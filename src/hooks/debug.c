/* Developer hooks.
 *   RC_START_LEVEL=n   the first gameplay level the game loads (normally 0, New Junk City) becomes level n
 *                      (LEVELnn.EW; 29 = title). For screenshots and tests only: the game's progress is not adjusted.
 *   RC_START_CONTINUED=1   with it: enter that level as if coming from another one (new_game = 0) */
#include "hooks.h"
#include "../compat/window.h"
#include "../runtime/api.h"
#include "../compat/common.h"
#include <SDL3/SDL.h>
#include <stdlib.h>

/* sub_43a45c(level, new_game): loads and starts a level */
uint32_t dbg_level_load(uint32_t eip) {
    (void)eip;
    static int start = -2;
    if (start == -2) { const char *e = getenv("RC_START_LEVEL"); start = e ? atoi(e) : -1; }
    if (start >= 0 && R32(R.esp + 4) == 0) {
        W32(R.esp + 4, (uint32_t)start); start = -1;
        if (getenv("RC_START_CONTINUED")) W32(R.esp + 8, 0);
    }
    log_msg("level %d (new game %d)", (int)R32(R.esp + 4), (int)R32(R.esp + 8));
    return HOOK_CONTINUE;
}

/* a level's tile plane (0x445480 backdrop, 0x4454a8 map) as an 8-bit BMP */
extern uint8_t screen_palette[256][3];
static void dump_plane(uint32_t plane, const char *path) {
    if (!plane) return;
    uint32_t w = R16(plane), h = R16(plane + 2), tiles = plane + R32(plane + 8);
    if (!w || !h || w > 4096 || h > 4096) return;
    uint32_t pw = w * 8, ph = h * 8, size = pw * ph;
    uint8_t *px = calloc(size, 1), hd[1078] = { 'B', 'M' };
    if (!px) return;
    for (uint32_t c = 0; c < w * h; c++) {
        uint32_t v = R16(plane + 0x14 + c * 2), t = tiles + (v & 0xfff) * 64;
        for (uint32_t i = 0; i < 64; i++) {
            uint32_t sx = i & 7, sy = i >> 3;
            if (v & 0x4000) sx = 7 - sx;
            if (v & 0x2000) sy = 7 - sy;
            px[(ph - 1 - (c / w * 8 + (i >> 3))) * pw + c % w * 8 + (i & 7)] = R8(t + sy * 8 + sx);
        }
    }
    uint32_t v32[] = { 1078 + size, 0, 1078, 40, pw, ph, 1u | 8u << 16, 0, size };
    memcpy(hd + 2, v32, sizeof v32);
    for (int i = 0; i < 256; i++) for (int k = 0; k < 3; k++) hd[54 + i * 4 + k] = screen_palette[i][2 - k];
    FILE *f = fopen(path, "wb");
    if (f) { fwrite(hd, 1, sizeof hd, f); fwrite(px, 1, size, f); fclose(f); }
    free(px);
}

/* RC_DUMP_STARTS=1: the data section at every level start: start_<level>_played.bin (and a copy of the save) or
 * start_<level>_continued.bin, to compare a continued game with a played one */
void dbg_level_state(uint32_t level, bool restored, const char *save) {
    if (!getenv("RC_DUMP_STARTS")) return;
    char p[64]; snprintf(p, sizeof p, "start_%u_%s.bin", level, restored ? "continued" : "played");
    FILE *f = fopen(p, "wb");
    if (f) { fwrite(M + 0x444000, 1, 0x6f000, f); fclose(f); }
    if (save) { snprintf(p, sizeof p, "start_%u.ini", level); SDL_CopyFile(save, p); }
}

/* sub_43b648: once per game frame.
 *   RC_DUMP=ms         write the tile planes (backdrop.bmp, map.bmp) and the game's data section (0x444000..0x4b3000) to dump_<ms>.bin every so many ms
 *   RC_GOD=1           health 100 and 1000 shots on every frame */
