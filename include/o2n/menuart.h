#pragma once

/*
 * The in-game menu's picture (o2n/livemenu.h): a sheet of parchment with torn
 * edges, its rows in ink. The paper and the letters are baked ahead of time
 * (src/runtime/art/menuart.bin): drawn for this program, the letters from
 * Almendra (SIL Open Font License, src/runtime/art/OFL-Almendra.txt).
 *
 * Pure and host-tested: tests/livemenu.c draws it too.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "o2n/livemenu.h"

#define O2N_MENU_ART 704u /* the sheet's canvas, both ways; also its rows' pixels */

/* px: O2N_MENU_ART squared, RGBA bytes with the colour already times alpha.
   False: art is not a baked file. */
bool o2n_menu_draw(uint32_t *px, const void *art, size_t size, const O2nMenuView *v);
