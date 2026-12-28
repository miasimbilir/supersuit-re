/* Modern controller support (SDL gamepad), see game_menu.h.
 *
 * The game knows a keyboard and a 4-button Win95 joystick. Our controller mapping lives in settings.ini
 * (pad_jump, pad_shoot, pad_whip, pad_select = SDL gamepad button names, e.g. "a", "b", "x", "y", "leftshoulder",
 * "lefttrigger"; defaults A/B/X/Y, positional: SOUTH/EAST/WEST/NORTH). Movement = left stick and d-pad;
 * Start = Esc (pause menu, user32.c).
 * How it reaches the game: with the game's own joystick option off (the default), the game polls its keyboard
 * keys with GetAsyncKeyState; a polled key is reported down when the controller input of the same action is
 * held (game_menu_pad_vk). The key table is read from game memory, so remapped keys keep working, and keyboard
 * and controller work at the same time. If the player enables the game's joystick option, joyGetPos (winmm.c)
 * reports the bits of the game's Joy_* table for our actions (game_menu_pad_joy_buttons).
 * Game addresses (60-byte entries at 0x44ba30, key code at +0x24): 0x44ba54 up, 0x44ba90 down, 0x44bacc left,
 * 0x44bb08 right, 0x44bb44 whip (Q), 0x44bb80 shoot (E), 0x44bbbc jump (W), 0x44bbf8 select (Space, not polled);
 * joystick table (button mask < 0x10, else a VK) 0x44bc34 whip, 0x44bc70 shoot, 0x44bcac jump, 0x44bce8 select;
 * 0x44b8f0 joystick option on.
 * Testing without hardware: RC_TEST_PAD=xbox|ps|nintendo attaches an SDL virtual gamepad (RC_TEST_PAD_LATE=1:
 * only when the script says "pad.attach"); RC_INPUT "ms:pad.a;ms:-pad.a" presses its buttons (user32.c).
 */
#include "game_menu.h"

static const char *const PAD_KEYS[GP_ACTIONS] = { "pad_jump", "pad_shoot", "pad_whip", "pad_select" };
static const char *const PAD_DEFAULTS[GP_ACTIONS] = { "a", "b", "x", "y" };
static const uint32_t KEY_SLOT[4 + GP_ACTIONS] = { 0x44ba54, 0x44ba90, 0x44bacc, 0x44bb08, 0x44bbbc, 0x44bb80, 0x44bb44, 0x44bbf8 };
static const uint32_t JOY_SLOT[GP_ACTIONS] = { 0x44bcac, 0x44bc70, 0x44bc34, 0x44bce8 };
#define ADDR_JOY_ON 0x44b8f0u

/* ---------- device ---------- */
static SDL_Gamepad *pad;
static bool ready, tried;
static uint64_t last_scan;
static SDL_JoystickID test_id; static SDL_Joystick *test_joy;
static void test_attach(void) {
    const char *t = SDL_getenv("RC_TEST_PAD");
    if (!t || test_id) return;
    SDL_VirtualJoystickDesc d; SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD; d.naxes = SDL_GAMEPAD_AXIS_COUNT; d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    if (!SDL_strcasecmp(t, "ps")) { d.vendor_id = 0x054c; d.product_id = 0x09cc; d.name = "Test PS4 Controller"; }
    else if (!SDL_strcasecmp(t, "nintendo")) { d.vendor_id = 0x057e; d.product_id = 0x2009; d.name = "Test Switch Pro Controller"; }
    else { d.vendor_id = 0x045e; d.product_id = 0x028e; d.name = "Test Xbox 360 Controller"; }
    test_id = SDL_AttachVirtualJoystick(&d);
    test_joy = test_id ? SDL_OpenJoystick(test_id) : NULL;
    log_msg("pad: virtual test gamepad %s (%s)", test_joy ? "attached" : "failed", test_joy ? d.name : SDL_GetError());
}
SDL_Gamepad *gpad_get(void) {
    if (!tried) {
        tried = true;
        if (SDL_InitSubSystem(SDL_INIT_GAMEPAD)) ready = true;
        else log_msg("pad: SDL_INIT_GAMEPAD unavailable: %s", SDL_GetError());
        if (ready && SDL_getenv("RC_TEST_PAD") && !SDL_getenv("RC_TEST_PAD_LATE")) test_attach();
    }
    if (!ready) return NULL;
    SDL_UpdateGamepads();
    if (pad && !SDL_GamepadConnected(pad)) { log_msg("pad: controller disconnected"); SDL_CloseGamepad(pad); pad = NULL; }
    if (!pad) {                                       /* hot-plug: look for a controller twice a second */
        uint64_t t = SDL_GetTicks();
        if (last_scan && t - last_scan < 500) return NULL;
        last_scan = t;
        int n = 0; SDL_JoystickID *l = SDL_GetGamepads(&n);
        if (l && n > 0) { pad = SDL_OpenGamepad(l[0]); if (pad) log_msg("pad: controller connected: %s (type %d)", SDL_GetGamepadName(pad), (int)SDL_GetGamepadType(pad)); }
        SDL_free(l);
    }
    return pad;
}
void gpad_test_input(const char *name, bool down) {
    if (!SDL_strcasecmp(name, "attach")) { if (!tried) gpad_get(); test_attach(); return; }
    if (!test_joy) return;
    if (!SDL_strcasecmp(name, "lefttrigger") || !SDL_strcasecmp(name, "righttrigger")) {
        SDL_SetJoystickVirtualAxis(test_joy, name[0] == 'l' ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, down ? 32767 : 0);
        return;
    }
    if (!SDL_strncasecmp(name, "stick", 5)) {          /* stickleft/right/up/down: left stick fully over */
        const char *d = name + 5; bool x = !SDL_strcasecmp(d, "left") || !SDL_strcasecmp(d, "right");
        bool neg = !SDL_strcasecmp(d, "left") || !SDL_strcasecmp(d, "up");
        SDL_SetJoystickVirtualAxis(test_joy, x ? SDL_GAMEPAD_AXIS_LEFTX : SDL_GAMEPAD_AXIS_LEFTY, down ? (neg ? -32768 : 32767) : 0);
        return;
    }
    SDL_GamepadButton b = SDL_GetGamepadButtonFromString(name);
    if (b != SDL_GAMEPAD_BUTTON_INVALID) SDL_SetJoystickVirtualButton(test_joy, b, down);
    else log_msg("pad: unknown test input '%s'", name);
}

