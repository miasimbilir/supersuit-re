/* Widescreen (setting "widescreen": 0 = original 4:3, 1 = 16:9, 2 = 16:10).
 *
 * How the game draws a frame (sub_43b648):
 *   - It copies its scroll values into drawing-only copies: map camera [0x4af964]/[0x4af968], backdrop camera
 *     [0x4af96c]/[0x4af970]. Game logic keeps its own (0x4594b6/b8).
 *   - Origin of the visible screen in the 448x256 8-bit buffer: [0x4449f0] = bits + 17*448 + (camera x & 7).
 *     Sprite cull window: camera .. [0x444a24] = camera x + 320, camera y .. [0x44548c] = camera y + 224.
 *   - Backdrop: sub_436094 (wrapping tile plane). Map: sub_437750 (tile plane clamped to the map; high-priority tiles
 *     are queued and drawn after the sprites by sub_437220). Both draw 41 tile columns (328 px) and 29 rows.
 *   - Sprites: sub_438b20 (behind the queued tiles) and sub_438e3a (in front, HUD included) call the RLE blitter
 *     sub_432bb0 (no horizontal clipping). Flag 0x10 = screen coordinates: only the HUD uses it (sub_415726).
 *   - sub_43b590 BitBlts the 320x224 rectangle at (camera x & 7, 17) to the window.
 *
 * Widescreen = a wider view of V pixels (424 for 16:9, 384 for 16:10 with the original pixel aspect): the drawing
 * camera moves left by `left` pixels, the planes draw more columns, the cull window grows by left + right, sprites are
 * clipped to the view and the HUD's right half moves to the new right edge. The view never goes past the map; a scene
 * narrower than V keeps its content and the presenter adds bars.
 *
 * Gameplay: the game creates a level's enemies and items when their map cell comes within 16 pixels of the 4:3 screen,
 * which is inside the wide view. ws_early_spawn looks further out, for plain objects only; triggers and
 * bosses keep their original moment. Nothing else in the game's logic changes, and with 4:3 nothing changes at all.
 */
#include "hooks.h"
#include "../compat/window.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void log_msg(const char *fmt, ...);

#define CAM_X     0x4af964u
#define CAM_BX    0x4af96cu
#define ORIGIN    0x4449f0u
#define CULL_X    0x444a24u
#define LEVEL     0x4454b4u
#define HAS_MAP   0x4454b0u
#define HAS_BACK  0x444a0cu
#define MAP       0x4454a8u
#define COLUMNS   0x4ab1b4u

static int left, right, columns = 41;   /* this frame: extra pixels on each side, tile columns per plane row */
static uint32_t follow_site;            /* code that set the backdrop scroll last (return address in sub_430b8f) */
static int32_t sprite_x;                /* screen x of the current sprite's first pixel */

static int ws_extra(void) { return left + right; }
static bool ws_on(void) { return ws_extra() > 0; }

/* sub_430b8f(backdrop x): every level computes its backdrop scroll with its own formula; remember which one */
uint32_t ws_backdrop_scroll(uint32_t eip) { (void)eip; follow_site = R32(R.esp); return HOOK_CONTINUE; }

/* the part of that formula that depends on the camera (0 = the backdrop stands still or drifts by itself) */
static int32_t backdrop_follow(int32_t x) {
    switch (follow_site) {
    case 0x41acd2: case 0x41c097: case 0x42a2e4: return x;
    case 0x41fc48: case 0x4217ec: case 0x42ef24: return x >> 1;
    case 0x4176b2: case 0x42c8ab:                return x >> 3;
    case 0x42a92f: x >>= 5;                      return x < 0 ? 0 : x > 0xc0 ? 0xc0 : x;
    default:                                     return 0;
    }
}

/* scenes built for one 320-pixel screen */
static bool fixed_screen(uint32_t level) {
    switch (level) {
    case 1: case 4: case 7: case 11: case 13: case 15: case 17: return true;    /* asteroid races: one-screen tunnel */
    default: return level >= 24 && level <= 30;                                 /* cards, Continue, endings, title */
    }
}

