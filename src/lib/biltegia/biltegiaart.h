/* SPDX-License-Identifier: GPL-3.0-or-later
 * biltegiaart - the 8x8 pictures of Biltegia (original art, drawn here).
 * Each is 8 rows of bits, MSB left; no masks (opaque boxes).
 * `const`: they stay in the program image, no RAM.
 */
#ifndef BILTEGIA_ART_H
#define BILTEGIA_ART_H

#include "sprite.h"

#define BG_SPR(name, ...) \
	static const uint8_t a_##name[8] = { __VA_ARGS__ }; \
	static const Sprite sp_##name = { 8, 8, a_##name, 0 }

/* the floor: one speck in a corner of each tile */
BG_SPR(floor, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01);
/* a wall: solid blocks with a seam */
BG_SPR(wall, 0xFF, 0xFF, 0xDB, 0xFF, 0xFF, 0xDB, 0xFF, 0xFF);
/* a crate: a frame with a cross */
BG_SPR(crate, 0xFF, 0xC3, 0xA5, 0x99, 0x99, 0xA5, 0xC3, 0xFF);
/* a crate on its spot: the same, filled in the middle */
BG_SPR(crateok, 0xFF, 0xFF, 0xE7, 0xDB, 0xDB, 0xE7, 0xFF, 0xFF);
/* a spot: a small diamond on the floor */
BG_SPR(spot, 0x00, 0x00, 0x18, 0x24, 0x24, 0x18, 0x00, 0x00);
/* the porter with a cap */
BG_SPR(porter, 0x3C, 0x7E, 0x24, 0x3C, 0x18, 0x7E, 0x18, 0x24);

#endif
