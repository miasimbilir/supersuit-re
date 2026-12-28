/* In-game style menus (setting "menu_style": "game" = default, "windows" = the original Win95 dialogs and menu bar,
 * also used by the automated comparisons with the original).
 *
 * The game keeps doing the work: the pause menu replaces the quit dialog (the game's Esc handler pauses itself and calls
 * DialogBoxParamA), the options screen drives the game's own property sheet pages (created hidden; changes go through
 * the game's dialog procedures, leaving presses OK), level select posts the File menu's WM_COMMAND ids.
 * Texts: written in English here, drawn in the player's language (T(), lang.h).
 * Drawing: a 320x224 layer in game pixels with the game's own 8x8 sprite font, read from its memory at run time,
 * scaled into the 640x480 dialog overlay.
 *
 * Game addresses (WORM.EXE):
 *  0x445600  sprite font: +0x0a frame size (u16), +0x0c width, +0x0e height, pixels at +0x10 (0 = transparent);
 *            frame 0 = '!', ASCII order up to 'Z' ('#' is a TM sign, '<' '>' look like brackets, '@' is a copyright sign)
 *  0x43c460  pause(on), what the game calls around its dialogs
 *  0x403b0e  DialogProc of the quit dialog (IDOK posts WM_CLOSE; any command ends the dialog)
 *  0x446ce0  "give up the current game?" (LoadString'd at run time)
 *  0x40327e  the level commands of the File menu; they unlock per difficulty (0x446fd0 bit masks) */
#include "game_menu.h"
#include "../version.h"
#include "lang.h"
#include <stdlib.h>

#define GW 320
#define GH 224
#define ADDR_PAUSE     0x43c460u
#define ADDR_PAUSED    0x44cffcu   /* the game pauses itself when its window loses the focus */
#define ADDR_ABANDON   0x446ce0u
#define ADDR_LEVEL     0x4454b4u
#define ADDR_GAME      0x4af950u    /* >= 0x800: a real game, below: the recorded demo */
#define WM_KEYDOWN_    0x100u
#define WM_SYSKEYDOWN_ 0x104u
#define WM_CHAR_       0x102u
#define WM_COMMAND_    0x111u
#define WM_CLOSE_      0x10u
#define CMD_NEW_GAME   40036u
#define CMD_PROPERTIES 40038u
bool progress_have_save(void);      /* src/hooks/progress.c */
bool progress_to_lose(void);
void progress_continue_arm(void);

bool game_menu_enabled(void) {
    static int on = -1;
    if (on < 0) on = SDL_strcasecmp(setting_get("menu_style", "game"), "windows") != 0;
    return on;
}

/* ---------- 320x224 drawing ---------- */
static uint32_t buf[GH][GW];
/* while the game is stopped under a menu its palette is darkened */
static uint8_t pal_saved[256][3], pal_dark[256][3]; static bool dimmed;
static void px(int x, int y, uint32_t c) { if ((unsigned)x < GW && (unsigned)y < GH) buf[y][x] = c; }
static void fill(int x, int y, int w, int h, uint32_t c) { for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) px(i, j, c); }

typedef struct { uint32_t ink, shadow; } Ink;       /* shadow 0 = none */
/* over the game: light letters with a dark shadow; on the white title screen: dark sketch ink, no shadow */
static const Ink INK_NORMAL = { 0xFFB8B4C8u, 0xFF000000u }, INK_SELECTED = { 0xFFFFD040u, 0xFF000000u },
                 INK_OFF = { 0xFF686478u, 0xFF000000u }, INK_HEAD = { 0xFFFF7830u, 0xFF000000u },
                 INK_PAPER = { 0xFF303048u, 0 }, INK_PAPER_SELECTED = { 0xFFD84808u, 0 };

static struct { int h; } font;
static bool font_load(void) { Glyph8 g; font.h = 8; return glyph8('A', 0, &g); }
/* a letter advances by its inked columns + 1 */
static int glyph_span(uint32_t c, Glyph8 *g) { return glyph8(c, 0, g) ? g->right - g->left + 2 : 5; }
static int text_w(const char *s) { int w = 0; Glyph8 g; for (uint32_t c; (c = utf8_next(&s)) != 0; ) w += glyph_span(c, &g); return w > 0 ? w - 1 : 0; }
static void text(int x, int y, const char *s, Ink k) {
    for (int pass = k.shadow ? 0 : 1; pass < 2; pass++) {
        int cx = x; Glyph8 g; const char *p = s;
        for (uint32_t c; (c = utf8_next(&p)) != 0; ) {
            int w = glyph_span(c, &g);
            for (int j = 0; j < GLYPH_ROWS; j++) for (int i = g.left; i <= g.right; i++)
                if (g.row[j] >> i & 1) px(cx - g.left + i + !pass, y + j - GLYPH_TOP + !pass, pass ? k.ink : k.shadow);
            cx += w;
        }
    }
}
static void text_c(int cx, int y, const char *s, Ink k) { text(cx - text_w(s) / 2, y, s, k); }
/* the game's menu and dialog texts: "&New Game" -> "New Game", line breaks -> spaces, " Easy", "Jump:" -> "Easy", "Jump" */
static void clean(const char *s, char *o, size_t n) {
    size_t k = 0;
    while (*s == ' ' || *s == '\t') s++;
    for (; *s && k + 1 < n; s++) if (*s != '&') o[k++] = *s == '\n' || *s == '\t' || *s == '\r' ? ' ' : *s;
    while (k && (o[k - 1] == ' ' || o[k - 1] == ':')) k--;
    o[k] = 0;
}