/* Most backdrops repeat without a seam. These are single pictures that do not (width in pixels, 0 = repeats). */
static int32_t picture_width(uint32_t level) {
    switch (level) {
    case 2: case 22: case 3:  return 512;
    case 5: case 6:           return 360;
    case 12: case 32:         return 320;
    default:                  return 0;
    }
}

/* How far the wide view reaches beyond the 4:3 screen on each side when the game's camera is at cam. */
static void view_sides(int32_t cam, int extra, int *l, int *r) {
    int32_t map_w = (int32_t)R16(R32(MAP)) * 8;
    /* map pixels beyond the 4:3 view; the first 16 columns of a map are empty, the game's camera never shows them */
    int32_t room_left = cam < 16 ? 0 : cam - 16, room_right = map_w - 320 - cam;
    if (room_right < 0) room_right = 0;
    *l = extra / 2;
    if (*l > room_left) *l = room_left;
    *r = extra - *l;
    if (*r > room_right) { *r = room_right; *l = extra - *r; if (*l > room_left) *l = room_left; }
}

/* sub_43b648, after the camera copies: choose this frame's view and shift the drawing cameras */
uint32_t ws_frame_camera(uint32_t eip) {
    (void)eip;
    left = right = 0;
    int extra = present_view_width() - 320;      /* can change at run time (menu) */
    if (extra > 0 && !fixed_screen(R32(LEVEL)) && R32(HAS_MAP) && R32(MAP) && !R32(0x4ab19cu)) {
        int32_t cam = (int32_t)R32(CAM_X);
        view_sides(cam, extra, &left, &right);
        W32(CAM_X, (uint32_t)(cam - left));
        /* Near the end of a map the wide view stops earlier than the game's camera; the backdrop must stop with it,
         * so its scroll is taken for a camera in the middle of the view. */
        int32_t half = ws_extra() / 2, middle = cam - left + half;
        int32_t back = (int32_t)R32(CAM_BX) + backdrop_follow(middle) - backdrop_follow(cam) - half;
        uint32_t level = R32(LEVEL);
        int32_t room = picture_width(level) - 320 - ws_extra();
        if (level == 3) {               /* pans over the whole picture (0..192 in 4:3), so it has less way to go now */
            back = (middle + 16) * room / (192 * 32);
        }
        if (room >= 0) back = back < 0 ? 0 : back > room ? room : back;
        W32(CAM_BX, (uint32_t)back);
    }
    static const char *dbg; static bool dbg_read;
    if (!dbg_read) { dbg = getenv("RC_DEBUG_CAMERA"); dbg_read = true; }
    if (dbg) log_msg("camera level %u drawn %d/%d view %d+%d follow %x", R32(LEVEL), (int)R32(CAM_X), (int)R32(CAM_BX), left, right, follow_site);
    columns = (320 + ws_extra() + 14) / 8;        /* enough for the view plus 7 pixels of fine scroll */
    present_set_extent(left, right);
    return HOOK_CONTINUE;
}

/* sub_43b648, after [0x444a24] = camera x + 320: widen the sprite cull window */
uint32_t ws_frame_cull(uint32_t eip) {
    static FILE *f; static int on = -1; static uint32_t n;   /* RC_SPRITE_LOG=file: every sprite of every frame */
    if (on < 0) { const char *e = getenv("RC_SPRITE_LOG"); on = e && (f = fopen(e, "w")); }
    if (on) {
        n++;
        for (uint32_t p = 0x444e40; p < R32(0x444a14); p += 0x14)
            if (!(R32(p + 16) & 0x10)) {
                uint32_t set = R32(p + 8); if (!set || R32(set) != 0x34561234u || R32(p + 12) >= R16(set + 0xa)) continue;
                uint32_t fr = set + R32(set + 0xc + 4 * R32(p + 12));
                fprintf(f, "%u %u %d %d %d %d %d %d %d %d %d %x %.12s\n", n, R32(LEVEL), (int)R32(CAM_X) + left, left, (int)R32(CAM_X + 4),
                        (int)R32(p), (int)R32(p + 4), (int)R32(fr), (int)R32(fr + 4), (int)R32(fr + 8), (int)R32(fr + 12), R32(p + 16), (const char *)(M + R32(set + 4)));
            }
        fflush(f);
    }
    (void)eip; W32(CULL_X, R32(CULL_X) + (uint32_t)ws_extra());
    return HOOK_CONTINUE;
}