/* ---------- buttons (pseudo buttons after the SDL ones: the analog triggers) ---------- */
#define PB_LT ((int)SDL_GAMEPAD_BUTTON_COUNT)
#define PB_RT ((int)SDL_GAMEPAD_BUTTON_COUNT + 1)
static int parse_button(const char *s) {
    if (!SDL_strcasecmp(s, "lefttrigger")) return PB_LT;
    if (!SDL_strcasecmp(s, "righttrigger")) return PB_RT;
    SDL_GamepadButton b = SDL_GetGamepadButtonFromString(s);
    return b == SDL_GAMEPAD_BUTTON_INVALID ? -1 : (int)b;
}
static const char *button_string(int b) {
    return b == PB_LT ? "lefttrigger" : b == PB_RT ? "righttrigger" : SDL_GetGamepadStringForButton((SDL_GamepadButton)b);
}
int gpad_action_button(int a) {
    int b = parse_button(setting_get(PAD_KEYS[a], PAD_DEFAULTS[a]));
    return b >= 0 ? b : parse_button(PAD_DEFAULTS[a]);
}
bool gpad_pressed(int b) {
    SDL_Gamepad *g = pad; if (!g || b < 0) return false;
    if (b == PB_LT) return SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 16000;
    if (b == PB_RT) return SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000;
    return SDL_GetGamepadButton(g, (SDL_GamepadButton)b);
}
/* first held button (for remapping), -1 if none */
int gpad_any_button(void) {
    if (!gpad_get()) return -1;
    for (int b = 0; b <= PB_RT; b++) if (gpad_pressed(b)) return b;
    return -1;
}
/* directions: d-pad or left stick (25% dead zone, like the joyGetPos emulation) */
bool gpad_dir(int d) {
    SDL_Gamepad *g = pad; if (!g) return false;
    static const SDL_GamepadButton DP[4] = { SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT };
    if (SDL_GetGamepadButton(g, DP[d])) return true;
    int v = SDL_GetGamepadAxis(g, d < 2 ? SDL_GAMEPAD_AXIS_LEFTY : SDL_GAMEPAD_AXIS_LEFTX);
    return (d == 0 || d == 2) ? v < -8192 : v > 8192;
}
void gpad_assign(int a, int b) {
    int old = gpad_action_button(a);
    for (int i = 0; i < GP_ACTIONS; i++) if (i != a && gpad_action_button(i) == b) setting_set(PAD_KEYS[i], button_string(old));   /* swap */
    setting_set(PAD_KEYS[a], button_string(b));
    log_msg("pad: %s = %s", PAD_KEYS[a], button_string(b));
}

