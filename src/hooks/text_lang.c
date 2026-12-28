/* The translated texts inside the game (language: src/compat/lang.c, translations: lang/). English changes nothing.
 *
 * Small letters (ending, credits): text codes 0x95 + n stand for ACCENTED[n]; the game puts them in its text list like any
 * other letter and we draw them when it comes to the frame number 116 + n (+ 58 in the second colouring).
 * Colourful letters (level names, short messages): every letter is an object with a frame of the sprite set "asciiset"
 * ([0x4ad1f4]). The accented ones go to an extra sprite set in the same format, built from the player's copy. */
#include "hooks.h"
#include "../compat/common.h"
#include "../compat/lang.h"
#include <SDL3/SDL.h>
#include <string.h>

#define PRIVATE_CODE 0x95u
#define FRAME_CODE(c) ((c) - 0x21u)
#define TEXT_PTR 0x49b490u

/* ---------- small letters ---------- */
/* 0x42f510: draw(x, y, font, frame) into the 448-pixel wide frame buffer; true = drawn here */
bool lang_text_glyph(void) {
    uint32_t f = R32(R.esp + 16), first = FRAME_CODE(PRIVATE_CODE);
    if (f < first || f >= first + 116u) return false;
    int n = (int)(f - first), set = n >= 58; Glyph8 g;
    if (set) n -= 58;
    if (n >= ACCENTED_N || !glyph8(ACCENTED[n].cp, set, &g)) return true;
    int x = (int)R32(R.esp + 4), y = (int)R32(R.esp + 8) - GLYPH_TOP;
    for (int j = 0; j < GLYPH_ROWS; j++) for (int i = 0; i < 8; i++)
        if (g.row[j] >> i & 1 && y + j >= 0 && y + j < 224 && x + i >= 0 && x + i < 448) W8(R32(0x4449f0) + (uint32_t)((y + j) * 448 + x + i), g.color);
    return true;
}

typedef struct { uint32_t base, n, cap; } Out;
static void put(Out *o, uint32_t b) { if (o->n < o->cap) W8(o->base + o->n++, (uint8_t)b); }
static uint8_t text_code(uint32_t cp) { int k = accented_index(cp); return (uint8_t)(k >= 0 ? PRIVATE_CODE + (uint32_t)k : cp < 0x20 || cp > 'Z' ? ' ' : cp); }
static int letters(const char *s) { int n = 0; while (utf8_next(&s)) n++; return n; }
/* one centred line; color 0 = as before, 9 heading, 10 text */
static void put_line(Out *o, const char *s, int bytes, int color) {
    char t[256]; if (bytes > 255) bytes = 255;
    memcpy(t, s, (size_t)bytes); t[bytes] = 0;
    int w = letters(t); const char *p = t;
    if (color) put(o, (uint32_t)color);
    if (w < 40) { put(o, 1); put(o, (uint32_t)(40 - w) / 2); }
    for (uint32_t c; (c = utf8_next(&p)) != 0; ) put(o, text_code(c));
    put(o, 0);
}
static void put_paragraph(Out *o, const char *s, int width) {
    int color = 10;
    while (*s) {
        while (*s == ' ') s++;
        const char *p = s, *fit = s; int n = 0;
        while (*p) { const char *q = p; uint32_t c = utf8_next(&q); if (c == ' ') fit = p; if (++n > width) break; p = q; }
        if (!*p || fit == s) fit = p;
        if (fit > s) put_line(o, s, (int)(fit - s), color);
        color = 0; s = fit;
    }
}
/* before the scroller 0x42dc5c is called with [TEXT_PTR] = its lines (0 ends a line, 7 = empty line, 0xfd = end): the worm
 * text comes from the translation, the credits are the game's own with translated job titles */
