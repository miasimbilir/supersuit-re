/* Title screen (level 29) with the start menu: the sketched Jim keeps moving at the left, the menu takes the place of
 * the handwritten "Hit any key to start". */
#include "hooks.h"
#include "../compat/game_menu.h"

#define JIM_SCRIPT 0x45958eu      /* the sketched Jim's animation; 0 = over (the recorded demo starts) */
#define HIT_ANY_KEY 0x4595c4u     /* the "Hit any key to start" object; first byte 0 = none */

/* 0x432b18, in the title loop 0x432b13..0x432b31 after each frame: leaves for a new game when a key came, for the demo
 * when Jim's animation is over. With the menu, only the menu leaves; when the animation is over it starts again. */
uint32_t title_loop(uint32_t eip) {
    (void)eip;
    switch (game_menu_title_frame()) {
    case TITLE_ORIGINAL: return HOOK_CONTINUE;
    case TITLE_START: return 0x432b73u;
    default: break;
    }
    W32(0x4af94cu, 0); W8(0x459513u, 0);             /* no key pressed */
    if (!R32(JIM_SCRIPT)) return 0x432a54u;          /* create both objects again */
    W8(HIT_ANY_KEY, 0);
    return 0x432b13u;
}
