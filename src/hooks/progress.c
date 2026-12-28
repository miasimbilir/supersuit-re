/* "Continue where you left off".
 *
 * The original game only remembers which levels were reached (File menu). Here, every time a level starts, what the
 * game carries from level to level is written to {saves}/continue.ini; CONTINUE on the title menu starts a new game the
 * normal way, but with that level and that state.
 *
 * All level starts (new game, next level, next part, another try) pass 0x434ad6. What is carried is what the game's
 * new-game code resets just before it (0x434a51..0x434ad1): the block 0x45e5fc..0x45e627 (energy, shots, ...), the
 * lives, the continues, the difficulty and the place in the level order. Putting it back at the same address is
 * therefore the same as having played up to that level.
 *
 * Saves must outlive updates: a file from any earlier version is accepted. New keys may be added; a file without them
 * stays valid and the game keeps its new-game value for what is missing. When a new game replaces the progress of
 * another one, the old file is kept as continue-previous.ini; it is also read when continue.ini is damaged. */
#include "hooks.h"
#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdio.h>

void log_msg(const char *fmt, ...);
FILE *save_file_open(const char *path);             /* compat/common.c */
bool save_file_close(FILE *f, const char *path);
const char *saves_dir(void);                        /* compat/kernel32.c, ends with a separator */
uint32_t dbg_level_load(uint32_t eip);
void dbg_level_state(uint32_t level, bool restored, const char *save);

#define ADDR_LEVEL 0x4454b4u
#define ADDR_GAME  0x4af950u      /* >= 0x800: a real game, below: the recorded demo */
#define ADDR_NEXT  0x45e9c2u      /* pointer into the level order */
#define ORDER      0x4a22aeu      /* {kind, stage} word pairs, ends with 0xff */
#define ORDER_END  0x4a22feu
#define ADDR_OPTION 0x4af828u     /* the DIFFICULTY option (0..2) the game copies into a new game */
#define CARRIED    0x45e5fcu      /* carried block */
#define CARRIED_N  44

typedef struct { uint32_t addr; const char *key; bool needed; } Field;
static const Field FIELDS[] = {
    { 0x45950eu, "lives", true },            /* a digit character */
    { 0x459516u, "continues", true },
    { 0x4594ebu, "difficulty", true }, { 0x4594ecu, "difficulty_chosen", true },
    { 0x4594d2u, "stage", true },
};
#define NFIELDS ((int)(sizeof FIELDS / sizeof FIELDS[0]))

/* every level and level part, but not the cards, Continue, the endings and the title (24..30) */
static bool continuable(uint32_t lv) { return lv <= 23 || (lv >= 31 && lv <= 37); }

typedef struct {
    bool ok, fresh; uint32_t level; int next;        /* fresh: written at the start of a new game */
    uint32_t v[NFIELDS]; uint8_t carried[CARRIED_N];
} Save;
static Save loaded; static bool loaded_tried;
#define SAVE_NAME "continue.ini"
#define PREVIOUS_NAME "continue-previous.ini"
static void save_path(char *o, size_t n, const char *name) { SDL_snprintf(o, n, "%s%s", saves_dir(), name); }

static bool read_save(Save *s, const char *name) {
    char path[1200]; save_path(path, sizeof path, name);
    size_t n = 0; char *text = (char *)SDL_LoadFile(path, &n);
    SDL_zerop(s); s->next = -1;
    if (!text) return false;
    bool have_level = false, have_carried = false, have[NFIELDS] = { 0 };
    char *ctx = NULL;
    for (char *line = SDL_strtok_r(text, "\r\n", &ctx); line; line = SDL_strtok_r(NULL, "\r\n", &ctx)) {
        char *eq = SDL_strchr(line, '='); if (!eq) continue;
        *eq = 0; const char *val = eq + 1;
        if (!SDL_strcmp(line, "level")) { s->level = (uint32_t)SDL_strtoul(val, NULL, 0); have_level = *val >= '0' && *val <= '9'; continue; }
        if (!SDL_strcmp(line, "next")) { s->next = SDL_atoi(val); continue; }
        if (!SDL_strcmp(line, "fresh")) { s->fresh = SDL_atoi(val) != 0; continue; }
        if (!SDL_strcmp(line, "carried")) {
            int k = 0; unsigned b;
            while (k < CARRIED_N && SDL_isxdigit(val[0]) && SDL_isxdigit(val[1]) && SDL_sscanf(val, "%2x", &b) == 1) { s->carried[k++] = (uint8_t)b; val += 2; }
            have_carried = k == CARRIED_N;
            continue;
        }
        for (int i = 0; i < NFIELDS; i++) if (!SDL_strcmp(line, FIELDS[i].key)) { s->v[i] = (uint32_t)SDL_strtoul(val, NULL, 0); have[i] = true; }
    }
    SDL_free(text);
    /* values the game cannot have mean a damaged file */
    s->ok = have_level && have_carried && continuable(s->level) && s->next < (int)(ORDER_END - ORDER) &&
            s->v[0] >= '0' && s->v[0] <= '9' && s->v[1] <= 9 && s->v[2] <= 2 && s->v[3] <= 2 && s->v[4] <= 30;    /* stage 30: the worm-only part of New Junk City (level 21) */
    for (int i = 0; i < NFIELDS; i++) if (FIELDS[i].needed && !have[i]) s->ok = false;
    for (int i = 0; i < 4; i++) {                    /* shots and energy: four digit characters each */
        uint8_t a = s->carried[0x45e616u - CARRIED + (unsigned)i], b = s->carried[0x45e61eu - CARRIED + (unsigned)i];
        if (a < '0' || a > '9' || b < '0' || b > '9') s->ok = false;
    }
    if (!s->ok) log_msg("continue: %s is damaged or incomplete", path);
    return s->ok;
}
static bool store(const Save *s, const char *name) {
    char path[1200]; save_path(path, sizeof path, name);
    FILE *f = save_file_open(path); if (!f) { log_msg("continue: cannot write %s", path); return false; }
    fprintf(f, "; state at the start of the last level reached (CONTINUE on the title menu)\nlevel=%u\n", s->level);
    for (int i = 0; i < NFIELDS; i++) fprintf(f, "%s=%u\n", FIELDS[i].key, s->v[i]);
    fprintf(f, "next=%d\nfresh=%d\ncarried=", s->next, s->fresh);
    for (int i = 0; i < CARRIED_N; i++) fprintf(f, "%02x", s->carried[i]);
    fputc('\n', f);
    return save_file_close(f, path);
}
/* continue.ini is there but unusable (a missing file means "no save", not "use the old one") */
static bool save_exists(void) { char p[1200]; save_path(p, sizeof p, SAVE_NAME); return SDL_GetPathInfo(p, NULL); }
bool progress_have_save(void) {
    if (!loaded_tried) { loaded_tried = true; if (!read_save(&loaded, SAVE_NAME) && save_exists()) read_save(&loaded, PREVIOUS_NAME); }
    return loaded.ok;
}