/* sub_43b648, backdrop drawn, map next: a picture narrower than the view is continued with its mirror image */
uint32_t ws_backdrop_sides(uint32_t eip) {
    (void)eip;
    int32_t pic = picture_width(R32(LEVEL)), view = 320 + ws_extra();
    if (!ws_on() || !pic || pic >= view || !R32(HAS_BACK)) return HOOK_CONTINUE;
    int32_t p0 = -(int32_t)R32(CAM_BX), p1 = p0 + pic;
    if (p0 < 0 || p1 > view) return HOOK_CONTINUE;
    uint8_t *line = M + R32(ORIGIN);
    for (int y = 0; y < 224; y++, line += 0x1c0) {
        for (int32_t x = 0; x < p0; x++) line[x] = line[2 * p0 - 1 - x];
        for (int32_t x = p1; x < view; x++) line[x] = line[2 * p1 - 1 - x];
    }
    return HOOK_CONTINUE;
}

/* "For Pete's Sake" (level 14), fixed sky drawn, moving ground next: the sky is one picture of 336 pixels with a planet
 * and a sun. It stays at the left; to the right its last 72 pixels (clouds only) go on, back and forth. */
uint32_t ws_pete_sky(uint32_t eip) {
    (void)eip;
    if (!ws_on()) return HOOK_CONTINUE;
    uint8_t *line = M + R32(ORIGIN);
    int view = 320 + ws_extra();
    for (int y = 0; y < 224; y++, line += 0x1c0)
        for (int x = 336; x < view; x++) { int k = (x - 336) % 144; line[x] = line[k < 72 ? 335 - k : 264 + k - 72]; }
    return HOOK_CONTINUE;
}

/* mov [0x4ab1b4], 0x29: tile columns per row */
uint32_t ws_plane_columns(uint32_t eip) {
    (void)eip;
    if (!ws_on()) return HOOK_CONTINUE;
    W32(COLUMNS, (uint32_t)columns);
    return HOOK_SKIP;
}

/* add edi, 0xcb8 / lea edi, [edi + 0xcb8]: from the end of a tile row to the start of the next (8 lines down) */
uint32_t ws_plane_row_advance(uint32_t eip) {
    if (!ws_on()) return HOOK_CONTINUE;
    uint32_t a = R.edi, b = 8u * 0x1c0u - 8u * (uint32_t)columns;
    R.edi = a + b;
    if (R8(eip) != 0x8d) FSET(F_ADD, 4, a, b, R.edi);   /* add sets flags, lea does not */
    return HOOK_SKIP;
}

/* High-priority tiles wait in a list until the sprites are drawn. The game's list (0x4ab220) holds 1260 entries: enough
 * for 41 x 29 tiles, not for a wide view, so wide frames use this one (last in, first out, like the game's). */
static struct { uint32_t to, tile; } front[64 * 32];
static int fronts;

/* sub_437750: the list starts empty */
uint32_t ws_front_reset(uint32_t eip) { (void)eip; fronts = 0; return HOOK_CONTINUE; }

/* mov eax, [0x4acfa8] ... mov [eax], edi / mov [eax + 4], ebx: put one tile on the list */
uint32_t ws_front_push(uint32_t eip) {
    if (!ws_on()) return HOOK_CONTINUE;
    if (fronts < (int)(sizeof front / sizeof *front)) { front[fronts].to = R.edi; front[fronts++].tile = R.ebx; }
    return eip + 0x11;
}

/* sub_437220, top of its loop: take one tile from the list and draw it */
uint32_t ws_front_pop(uint32_t eip) {
    (void)eip;
    if (!ws_on() || !fronts) return HOOK_CONTINUE;
    fronts--;
    R.edi = front[fronts].to; R.ebx = front[fronts].tile;
    return 0x437246u;
}

