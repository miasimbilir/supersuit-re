/* Supersuit RE - which language the player sees. "auto" (the default) follows the system language; anything we have no
 * translation for plays in English. Automated runs are English unless the setting says otherwise. */
#include "common.h"
#include "lang.h"
#include <SDL3/SDL.h>

static const char *const CODES[LANG_COUNT] = { "en", "tr", "de", "fr", "es", "it" };
static const char *const NAMES[LANG_COUNT] = { "ENGLISH", "TÜRKÇE", "DEUTSCH", "FRANÇAIS", "ESPAÑOL", "ITALIANO" };

static int system_lang(void) {
    static int cached = -1;
    if (cached >= 0) return cached;
    cached = LANG_EN;
    if (SDL_getenv("RC_AUTO") && !SDL_getenv("RC_SYSTEM_LANGUAGE")) return cached;
    int n = 0; SDL_Locale **l = SDL_GetPreferredLocales(&n);
    for (int i = 0; l && i < n && l[i]; i++) {         /* the first preferred language we have */
        int k = 0; while (k < LANG_COUNT && SDL_strcasecmp(l[i]->language, CODES[k])) k++;
        if (k < LANG_COUNT) { cached = k; break; }
    }
    SDL_free(l);
    return cached;
}
int lang_now(void) {
    const char *s = setting_get("language", "auto");
    for (int i = 0; i < LANG_COUNT; i++) if (!SDL_strcasecmp(s, CODES[i])) return i;
    return system_lang();
}
const char *lang_name(int lang) { return NAMES[SDL_clamp(lang, 0, LANG_COUNT - 1)]; }
void lang_step(int dir) { setting_set("language", CODES[(lang_now() + dir + LANG_COUNT) % LANG_COUNT]); }

const char *TK(const char *key, const char *english) {
    int l = lang_now();
    if (l != LANG_EN) for (int i = 0; i < LANG_TABLE_N; i++) if (!SDL_strcasecmp(LANG_TABLE[i].key, key)) return LANG_TABLE[i].text[l - 1];
    return english;
}
const char *T(const char *english) { return TK(english, english); }