uint32_t lang_ending(uint32_t eip) {
    (void)eip;
    if (SDL_getenv("RC_CREDITS")) W32(TEXT_PTR, 0x4aa9beu);   /* testing: without the worm text */
    int l = lang_now();                                 /* English: only the maker's lines are added */
    static uint32_t mem; if (!mem) mem = g_alloc(0x8000);
    Out o = { mem, 0, 0x7ff0 };
    uint32_t p = R32(TEXT_PTR), blanks = 0; bool worm = false, credits = false, port = false; int color = 0;
    while (R8(p) != 0xfd && o.n < o.cap) {
        if (R8(p) == 7) { p++; if (worm) blanks++; else put(&o, 7); continue; }
        uint32_t line = p; char t[64]; int n = 0, new_color = 0;
        for (; R8(p); p++) {
            uint8_t c = R8(p);
            if (c == 1) p++; else if (c == 9 || c == 10) new_color = c; else if (c >= 0x20 && n < 63) t[n++] = (char)c;
        }
        t[n] = 0; p++;
        if (new_color) color = new_color;
        if (!credits && !strcmp(t, "EARTHWORM JIM FOR WINDOWS 95")) { while (blanks) { put(&o, 7); blanks--; } credits = true; worm = false; }
        if (credits) {
            if (!port && !strcmp(t, "PRODUCER")) {     /* the port: after the title and copyright lines, before the first job */
                port = true;
                put_line(&o, "SUPERSUIT RE", 12, 9); put(&o, 7);
                put_line(&o, "RECOMP", 6, 9); put_line(&o, "MIASIMBILIR", 11, 10); put(&o, 7);
            }
            /* names are white; so are the last words */
            const char *tr = color == 9 || !strcmp(t, "THE END") || !strcmp(t, "REALLY!") || !strcmp(t, "BYE!") ? T(t) : t;
            if (tr != t) put_line(&o, tr, (int)strlen(tr), new_color); else for (uint32_t a = line; a < p; a++) put(&o, R8(a));
        } else if (l != LANG_EN && !worm && !strncmp(t, "WHAT A WORM", 11)) {   /* the whole text up to the credits */
            worm = true;
            const char *const *e = LANG_ENDING[l]; bool after_heading = false;
            for (int i = 0; e[i]; i++) {
                bool h = !strncmp(e[i], "= ", 2);
                if (h && i && !after_heading) put(&o, 7);
                if (i && !(h && after_heading)) put(&o, 7);
                if (h) put_line(&o, e[i] + 2, (int)strlen(e[i] + 2), 9); else put_paragraph(&o, e[i], 37);
                after_heading = h;
            }
        } else if (!worm) for (uint32_t a = line; a < p; a++) put(&o, R8(a));
        else blanks = 0;
    }
    W8(mem + o.n, 0xfd);
    if (o.n >= o.cap) log_msg("ending text: too long");
    W32(TEXT_PTR, mem);
    return HOOK_CONTINUE;
}

/* ---------- colourful letters ---------- */
#define ASCIISET 0x4ad1f4u
#define LETTERS  0x4a3deau        /* animation per text code - 0x20: +0 frame descriptor (+4 width + 0x80, +10 sprite set variable, +14 frame + 1) */
#define INK_BLACK 0x35            /* outline and shadow in this set */
#define BW 64
#define BH 64
#define ROOM_TOP 12
typedef struct { int w, h, xo, yo; uint8_t p[BH][BW]; } Pic;

