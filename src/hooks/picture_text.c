/* The words that are part of a picture (GAME OVER ...) in the player's language.
 *
 * Nothing is copied from the game: the letters are our own shapes, filled, outlined and shaded when the level loads, in the
 * manner of the originals and with the level's own colours. The result is cut into 8x8 tiles that are added to the level's tile
 * plane (header: +0 width, +2 height in tiles, +8 offset of the tiles, +0x14 the map: bits 0-11 tile, 13/14 flips, 12/15 drawing). */
#include "hooks.h"
#include "../compat/common.h"
#include "../compat/lang.h"
#include <SDL3/SDL.h>
#include <math.h>

#define PLANE 0x4454a8u
#define LEVEL 0x4454b4u
#define PW 512
#define PH 224

/* ---------- letter shapes: 100 units high, y down; '+' adds, '-' cuts; P polygon (x, y ...), E ellipse (cx, cy, rx, ry) ---------- */
typedef struct { char op, kind; int8_t n; int16_t v[28]; } Part;
typedef struct { uint32_t ch; int w; Part part[6]; } Shape;
static const Shape SHAPES[] = {
    { 'B', 62, { { '+', 'P', 5, { 2,4, 34,0, 40,50, 38,100, 6,100 } }, { '+', 'E', 4, { 32,27, 25,27 } }, { '+', 'E', 4, { 33,72, 29,28 } },
                 { '-', 'P', 4, { 24,20, 34,18, 35,36, 25,37 } }, { '-', 'P', 4, { 25,60, 37,59, 38,80, 25,81 } } } },
    { 0x130, 32, { { '+', 'P', 4, { 2,34, 27,30, 30,97, 5,100 } }, { '+', 'P', 4, { 0,5, 21,0, 26,19, 6,24 } } } },
    { 'N', 72, { { '+', 'P', 10, { 4,8, 20,0, 45,50, 44,6, 68,2, 70,98, 50,100, 26,58, 27,97, 2,100 } } } },
    { 'O', 70, { { '+', 'E', 4, { 35,50, 35,50 } }, { '-', 'E', 4, { 36,56, 13,17 } } } },
    { 'T', 66, { { '+', 'P', 8, { 0,6, 64,0, 66,27, 46,28, 48,98, 20,100, 21,30, 2,32 } } } },
    { 'U', 68, { { '+', 'P', 5, { 0,6, 25,2, 27,60, 14,86, 3,60 } }, { '+', 'P', 5, { 42,0, 68,5, 64,62, 54,86, 41,60 } }, { '+', 'E', 4, { 34,64, 31,36 } },
                 { '-', 'P', 6, { 27,-5, 42,-5, 41,58, 38,66, 31,67, 27,60 } } } },
    { 'Y', 72, { { '+', 'P', 9, { 0,8, 25,0, 38,34, 47,2, 73,6, 50,60, 51,98, 25,100, 25,60 } } } },
    { '\'', 24, { { '+', 'P', 5, { 4,0,22,2,17,17,4,32,9,15 } } } },
    { '1', 40, { { '+', 'P', 7, { 0,20, 20,0, 36,0, 37,98, 13,100, 13,36, 4,42 } } } },
    { '6', 64, { { '+', 'P', 5, { 1,64, 26,0, 54,5, 34,42, 28,66 } }, { '+', 'E', 4, { 32,67, 31,33 } }, { '-', 'E', 4, { 33,68, 11,13 } } } },
    { 'A', 74, { { '+', 'P', 8, { 26,4,46,0,74,98,50,100,46,80,25,82,22,100,0,97 } }, { '-', 'P', 3, { 30,62,36,34,42,60 } } } },
    { 'C', 66, { { '+', 'E', 2, { 34,50,34,50 } }, { '-', 'E', 2, { 38,50,14,24 } }, { '-', 'P', 4, { 40,36,80,22,80,72,42,62 } } } },
    { 'D', 66, { { '+', 'P', 4, { 2,3,28,0,28,100,4,100 } }, { '+', 'E', 2, { 28,50,38,50 } }, { '-', 'P', 4, { -15,-5,2,-5,4,105,-15,105 } }, { '-', 'P', 5, { 25,25,36,28,42,50,37,72,26,76 } } } },
    { 'E', 58, { { '+', 'P', 12, { 2,4,54,0,57,24,26,27,27,38,48,36,49,59,27,61,28,76,58,73,57,98,4,100 } } } },
    { 'F', 57, { { '+', 'P', 10, { 2,4,56,0,57,25,26,28,27,42,48,40,48,62,28,64,29,99,5,100 } } } },
    { 'G', 72, { { '+', 'E', 2, { 35,50,35,50 } }, { '-', 'E', 2, { 38,50,14,24 } }, { '-', 'P', 4, { 40,38,84,20,84,52,44,52 } }, { '+', 'P', 6, { 40,50,72,47,71,96,52,98,51,68,40,69 } } } },
    { 'H', 70, { { '+', 'P', 12, { 2,2,25,0,26,36,44,35,43,3,67,0,70,98,47,100,46,60,27,61,28,98,4,100 } } } },
    { 'I', 30, { { '+', 'P', 4, { 2,3,27,0,29,97,4,100 } } } },
    { 'J', 54, { { '+', 'P', 4, { 26,0,52,3,53,70,28,70 } }, { '+', 'E', 2, { 27,70,26,30 } }, { '-', 'P', 6, { -5,30,27,30,28,66,24,73,20,64,-5,60 } } } },
    { 'K', 72, { { '+', 'P', 11, { 2,2,25,0,26,34,45,1,71,6,47,46,72,96,46,100,29,66,28,98,4,100 } } } },
    { 'L', 56, { { '+', 'P', 6, { 2,3,26,0,28,73,56,70,57,97,4,100 } } } },
    { 'M', 90, { { '+', 'P', 13, { 0,98,12,2,32,0,46,46,60,0,80,3,90,98,67,100,63,46,52,84,40,84,28,46,23,100 } } } },
    { 'P', 60, { { '+', 'P', 4, { 2,4,28,0,28,100,5,100 } }, { '+', 'E', 2, { 30,32,30,32 } }, { '-', 'P', 5, { 25,22,35,21,39,32,35,43,26,44 } } } },
    { 'R', 68, { { '+', 'P', 4, { 2,4,28,0,28,100,5,100 } }, { '+', 'E', 2, { 30,32,30,32 } }, { '+', 'P', 5, { 24,56,46,52,70,95,45,100,26,70 } }, { '-', 'P', 5, { 25,22,35,21,39,32,35,43,26,44 } } } },
    { 'S', 60, { { '+', 'E', 2, { 30,28,29,28 } }, { '+', 'E', 2, { 30,71,30,29 } }, { '-', 'P', 4, { 30,25,64,28,64,47,34,38 } }, { '-', 'P', 4, { -4,53,26,62,31,74,-4,72 } } } },
    { 'V', 72, { { '+', 'P', 7, { 0,3,25,0,37,56,48,0,73,4,47,100,26,98 } } } },
    { 'W', 98, { { '+', 'P', 13, { 0,4,22,0,31,54,41,8,57,8,67,54,76,0,98,4,80,100,60,98,49,56,38,98,18,100 } } } },
    { 'Z', 62, { { '+', 'P', 10, { 3,5,60,0,60,24,32,74,61,72,60,98,2,100,1,78,30,28,4,31 } } } },
};
/* number in level 24 (GAME OVER), then in level 25 (you have earned ...), 30 (CONTINUE), 27 (the best) */
static const uint8_t COLORS[][4] = {
    { 39,39,39,39 }, { 40,40,40,40 }, { 43,43,43,43 }, { 44,44,44,44 }, { 47,47,47,47 }, { 52,52,52,52 },
    { 72,72,72,72 }, { 74,74,74,74 }, { 101,101,102,102 }, { 102,103,104,101 }, { 103,102,101,103 }, { 104,104,103,112 },
    { 105,107,108,106 }, { 106,106,105,116 }, { 107,113,109,110 }, { 108,111,106,117 }, { 109,105,110,118 }, { 110,112,107,109 },
    { 111,116,115,111 }, { 112,115,114,108 }, { 113,114,112,107 }, { 114,110,111,120 }, { 115,120,120,114 }, { 116,109,113,115 },
    { 117,121,121,121 }, { 118,117,116,104 }, { 119,119,118,130 }, { 120,122,122,105 }, { 121,89,89,137 } };
