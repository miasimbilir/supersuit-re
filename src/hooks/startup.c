/* Start-up hooks. */
#include "hooks.h"

/* In sub_408ac0 (DISPDIB set-up, called once at start): skip the attempt and the error box, take the failure exit
 * (0x408be0: window handle = 0, return 0). The caller then turns the full-screen DISPDIB mode off. */
uint32_t no_dispdib(uint32_t eip) { (void)eip; return 0x408be0u; }