/* map plane: [0x4ab1b8] = map words skipped after a drawn row (width*2 - 2*41) */
uint32_t ws_map_stride(uint32_t eip) {
    (void)eip;
    if (ws_on()) W32(0x4ab1b8u, R32(0x4ab1b8u) - 2u * (uint32_t)(columns - 41));
    return HOOK_CONTINUE;
}

/* map plane: cmp eax, ecx with ecx = map width*8 - 320 -> clamp to map width*8 - view */
uint32_t ws_map_clamp(uint32_t eip) { (void)eip; if (ws_on()) R.ecx -= (uint32_t)ws_extra(); return HOOK_CONTINUE; }

/* no backdrop: one line of the solid fill, rep stosd of 0x50 dwords of eax to [edi] */
uint32_t ws_fill_line(uint32_t eip) {
    if (!ws_on()) return HOOK_CONTINUE;
    memset(M + R.edi, (int)(R.eax & 0xff), (size_t)(320 + ws_extra()));
    R.edi += 0x140; R.ecx = 0;                     /* as after the original fill */
    return eip + 2;
}

/* "Snot a Problem": one line of the wavy liquid, rep movsd of 0x50 dwords from [esi] to [edi] */
uint32_t ws_liquid_line(uint32_t eip) {
    (void)eip;
    if (!ws_on()) return HOOK_CONTINUE;
    memmove(M + R.edi, M + R.esi, (size_t)(320 + ws_extra()));
    R.edi += 0x140; R.esi += 0x140; R.ecx = 0;     /* as after the original copy */
    return 0x437c82u;
}

/* sub_432bb0 after the cull test: remember the screen x where the sprite's rows start.
 * esi = frame header (+0 width, +8 x offset), ebp = sprite (+0 world x). Flipped variants draw leftwards. */
uint32_t ws_sprite_place(uint32_t eip) {
    if (!ws_on()) return HOOK_CONTINUE;
    int32_t x = (int32_t)R32(R.ebp), ox = (int32_t)R32(R.esi + 8);
    sprite_x = (eip == 0x432e09u || eip == 0x433010u ? x - ox : x + ox) - (int32_t)R32(CAM_X);
    return HOOK_CONTINUE;
}

/* sub_432bb0 row loop: the whole RLE blit in C, clipped to the visible width.
 * Bytes: 0x80+n = n-0x7f literal pixels, <0x7e = skip, 0x7e = end, 0x7f = next row. ebx = rows left. */
uint32_t ws_sprite_blit(uint32_t eip) {
    if (!ws_on()) return HOOK_CONTINUE;
    int dir = (eip == 0x432e72u || eip == 0x433079u) ? -1 : 1;
    int32_t row_step = (eip == 0x432f7eu || eip == 0x433079u) ? -0x1c0 : 0x1c0;
    int32_t width = 320 + ws_extra(), x = sprite_x;
    uint32_t edi = R.edi, esi = R.esi, rows = R.ebx, row = edi;
    for (;;) {
        uint8_t c = R8(esi++);
        if (c & 0x80) {
            for (int n = c - 0x7f; n > 0; n--, esi++, edi += (uint32_t)dir, x += dir)
                if (x >= 0 && x < width) M[edi] = M[esi];
        } else if (c < 0x7e) {
            edi += (uint32_t)(dir * c); x += dir * c;
        } else if (c == 0x7e) {
            break;
        } else {
            row += (uint32_t)row_step; edi = row; x = sprite_x;
            if (--rows == 0) break;
        }
    }
    R.edi = edi; R.esi = esi; R.ebx = rows; R.ecx = 0;
    return 0x4330e8u;               /* common exit of sub_432bb0 */
}

/* sub_432bb0, sprite with screen coordinates (HUD): items right of the original centre move to the new right edge.
 * The coloured letters of a message ("COW LAUNCHED") stay together around the centre.
 * The game adds the camera to the sprite right after this. */