/* ---------- menu state ----------
 * Vertical lists, one item per line, a worm as the cursor, the value on the same line in a right column.
 * Up/Down = choose, Left/Right = change the value, Enter = select / change, Esc = back. */
enum { S_TITLE, S_PAUSE, S_CONFIRM, S_OPTIONS, S_LEVELS, S_KEYS, S_PAD };
typedef struct { int kind, sel, scroll; } Screen;
static Screen stack[8]; static int depth;
enum { ACT_NONE, ACT_RESUME, ACT_QUIT, ACT_OPTIONS, ACT_COMMAND, ACT_START, ACT_CONTINUE };
static int pending, pending_cmd;                      /* action run outside input handling (modal loop / title tick) */
static int confirm_act, confirm_cmd; static char confirm_text[160];
static uint32_t quit_dlg, sheet;                      /* hidden quit dialog / property sheet being driven */
enum { CAPTURE_KEY = 1000, CAPTURE_PAD = 2000 };
static int capture_row = -1; static uint64_t capture_t; static bool capture_pad_armed;
static uint32_t focus_ctl;

/* the game is stopped inside a modal call (pause menu or property sheet): only then is the palette darkened */
static bool game_stopped(void) { return quit_dlg || sheet; }
static void dim_update(void) {
    bool want = depth > 0 && game_stopped();
    if (want && !dimmed) {
        memcpy(pal_saved, screen_palette, sizeof pal_saved);
        for (int i = 0; i < 256; i++) for (int k = 0; k < 3; k++) pal_dark[i][k] = (uint8_t)(screen_palette[i][k] * 2 / 5);
        memcpy(screen_palette, pal_dark, sizeof pal_dark);
        dimmed = true;
    } else if (!want && dimmed) {
        if (!memcmp(screen_palette, pal_dark, sizeof pal_dark)) memcpy(screen_palette, pal_saved, sizeof pal_saved);   /* unless the game set a new palette meanwhile */
        dimmed = false;
    }
}
bool game_menu_active(void) { return depth > 0; }
uint32_t game_menu_focus(void) { return depth > 0 ? focus_ctl : 0; }
static void push(int kind, int sel) { if (depth < 8) stack[depth++] = (Screen){ kind, sel, 0 }; dim_update(); dlg_changed(); }
static void pop(void) { if (depth > 0) depth--; capture_row = -1; dim_update(); dlg_changed(); }
static Screen *top(void) { return depth ? &stack[depth - 1] : NULL; }
static bool from_title(void) { return depth > 0 && stack[0].kind == S_TITLE; }

/* ---------- property sheet controls ---------- */
static Window *ctl_in(Window *page, uint32_t id) {
    for (int k = 0; page && k < page->child_n; k++) { Window *c = win_get(page->children[k]); if (c && c->id == id && c->kind != CTL_STATIC) return c; }
    return NULL;
}
/* control `id` on the page that has a control `mark` (ids repeat between pages) */
static Window *page_with(uint32_t mark) {
    uint32_t pages[16]; int n = dlg_sheet_pages(sheet, pages, 16);
    for (int i = 0; i < n; i++) { Window *p = win_get(pages[i]); if (ctl_in(p, mark)) return p; }
    return NULL;
}
static Window *ctl(uint32_t mark, uint32_t id) { return ctl_in(page_with(mark), id); }
enum { SFX_ON = 1008, MUSIC_ON = 1010, MUSIC_VOL = 1012, SFX_VOL = 1013, EASY = 1005 };   /* EASY + 1 normal, + 2 difficult */

enum { KEYS_N = 7 };
static const uint32_t KEY_IDS[KEYS_N] = { 1038, 1037, 1039, 1033, 1034, 1035, 1036 };
static const char *const KEY_NAMES[KEYS_N] = { "JUMP", "FIRE", "WHIP", "UP", "DOWN", "LEFT", "RIGHT" };
enum { PAD_N = 3 };                                   /* GP_SELECT does nothing in this game */
static Window *key_ctl(int i) { return ctl(1038, KEY_IDS[i]); }

/* ---------- option rows ---------- */
enum { R_DIFFICULTY, R_KEYS, R_PAD, R_MUSIC, R_MUSIC_VOL, R_SFX, R_SFX_VOL, R_FULLSCREEN, R_WIDESCREEN, R_FILTER, R_SPEED, R_LANGUAGE, R_LINK, R_COUNT };
static const char *const ROW_NAMES[R_COUNT] = { "DIFFICULTY", "KEYBOARD", "CONTROLLER", "MUSIC", "MUSIC VOLUME", "SOUND EFFECTS", "EFFECTS VOLUME",
                                                "FULL SCREEN", "WIDESCREEN", "FILTER", "GAME SPEED", "LANGUAGE", "RECOMP: MIASIMBILIR" };
