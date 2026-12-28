/* Words that are sprites, in the player's language: the floating CONTINUE sign ("ob_conti") and RUN HERE ("bl_help").
 *
 * After the game has loaded them, a new set in the same format takes their place. CONTINUE: thin pen strokes of our own that pulse
 * and spin away in the manner of the original; its last frame (the arrow) and the arrow of RUN HERE stay the player's copy.
 * The signposts of single levels ("bl_free2" STUD / WIMP, "bl_free" ADVANCED / HOME) and the plate of the door lever ("dr_lock"
 * CLOSED / OPEN) keep the player's picture; only the lettering is painted over and written anew.
 * Set: +0 magic, +4 name, +0xa number of frames, +0xc offset of every frame; frame: width, height, x, y offset, then the rows
 * (0-0x7d skip, 0x80+ pixels, 0x7f next row, 0x7e end). */
#include "hooks.h"
#include "../compat/common.h"
#include "../compat/lang.h"
#include <SDL3/SDL.h>
#include <math.h>
#include <string.h>

#define CONTINUE_SET 0x4adf50u
#define HELP_SET     0x4ad3c0u
#define MAGIC        0x34561234u
#define S 160                                         /* drawing board; the sprite's own point is in the middle */
enum { BLUE = 49, PALE = 50, SKY = 51, WHITE = 52, BLACK = 53 };
static uint8_t board[S][S];

/* the used part of the board as a frame at `a`; returns the end */
static uint32_t frame_write(uint32_t a) {
    int x0 = S, x1 = -1, y0 = S, y1 = -1;
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) if (board[y][x]) { x0 = SDL_min(x0, x); x1 = SDL_max(x1, x); y0 = SDL_min(y0, y); y1 = SDL_max(y1, y); }
    if (x1 < 0) { x0 = x1 = y0 = y1 = S / 2; }
    W32(a, (uint32_t)(x1 - x0 + 1)); W32(a + 4, (uint32_t)(y1 - y0 + 1)); W32(a + 8, (uint32_t)(x0 - S / 2)); W32(a + 12, (uint32_t)(y0 - S / 2));
    uint32_t d = a + 0x10;
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; ) {
            int n = 0; bool ink = board[y][x] != 0;
            while (x + n <= x1 && n < 0x60 && (board[y][x + n] != 0) == ink) n++;
            if (ink) { W8(d++, (uint8_t)(0x7f + n)); for (int i = 0; i < n; i++) W8(d++, board[y][x + i]); }
            else if (x + n <= x1) W8(d++, (uint8_t)n);
            x += n;
        }
        W8(d++, y == y1 ? 0x7e : 0x7f);
    }
    return (d + 3) & ~3u;
}
static void frame_read(uint32_t set, uint32_t k) {    /* onto the board */
    uint32_t a = set + R32(set + 0xc + 4 * k), d = a + 0x10;
    int w = (int)R32(a), h = (int)R32(a + 4), x0 = S / 2 + (int)R32(a + 8), y0 = S / 2 + (int)R32(a + 12), x = 0, y = 0;
    memset(board, 0, sizeof board);
    while (y < h) {
        uint8_t c = R8(d++);
        if (c & 0x80) for (int i = c - 0x7f; i > 0; i--, x++) { uint8_t v = R8(d++); if (x < w && x + x0 >= 0 && x + x0 < S && y + y0 >= 0 && y + y0 < S) board[y + y0][x + x0] = v; }
        else if (c < 0x7e) x += c; else if (c == 0x7e) break; else { x = 0; y++; }
    }
}