uint32_t ws_hud_sprite(uint32_t eip) {
    (void)eip;
    if (!ws_on()) return HOOK_CONTINUE;
    if (!memcmp(M + R32(R32(R.ebp + 8) + 4), "asciiset", 8)) W32(R.ebp, R32(R.ebp) + (uint32_t)(ws_extra() / 2));
    else if ((int32_t)R32(R.ebp) >= 160) W32(R.ebp, R32(R.ebp) + (uint32_t)ws_extra());
    return HOOK_CONTINUE;
}

/* sub_42f510(x, y, glyph, n): text in screen coordinates stays centred */
bool lang_text_glyph(void);
uint32_t ws_text_glyph(uint32_t eip) {
    (void)eip;
    if (ws_on()) W32(R.esp + 4, R32(R.esp + 4) + (uint32_t)(ws_extra() / 2));
    if (lang_text_glyph()) { uint32_t back = R32(R.esp); R.esp += 4; return back; }   /* an accented letter (text_lang.c) */
    return HOOK_CONTINUE;
}

/* push eax = x of "DEMONSTRATION" / "PAUSED" (GDI text) */
uint32_t ws_centre_text(uint32_t eip) { (void)eip; if (ws_on()) R.eax += (uint32_t)(ws_extra() / 2); return HOOK_CONTINUE; }

/* ---- objects appear outside the wide view ---- */

static bool plain_object(uint32_t f) {
    for (int i = 0; i < 2 && R16(f) == 0x3d80; i++) {
        f += 7;
        if ((R8(f) & 0xf0) == 0x70) f += 2; else if (R8(f) == 0x0f && (R8(f + 1) & 0xf0) == 0x80) f += 6; else return false;
    }
    if (R16(f) == 0x05c6 && R32(f + 2) == 0x45e767u) f += 7;      /* sets a flag nothing reads */
    if (R16(f) != 0x05c7 || R32(f + 2) != 0x49b4a8u || R8(f + 10) != 0xe8) return false;
    uint32_t to = f + 15 + R32(f + 11);
    return to == 0x42ddb8u || to == 0x42ddc5u || to == 0x42ddd2u;
}

/* Objects of which only a few exist at a time. Created everywhere around the view, those out of sight would take the
 * places of those in sight; these get one look, when their cell crosses a line outside the wide view, as the game does it
 * at the edge of the 4:3 screen. */
static bool limited_object(uint32_t f) {
    switch (f) {
    case 0x42bafbu: case 0x42bbcdu:                                      /* wasps: up to three */
    case 0x41e475u: case 0x41e527u: case 0x41e56fu:                      /* tentacle, sauce, pincers */
    case 0x41e596u: case 0x41e5a1u: case 0x41e652u: case 0x41e65du:      /* seesaws and platforms: a cell for each end */
    case 0x41e70eu: case 0x41e719u:
    case 0x42b542u: case 0x42c982u: case 0x417f1du: return true;         /* diving board, spring, crow */
    default: return false;
    }
}

/* The game has 26 places for objects, 22 of them for most kinds. Some stay free for what appears on the 4:3 screen, so that nothing goes
 * missing in a crowded place. */
#define PLACES    0x45956eu
#define PLACE     0x56u
#define KEEP_FREE 6
static int free_places(void) {
    int n = 0;
    for (uint32_t o = PLACES; o < PLACES + 22 * PLACE; o += PLACE) n += R8(o) == 0;
    return n;
}

/* Places are running out: put the plain objects furthest outside the view (x, y, w, h) back on the map, as the game does
 * with everything that gets too far away (sub_43717b). They come again when the view gets near. */
static void make_room(int x, int y, int w, int h) {
    while (free_places() < 5) {
        uint32_t far = 0; int most = 24;
        for (uint32_t o = PLACES; o < PLACES + 26 * PLACE; o += PLACE) {
            uint8_t code = R8(o + 0x34);                /* its map cell */
            if (!R8(o) || !code || !(R8(o + 6) & 0x20) || !plain_object(R32(0x4a3552u + code * 4u))) continue;
            int ox = (int16_t)R16(o + 2) - x, oy = (int16_t)R16(o + 4) - 0xf0 - y;
            int away = SDL_max(SDL_max(-ox, ox - w), SDL_max(-oy, oy - h));
            if (away > most) { most = away; far = o; }
        }
        if (!far) return;
        W32(0x49b494u, far);
        guest_call(0x43717bu, 0, NULL);
    }
}

