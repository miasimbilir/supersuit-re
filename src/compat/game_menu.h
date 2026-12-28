/* In-game style menus (game_menu.c) and the controller (game_menu_pad.c): where they plug into the window layer. */
#ifndef RC_GAME_MENU_H
#define RC_GAME_MENU_H
#include "window.h"

/* ---- game_menu.c ---- */
bool game_menu_enabled(void);                       /* menu_style != "windows" */
enum { TITLE_ORIGINAL, TITLE_STAY, TITLE_START };
void game_menu_focus_gained(void);
int  game_menu_title_frame(void);                   /* title loop, once per frame: what to do next (src/hooks/title.c) */
bool game_menu_active(void);                        /* a game-style menu screen is open */
uint32_t game_menu_quit_dialog(uint32_t hdlg);      /* pause menu in place of the quit dialog; returns the EndDialog result */
uint32_t game_menu_property_sheet(uint32_t sheet);  /* options screen over a hidden property sheet; returns 1 (applied) */
bool game_menu_key(uint32_t msg, uint32_t vk, uint32_t l);
bool game_menu_mouse(int kind, int x, int y, int button);   /* UI (640x480) coordinates */
uint32_t game_menu_focus(void);                     /* control that should be returned by GetFocus, or 0 */
uint32_t game_menu_pad_key(void);                   /* gamepad press that the game should see as a key (VK), or 0 */
void game_menu_tick(void);                          /* called from events_pump: title menu */
int  game_menu_async_key(uint32_t vk);              /* GetAsyncKeyState override: -1 none, 0 up, 1 down */
void game_menu_render(uint32_t *layer, const char *loading_text);   /* draw into the 640x480 overlay */

/* ---- game_menu_pad.c: modern controller (SDL gamepad); mapping in settings.ini pad_jump/pad_shoot/pad_whip/pad_select ---- */
enum { GP_JUMP, GP_SHOOT, GP_WHIP, GP_SELECT, GP_ACTIONS };
SDL_Gamepad *gpad_get(void);                        /* the controller in use (hot-plug), or NULL */
const char *gpad_name(void);                        /* its name, or NULL */
int  gpad_action_button(int action);                /* SDL button (or pseudo button for the triggers) */
bool gpad_pressed(int button);
int  gpad_any_button(void);                         /* first held button, -1 if none */
bool gpad_dir(int d);                               /* 0 up, 1 down, 2 left, 3 right (d-pad or left stick) */
void gpad_block_game_input(void);                   /* menus: keep held buttons from the game until released */
void gpad_assign(int action, int button);           /* swaps with the action that had the button */
const char *gpad_button_name(int button);           /* as printed on the controller (Xbox / PlayStation / Nintendo) */
void gpad_test_input(const char *name, bool down);  /* RC_TEST_PAD virtual controller ("a", "start", "stickleft", "attach") */
bool game_menu_pad_vk(uint32_t vk);                 /* GetAsyncKeyState: key of an action held on the controller */
uint32_t game_menu_pad_joy_buttons(void);           /* joyGetPos buttons for the game's Joy_* table */

/* ---- window_dialog.c helpers for the game menu ---- */
int  dlg_sheet_pages(uint32_t sheet, uint32_t *pages, int max);
void dlg_click(uint32_t ctl);                       /* same as clicking a button (BN_CLICKED to the page) */
void dlg_track_set(uint32_t ctl, int pos);          /* same as moving a trackbar (WM_H/VSCROLL to the page) */
void dlg_set_focus(uint32_t dlg, uint32_t ctl);
uint32_t dlg_menu_res_id(void);                     /* resource id of the main window's menu (language) */
int  dlg_menu_items(int popup, uint16_t *ids, uint16_t *flags, char (*text)[64], int max);   /* items of a top-level popup */
#endif