/* ---------- pen strokes: x, y in tenths of the letter's height; -1 lifts the pen ---------- */
typedef struct { char ch; int8_t w; int8_t p[26]; } Strokes;
#define UP (-1)
#define END (-2)
static const Strokes LETTERS[] = {
    { 'A', 7, { 0,10, 3,0, 7,10, UP, 1,6, 6,6, END } },       { 'C', 6, { 6,2, 4,0, 1,1, 0,4, 0,7, 2,10, 4,10, 6,8, END } },
    { 'D', 6, { 0,10, 0,0, 3,0, 6,3, 6,7, 3,10, 0,10, END } }, { 'E', 5, { 5,0, 0,0, 0,10, 5,10, UP, 0,5, 4,5, END } },
    { 'I', 1, { 0,0, 0,10, END } },                           { 'M', 9, { 0,10, 0,0, 4,5, 9,0, 9,10, END } },
    { 'N', 6, { 0,10, 0,0, 6,10, 6,0, END } },                { 'O', 6, { 2,0, 4,0, 6,3, 6,7, 4,10, 2,10, 0,7, 0,3, 2,0, END } },
    { 'R', 6, { 0,10, 0,0, 4,0, 6,2, 4,5, 0,5, UP, 3,5, 6,10, END } }, { 'T', 6, { 0,0, 6,0, UP, 3,0, 3,10, END } },
    { 'U', 6, { 0,0, 0,8, 2,10, 4,10, 6,8, 6,0, END } },      { 'V', 6, { 0,0, 3,10, 6,0, END } },
    { 'W', 9, { 0,0, 2,10, 4,3, 6,10, 9,0, END } },           { 'F', 5, { 5,0, 0,0, 0,10, UP, 0,5, 4,5, END } },
    { 'G', 6, { 6,2, 4,0, 1,1, 0,4, 0,7, 2,10, 5,10, 6,6, 4,6, END } }, { 'H', 6, { 0,0, 0,10, UP, 6,0, 6,10, UP, 0,5, 6,5, END } },
    { 'K', 6, { 0,0, 0,10, UP, 6,0, 0,6, UP, 2,4, 6,10, END } }, { 'L', 5, { 0,0, 0,10, 5,10, END } },
    { 'P', 6, { 0,10, 0,0, 4,0, 6,3, 4,6, 0,6, END } },       { 'S', 6, { 6,1, 3,0, 0,2, 1,4, 5,6, 6,8, 3,10, 0,9, END } },
    { 'X', 6, { 0,0, 6,10, UP, 6,0, 0,10, END } },
};
static const Strokes *strokes(char c) { for (size_t i = 0; i < SDL_arraysize(LETTERS); i++) if (LETTERS[i].ch == c) return &LETTERS[i]; return NULL; }

typedef struct { float x0, y0, x1, y1; } Line;
static float distance(const Line *l, float x, float y) {
    float dx = l->x1 - l->x0, dy = l->y1 - l->y0, q = dx * dx + dy * dy, t = q > 0 ? SDL_clamp(((x - l->x0) * dx + (y - l->y0) * dy) / q, 0.0f, 1.0f) : 0;
    return hypotf(x - l->x0 - t * dx, y - l->y0 - t * dy);
}
/* `s` as lines around (0, 0): letters about `high` pixels high, `gap` between them, no wider than `max_w`, turned */
static int lay_out(const char *s, float high, float gap, float max_w, float turn, float scale, Line *l, int max) {
    static const float SIZE[8] = { 1.15f, .85f, 1, .9f, 1.05f, .95f, 1.1f, 1 }, DY[8] = { -1, -1.5f, .5f, -.5f, 1, .5f, 1.5f, 0 };
    int n = 0, i = 0; float x = 0;
    for (uint32_t c; (c = utf8_next(&s)) != 0; i++) {
        int a = accented_index(c); const Strokes *t = strokes(a >= 0 ? ACCENTED[a].base : (char)c); if (!t) continue;
        float k = high * SIZE[i % 8] / 10, y = DY[i % 8] * high / 9.5f - high * SIZE[i % 8] / 2, px = 0, py = 0; bool down = false;
        for (const int8_t *p = t->p; *p != END; ) {
            if (*p == UP) { down = false; p++; continue; }
            float nx = x + p[0] * k * .8f, ny = y + p[1] * k; p += 2;
            if (down && n < max) l[n++] = (Line){ px, py, nx, ny };
            px = nx; py = ny; down = true;
        }
        float mid = x + t->w * k * .4f;
        if (a >= 0 && ACCENTED[a].mark == MARK_DIAER) for (int d = -1; d < 2; d += 2) if (n < max) l[n++] = (Line){ mid + d * 1.8f, y - 2.6f, mid + d * 1.8f, y - 2.4f };
        if (a >= 0 && ACCENTED[a].mark == MARK_CEDIL && n < max) l[n++] = (Line){ mid + .5f, y + 10 * k + 1, mid - .5f, y + 10 * k + 2.4f };
        x += t->w * k * .8f + gap;
    }
    x -= gap;
    float c = cosf(turn) * scale, sn = sinf(turn) * scale, fit = x > max_w ? max_w / x : 1;
    for (i = 0; i < n; i++) {
        Line q = l[i]; q.x0 = (q.x0 - x / 2) * fit; q.x1 = (q.x1 - x / 2) * fit;
        l[i] = (Line){ q.x0 * c - q.y0 * sn, q.x0 * sn + q.y0 * c, q.x1 * c - q.y1 * sn, q.x1 * sn + q.y1 * c };
    }
    return n;
}
static float nearest(const Line *l, int n, float x, float y) { float d = 99; for (int i = 0; i < n; i++) d = SDL_min(d, distance(&l[i], x, y)); return d; }
static Line lines[160];
static void draw_word(const char *s, int frame) {
    static const struct { float turn, scale, core, rim; } LOOK[6] = { { 0, 1, .66f, 0 }, { 0, 1, .75f, 1.15f }, { 0, 1.04f, 1.05f, 1.8f }, { .32f, .9f, .70f, 0 }, { .80f, .72f, .70f, 0 }, { 1.15f, .5f, .70f, 0 } };
    int n = lay_out(s, 9.5f, 3, 54, LOOK[frame].turn, LOOK[frame].scale, lines, 160);
    memset(board, 0, sizeof board);
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
        float d = nearest(lines, n, (float)(x - S / 2 + 3), (float)(y - S / 2));     /* the original's middle is 3 to the left */
        int k = (x / 3 + y / 4) % 4;
        if (d <= LOOK[frame].core) board[y][x] = frame == 1 || frame == 2 ? WHITE : k == 0 ? BLUE : k == 1 ? SKY : PALE;
        else if (d <= LOOK[frame].rim) board[y][x] = SKY;
    }
}