static Window *row_ctl(int row) {
    switch (row) {
    case R_SFX: return ctl(SFX_ON, SFX_ON);
    case R_SFX_VOL: return ctl(SFX_ON, SFX_VOL);
    case R_MUSIC: return ctl(SFX_ON, MUSIC_ON);
    case R_MUSIC_VOL: return ctl(SFX_ON, MUSIC_VOL);
    default: return NULL;
    }
}
static bool fullscreen_now(void) { SDL_Window *w = present_window(); return w && (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN); }
static const char *onoff(bool v) { return v ? "ON" : "OFF"; }
static const char *const FILTERS[3] = { "sharp", "faithful", "crt" };   /* setting "filter" (window_present.c) */
static int filter_index(void) { const char *f = setting_get("filter", "sharp"); for (int i = 1; i < 3; i++) if (!SDL_strcasecmp(f, FILTERS[i])) return i; return 0; }
static bool speed_70hz(void) { return !SDL_strcasecmp(setting_get("game_speed", "normal"), "70hz"); }
void game_speed_changed(void);                        /* winmm.c */
static int difficulty_now(void) { for (int i = 0; i < 3; i++) { Window *c = ctl(EASY, EASY + (uint32_t)i); if (c && c->state) return i; } return 1; }
/* volume 0..9 (vertical trackbars: the top, i.e. the minimum position, is full volume) */
static int vol_level(Window *c) { int range = c->tb_max - c->tb_min; return range > 0 ? ((c->tb_max - (int)c->state) * 9 + range / 2) / range : 0; }
static void row_value(int row, char *o, size_t n) {
    static const char *const WIDE[3] = { "4:3", "16:9", "16:10" }, *const HARD[3] = { "EASY", "NORMAL", "DIFFICULT" };
    Window *c = row_ctl(row);
    switch (row) {
    case R_LANGUAGE: SDL_strlcpy(o, lang_name(lang_now()), n); return;
    case R_DIFFICULTY: SDL_strlcpy(o, HARD[difficulty_now()], n); return;
    case R_SFX_VOL: case R_MUSIC_VOL: if (c) SDL_snprintf(o, n, "%d", vol_level(c)); return;
    case R_SFX: case R_MUSIC: if (c) SDL_strlcpy(o, onoff(c->state != 0), n); return;
    case R_FULLSCREEN: SDL_strlcpy(o, onoff(fullscreen_now()), n); return;
    case R_WIDESCREEN: SDL_strlcpy(o, WIDE[SDL_clamp(setting_get_int("widescreen", 0), 0, 2)], n); return;
    case R_FILTER: SDL_strlcpy(o, FILTERS[filter_index()], n); return;
    case R_SPEED: SDL_strlcpy(o, speed_70hz() ? "FAST 70 HZ" : "NORMAL", n); return;
    default: return;
    }
}

/* ---------- level list (the game's File menu: enabled items are the levels reached) ---------- */
typedef struct { uint16_t id; char text[64]; } Level;
static int levels_get(Level *lv, int max) {
    uint16_t ids[64], fl[64]; char tx[64][64];
    int n = dlg_menu_items(0, ids, fl, tx, 64), k = 0;
    for (int i = 0; i < n && k < max; i++) {
        bool level = (ids[i] >= 40001 && ids[i] <= 40023) || (ids[i] >= 40031 && ids[i] <= 40034) || ids[i] == 40047;
        if (level && !(fl[i] & 3)) { lv[k].id = ids[i]; clean(tx[i], lv[k].text, sizeof lv[k].text); k++; }
    }
    return k;
}
/* the game asks before giving up a game in progress (same test as 0x40327e) */
static bool game_in_progress(void) { return R32(ADDR_LEVEL) != 29 && R32(ADDR_GAME) >= 0x800; }

/* ---------- items of the current screen ---------- */
typedef struct { char label[64], value[64]; int tag; bool changeable, disabled; } Item;
enum { T_START, T_RESUME, T_OPTIONS, T_LEVELS, T_QUIT, T_YES, T_NO, T_CONTINUE, T_TITLE };
#define ITEM_MAX 32
static Item *add(Item *it, int *n, const char *label, int tag) { Item *i = &it[(*n)++]; SDL_strlcpy(i->label, T(label), sizeof i->label); i->tag = tag; return i; }
static int items(Item *it) {
    Screen *s = top(); if (!s) return 0;
    int n = 0; bool blink = (SDL_GetTicks() / 400) & 1;
    memset(it, 0, sizeof(Item) * ITEM_MAX);
    switch (s->kind) {
    case S_TITLE:
        if (progress_have_save()) add(it, &n, "CONTINUE", T_CONTINUE);
        add(it, &n, "NEW GAME", T_START);
        add(it, &n, "LEVEL SELECT", T_LEVELS); add(it, &n, "OPTIONS", T_OPTIONS); add(it, &n, "QUIT", T_QUIT);
        break;
    case S_PAUSE:
        add(it, &n, "RESUME", T_RESUME); add(it, &n, "OPTIONS", T_OPTIONS); add(it, &n, "LEVEL SELECT", T_LEVELS);
        add(it, &n, "MAIN MENU", T_TITLE); add(it, &n, "QUIT", T_QUIT);
        break;
    case S_CONFIRM: add(it, &n, "YES", T_YES); add(it, &n, "NO", T_NO); break;
    case S_LEVELS: {
        Level lv[ITEM_MAX]; int nl = levels_get(lv, ITEM_MAX - 1);
        for (int i = 0; i < nl; i++) add(it, &n, lv[i].text, lv[i].id);
        break;
    }
    case S_OPTIONS:
        for (int r = 0; r < R_COUNT; r++) {
            if (r == R_LINK && !from_title()) continue;   /* not during a game */
            Window *c = row_ctl(r);
            Item *i = add(it, &n, ROW_NAMES[r], r);
            char v[64] = ""; row_value(r, v, sizeof v); SDL_strlcpy(i->value, T(v), sizeof i->value);
            i->changeable = r != R_KEYS && r != R_PAD && r != R_LINK;
            i->disabled = (c && c->disabled) || (r == R_DIFFICULTY && !from_title());   /* a new difficulty ends the game being played */
        }
        break;
    case S_KEYS:
        for (int k = 0; k < KEYS_N; k++) {
            Window *c = key_ctl(k); Item *i = add(it, &n, KEY_NAMES[k], k);
            i->disabled = !c || c->disabled;
            SDL_strlcpy(i->value, capture_row == CAPTURE_KEY + k ? (blink ? T("PRESS A KEY") : "") : c ? T(c->text) : "", sizeof i->value);
        }
        break;
    case S_PAD:                                       /* same order as GP_JUMP, GP_SHOOT, GP_WHIP */
        for (int k = 0; k < PAD_N; k++) {
            Item *i = add(it, &n, KEY_NAMES[k], k);
            i->disabled = !gpad_get();
            SDL_strlcpy(i->value, capture_row == CAPTURE_PAD + k ? (blink ? T("PRESS A BUTTON") : "") : T(gpad_button_name(gpad_action_button(k))), sizeof i->value);
        }
        break;
    }
    return n;
}

