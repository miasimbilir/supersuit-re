/* Supersuit RE - the language of the texts (setting "language": auto, en, tr, de, fr, es, it). Translations: lang/ */
#ifndef RC_LANG_H
#define RC_LANG_H
#include <stdint.h>
#include <stdbool.h>

enum { LANG_EN, LANG_TR, LANG_DE, LANG_FR, LANG_ES, LANG_IT, LANG_COUNT };
typedef struct { const char *key; const char *text[LANG_COUNT - 1]; } LangEntry;
extern const LangEntry LANG_TABLE[]; extern const int LANG_TABLE_N;             /* lang_table.c, generated */
extern const char *const *const LANG_ENDING[LANG_COUNT];

int lang_now(void);
const char *lang_name(int lang);                    /* in its own language, for the menu */
void lang_step(int dir);                            /* next / previous language; writes the setting */
const char *T(const char *english);                 /* translation (UTF-8), or `english` itself if there is none */
const char *TK(const char *key, const char *english);

/* ---- letters derived from the game's 8x8 font (glyphs.c) ---- */
#define GLYPH_TOP 3                                 /* rows above the 8 rows of the font */
#define GLYPH_ROWS 14
typedef struct { uint8_t row[GLYPH_ROWS]; int left, right; uint8_t color; } Glyph8;   /* bit i = column i; right < left: nothing */
enum { MARK_NONE, MARK_ACUTE, MARK_GRAVE, MARK_CIRC, MARK_DIAER, MARK_TILDE, MARK_BREVE, MARK_CEDIL, MARK_DOTLESS, MARK_FLIP };
typedef struct { uint16_t cp; char base; uint8_t mark; } Accented;
extern const Accented ACCENTED[]; extern const int ACCENTED_N;                  /* at most 58 */
uint32_t utf8_next(const char **s);                 /* 0 at the end; a stray byte is returned as it is */
int accented_index(uint32_t cp);                    /* -1 = none */
bool glyph8(uint32_t cp, int color_set, Glyph8 *g); /* color_set 0 / 1: the font's two colourings */
#endif