static bool pic_read(uint32_t set, uint32_t frame, Pic *g) {
    memset(g, 0, sizeof *g);
    if (frame >= R16(set + 0xa)) return false;
    uint32_t a = set + R32(set + 0xc + 4 * frame), d = a + 0x10; int x = 0, y = ROOM_TOP;
    g->w = (int)R32(a); g->h = (int)R32(a + 4); g->xo = (int)R32(a + 8); g->yo = (int)R32(a + 12);
    if (g->w > BW - 4 || g->h > BH - ROOM_TOP - 12) return false;
    while (y < ROOM_TOP + g->h) {
        uint8_t c = R8(d++);
        if (c & 0x80) for (int i = c - 0x7f; i > 0; i--, x++) { uint8_t v = R8(d++); if (x < BW) g->p[y][x] = v; }
        else if (c < 0x7e) x += c; else if (c == 0x7e) break; else { x = 0; y++; }
    }
    return true;
}
/* rows y0.. of h rows; returns the bytes written at `a` */
static uint32_t pic_write(const Pic *g, int y0, int h, uint32_t a) {
    W32(a, (uint32_t)g->w); W32(a + 4, (uint32_t)h); W32(a + 8, (uint32_t)g->xo); W32(a + 12, (uint32_t)(g->yo + y0 - ROOM_TOP));
    uint32_t d = a + 0x10;
    for (int y = y0; y < y0 + h; y++) {
        for (int x = 0; x < g->w; ) {
            int n = 0; bool ink = g->p[y][x] != 0;
            while (x + n < g->w && n < 0x60 && (g->p[y][x + n] != 0) == ink) n++;
            if (ink) { W8(d++, (uint8_t)(0x7f + n)); for (int i = 0; i < n; i++) W8(d++, g->p[y][x + i]); }
            else if (x + n < g->w) W8(d++, (uint8_t)n);
            x += n;
        }
        W8(d++, y == y0 + h - 1 ? 0x7e : 0x7f);
    }
    return d - a;
}
static bool colored(uint8_t v) { return v && v != INK_BLACK; }
/* the marks, 2-3 rows of ink; the outline and the shadow are added around them */
static const char *const BIG_MARKS[][4] = {
    [MARK_ACUTE] = { "....###", "...###.", "..##...", "" },  [MARK_GRAVE] = { "###....", ".###...", "...##..", "" },
    [MARK_CIRC]  = { "...##...", "..####..", ".##..##.", "" }, [MARK_DIAER] = { "##...##", "##...##", "##...##", "" },
    [MARK_TILDE] = { ".###..##", "########", "##..###.", "" }, [MARK_BREVE] = { "##...##", "##...##", ".#####.", "" },
    [MARK_CEDIL] = { "..##..", "..###.", "...##.", ".###.." },
};
/* `mask` ink in `color`, with the set's black outline and a shadow to the lower right, under what is there already */
static void stamp(Pic *g, uint8_t mask[BH][BW], uint8_t color, bool keep) {
    static const int8_t AROUND[13][2] = { {-1,-1},{0,-1},{1,-1},{-1,0},{1,0},{-1,1},{0,1},{1,1},{2,1},{1,2},{2,2},{0,2},{2,0} };
    for (int y = 0; y < BH; y++) for (int x = 0; x < BW; x++) if (mask[y][x])
        for (int k = 0; k < 13; k++) { int xx = x + AROUND[k][0], yy = y + AROUND[k][1]; if (xx >= 0 && yy >= 0 && xx < BW && yy < BH && !g->p[yy][xx]) g->p[yy][xx] = INK_BLACK; }
    for (int y = 0; y < BH; y++) for (int x = 0; x < BW; x++) if (mask[y][x]) g->p[y][x] = keep ? mask[y][x] : color;
}
static void accent(Pic *g, int mark) {
    int bottom = ROOM_TOP + g->h - 1;
    if (mark == MARK_FLIP) {                          /* turn the ink around, then outline it again */
        static uint8_t ink[BH][BW]; memset(ink, 0, sizeof ink);
        int x0 = BW, x1 = 0, y0 = BH, y1 = 0;
        for (int y = 0; y < BH; y++) for (int x = 0; x < BW; x++) if (colored(g->p[y][x])) { x0 = SDL_min(x0, x); x1 = SDL_max(x1, x); y0 = SDL_min(y0, y); y1 = SDL_max(y1, y); }
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) if (colored(g->p[y0 + y1 - y][x0 + x1 - x])) ink[y][x] = g->p[y0 + y1 - y][x0 + x1 - x];
        memset(g->p, 0, sizeof g->p); stamp(g, ink, 0, true);
        return;
    }
    /* the dot of the small-letter i: rows of ink above the first row without ink */
    if (mark != MARK_CEDIL && g->w <= 12) {
        int y = ROOM_TOP, seen = 0;
        for (; y < bottom; y++) { bool ink = false; for (int x = 0; x < g->w; x++) ink |= colored(g->p[y][x]); if (ink) seen = 1; else if (seen) break; }
        if (y < bottom) {                             /* lengthen the stem: it starts one row above the gap again */
            int first = y; while (first < bottom) { bool ink = false; for (int x = 0; x < g->w; x++) ink |= colored(g->p[first][x]); if (ink) break; first++; }
            memset(g->p, 0, (size_t)(first - 1) * BW);
        }
    }
    int count[256] = { 0 }, ink_y0 = BH, ink_y1 = 0, x0 = BW, x1 = 0, best = 0;
    for (int y = 0; y < BH; y++) for (int x = 0; x < BW; x++) if (colored(g->p[y][x])) {
        count[g->p[y][x]]++; ink_y0 = SDL_min(ink_y0, y); ink_y1 = SDL_max(ink_y1, y); x0 = SDL_min(x0, x); x1 = SDL_max(x1, x);
    }
    if (mark == MARK_DOTLESS) return;
    for (int i = 0; i < 256; i++) if (count[i] > count[best]) best = i;
    static uint8_t mask[BH][BW]; memset(mask, 0, sizeof mask);
    int mw = (int)strlen(BIG_MARKS[mark][0]), mx = SDL_max((x0 + x1 + 1 - mw) / 2 + (mark == MARK_CEDIL ? 1 : 0), 1), my = mark == MARK_CEDIL ? ink_y1 + 1 : ink_y0 - 5;
    if (mark != MARK_CEDIL) {                         /* above the ink under the mark, not above the highest corner of a slanted letter */
        int near = BH; for (int x = mx; x < mx + mw && x < BW; x++) for (int y = 0; y < near; y++) if (colored(g->p[y][x])) near = y;
        if (near < BH) my = near - 5;
    }
    for (int j = 0; j < 4; j++) for (int i = 0; BIG_MARKS[mark][j][i]; i++) if (BIG_MARKS[mark][j][i] == '#' && my + j >= 1 && my + j < BH - 2 && mx + i < BW - 2) mask[my + j][mx + i] = 1;
    stamp(g, mask, (uint8_t)best, false);
}