/* One map cell, as in sub_412507 / sub_4126e8. A cell is cleared when its object is created and written back when the
 * object goes away, so looking twice never makes two objects. x, y = the cell's position without the edge offsets. */
static void spawn_cell(uint32_t cell, uint32_t x, uint32_t y, uint32_t off_x, uint32_t off_y, bool edge) {
    uint32_t block = (uint32_t)(R8(cell) << 8 | R8(cell + 1)) >> 1;
    uint8_t code = R8(0x45a5ffu + block);
    if (!code) return;
    uint32_t handler = R32(0x4a3552u + code * 4u);
    if (!plain_object(handler) && !(edge && limited_object(handler))) return;
    if (free_places() <= KEEP_FREE) return;
    W32(0x49b494u, 0x4a3552u); W32(0x49b498u, 0x45a5ffu);
    W16(0x49b478u, (uint16_t)block); W8(0x49b47cu, code);
    W16(0x4594d8u, (uint16_t)x); W16(0x4594dau, (uint16_t)y);
    W16(0x45e80au, (uint16_t)off_x); W16(0x45e80cu, (uint16_t)off_y);
    guest_call(handler, 0, NULL);
}

/* testing, RC_SPAWN=ms:handler:dx:dy (handler in hex): create that map object once, dx, dy pixels from the camera's corner */
void ws_test_spawn(uint32_t now) {
    static int on = -1; static unsigned at, handler; static int dx, dy;
    if (on < 0) { const char *e = getenv("RC_SPAWN"); on = e && sscanf(e, "%u:%x:%d:%d", &at, &handler, &dx, &dy) == 4; }
    if (on <= 0 || now < at) return;
    on = 0;
    if (dx < 0) {                                     /* dx < 0: only list where the level has that object (handler 0: all objects) */
        uint32_t stride = R16(0x4594acu), w = R16(0x4594aeu), n = 0;
        uint32_t base = R32(0x4594d4u) - (R16(0x4594c8u) >> 4) * stride - (R16(0x4594c6u) >> 4) * 2u;
        for (uint32_t r = 0; r < 220; r++) for (uint32_t c = 0; c < w; c++) {
            uint32_t cell = base + r * stride + c * 2, code = R8(0x45a5ffu + ((uint32_t)(R8(cell) << 8 | R8(cell + 1)) >> 1));
            uint32_t h = code ? R32(0x4a3552u + code * 4u) : 0;
            if (h && (!handler || (h == handler && n++ < 40))) log_msg("object %x at %u,%u%s", h, c * 16, r * 16, plain_object(h) ? "" : " (not plain)");
        }
        return;
    }
    uint8_t temps[0x3c], pos[4], off[4];
    memcpy(temps, M + 0x49b470, sizeof temps); memcpy(pos, M + 0x4594d8, 4); memcpy(off, M + 0x45e80a, 4);
    W16(0x4594d8u, (uint16_t)(R16(0x4594c6u) & ~15u)); W16(0x4594dau, (uint16_t)(R16(0x4594c8u) & ~15u));
    W16(0x45e80au, (uint16_t)dx); W16(0x45e80cu, (uint16_t)dy);
    guest_call(handler, 0, NULL);
    memcpy(M + 0x49b470, temps, sizeof temps); memcpy(M + 0x4594d8, pos, 4); memcpy(M + 0x45e80a, off, 4);
    log_msg("test object %x", handler);
}

/* The game creates an object when its map cell reaches the edge of the 4:3 screen (16 pixels outside it left and right, at
 * the edge itself above and below) and removes it 120 pixels outside (sub_4368d8). Around the wide view the same objects
 * are created up to MARGIN pixels outside it, on all four sides, so that also big ones slide in instead of appearing. */
#define MARGIN 64