static const Shape *shape_of(uint32_t c) {
    c = c == 0xC9 ? 'E' : c == 0xC1 ? 'A' : c == 0xCD || c == 0xCC ? 'I' : c;                /* the accent is drawn by in_accent */
    for (size_t i = 0; i < SDL_arraysize(SHAPES); i++) if (SHAPES[i].ch == c) return &SHAPES[i];
    return NULL;
}

static bool in_part(const Part *p, float x, float y) {
    if (p->kind == 'E') { float a = (x - p->v[0]) / p->v[2], b = (y - p->v[1]) / p->v[3]; return a * a + b * b <= 1.0f; }
    bool in = false;
    for (int i = 0, j = p->n - 1; i < p->n; j = i++) {
        float xi = p->v[2 * i], yi = p->v[2 * i + 1], xj = p->v[2 * j], yj = p->v[2 * j + 1];
        if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) in = !in;
    }
    return in;
}
static bool in_shape(const Shape *s, float x, float y) {
    bool in = false;
    for (int i = 0; i < 6 && s->part[i].op; i++) if (in_part(&s->part[i], x, y)) in = s->part[i].op == '+';
    return in;
}

static bool in_accent(uint32_t c, float x, float y) {
    if (c != 0xC9 && c != 0xC1 && c != 0xCD && c != 0xCC) return false;
    float m = c == 0xC9 ? 30 : c == 0xC1 ? 38 : 16, d = c == 0xCC ? m - x : x - m;                /* a slanted bar above the letter */
    return y > -32 && y < -8 && d > -14 - (y + 8) * .6f && d < 6 - (y + 8) * .6f;
}