uint32_t dbg_frame(uint32_t eip) {
    (void)eip;
    static int every = -2; static uint32_t next, frame;
    static int god = -1;
    if (god < 0) god = getenv("RC_GOD") != NULL;
    if (god) { W32(0x45e61e, 0x30303130); W32(0x45e616, 0x30303031); }   /* "0100" %, "1000" shots */
    if (every == -2) { const char *e = getenv("RC_DUMP"); every = e ? atoi(e) : -1; }
    frame++;
    if (every > 0 && ms_now() >= next) {
        next = ms_now() + (uint32_t)every;
        char p[64]; snprintf(p, sizeof p, "dump_%07u.bin", ms_now());
        FILE *f = fopen(p, "wb");
        if (f) { fwrite(M + 0x444000, 1, 0x6f000, f); fclose(f); }
        uint32_t font = R32(0x445600);                     /* the game's sprite font (0x42f510): header 0x10, then frames */
        if (font && (f = fopen("font.bin", "wb"))) { fwrite(M + font, 1, 0x10 + 116u * R16(font + 0xa), f); fclose(f); }
        uint32_t big = R32(0x4ad1f4);                      /* "asciiset": the coloured letters of the level names (RLE sprite set) */
        if (big && (f = fopen("asciiset.bin", "wb"))) { fwrite(M + big, 1, 0x10000, f); fclose(f); }
        extern uint32_t lang_letter_set;                  /* our accented ones (text_lang.c) */
        if (lang_letter_set && (f = fopen("asciiset2.bin", "wb"))) { fwrite(M + lang_letter_set, 1, 0x10000, f); fclose(f); }
        if ((f = fopen("sprites.bin", "wb"))) {            /* every sprite set of the level: name, size, data (analysis/sprites.py) */
            for (uint32_t v = 0x4ad100; v < 0x4aeb00; v += 4) {   /* the variables that point to them */
                uint32_t set = R32(v); if (set < 0x4b3000u || set > 0x8000000u || R32(set) != 0x34561234u) continue;
                uint32_t n = R16(set + 0xa), end = 0;
                for (uint32_t k = 0; k < n; k++) end = SDL_max(end, R32(set + 0xc + 4 * k));
                end += 0x10; while (R8(set + end) != 0x7e) { uint8_t c = R8(set + end); end += c & 0x80 ? c - 0x7eu : 1u; }
                end++;
                char name[16] = ""; SDL_strlcpy(name, (const char *)(M + R32(set + 4)), sizeof name);
                fwrite(name, 1, sizeof name, f); fwrite(&end, 4, 1, f); fwrite(M + set, 1, end, f);
            }
            fclose(f);
        }
        if ((f = fopen("palette.bin", "wb"))) { fwrite(screen_palette, 1, sizeof screen_palette, f); fclose(f); }
        if (R32(0x444a0c)) dump_plane(R32(0x445480), "backdrop.bmp");
        if (R32(0x4454b0)) dump_plane(R32(0x4454a8), "map.bmp");
    }
    return HOOK_CONTINUE;
}

/* RC_SWEEP: the steps of a frame that move Jim and the camera are left out, Jim waits above the screen */
uint32_t dbg_still(uint32_t eip) {
    (void)eip;
    static int on = -1;
    if (on < 0) on = getenv("RC_SWEEP") != NULL;
    if (!on) return HOOK_CONTINUE;
    W16(0x45951a, (uint16_t)(R16(0x4594b6) + 160)); W16(0x45951c, (uint16_t)(R16(0x4594b8) + 0x20));   /* 0xf0 = top of the screen */
    uint32_t back = R32(R.esp); R.esp += 4;
    return back;
}

/* sub_4118f8: once per frame in a level, checks the end-of-level countdown (0x45e74d; 0x45e60f = completed).
 *   RC_TOUR=ms         finish every level after so many ms, through the game's own code
 *   RC_START_STAGE=n   with it: the first level finished is followed by entry n of the game's level order (0x4a22ae)
 *   RC_EASY=1          with it: the ending of the easy difficulty (the long text)
 *   RC_WARP=ms         move to a random place of the level every so many ms (RC_WARP_SEED=n)
 *   RC_SWEEP=px       move the camera over the whole level, row by row, px pixels a frame
 *   RC_DIE=ms          lose a life every so many ms (countdown 0x45e74a) */