/* ---------- actions ---------- */
#define ASK_OVERWRITE "Start a new game? Your saved progress will be lost."
static void ask(int act, int cmd, const char *msg) {
    confirm_act = act; confirm_cmd = cmd; char m[160]; clean(msg, m, sizeof m); SDL_strlcpy(confirm_text, T(m), sizeof confirm_text);
    push(S_CONFIRM, 1);                               /* default NO */
}
static void do_action(int act, int cmd) { pending = act; pending_cmd = cmd; }
static bool cur_item(Item *o) { Item it[ITEM_MAX]; Screen *s = top(); int n = items(it); if (!s || s->sel < 0 || s->sel >= n) return false; *o = it[s->sel]; return true; }
/* Left (-1) / Right (+1): change the value of the selected line */
static void change(int dir) {
    Screen *s = top(); Item it;
    if (!s || s->kind != S_OPTIONS || !cur_item(&it) || it.disabled || !it.changeable) return;
    Window *c = row_ctl(it.tag);
    switch (it.tag) {
    case R_DIFFICULTY: { Window *d = ctl(EASY, EASY + (uint32_t)((difficulty_now() + dir + 3) % 3)); if (d) dlg_click(d->h); break; }
    case R_SFX_VOL: case R_MUSIC_VOL:
        if (c) { int range = c->tb_max - c->tb_min, lvl = SDL_clamp(vol_level(c) + dir, 0, 9); dlg_track_set(c->h, c->tb_max - (range * lvl + 4) / 9); }
        break;
    case R_SFX: case R_MUSIC: if (c) dlg_click(c->h); break;
    case R_FULLSCREEN: setting_set_int("fullscreen", !fullscreen_now()); present_apply_display_settings(); break;
    case R_WIDESCREEN: setting_set_int("widescreen", (SDL_clamp(setting_get_int("widescreen", 0), 0, 2) + dir + 3) % 3); present_apply_display_settings(); break;
    case R_FILTER: setting_set("filter", FILTERS[(filter_index() + dir + 3) % 3]); present_apply_display_settings(); break;
    case R_LANGUAGE: lang_step(dir); break;
    case R_SPEED: setting_set("game_speed", speed_70hz() ? "normal" : "70hz"); game_speed_changed(); break;
    }
    dlg_changed();
}
static void move_sel(int dir) {
    Screen *s = top(); if (!s) return;
    Item it[ITEM_MAX]; int n = items(it); if (n <= 0) return;
    s->sel = ((s->sel + dir) % n + n) % n;            /* wraps around */
    dlg_changed();
}
/* the maker's page, in the player's browser; automated runs only log it */
static void open_link(void) {
    log_msg("link: " APP_LINK);
    if (!test_auto() && !SDL_OpenURL(APP_LINK)) log_msg("link: cannot open it: %s", SDL_GetError());
}
static void activate(void) {
    Screen *s = top(); Item it; if (!s || !cur_item(&it)) return;
    switch (s->kind) {
    case S_TITLE: case S_PAUSE:
        switch (it.tag) {
        case T_CONTINUE: do_action(ACT_CONTINUE, 0); break;
        case T_START: if (progress_to_lose()) ask(ACT_START, 0, ASK_OVERWRITE); else do_action(ACT_START, 0); break;
        case T_RESUME: do_action(ACT_RESUME, 0); break;
        case T_OPTIONS: do_action(ACT_OPTIONS, 0); break;
        case T_LEVELS: push(S_LEVELS, 0); break;
        case T_TITLE: ask(ACT_COMMAND, (int)CMD_NEW_GAME, GS(ADDR_ABANDON)); break;   /* File > New Game returns to the title */
        case T_QUIT: ask(ACT_QUIT, 0, "Quit this adventure?"); break;
        }
        return;
    case S_CONFIRM: if (it.tag == T_YES) do_action(confirm_act, confirm_cmd); else pop(); return;
    case S_LEVELS:
        if (game_in_progress()) ask(ACT_COMMAND, it.tag, GS(ADDR_ABANDON));
        else if (progress_to_lose()) ask(ACT_COMMAND, it.tag, ASK_OVERWRITE);
        else do_action(ACT_COMMAND, it.tag);
        return;
    case S_OPTIONS:
        if (it.tag == R_KEYS) push(S_KEYS, 0);
        else if (it.tag == R_PAD) push(S_PAD, 0);
        else if (it.tag == R_LINK) open_link();
        else if (it.tag != R_MUSIC_VOL && it.tag != R_SFX_VOL) change(1);
        return;
    case S_KEYS: {
        Window *c = key_ctl(it.tag); if (!c || c->disabled) return;
        capture_row = CAPTURE_KEY + it.tag; focus_ctl = c->h; dlg_set_focus(c->parent, c->h); dlg_changed();
        return;
    }
    case S_PAD: if (gpad_get()) { capture_row = CAPTURE_PAD + it.tag; capture_t = SDL_GetTicks(); capture_pad_armed = false; dlg_changed(); } return;
    }
}
static void back(void) {
    Screen *s = top(); if (!s) return;
    if (capture_row >= 0) { capture_row = -1; dlg_changed(); return; }
    if (s->kind == S_PAUSE) do_action(ACT_RESUME, 0);
    else if (s->kind == S_TITLE) { Item it[ITEM_MAX]; s->sel = items(it) - 1; dlg_changed(); }   /* Esc on the title menu: go to QUIT */
    else pop();
}

