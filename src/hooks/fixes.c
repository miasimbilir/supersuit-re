/* Fixes for bugs of the original game (they crash the 1995 program too). */
#include "hooks.h"

/* sub_437750, "Snot a Problem" (levels 8-10): the wavy liquid at the bottom is drawn with a do-while loop over
 * camera_y - 0xa80 rows. When the camera is at exactly 0xa80 the count is 0, the loop runs 2^32 times and writes
 * over all memory. The branch before it (jb = nothing visible) must be taken for 0 rows as well. */
uint32_t fix_snot_zero_rows(uint32_t eip) {
    (void)eip;
    return R.eax == 0 ? 0x437ca9 : HOOK_CONTINUE;
}
