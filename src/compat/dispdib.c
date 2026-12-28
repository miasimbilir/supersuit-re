/* DISPDIB compatibility layer.
 * The original uses the 16-bit DISPDIB.DLL (LoadModule + a "DisplayDibWindow" window) for a real 320x200 full screen
 * and then writes to VGA memory. There is no such thing today: the hook at 0x408b12 (src/hooks/startup.c) makes the
 * set-up function answer "not available", so the game always draws through its window (GDI) path. Our full screen
 * scales that picture. No exported functions; the VGA palette ports are in gdi32.c. */
#include "common.h"

const ApiEntry API_DISPDIB[] = {
    {0}
};