/* ---------- input ---------- */
static void capture_key(uint32_t msg, uint32_t vk, uint32_t l) {
    Window *c = key_ctl(capture_row - CAPTURE_KEY); capture_row = -1; dlg_changed();
    if (!c || vk == 0x1B) return;
    uint32_t h = c->h;
    win_call(c->parent, 0, 0, 0);                     /* WM_NULL: the page procs note their window on any message */
    /* same path as a key pressed in the game's key box (window_dialog.c dlg_key: subclassed edit control) */
    win_call(h, msg, vk, l);
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9') || vk == ' ')
        if (win_get(h)) win_call(h, WM_CHAR_, vk >= 'A' && vk <= 'Z' ? vk + 32 : vk, l);
    log_msg("game menu: key %02x assigned -> \"%s\"", vk, win_get(h) ? win_get(h)->text : "?");
}
bool game_menu_key(uint32_t msg, uint32_t vk, uint32_t l) {
    if (!depth) return false;
    if (msg != WM_KEYDOWN_ && msg != WM_SYSKEYDOWN_) return true;
    bool repeat = l & (1u << 30);
    if (capture_row >= CAPTURE_PAD) { if (vk == 0x1B) back(); return true; }   /* waiting for a controller button */
    if (capture_row >= CAPTURE_KEY) { if (!repeat) capture_key(msg, vk, l); return true; }
    switch (vk) {
    case 0x26: move_sel(-1); break;
    case 0x28: move_sel(1); break;
    case 0x25: change(-1); break;
    case 0x27: change(1); break;
    case 0x0D: case 0x20: if (!repeat) activate(); break;
    case 0x1B: if (!repeat) back(); break;
    }
    return true;
}
/* while a menu is open its keys are not game keys (the game also ends its pause on any key it polls as pressed) */
int game_menu_async_key(uint32_t vk) { (void)vk; return depth > 0 ? 0 : -1; }

static int geo_x0, geo_x1, geo_y0, geo_rh, geo_first, geo_vis, geo_vx;   /* set while drawing, used by the mouse */
bool game_menu_mouse(int kind, int x, int y, int button) {
    if (!depth) return false;
    if (capture_row >= 0 || kind != 1) return true;
    if (button == 3) { back(); return true; }
    int gx = x / 2, gy = y * GH / SCREEN_H;
    if (geo_rh <= 0 || gx < geo_x0 - 16 || gx >= geo_x1 + 16) return true;
    if (gy < geo_y0) { if (gy >= geo_y0 - geo_rh && geo_first > 0) move_sel(-1); return true; }   /* the "more above" marker */
    Screen *s = top(); Item it[ITEM_MAX]; int n = items(it), r = (gy - geo_y0) / geo_rh, i = geo_first + r;
    if (r >= geo_vis) { if (r == geo_vis && i < n) move_sel(1); return true; }
    if (i >= n) return true;
    if (i != s->sel) { s->sel = i; dlg_changed(); return true; }
    if (it[i].changeable && geo_vx && gx >= geo_vx - 8) change(1); else activate();   /* click on the value: next value */
    return true;
}

/* ---------- controller ---------- */
static void game_pause(int on);
static uint32_t pad_prev;
enum { P_UP = 1, P_DOWN = 2, P_LEFT = 4, P_RIGHT = 8, P_A = 16, P_B = 32, P_START = 64, P_ANY = 128 };
static uint32_t pad_state(void) {                     /* by position: south (A / Cross) confirms, east (B / Circle) goes back */
    if (!gpad_get()) return 0;
    uint32_t b = 0;
    for (int d = 0; d < 4; d++) if (gpad_dir(d)) b |= 1u << d;
    if (gpad_pressed(SDL_GAMEPAD_BUTTON_SOUTH)) b |= P_A;
    if (gpad_pressed(SDL_GAMEPAD_BUTTON_EAST)) b |= P_B;
    if (gpad_pressed(SDL_GAMEPAD_BUTTON_START)) b |= P_START;
    if (gpad_pressed(SDL_GAMEPAD_BUTTON_WEST) || gpad_pressed(SDL_GAMEPAD_BUTTON_NORTH)) b |= P_ANY;
    return b;
}
/* Buttons that become keys while no game-style menu is open. In a level Start = Esc (pause menu). With the Win95 dialogs:
 * title ("Hit any key"): any button = Enter; dialog: A = Enter, B = Esc, directions = arrows. */
