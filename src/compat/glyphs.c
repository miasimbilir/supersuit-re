/* Supersuit RE - accented letters for the translations. The game's 8x8 font has only '!'..'Z'; the others are built at run
 * time from the player's copy: the base letter plus a small mark above or below its 8 rows. */
#include "common.h"
#include "lang.h"

#define ADDR_FONT 0x445600u     /* +0x0a frame size (u16), +0x0c width, +0x0e height, pixels at +0x10; 58 letters, twice */

const Accented ACCENTED[] = {   /* the order defines the private codes in the game's strings (src/hooks/text_lang.c) */
    { 0x00C7, 'C', MARK_CEDIL }, { 0x011E, 'G', MARK_BREVE }, { 0x0131, 'I', MARK_DOTLESS }, { 0x00D6, 'O', MARK_DIAER },
    { 0x015E, 'S', MARK_CEDIL }, { 0x00DC, 'U', MARK_DIAER }, { 0x00C4, 'A', MARK_DIAER },   { 0x00C0, 'A', MARK_GRAVE },
    { 0x00C2, 'A', MARK_CIRC },  { 0x00C8, 'E', MARK_GRAVE }, { 0x00C9, 'E', MARK_ACUTE },   { 0x00CA, 'E', MARK_CIRC },
    { 0x00CB, 'E', MARK_DIAER }, { 0x00CE, 'I', MARK_CIRC },  { 0x00CF, 'I', MARK_DIAER },   { 0x00D4, 'O', MARK_CIRC },
    { 0x00D9, 'U', MARK_GRAVE }, { 0x00DB, 'U', MARK_CIRC },  { 0x00C1, 'A', MARK_ACUTE },   { 0x00CD, 'I', MARK_ACUTE },
    { 0x00D3, 'O', MARK_ACUTE }, { 0x00DA, 'U', MARK_ACUTE }, { 0x00D1, 'N', MARK_TILDE },   { 0x00CC, 'I', MARK_GRAVE },
    { 0x00D2, 'O', MARK_GRAVE }, { 0x00BF, '?', MARK_FLIP },  { 0x00A1, '!', MARK_FLIP },
};
const int ACCENTED_N = (int)(sizeof ACCENTED / sizeof *ACCENTED);
int accented_index(uint32_t cp) { for (int i = 0; i < ACCENTED_N; i++) if (ACCENTED[i].cp == cp) return i; return -1; }

uint32_t utf8_next(const char **s) {
    const uint8_t *p = (const uint8_t *)*s; uint32_t c = *p; int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC2 ? 1 : 0;
    if (!c) return 0;
    for (int i = 1; i <= n; i++) if ((p[i] & 0xC0) != 0x80) n = 0;
    *s += n + 1;
    if (!n) return c;
    c &= 0x3Fu >> n;
    for (int i = 1; i <= n; i++) c = c << 6 | (p[i] & 0x3Fu);
    return c;
}

/* marks: two rows, drawn 6 columns wide around the middle of the letter */
static const char *const MARKS[][2] = {
    [MARK_ACUTE] = { "...##.", "..##.." }, [MARK_GRAVE] = { ".##...", "..##.." }, [MARK_CIRC] = { "..##..", ".#..#." },
    [MARK_DIAER] = { "##..##", "##..##" }, [MARK_TILDE] = { ".##..#", "#..##." }, [MARK_BREVE] = { ".#..#.", "..##.." },
    [MARK_CEDIL] = { "...##.", "..##.." },
};
bool glyph8(uint32_t cp, int color_set, Glyph8 *g) {
    memset(g, 0, sizeof *g); g->left = 0; g->right = -1;
    uint32_t set = R32(ADDR_FONT); if (set < 0x1000 || set >= 0xF0000000u || R8(set + 0xc) != 8 || R8(set + 0xe) != 8) return false;
    if (cp >= 'a' && cp <= 'z') cp -= 32;
    int k = accented_index(cp), mark = k < 0 ? MARK_NONE : ACCENTED[k].mark, top = 99, bottom = 0;
    if (k >= 0) cp = (uint8_t)ACCENTED[k].base;
    if (cp < '!' || cp > 'Z') return false;
    uint32_t a = set + 0x10 + (cp - '!' + (color_set ? 58u : 0u)) * R16(set + 0xa);
    for (uint32_t i = 0; i < 64; i++) { uint8_t v = R8(a + i); if (v) { g->row[GLYPH_TOP + i / 8] |= (uint8_t)(1u << (i & 7)); g->color = v; } }
    uint8_t *r = g->row + GLYPH_TOP;
    if (cp == 'I' && mark) { r[1] = r[2] = r[4]; }                              /* the font's I has a dot */
    uint8_t all = 0;
    for (int y = 0; y < 8; y++) if (r[y]) { if (top == 99) top = y; bottom = y; all |= r[y]; }
    if (!all) return false;
    int lo = 0, hi = 7; while (!(all >> lo & 1)) lo++; while (!(all >> hi & 1)) hi--;
    if (mark == MARK_FLIP) {
        Glyph8 f = *g;
        for (int y = top; y <= bottom; y++) { r[y] = 0; for (int x = lo; x <= hi; x++) if (f.row[GLYPH_TOP + top + bottom - y] >> (lo + hi - x) & 1) r[y] |= (uint8_t)(1u << x); }
    } else if (mark && mark != MARK_DOTLESS) {
        int y = mark == MARK_CEDIL ? bottom + 1 : top - 3, x0 = (lo + hi + 1) / 2 - 3;
        for (int j = 0; j < 2; j++) for (int i = 0; i < 6; i++) {
            int x = x0 + i, yy = GLYPH_TOP + y + j;
            if (MARKS[mark][j][i] == '#' && x >= 0 && x < 8 && yy >= 0 && yy < GLYPH_ROWS) { g->row[yy] |= (uint8_t)(1u << x); lo = x < lo ? x : lo; hi = x > hi ? x : hi; }
        }
    }
    g->left = lo; g->right = hi;
    return true;
}