/* ---------- drawing ---------- */
enum { WHITE = 52, BLACK = 39, NAVY = 40, VIOLET = 104, EDGE = 101, EDGE_LIGHT = 103 };
enum { DARK, LIGHT, FIRE, SMALL };
typedef struct { const Shape *s; uint32_t c; float x, y, h, rot; int style; } Letter;
static uint8_t level_color[256];
static uint8_t pic[PH][PW], cover[PH][PW];            /* cover: 0..16 of the current letter */
static int hash(int x, int y) { uint32_t h = (uint32_t)(x * 374761393 + y * 668265263); h = (h ^ h >> 13) * 1274126177u; return (int)((h ^ h >> 16) & 15); }

static void letter_cover(const Letter *l) {
    memset(cover, 0, sizeof cover);
    float k = l->h / 100, w = l->s->w * k, c = cosf(l->rot), s = sinf(l->rot), mx = l->x + w / 2, my = l->y + l->h / 2;
    int x0 = SDL_max(0, (int)(l->x - 8)), x1 = SDL_min(PW - 1, (int)(l->x + w + 8)), y0 = SDL_max(0, (int)(l->y - 8 - l->h * .35f)), y1 = SDL_min(PH - 1, (int)(l->y + l->h + 8));
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) {
        float dx = x + (i + 0.5f) / 4 - mx, dy = y + (j + 0.5f) / 4 - my;
        float ux = (dx * c + dy * s + w / 2) / k, uy = (-dx * s + dy * c + l->h / 2) / k;
        if (in_shape(l->s, ux, uy) || in_accent(l->c, ux, uy)) cover[y][x]++;
    }
}
static bool in(int x, int y) { return x >= 0 && y >= 0 && x < PW && y < PH && cover[y][x] >= 8; }
static void letter_shadow(const Letter *l) {
    bool small = l->style == SMALL; int far = small ? 2 : l->h > 60 ? 6 : 4;
    for (int k = far; k > 0; k--) for (int y = 0; y < PH - 7; y++) for (int x = 0; x < PW - 7; x++) {
        if (cover[y][x] >= 8) pic[y + k][x + k] = level_color[small ? EDGE : BLACK];
        else if (cover[y][x] >= 3 && k == far && pic[y + k][x + k] == WHITE) pic[y + k][x + k] = level_color[!small && hash(x, y) & 1 ? EDGE : EDGE_LIGHT];
    }
}
static void letter_fill(const Letter *l) {
    int top = PH, bottom = 0;
    for (int y = 0; y < PH; y++) for (int x = 0; x < PW; x++) if (in(x, y)) { top = SDL_min(top, y); bottom = SDL_max(bottom, y); }
    for (int y = 0; y < PH; y++) for (int x = 0; x < PW; x++) {
        if (!in(x, y)) { if (cover[y][x] >= 4 && pic[y][x] == WHITE) pic[y][x] = level_color[EDGE_LIGHT]; continue; }
        int right = 1, left = 1, up = 1, down = 1, n = hash(x, y);
        while (right < 9 && in(x + right, y)) right++;
        while (left < 9 && in(x - left, y)) left++;
        while (up < 9 && in(x, y - up)) up++;
        while (down < 9 && in(x, y + down)) down++;
        int t = (y - top) * 100 / SDL_max(1, bottom - top) + n / 2 - 4; uint8_t c;
        if (l->style == SMALL) {
            c = t > 82 ? NAVY : VIOLET;
            if (left == 1 && t < 70 && right > 2) c = 102;
            if (up == 2 && left <= 2 && t < 40 && right > 1) c = 111;
        } else if (l->style == FIRE) {
            static const uint8_t RAMP[8] = { 43, 120, 44, 44, 118, 119, 121, 74 };
            c = RAMP[SDL_clamp(t * 8 / 100, 0, 7)];
            if (left <= 3) c = t < 50 ? 121 : 74;
            if (up == 2) c = t < 60 ? 74 : c;
            if (right == 2 || right == 3) c = t < 50 ? 43 : 118;
            if (left == 1 || up == 1 || right == 1 || down == 1) c = 43;
        } else if (l->style == DARK) {
            static const uint8_t RAMP[8] = { 102, 108, 109, 109, 104, 114, NAVY, 116 };
            c = RAMP[SDL_clamp(t * 8 / 100, 0, 7)];
            if (t > 92) c = 47;
            if (t < 45 && n == 3) c = 102;
            if (up == 2 && t < 60) c = right < 7 ? (n & 1 ? 105 : EDGE_LIGHT) : EDGE;                    /* light from above */
            else if (left == 2) c = t < 70 ? EDGE : 106;
            else if (right == 2 && t < 70) c = 102;
            if (left == 1 || up == 1 || right == 1) c = left == 1 && t > 50 ? VIOLET : NAVY;
            bool flat = in(x - 1, y) || in(x + 1, y);
            if (down == 1) c = flat && t > 48 ? (n < 6 ? 43 : 120) : t > 50 ? BLACK : VIOLET;                                   /* red light from below */
        } else {
            c = right <= 2 ? EDGE_LIGHT : right == 3 ? 112 : right == 4 ? 113 : right <= 6 ? 105 : n < 5 || t < 22 ? 111 : WHITE;
            if (t > 78 && c == WHITE) c = 105;
            if (up == 2 || left == 2) c = 111;
            if (left == 1 || up == 1 || right == 1) c = VIOLET;
            if (down == 1) c = t > 35 ? 106 : VIOLET;
            else if (down == 2 && t > 35 && right > 1 && left > 1) c = n < 5 ? 121 : n < 11 ? 118 : 119;
            else if (down == 3 && t > 35) c = VIOLET;
        }
        pic[y][x] = level_color[c];
    }
}