uint32_t lang_letter_set;         /* the extra sprite set, for RC_DUMP */
static uint32_t letter_table;     /* our copy of LETTERS, 224 entries */
static bool big_ready(void) {
    static uint32_t made_from; static uint32_t set_var, anims;
    uint32_t set = R32(ASCIISET);
    if (set < 0x1000 || set >= 0xF0000000u || R32(set) != 0x34561234u) return false;
    if (made_from == set) return true;
    if (!letter_table) { letter_table = g_alloc(224 * 4); set_var = g_alloc(4); anims = g_alloc(64u * 48u); }
    uint32_t x = g_alloc(0x18000), p = x + 0xc + 4u * (uint32_t)ACCENTED_N;
    for (uint32_t i = 0; i < 0xc; i++) W8(x + i, R8(set + i));
    W16(x + 0xa, (uint16_t)ACCENTED_N); W32(set_var, x);
    for (uint32_t i = 0; i < 224; i++) W32(letter_table + 4 * i, i < 64 ? R32(LETTERS + 4 * i) : 0);
    for (int i = 0; i < ACCENTED_N; i++) {
        uint32_t from = R32(LETTERS + 4u * ((uint32_t)ACCENTED[i].base - 0x20u)), desc = R32(from), to = anims + 48u * (uint32_t)i, d2 = to + 24;
        static Pic g; if (!pic_read(set, R8(desc + 14) - 1u, &g)) return false;
        accent(&g, ACCENTED[i].mark);
        int y0 = BH, y1 = 0; for (int y = 0; y < BH; y++) for (int c = 0; c < BW; c++) if (g.p[y][c]) { y0 = SDL_min(y0, y); y1 = SDL_max(y1, y); g.w = SDL_max(g.w, c + 1); }
        W32(x + 0xc + 4u * (uint32_t)i, p - x); p += pic_write(&g, y0, y1 - y0 + 1, p); p = (p + 3) & ~3u;
        for (uint32_t k = 0; k < 24; k++) { W8(to + k, R8(from + k)); W8(d2 + k, R8(desc + k)); }
        W32(to, d2); W32(d2 + 10, set_var); W8(d2 + 14, (uint8_t)(i + 1));
        W32(letter_table + 4u * (PRIVATE_CODE - 0x20u + (uint32_t)i), to);
    }
    made_from = set; lang_letter_set = x;
    log_msg("asciiset: %d accented letters, %u bytes", ACCENTED_N, p - x);
    return true;
}