/* Entry of the four scans after a 16-pixel scroll step: sub_412507 left column, sub_412512 right column (16 cells),
 * sub_4126e8 top row, sub_4126f3 bottom row (23 cells). [0x4594d4] = first cell of that column or row; the first
 * column of the scans lies 16 pixels left of the screen. */
uint32_t ws_early_spawn(uint32_t eip) {
    uint32_t level = R32(LEVEL);
    if (present_view_width() <= 320 || fixed_screen(level) || R32(0x4af950u) < 0x800u) return HOOK_CONTINUE;   /* demo: as recorded */
    uint32_t caller = R32(R.esp + 8);              /* the game's frame, or the scrolling that fills the screen at a level start */
    bool playing = caller == 0x434eb8u || caller == 0x435603u;
    uint8_t temps[0x3c], pos[4], off[4];           /* the game's scratch variables 0x49b470..0x49b4ab */
    memcpy(temps, M + 0x49b470, sizeof temps); memcpy(pos, M + 0x4594d8, 4); memcpy(off, M + 0x45e80a, 4);
    int stride = R16(0x4594acu), width = R16(0x4594aeu), height = R16(R32(MAP) + 2) / 2;
    int col = (R16(0x4594c6u) >> 4) - 1, row = R16(0x4594c8u) >> 4, x = (col + 1) * 16, y = row * 16;
    uint32_t cell = R32(0x4594d4u) - (uint32_t)(eip == 0x412512u ? 22 * 2 : 0) - (uint32_t)(eip == 0x4126f3u ? 15 * stride : 0);
    int extra = present_view_width() - 320, l, r;
    view_sides(x + (int16_t)R16(0x45e6f7u), extra, &l, &r);
    make_room(x + (int16_t)R16(0x45e6f7u) - l, y + (int16_t)R16(0x45e6f9u), 320 + extra, 224);
    int c0 = -(l + MARGIN - 16) / 16, c1 = (320 + r + MARGIN + 16) / 16, r0 = -MARGIN / 16, r1 = 14 + MARGIN / 16;
    int line_col = eip == 0x412507u ? c0 : eip == 0x412512u ? c1 : 99, line_row = eip == 0x4126e8u ? r0 : eip == 0x4126f3u ? r1 : 99;
    for (int j = r0; j <= r1; j++) for (int i = c0; i <= c1; i++) {
        if (col + i < 0 || col + i >= width || row + j < 0 || row + j >= height) continue;
        if (i >= 0 && i <= 22 && j >= 0 && j <= 15) { i = 22; continue; }                    /* the game's own part */
        if (playing && i * 16 > -l && i * 16 < 320 + r + 16 && j >= 0 && j <= 14) continue;   /* in sight: too late */
        spawn_cell(cell + (uint32_t)(j * stride + i * 2), (uint32_t)x, (uint32_t)y, (uint32_t)(i * 16 - 16), (uint32_t)(j * 16 + 0xf0),
                   !playing || i == line_col || j == line_row);
    }
    memcpy(M + 0x49b470, temps, sizeof temps); memcpy(M + 0x4594d8, pos, 4); memcpy(M + 0x45e80a, off, 4);
    return HOOK_CONTINUE;
}

/* sub_4368d8, the two sides of the area objects live in, 120 pixels beyond the 4:3 screen. Around the wide view 48 more
 * (seesaws and platforms lie that far from their map cell), and what one side of the view gains at the end of a map. */
uint32_t ws_object_area(uint32_t eip) {
    int extra = present_view_width() - 320, l, r;
    if (extra <= 0 || fixed_screen(R32(LEVEL)) || !R32(HAS_MAP) || !R32(MAP) || R32(0x4af950u) < 0x800u) return HOOK_CONTINUE;
    view_sides((int16_t)R16(0x4594b6u), extra, &l, &r);
    if (free_places() <= KEEP_FREE) return HOOK_CONTINUE;      /* crowded: the original area, which frees places */
    int more = (eip == 0x436a03u ? l : r) - extra / 2;
    W16(0x49b470u, (uint16_t)(R16(0x49b470u) + 48 + (more > 0 ? more : 0)));
    return HOOK_CONTINUE;
}