uint32_t game_menu_pad_key(void) {
    if (depth) return 0;
    uint32_t b = pad_state(), pressed = b & ~pad_prev; pad_prev = b;
    if (!pressed) return 0;
    if (!game_menu_enabled()) {
        static const uint8_t ARROW[4] = { 0x26, 0x28, 0x25, 0x27 };
        if (dlg_input_active()) {
            gpad_block_game_input();                  /* the button that closes the dialog must not make Jim jump */
            if (pressed & P_A) return 0x0D;
            if (pressed & (P_B | P_START)) return 0x1B;
            for (int d = 0; d < 4; d++) if (pressed & 1u << d) return ARROW[d];
            return 0;
        }
        if (R32(ADDR_LEVEL) == 29) return pressed & (P_A | P_B | P_START | P_ANY) ? 0x0D : 0;
    }
    if (R32(ADDR_PAUSED) && !game_stopped() && pressed & (P_A | P_B | P_START | P_ANY)) {   /* paused by losing the focus: any button goes on */
        gpad_block_game_input(); game_pause(0);
        return 0;
    }
    return pressed & P_START ? 0x1B : 0;
}
static void pad_dir(uint32_t d) {
    if (d & P_UP) move_sel(-1);
    if (d & P_DOWN) move_sel(1);
    if (d & P_LEFT) change(-1);
    if (d & P_RIGHT) change(1);
}
static void pad_poll(void) {
    gpad_block_game_input();
    static uint64_t repeat_t; static uint32_t repeat_dir;
    uint32_t b = pad_state(), pressed = b & ~pad_prev; pad_prev = b;
    uint64_t t = SDL_GetTicks();
    if (capture_row >= CAPTURE_PAD) {                 /* the next button (Start cancels) */
        int btn = gpad_any_button();
        if (btn < 0) capture_pad_armed = true;
        else if (capture_pad_armed) {
            int a = capture_row - CAPTURE_PAD; capture_row = -1; dlg_changed();
            if (btn != SDL_GAMEPAD_BUTTON_START) gpad_assign(a, btn);
            pad_prev = ~0u;                           /* the button just assigned does not also act in the menu */
        }
        if (t - capture_t > 8000 || !gpad_get()) { capture_row = -1; dlg_changed(); }
        return;
    }
    if (capture_row >= CAPTURE_KEY) { if (pressed & P_B) back(); return; }   /* waiting for a keyboard key */
    pad_dir(pressed);
    if (pressed & P_A) activate();
    else if (pressed & P_B) back();
    else if (pressed & P_START) {                     /* closes the pause menu, selects on the title menu */
        Screen *s = top();
        if (s && s->kind == S_PAUSE) do_action(ACT_RESUME, 0); else if (s && s->kind == S_TITLE) activate(); else back();
    }
    uint32_t dir = b & (P_UP | P_DOWN | P_LEFT | P_RIGHT);
    if (pressed & dir) { repeat_dir = dir; repeat_t = t + 350; }
    else if (dir && dir == repeat_dir && t >= repeat_t) { repeat_t = t + 110; pad_dir(dir); }
    else if (!dir) repeat_dir = 0;
}