/* ---------- signposts; positions are pixels of the original frame ---------- */
static int ox, oy;                                    /* its first pixel on the board */
#define PX(x, y) board[(y) + oy][(x) + ox]
static void sign_read(uint32_t set, uint32_t k) { uint32_t a = set + R32(set + 0xc + 4 * k); frame_read(set, k); ox = S / 2 + (int)R32(a + 8); oy = S / 2 + (int)R32(a + 12); }
/* ink[0..2]: the letter's colours from its top to its foot; shadow 0 = none */
static void sign_word(const char *s, float cx, float cy, float high, float max_w, float turn, float core, const uint8_t ink[3], uint8_t shadow) {
    int n = lay_out(s, high, 2.2f, max_w, turn, 1, lines, 160);
    for (int pass = shadow ? 0 : 1; pass < 2; pass++) for (int y = 0; y < 72; y++) for (int x = 0; x < 84; x++) {
        float px = x - cx - (pass ? 0 : 1), py = y - cy - (pass ? 0 : 1);
        if (nearest(lines, n, px, py) > core) continue;
        float down = (py * cosf(turn) - px * sinf(turn)) / high + .5f;
        PX(x, y) = pass ? ink[down < .34f ? 0 : down < .67f ? 1 : 2] : shadow;
    }
}
/* a strip along the line (x0, y0)-(x1, y1) gets the board's two colours */
static void sign_clean(float x0, float y0, float x1, float y1, float half, uint8_t main, uint8_t grain) {
    float dx = x1 - x0, dy = y1 - y0, len = hypotf(dx, dy); dx /= len; dy /= len;
    for (int y = 0; y < 72; y++) for (int x = 0; x < 84; x++) {
        float a = (x - x0) * dx + (y - y0) * dy, b = (y - y0) * dx - (x - x0) * dy;
        if (a >= 0 && a <= len && fabsf(b) <= half && PX(x, y)) PX(x, y) = ((x * 37 + y * 101) ^ (x * y * 7)) % 17 < 3 ? grain : main;
    }
}
static void draw_stud(const char *a, const char *b) {
    static const uint8_t RED[3] = { 43, 43, 43 }, SNOW[3] = { WHITE, PALE, PALE };
    for (int y = 12; y < 34; y++) for (int x = 3; x < 45; x++) if (PX(x, y) == 43) PX(x, y) = y < 25 - x / 5 ? WHITE : PALE;
    sign_word(a, 23, 21.5f, strlen(a) < 5 ? 11.5f : 10, 29, -.33f, .85f, RED, 0);
    for (int y = 34; y < 54; y++) for (int x = 28; x < 68; x++) {                      /* the blue board, without what stuck out of it */
        if ((y >= 49 && x >= 55) || (y < 38 && x >= 46 && x <= 50)) continue;
        int foot = 47 + (x - 28) * 5 / 37;
        PX(x, y) = y < 38 || x > 65 || y > foot + 1 ? 0 : y > foot || x == 65 ? 40 : 42;
    }
    sign_word(b, 46.5f, 43, strlen(b) < 5 ? 10.5f : 9.5f, 34, .07f, .8f, SNOW, 40);
}
static void draw_advanced(const char *a, const char *b) {
    static const uint8_t FLAME[3] = { 146, 136, 129 }, LIME[3] = { 184, 134, 134 };
    sign_clean(8, 41.5f, 52.5f, 15, 6.5f, 179, 173);
    sign_word(a, 28.5f, 29.5f, 8.5f, 44, -.55f, .8f, FLAME, 243);
    sign_clean(13, 53.5f, 44.5f, 55.7f, 5.2f, 173, 178);
    sign_word(b, 28, 54.7f, 7.6f, 28, .08f, .62f, LIME, 243);
}
/* the plate: 27 x 7 pixels, letters of 5 rows with an outline, the rest see-through */
typedef struct { char ch; const char *row[5]; } Small;
static const Small SMALL[] = {
    { 'A', { ".#.", "#.#", "###", "#.#", "#.#" } }, { 'B', { "##.", "#.#", "##.", "#.#", "##." } }, { 'C', { ".##", "#..", "#..", "#..", ".##" } },
    { 'D', { "##.", "#.#", "#.#", "#.#", "##." } }, { 'E', { "###", "#..", "##.", "#..", "###" } }, { 'F', { "###", "#..", "##.", "#..", "#.." } },
    { 'H', { "#.#", "#.#", "###", "#.#", "#.#" } }, { 'I', { "#", "#", "#", "#", "#" } },           { 'K', { "#.#", "#.#", "##.", "#.#", "#.#" } },
    { 'L', { "#..", "#..", "#..", "#..", "###" } }, { 'M', { "#...#", "##.##", "#.#.#", "#...#", "#...#" } }, { 'O', { "###", "#.#", "#.#", "#.#", "###" } },
    { 'P', { "###", "#.#", "###", "#..", "#.." } }, { 'R', { "##.", "#.#", "##.", "#.#", "#.#" } }, { 'S', { "###", "#..", "###", "..#", "###" } },
    { 'T', { "###", ".#.", ".#.", ".#.", ".#." } }, { 'U', { "#.#", "#.#", "#.#", "#.#", "###" } }, { 'V', { "#.#", "#.#", "#.#", "#.#", ".#." } },
    { 'Z', { "###", "..#", ".#.", "#..", "###" } },
};
static void draw_plate(const char *s, int left, uint8_t ink, uint8_t outline) {
    static uint8_t at[9][64]; memset(at, 0, sizeof at); int w = 1;
    for (uint32_t c; (c = utf8_next(&s)) != 0; ) {
        int a = accented_index(c); char ch = a >= 0 ? ACCENTED[a].base : (char)c;
        for (size_t i = 0; i < SDL_arraysize(SMALL); i++) if (SMALL[i].ch == ch) {
            int lw = (int)strlen(SMALL[i].row[0]); if (w + lw > 60) break;
            for (int y = 0; y < 5; y++) for (int x = 0; x < lw; x++) if (SMALL[i].row[y][x] == '#') at[y + 2][w + x] = 1;
            if (a >= 0 && ACCENTED[a].mark == MARK_ACUTE) at[1][w + lw - 1] = 1;
            if (a >= 0 && ACCENTED[a].mark == MARK_CEDIL) at[7][w + 1] = 1;
            w += lw + 1;
        }
    }
    w -= 2;                                           /* ink from 1 to w */
    for (int y = 0; y < 7; y++) for (int x = 0; x < 27; x++) {
        int i = x - (27 - w) / 2 + 1; uint8_t v = 0;
        if (i >= 0 && i < 63) {
            if (at[y + 1][i]) v = ink;
            else for (int dy = -1; dy < 2; dy++) for (int dx = -1; dx < 2; dx++) if (i + dx >= 0 && at[y + 1 + dy][i + dx]) v = outline;
        }
        PX(left + x, 60 + y) = v;
    }
}