uint32_t dbg_level_end(uint32_t eip) {
    (void)eip;
    static int tour = -2, die, first; static uint32_t since, died; static int stage = -1;
    if (tour == -2) {
        const char *e = getenv("RC_TOUR"); tour = e ? atoi(e) : -1;
        e = getenv("RC_DIE"); die = e ? atoi(e) : -1;
        e = getenv("RC_START_STAGE"); first = e ? atoi(e) : -1;
    }
    uint32_t now = ms_now();
    if (R8(0x4594d2) != stage || !since) { stage = R8(0x4594d2); since = died = now; }
    static int warp = -2; static uint32_t warped, seed;
    if (warp == -2) { const char *e = getenv("RC_WARP"); warp = e ? atoi(e) : -1; e = getenv("RC_WARP_SEED"); seed = e ? (uint32_t)atoi(e) : 1; warped = now; }
    extern void ws_test_spawn(uint32_t now); ws_test_spawn(now);
    if (warp > 0 && now - warped >= (uint32_t)warp && R32(0x4454a8)) {
        uint32_t map = R32(0x4454a8), w = R16(map) * 8u, h = R16(map + 2) * 8u;       /* level size in 8-pixel tiles */
        warped = now; seed = seed * 1103515245u + 12345u;
        uint32_t x = w > 500 ? 32 + (seed >> 8) % (w - 400) : 0, y = h > 400 ? 32 + (seed >> 12) % (h - 300) : 0;
        W16(0x4594b6, (uint16_t)x); W16(0x4594b8, (uint16_t)y);
        log_msg("warp: camera %u,%u of %ux%u (level %d)", x, y, w, h, (int)R32(0x4454b4));
    }
    static int sweep = -2, row, dir = 1, down, back;                 /* serpentine over the whole map */
    if (sweep == -2) { const char *e = getenv("RC_SWEEP"); sweep = e ? atoi(e) : -1; row = -1; }
    if (sweep > 0 && R32(0x4454a8)) {                          /* as the game scrolls: position, rest for the 16-pixel steps, flag */
        int w = R16(0x4594ae) * 16, h = R16(0x4594b0) * 16, x = R16(0x4594b6), y = R16(0x4594b8), dx = 0, dy = 0;
        uint32_t map = R32(0x4454a8);
        w = SDL_max(w, R16(map) * 8); h = R16(map + 2) * 8;
        if (row < 0) { row = 0; back = 0; while (y - back > 24) back += 8; }
        if (back > 0) { dy = y > 24 ? -8 : 0; back -= 8; }     /* first to the top */
        else if (down > 0) { dy = y + 4 <= h - 240 ? 4 : 0; down -= 4; if (!dy) { log_msg("sweep: bottom"); back = y; down = 0; } }
        else if (x + dir * sweep >= 24 && x + dir * sweep <= w - 353) dx = dir * sweep;
        else { dir = -dir; down = 160; log_msg("sweep: row %d of %dx%d at %d", row++, w, h, y); }
        if (dx) { W16(0x4594b6, (uint16_t)(x + dx)); W16(0x45e6f7, (uint16_t)(R16(0x45e6f7) + dx)); W8(dx > 0 ? 0x45e71b : 0x45e71a, 0xff); }
        if (dy) { W16(0x4594b8, (uint16_t)(y + dy)); W16(0x45e6f9, (uint16_t)(R16(0x45e6f9) + dy)); W8(dy > 0 ? 0x45e71d : 0x45e71c, 0xff); }
        W8(0x45e74a, 0);
    }
    if (die > 0 && now - died >= (uint32_t)die) { died = now; W8(0x45e74a, 1); log_msg("tour: losing a life in stage %d", stage); }
    if (tour > 0 && now - since >= (uint32_t)tour) {
        since = 0;
        if (first >= 0) { W32(0x45e9c2, 0x4a22ae + 4 * (uint32_t)first); first = -1; }
        log_msg("tour: finished stage %d (level %d)", stage, (int)R32(0x4454b4));
        W8(0x45e60f, 1); W8(0x45e74d, 1);
        if (getenv("RC_EASY")) W8(0x4594eb, 0);
    }
    return HOOK_CONTINUE;
}

/* sub_437750: background drawing.
 *   RC_POKE=ms:addr=value   from that time on, write a 32-bit value (hex) before the background of every frame is drawn */
uint32_t dbg_poke(uint32_t eip) {
    (void)eip;
    static int on = -1; static unsigned from, addr, value;
    if (on < 0) { const char *e = getenv("RC_POKE"); on = e && sscanf(e, "%u:%x=%x", &from, &addr, &value) == 3; }
    if (on && ms_now() >= from) W32(addr, value);
    return HOOK_CONTINUE;
}