/* one line centred at cx, cy; its letters are slightly out of line. styles: one of d, l, f per letter, repeated; or, for words in
 * two colours, 0 = dark up to '^', light after it */
static void words(const char *s, float cx, float cy, float height, float max_w, const char *styles) {
    static const struct { float dy, h, rot; } JUMBLE[] = { { .02f, 1.04f, -0.10f }, { -.12f, 1.12f, .07f }, { .08f, .94f, -.08f }, { -.08f, 1.10f, .05f },
                                                           { .06f, 1.02f, -.09f }, { -.02f, 1.0f, .10f }, { -.10f, 1.10f, -.06f }, { .02f, .98f, .07f } };
    bool small = height < 20, light = false; float calm = small ? .7f : 1, gap = small ? 1.2f : -0.06f * height, x = 0;
    Letter l[32]; int n = 0;
    for (uint32_t c; (c = utf8_next(&s)) != 0 && n < 32; ) {
        if (c == '^') { light = true; continue; }
        const Shape *p = shape_of(c); if (!p) { x += height * (small ? .55f : .3f); continue; }
        if (c == 0x130 && n) x += height * .07f;       /* room for the dot */
        const int j = n % 8; float h = height * (1 + (JUMBLE[j].h - 1) * calm); char st = styles ? styles[(size_t)n % strlen(styles)] : light ? 'l' : 'd';
        l[n++] = (Letter){ p, c, x, height * JUMBLE[j].dy * calm, h, JUMBLE[j].rot * calm, small ? SMALL : st == 'l' ? LIGHT : st == 'f' ? FIRE : DARK };
        x += (float)p->w * h / 100 + (c == 0x130 ? height * .05f : gap);
    }
    float k = x > max_w ? max_w / x : 1;
    for (int i = 0; i < n; i++) { l[i].x = cx + (l[i].x - x / 2) * k; l[i].y = cy + (l[i].y - height / 2) * k; l[i].h *= k; }
    for (int i = 0; i < n; i++) { letter_cover(&l[i]); letter_shadow(&l[i]); }
    for (int i = 0; i < n; i++) { letter_cover(&l[i]); letter_fill(&l[i]); }
}