static void draw_help(uint32_t set, const char *s) {
    frame_read(set, 0);
    /* keep the arrow (lower left), put the two lines where the original has them */
    int ax = S / 2 + (int)R32(set + R32(set + 0xc) + 8), ay = S / 2 + (int)R32(set + R32(set + 0xc) + 12);
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) if (y < ay + 9 || x > ax + 14) board[y][x] = 0;
    for (int line = 0; *s; line++) {
        int x = line ? ax + 18 : ax + 6, y = ay + line * 11; Glyph8 g;
        const char *p = s; uint32_t c;
        while ((c = utf8_next(&p)) != 0 && c != '^') {
            if (!glyph8(c, 0, &g)) { x += 5; continue; }
            for (int pass = 0; pass < 2; pass++) for (int j = 0; j < GLYPH_ROWS; j++) for (int i = g.left; i <= g.right; i++) if (g.row[j] >> i & 1) {
                int xx = x + i - g.left + !pass, yy = y + j - GLYPH_TOP + !pass;
                if (xx >= 0 && xx < S && yy >= 0 && yy < S && (pass || !board[yy][xx])) board[yy][xx] = pass ? WHITE : BLACK;
            }
            x += g.right - g.left + 2;
        }
        s = c ? p : "";
    }
}
static uint32_t set_begin(uint32_t mem, uint32_t from, uint32_t frames) {
    for (uint32_t i = 0; i < 0xc; i++) W8(mem + i, R8(from + i));
    W16(mem + 0xa, (uint16_t)frames);
    return mem + 0xc + 4 * frames;
}
/* 0x43a1fd: the sets every level uses are being loaded, these two are ready */
uint32_t sprite_text(uint32_t eip) {
    (void)eip;
    if (lang_now() == LANG_EN) return HOOK_CONTINUE;
    static uint32_t mem; if (!mem) mem = g_alloc(0x8000);
    uint32_t from = R32(CONTINUE_SET), p, end = mem; Glyph8 g;
    const char *s = TK("sprite.CONTINUE", "");
    if (*s && from && R32(from) == MAGIC && R16(from + 0xa) == 7) {
        p = set_begin(mem, from, 7);
        for (uint32_t k = 0; k < 7; k++) {
            if (k < 6) draw_word(s, (int)k); else frame_read(from, k);
            W32(mem + 0xc + 4 * k, p - mem); p = frame_write(p);
        }
        W32(CONTINUE_SET, mem); end = p;
    }
    from = R32(HELP_SET); s = TK("sprite.RUN HERE", "");
    if (*s && from && R32(from) == MAGIC && glyph8('A', 0, &g)) {
        p = set_begin(end, from, 1); draw_help(from, s);
        W32(end + 0xc, p - end); p = frame_write(p);
        W32(HELP_SET, end); end = p;
    }
    log_msg("sprite text: %u bytes", end - mem);
    return HOOK_CONTINUE;
}