/* ---------- drawing ---------- */
/* cursor: a little worm crawling towards the text, two frames ('#' body, '+' light, 'o' outline and eye) */
static void worm(int x, int y, bool f) {
    static const char *const art[2][7] = {
        { "............", ".......ooo..", ".ooo..o###o.", "o###oo##+o#o", "o####o#####o", ".oo#####ooo.", "...ooooo...." },
        { "............", ".......ooo..", "......o###o.", ".ooooo##+o#o", "o##########o", "o#######ooo.", ".ooooooo...." },
    };
    for (int j = 0; j < 7; j++) for (int i = 0; i < 12; i++) {
        char c = art[f][j][i];
        if (c != '.') px(x + i, y + j, c == '#' ? 0xFFE88870u : c == '+' ? 0xFFFFF0E0u : 0xFF401818u);
    }
}
static void tri(int x, int y, int dir, Ink k) {       /* small solid triangle: 0 up, 1 down, 2 left, 3 right; 4 px high */
    for (int pass = k.shadow ? 0 : 1; pass < 2; pass++) for (int j = 0; j < 4; j++) {
        int a = dir == 0 || dir == 2 ? j : 3 - j, o = !pass; uint32_t c = pass ? k.ink : k.shadow;
        if (dir < 2) fill(x - a + o, y + j + o, 2 * a + 1, 1, c); else fill(x + j + o, y - a + o, 1, 2 * a + 1, c);
    }
}
static int wrap_lines(const char *s, char out[4][128], int max_w) {
    int n = 0; out[0][0] = 0;
    while (*s && n < 4) {
        while (*s == ' ') s++;
        size_t len = 0, fit = 0;
        for (;;) {                                    /* add words while they fit */
            size_t e = len; while (s[e] == ' ') e++;
            while (s[e] && s[e] != ' ') e++;
            if (e == len || e >= 128) break;
            char t[128]; SDL_strlcpy(t, s, e + 1);
            if (fit && text_w(t) > max_w) break;
            len = fit = e;
        }
        if (!fit) break;
        SDL_strlcpy(out[n++], s, fit + 1); s += fit;
    }
    return n;
}
static void draw_menu(void) {
    Screen *s = top(); Item it[ITEM_MAX]; int n = items(it);
    if (!s || n <= 0) { geo_rh = 0; return; }
    bool paper = s->kind == S_TITLE;                  /* straight on the white title screen, beside the sketched Jim */
    int fh = font.h, rh = fh + (paper && n < 5 ? 6 : 4), vis = SDL_min(n, paper ? n : 13);
    s->sel = SDL_clamp(s->sel, 0, n - 1);
    s->scroll = SDL_clamp(s->scroll, s->sel - vis + 1, s->sel);
    s->scroll = SDL_clamp(s->scroll, 0, n - vis);

    char lines[4][128]; int nl = 0;                    /* heading */
    if (s->kind == S_CONFIRM) nl = wrap_lines(confirm_text, lines, 200);
    else if (!paper) {
        const char *head = s->kind == S_PAUSE ? "PAUSED" : s->kind == S_OPTIONS ? "OPTIONS" : s->kind == S_LEVELS ? "LEVEL SELECT" : s->kind == S_KEYS ? "KEYBOARD" : "CONTROLLER";
        SDL_strlcpy(lines[nl++], T(head), 128);
        if (s->kind == S_PAD) { const char *nm = gpad_name(); SDL_strlcpy(lines[nl++], nm ? nm : T("NO CONTROLLER"), 128); }
        while (s->kind == S_PAD && text_w(lines[1]) > 240) lines[1][SDL_strlen(lines[1]) - 1] = 0;
    }
    int lw = 0, vw = 0;                               /* labels left-aligned, values left-aligned in a second column */
    for (int i = 0; i < n; i++) { if (s->kind != S_OPTIONS || it[i].tag != R_LINK) lw = SDL_max(lw, text_w(it[i].label)); vw = SDL_max(vw, text_w(it[i].value)); }
    if (s->kind == S_OPTIONS) vw = SDL_max(vw, SDL_max(text_w(T("FAST 70 HZ")), text_w("FRANÇAIS")));     /* the panel does not change its width with the values */
    if (s->kind == S_KEYS) vw = SDL_max(vw, text_w(T("PRESS A KEY")));
    if (s->kind == S_PAD) vw = SDL_max(vw, text_w(T("PRESS A BUTTON")));
    int gap = vw ? 24 : 0, bw = lw + gap + vw, bh = vis * rh - (rh - fh), head_h = nl ? nl * (fh + 3) + 7 : 0;
    int x0 = (GW - bw) / 2 + 7, y0 = (GH - bh - head_h) / 2 + head_h;
    if (paper) { x0 = SDL_min(196, GW - 6 - lw); y0 = 156 + (GH - 156 - bh) / 2; }
    int vx = x0 + lw + gap;
    if (!paper) {
        int half = bw / 2 + 24, ty = y0 - head_h - 10, by = y0 + bh + 10;
        for (int i = 0; i < nl; i++) half = SDL_max(half, text_w(lines[i]) / 2 + 12);
        half = SDL_min(half, GW / 2 - 4);
        int l = GW / 2 - half;
        fill(l, ty, 2 * half, by - ty, 0xE0141024u);
        fill(l, ty, 2 * half, 1, 0xFF7058A0u); fill(l, by - 1, 2 * half, 1, 0xFF7058A0u);
        fill(l, ty, 1, by - ty, 0xFF7058A0u); fill(l + 2 * half - 1, ty, 1, by - ty, 0xFF7058A0u);
        for (int i = 0; i < nl; i++) text_c(GW / 2, y0 - head_h + i * (fh + 3), lines[i], i && s->kind == S_PAD ? INK_OFF : INK_HEAD);
    }
    if (paper) {                                       /* top corners: version and maker */
        const Ink grey = { 0xFF9898A8u, 0 };
        text(4, 3, APP_NAME " " RC_VERSION, grey);
        text(GW - 4 - text_w("RECOMP: MIASIMBILIR"), 3, "RECOMP: MIASIMBILIR", grey);
    }
    for (int r = 0; r < vis; r++) {
        int i = s->scroll + r, y = y0 + r * rh;
        bool sel = i == s->sel;
        Ink k = paper ? (sel ? INK_PAPER_SELECTED : INK_PAPER) : it[i].disabled ? INK_OFF : sel ? INK_SELECTED : INK_NORMAL;
        text(x0, y, it[i].label, k);
        if (it[i].value[0]) {
            text(vx, y, it[i].value, k);
            if (sel && it[i].changeable && !it[i].disabled) { tri(vx - 9, y + fh / 2, 2, k); tri(vx + text_w(it[i].value) + 5, y + fh / 2, 3, k); }
        }
        if (sel) worm(x0 - 17, y, (SDL_GetTicks() / 300) & 1);
    }
    if (s->scroll > 0) tri(GW / 2, y0 - 6, 0, INK_NORMAL);
    if (s->scroll + vis < n) tri(GW / 2, y0 + bh + 2, 1, INK_NORMAL);
    geo_x0 = x0; geo_x1 = x0 + bw; geo_y0 = y0; geo_rh = rh; geo_first = s->scroll; geo_vis = vis; geo_vx = vw ? vx : 0;
}
void game_menu_render(uint32_t *layer, const char *loading_text) {
    if (!font_load()) return;
    memset(buf, 0, sizeof buf);
    if (depth) draw_menu();
    else if (loading_text) text_c(GW / 2, GH / 2 - 4, T(loading_text), INK_NORMAL);
    else return;
    for (int y = 0; y < SCREEN_H; y++) {
        const uint32_t *src = buf[y * GH / SCREEN_H];
        uint32_t *d = layer + (size_t)y * SCREEN_W;
        for (int x = 0; x < SCREEN_W; x++) if (src[x >> 1] >> 24) d[x] = src[x >> 1];
    }
}