/* 0x416652 (colourful text, before its first letter): [TEXT_PTR] = the game's string: 0c <u32 script> = how the next letters move, 1 n / 2 n = x / y += n
 * (signed), 0 = end. [0x49b470] = x (+ 0x80), [0x49b49c] = table of the letters */
static int big_width(const char *s, int n) {
    int w = 0;
    for (const char *e = s + n; s < e; ) { uint32_t c = utf8_next(&s); w += c == ' ' ? 16 : R8(R32(R32(letter_table + 4u * (text_code(c) - 0x20u))) + 4) - 0x80; }
    return w;
}
uint32_t lang_title(uint32_t eip) {
    (void)eip;
    const char *dbg = SDL_getenv("RC_TITLE");         /* testing: show this entry of the game's title table instead */
    if (dbg) W32(TEXT_PTR, R32(0x49c3b0u + 8u * (uint32_t)SDL_atoi(dbg)));
    if (lang_now() == LANG_EN || !big_ready()) return HOOK_CONTINUE;
    char t[96]; int n = 0, ns = 0; uint32_t scripts[32]; bool each = false;
    for (uint32_t p = R32(TEXT_PTR); R8(p) && n < 95; p++) {
        uint8_t c = R8(p);
        if (c == 0xc) { if (ns < 32) scripts[ns++] = R32(p + 1); p += 4; }
        else if (c == 1) p++;
        else if (c == 2) { t[n++] = '^'; p++; }
        else if (c >= 0x20) t[n++] = (char)c;
    }
    t[n] = 0; each = ns > 1;
    const char *tr = T(t); if (tr == t || !ns) return HOOK_CONTINUE;
    static uint32_t mem; if (!mem) mem = g_alloc(1024);
    Out o = { mem, 0, 1020 };
    int x = 0, k = 0;
    if (!each) { put(&o, 0xc); for (int b = 0; b < 4; b++) put(&o, scripts[0] >> 8 * b); }
    for (const char *line = tr; ; ) {
        const char *end = strchr(line, '^'); int len = end ? (int)(end - line) : (int)strlen(line), w = big_width(line, len), start = (320 - w) / 2;
        if (w > 312) log_msg("text too wide: %.*s (%d)", len, line, w);
        if (line == tr) { W16(0x49b470u, (uint16_t)(0x80 + start)); }
        else {
            for (int d = start - x; d; ) { int s = SDL_clamp(d, -120, 120); put(&o, 1); put(&o, (uint32_t)s); d -= s; }
            put(&o, 2); put(&o, 40);
        }
        x = start + w;
        for (const char *p = line; p < line + len; ) {
            uint32_t c = utf8_next(&p);
            if (each && c != ' ') { uint32_t s = scripts[k++ % ns]; put(&o, 0xc); for (int b = 0; b < 4; b++) put(&o, s >> 8 * b); }
            put(&o, text_code(c));
        }
        if (!end) break;
        line = end + 1;
    }
    put(&o, 0);
    W32(TEXT_PTR, mem); W32(0x49b49cu, letter_table);
    return HOOK_CONTINUE;
}