/* right after a level's own set has been loaded: 0x43c647 / 0x43d67e bl_free2, 0x43d1d3 bl_free, 0x43ccd3 / 0x43ce64 dr_lock */
uint32_t sprite_sign(uint32_t eip) {
    if (lang_now() == LANG_EN) return HOOK_CONTINUE;
    static uint32_t mem; if (!mem) mem = g_alloc(0x8000);
    int kind = eip == 0x43d1d3u ? 1 : eip == 0x43ccd3u || eip == 0x43ce64u ? 2 : 0;
    static const uint32_t SET[3] = { 0x4ad3a4u, 0x4ad394u, 0x4ad5ecu }, W[3] = { 82, 55, 30 }, H[3] = { 65, 70, 69 };
    static const char *const KEY[3][2] = { { "sprite.STUD", "sprite.WIMP" }, { "sprite.ADVANCED", "sprite.HOME" }, { "sprite.CLOSED", "sprite.OPEN" } };
    uint32_t var = eip == 0x43d67eu ? 0x4ad394u : SET[kind], from = R32(var), frames = kind == 2 ? 3 : 1;
    const char *a = TK(KEY[kind][0], ""), *b = TK(KEY[kind][1], "");
    if (!*a || !*b || !from || R32(from) != MAGIC || R16(from + 0xa) != frames) return HOOK_CONTINUE;
    uint32_t first = from + R32(from + 0xc);
    if (R32(first) != W[kind] || R32(first + 4) != H[kind]) return HOOK_CONTINUE;      /* not the picture we know */
    uint32_t p = set_begin(mem, from, frames);
    for (uint32_t k = 0; k < frames; k++) {
        sign_read(from, k);
        if (kind == 0) draw_stud(a, b);
        else if (kind == 1) draw_advanced(a, b);
        else if (k == 0) draw_plate(a, 1, 138, 116);
        else draw_plate(b, 3, k == 1 ? 106 : WHITE, k == 1 ? 42 : 121);
        W32(mem + 0xc + 4 * k, p - mem); p = frame_write(p);
    }
    W32(var, mem);
    log_msg("sprite sign %d: %u bytes", kind, p - mem);
    return HOOK_CONTINUE;
}