/* would a new game replace more than the beginning of another one? */
bool progress_to_lose(void) { return progress_have_save() && !loaded.fresh; }

static bool armed;                                   /* CONTINUE chosen, level not loaded yet */
static bool restoring, new_game;                     /* about the level being loaded */
/* the title menu calls this, then starts a new game (src/hooks/title.c) */
void progress_continue_arm(void) { armed = progress_have_save(); }

/* sub_43a45c(level, new_game): the level loader */
uint32_t progress_level_load(uint32_t eip) {
    new_game = R32(R.esp + 8) != 0;
    if (armed) { armed = false; restoring = true; W32(R.esp + 4, loaded.level); }
    else if (new_game) restoring = false;
    return dbg_level_load(eip);                      /* RC_START_LEVEL (developer switch) */
}

/* 0x434ad6: the level is loaded and the carried state is final */
uint32_t progress_level_start(uint32_t eip) {
    (void)eip;
    uint32_t level = R32(ADDR_LEVEL);
    if (R32(ADDR_GAME) < 0x800u || !continuable(level)) return HOOK_CONTINUE;
    if (restoring && level == loaded.level) {
        restoring = new_game = false;
        for (int i = 0; i < NFIELDS; i++) W8(FIELDS[i].addr, loaded.v[i]);
        for (uint32_t i = 0; i < CARRIED_N; i++) W8(CARRIED + i, loaded.carried[i]);
        W32(ADDR_OPTION, loaded.v[2]);               /* level unlocks and the options screen go by the option */
        if (loaded.next >= 0) W32(ADDR_NEXT, ORDER + (uint32_t)loaded.next);
        log_msg("continue: level %u restored (lives %c, energy %.4s, shots %.4s)", level, (char)R8(0x45950eu), (const char *)(M + 0x45e61eu), (const char *)(M + 0x45e616u));
        dbg_level_state(level, true, NULL);
        return HOOK_CONTINUE;
    }
    Save now; SDL_zero(now);
    now.ok = true; now.level = level; now.fresh = new_game;
    for (int i = 0; i < NFIELDS; i++) now.v[i] = R8(FIELDS[i].addr);
    for (uint32_t i = 0; i < CARRIED_N; i++) now.carried[i] = R8(CARRIED + i);
    uint32_t next = R32(ADDR_NEXT);
    now.next = next >= ORDER && next < ORDER_END ? (int)(next - ORDER) : -1;
    /* a new game: keep the progress it is about to replace, unless that is only another fresh start */
    if (new_game && progress_have_save() && !loaded.fresh && store(&loaded, PREVIOUS_NAME))
        log_msg("continue: the save at level %u is kept as " PREVIOUS_NAME, loaded.level);
    if (store(&now, SAVE_NAME)) log_msg("continue: saved at the start of level %u (lives %c, energy %.4s, shots %.4s, next %d%s)", level, (char)now.v[0],
                                        (const char *)now.carried + (0x45e61eu - CARRIED), (const char *)now.carried + (0x45e616u - CARRIED), now.next, now.fresh ? ", new game" : "");
    loaded = now; loaded_tried = true; new_game = restoring = false;
    char path[1200]; save_path(path, sizeof path, SAVE_NAME); dbg_level_state(level, false, path);
    return HOOK_CONTINUE;
}