static void plane_read(uint32_t p) {
    uint32_t w = R16(p), tiles = p + R32(p + 8);
    for (uint32_t y = 0; y < PH; y++) for (uint32_t x = 0; x < PW; x++) {
        uint32_t v = R16(p + 0x14 + 2 * (y / 8 * w + x / 8)), a = x & 7, b = y & 7;
        pic[y][x] = R8(tiles + (v & 0xfff) * 64 + (v & 0x2000 ? 7 - b : b) * 8 + (v & 0x4000 ? 7 - a : a));
    }
}
/* tiles that changed are added behind the plane's data; returns the new size */
static uint32_t plane_write(uint32_t p, uint32_t size) {
    static uint8_t now[PH][PW]; memcpy(now, pic, sizeof now); plane_read(p);
    uint8_t blank = pic[0][0];                          /* the empty tile has another colour until the game has prepared the plane */
    uint32_t w = R16(p), tiles = R32(p + 8), next = (size - tiles + 63) / 64, first = next;
    for (uint32_t cy = 0; cy < PH / 8; cy++) for (uint32_t cx = 0; cx < PW / 8; cx++) {
        bool same = true;
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) { uint8_t c = now[cy * 8 + y][cx * 8 + x]; same &= (c == WHITE ? blank : c) == pic[cy * 8 + y][cx * 8 + x]; }
        if (same) continue;
        uint32_t cell = p + 0x14 + 2 * (cy * w + cx);
        if (next > 0xfff) { log_msg("picture text: too many tiles"); break; }
        for (int i = 0; i < 64; i++) {
            uint8_t c = now[cy * 8 + (uint32_t)i / 8][cx * 8 + (uint32_t)i % 8];
            W8(p + tiles + next * 64 + (uint32_t)i, c == blank ? WHITE : c);
        }
        W16(cell, (uint16_t)((R16(cell) & 0x9000) | next)); next++;
    }
    log_msg("picture text: level %u, %u tiles added", R32(LEVEL), next - first);
    return tiles + next * 64;
}
static void erase(int x0, int y0, int x1, int y1) { for (int y = y0; y < y1; y++) memset(&pic[y][x0], WHITE, (size_t)(x1 - x0)); }
/* 0x43a9e4: the level's plane is loaded at [PLANE], eax = its size (what follows it in memory is loaded after that) */
uint32_t picture_text(uint32_t eip) {
    (void)eip;
    uint32_t p = R32(PLANE), level = R32(LEVEL);
    int column = level == 24 ? 0 : level == 25 ? 1 : level == 30 ? 2 : level == 27 ? 3 : -1;
    if (column < 0 || lang_now() == LANG_EN || R16(p) != PW / 8 || R16(p + 2) != PH / 8) return HOOK_CONTINUE;
    for (int i = 0; i < 256; i++) level_color[i] = (uint8_t)i;
    for (size_t i = 0; i < SDL_arraysize(COLORS); i++) level_color[COLORS[i][0]] = COLORS[i][column];
    plane_read(p);
    #define TEXT(key) TK("picture." key, "")
    static const char PATTERN[] = "dldlddld";
    if (level == 24) { erase(0, 64, 320, 136); words(TEXT("GAME OVER"), 164, 103, 40, 236, NULL); }
    else if (level == 25) {
        erase(0, 0, 320, 112);
        words(TEXT("YOU HAVE EARNED"), 160, 26, 14, 290, "d"); words(TEXT("A"), 160, 45, 14, 200, "d"); words(TEXT("CONTINUE 2"), 163, 81, 38, 236, PATTERN);
    } else if (level == 30) {
        erase(0, 24, 320, 88); erase(64, 128, 128, 160); erase(200, 128, 264, 160);
        words(TEXT("CONTINUE"), 163, 57, 38, 236, PATTERN);
        words(TEXT("NO"), 92, 143, 14, 56, "d"); words(TEXT("YES"), 232, 143, 14, 56, "d");
    } else {
        erase(0, 0, 320, 184);
        const char *the = TEXT("THE"); bool two = !strcmp(the, "-");
        words(TEXT("U'RE"), 158, two ? 44 : 39, 42, 236, "ldddd"); if (!two) words(the, 160, 76, 14, 200, "d"); words(TEXT("BEST"), 168, 128, 70, 236, "lffl");
    }
    R.eax = plane_write(p, R.eax);
    return HOOK_CONTINUE;
}