/* ---------- names as printed on the controller ---------- */
static int family(void) {                            /* 0 Xbox/generic, 1 PlayStation, 2 Nintendo */
    if (!pad) return 0;
    switch (SDL_GetGamepadType(pad)) {
    case SDL_GAMEPAD_TYPE_PS3: case SDL_GAMEPAD_TYPE_PS4: case SDL_GAMEPAD_TYPE_PS5: return 1;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO: case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT: case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return 2;
    default: return 0;
    }
}
const char *gpad_button_name(int b) {
    int f = family();
    if (b >= SDL_GAMEPAD_BUTTON_SOUTH && b <= SDL_GAMEPAD_BUTTON_NORTH) {
        SDL_GamepadButtonLabel l = pad ? SDL_GetGamepadButtonLabel(pad, (SDL_GamepadButton)b) : SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN;
        switch (l) {
        case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
        case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
        case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
        case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
        case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "CROSS";
        case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "CIRCLE";
        case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "SQUARE";
        case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "TRIANGLE";
        default: { static const char *const XB[4] = { "A", "B", "X", "Y" }; return XB[b]; }
        }
    }
    switch (b) {
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return f == 1 ? "L1" : f == 2 ? "L" : "LB";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return f == 1 ? "R1" : f == 2 ? "R" : "RB";
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return f == 1 ? "L3" : "LS";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return f == 1 ? "R3" : "RS";
    case SDL_GAMEPAD_BUTTON_BACK: return f == 1 ? "SHARE" : f == 2 ? "-" : "BACK";
    case SDL_GAMEPAD_BUTTON_START: return f == 1 ? "OPTIONS" : f == 2 ? "+" : "START";
    case SDL_GAMEPAD_BUTTON_GUIDE: return "GUIDE";
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return "D-PAD UP";
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return "D-PAD DOWN";
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return "D-PAD LEFT";
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return "D-PAD RIGHT";
    case SDL_GAMEPAD_BUTTON_MISC1: return f == 2 ? "CAPTURE" : "SHARE";
    case SDL_GAMEPAD_BUTTON_TOUCHPAD: return "TOUCHPAD";
    case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1: return "P1";
    case SDL_GAMEPAD_BUTTON_LEFT_PADDLE1: return "P2";
    case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2: return "P3";
    case SDL_GAMEPAD_BUTTON_LEFT_PADDLE2: return "P4";
    default: break;
    }
    if (b == PB_LT) return f == 1 ? "L2" : f == 2 ? "ZL" : "LT";
    if (b == PB_RT) return f == 1 ? "R2" : f == 2 ? "ZR" : "RT";
    return "?";
}
const char *gpad_name(void) { return pad ? SDL_GetGamepadName(pad) : NULL; }

/* ---------- reaching the game ---------- */
static bool action_held(int slot) { return slot < 4 ? gpad_dir(slot) : gpad_pressed(gpad_action_button(slot - 4)); }
/* A button that closed a menu (B = back, A = RESUME) must not reach the game as SHOOT/JUMP when play resumes:
 * while a menu is open and after it closes, controller input stays blocked until every button and the
 * stick/d-pad are released. */
static bool blocked;
/* called by the menus every time they read the controller: the game may not poll while a modal menu is open, so
 * the block has to be armed from the menu side (otherwise B = back / A = RESUME reached the game as SHOOT/JUMP) */
void gpad_block_game_input(void) { blocked = true; }
static bool pad_blocked(void) {
    if (game_menu_active()) { blocked = true; return true; }
    if (blocked) {
        if (gpad_any_button() >= 0 || gpad_dir(0) || gpad_dir(1) || gpad_dir(2) || gpad_dir(3)) return true;
        blocked = false;
    }
    return false;
}
/* GetAsyncKeyState(vk): is a key the game polls for an action held on the controller? */
bool game_menu_pad_vk(uint32_t vk) {
    if (!pad || !vk || pad_blocked()) return false;
    bool joy_on = R32(ADDR_JOY_ON) != 0;
    if (!joy_on) {
        for (int i = 0; i < 4 + GP_ACTIONS; i++) if ((R32(KEY_SLOT[i]) & 0xff) == vk && action_held(i)) return true;
    } else {
        for (int i = 0; i < GP_ACTIONS; i++) { uint32_t v = R32(JOY_SLOT[i]); if (v >= 0x10 && (v & 0xff) == vk && action_held(4 + i)) return true; }
    }
    return false;
}
/* joyGetPos buttons (the game's joystick option on): the Joy_* bits of the actions held on the controller */
uint32_t game_menu_pad_joy_buttons(void) {
    uint32_t b = 0;
    if (pad_blocked()) return 0;
    for (int i = 0; i < GP_ACTIONS; i++) { uint32_t v = R32(JOY_SLOT[i]); if (v && v < 0x10 && action_held(4 + i)) b |= v; }
    return b;
}