/* ---------- title menu ---------- */
static bool start_wanted;                             /* NEW GAME / CONTINUE chosen: the title loop leaves */
static uint64_t title_seen, title_quiet_until;
/* called by the title loop after each of its frames (src/hooks/title.c) */
int game_menu_title_frame(void) {
    if (!game_menu_enabled()) return TITLE_ORIGINAL;
    uint64_t t = title_seen = SDL_GetTicks();
    if (start_wanted) { start_wanted = false; log_msg("game menu: start"); return TITLE_START; }
    if (!depth && t >= title_quiet_until) { push(S_TITLE, 0); log_msg("game menu: title menu"); }
    return TITLE_STAY;
}
static void run_pending(void);
static void game_pause(int on) { uint32_t a = (uint32_t)on; guest_call(ADDR_PAUSE, 1, &a); }
/* the window has the focus again. The game stays paused until it sees a key, but on the title screen every key belongs to
 * the menu: go on at once there. */
static bool resume_title;
void game_menu_focus_gained(void) { resume_title = true; }
void game_menu_tick(void) {
    run_pending();
    if (resume_title) {
        resume_title = false;
        if (game_menu_enabled() && !game_stopped() && R32(ADDR_LEVEL) == 29 && R32(ADDR_PAUSED)) game_pause(0);
    }
    if (game_stopped() || !from_title()) return;
    if (SDL_GetTicks() - title_seen > 1000 && R32(ADDR_LEVEL) != 29) { while (depth) pop(); return; }   /* the game left the title by itself */
    pad_poll();
}

/* ---------- modal loops ---------- */
static void modal_loop(bool (*finished)(void)) {
    uint64_t last_t = 0;
    while (!finished() && !quit_pending()) {
        timers_pump();
        events_pump();
        pad_poll();
        int count = 0;
        while (!finished() && count++ < 32 && pump_one_message()) {}
        run_pending();
        if (finished()) break;
        uint64_t t = SDL_GetTicks();
        if (t - last_t >= 15) { last_t = t; dlg_changed(); dlg_refresh_present(true); }
        SDL_Delay(test_auto() ? 2 : 1);
    }
}
static int pause_base; static bool pause_done;
static bool pause_finished(void) { return pause_done || !win_get(quit_dlg); }
static void run_pending(void) {
    int act = pending, cmd = pending_cmd; pending = ACT_NONE;
    if (act == ACT_NONE) return;
    uint32_t w = main_window(); if (!w) return;
    if (act == ACT_OPTIONS) {                         /* the game's own File > Properties: pause, property sheet, resume */
        log_msg("game menu: options");
        if (!quit_dlg) { post_message(w, WM_COMMAND_, CMD_PROPERTIES, 0); return; }   /* title: the game's message loop runs it */
        win_call(w, WM_COMMAND_, CMD_PROPERTIES, 0);
        game_pause(1);                                /* the command resumed the game: we are still in the pause menu */
        return;
    }
    if (!quit_dlg) {                                  /* title menu */
        while (depth) pop();
        title_quiet_until = SDL_GetTicks() + 3000;
        if (act == ACT_CONTINUE) progress_continue_arm();
        if (R32(ADDR_PAUSED)) game_pause(0);          /* chosen while the window was in the background */
        if (act == ACT_START || act == ACT_CONTINUE) start_wanted = true;
        if (act == ACT_COMMAND) { log_msg("game menu: WM_COMMAND %d", cmd); post_message(w, WM_COMMAND_, (uint32_t)cmd, 0); }
        if (act == ACT_QUIT) { log_msg("game menu: quit"); post_message(w, WM_CLOSE_, 0, 0); }
        return;
    }
    while (depth > pause_base + 1) pop();
    log_msg("game menu: %s", act == ACT_QUIT ? "quit" : act == ACT_COMMAND ? "level command" : "resume");
    win_call(quit_dlg, WM_COMMAND_, act == ACT_QUIT ? 1 : 2, 0);   /* IDOK posts WM_CLOSE; after IDCANCEL the game resumes */
    if (act == ACT_COMMAND) post_message(w, WM_COMMAND_, (uint32_t)cmd, 0);
    pause_done = true;
}

/* DialogBoxParamA with the quit dialog */
uint32_t game_menu_quit_dialog(uint32_t hdlg) {
    Window *p = win_get(hdlg); if (!p) return 2;
    if (R32(ADDR_LEVEL) == 29) { win_destroy(hdlg); return 2; }   /* title screen just appearing: its menu is about to open */
    p->visible = false; p->modal = true;
    quit_dlg = hdlg; pause_done = false; pause_base = depth;
    push(S_PAUSE, 0);
    log_msg("game menu: pause menu");
    modal_loop(pause_finished);
    while (depth > pause_base) pop();
    p = win_get(hdlg);
    uint32_t r = p ? (uint32_t)p->result : 2;
    if (p) win_destroy(hdlg);
    quit_dlg = 0;
    dim_update();
    dlg_changed();
    dlg_refresh_present(false);
    return r;
}

static int sheet_base;
static bool sheet_finished(void) { return depth <= sheet_base; }
/* PropertySheetA: its pages exist but stay hidden; returning 1 applies them (window_dialog.c presses OK) */
uint32_t game_menu_property_sheet(uint32_t hs) {
    sheet = hs; sheet_base = depth;
    push(S_OPTIONS, 0);
    if (!from_title()) stack[depth - 1].sel = R_KEYS;   /* the difficulty cannot be changed during a game */
    modal_loop(sheet_finished);
    while (depth > sheet_base) pop();
    capture_row = -1; focus_ctl = 0; sheet = 0;
    dim_update();
    return 1;
}
