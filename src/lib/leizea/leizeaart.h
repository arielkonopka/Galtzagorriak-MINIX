/* SPDX-License-Identifier: GPL-3.0-or-later
 * leizeaart - the 8x8 pictures of Leizea (original art, drawn here).
 * Generated from the pictures in the comments ("X" ink, "." clear and
 * see-through, "o" clear but opaque); a mask is only kept for the ones that
 * stand on the floor.  `const`: they stay in the program image, no RAM.
 */
#ifndef LEIZEA_ART_H
#define LEIZEA_ART_H

#include "sprite.h"

/*
 * XXXXXXXX
 * X...X...
 * X...X...
 * X...X...
 * XXXXXXXX
 * ..X...X.
 * ..X...X.
 * ..X...X.
 */
static const uint8_t a_wall_b[8] = { 0xFF, 0x88, 0x88, 0x88, 0xFF, 0x22, 0x22, 0x22 };
static const Sprite sp_wall = { 8, 8, a_wall_b, 0 };

/*
 * ........
 * ........
 * ........
 * ...X....
 * ........
 * ........
 * ........
 * .....X..
 */
static const uint8_t a_floor_b[8] = { 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x04 };
static const Sprite sp_floor = { 8, 8, a_floor_b, 0 };

/*
 * XX......
 * XX......
 * XXXX....
 * XXXX....
 * XXXXXX..
 * XXXXXX..
 * XXXXXXXX
 * XXXXXXXX
 */
static const uint8_t a_stairs_b[8] = { 0xC0, 0xC0, 0xF0, 0xF0, 0xFC, 0xFC, 0xFF, 0xFF };
static const Sprite sp_stairs = { 8, 8, a_stairs_b, 0 };

/*
 * ...XX...
 * ..XooX..
 * ..XooX..
 * ...XX...
 * .XXXXXX.
 * X.XXXX.X
 * ..X..X..
 * .XX..XX.
 */
static const uint8_t a_hero_b[8] = { 0x18, 0x24, 0x24, 0x18, 0x7E, 0xBD, 0x24, 0x66 };
static const uint8_t a_hero_m[8] = { 0x18, 0x3C, 0x3C, 0x18, 0x7E, 0xBD, 0x24, 0x66 };
static const Sprite sp_hero = { 8, 8, a_hero_b, a_hero_m };

/*
 * ........
 * ........
 * .X.XX...
 * XXXXXXX.
 * XoXXXXXX
 * .XXXXXX.
 * ..X..X..
 * ........
 */
static const uint8_t a_rat_b[8] = { 0x00, 0x00, 0x58, 0xFE, 0xBF, 0x7E, 0x24, 0x00 };
static const uint8_t a_rat_m[8] = { 0x00, 0x00, 0x58, 0xFE, 0xFF, 0x7E, 0x24, 0x00 };
static const Sprite sp_rat = { 8, 8, a_rat_b, a_rat_m };

/*
 * X......X
 * XX.XX.XX
 * XXXXXXXX
 * XoXXXXoX
 * .XXXXXX.
 * ..X..X..
 * ........
 * ........
 */
static const uint8_t a_bat_b[8] = { 0x81, 0xDB, 0xFF, 0xBD, 0x7E, 0x24, 0x00, 0x00 };
static const uint8_t a_bat_m[8] = { 0x81, 0xDB, 0xFF, 0xFF, 0x7E, 0x24, 0x00, 0x00 };
static const Sprite sp_bat = { 8, 8, a_bat_b, a_bat_m };

/*
 * .X....X.
 * .XX..XX.
 * .XXXXXX.
 * XXoXXoXX
 * XXXXXXXX
 * .XXooXX.
 * ..XXXX..
 * ...XX...
 */
static const uint8_t a_wolf_b[8] = { 0x42, 0x66, 0x7E, 0xDB, 0xFF, 0x66, 0x3C, 0x18 };
static const uint8_t a_wolf_m[8] = { 0x42, 0x66, 0x7E, 0xFF, 0xFF, 0x7E, 0x3C, 0x18 };
static const Sprite sp_wolf = { 8, 8, a_wolf_b, a_wolf_m };

/*
 * ..XXXX..
 * .XXXXXX.
 * .XooXoX.
 * .XXXXXX.
 * .XXooXX.
 * .XXXXXX.
 * .XXXXXX.
 * .X.XX.X.
 */
static const uint8_t a_ghost_b[8] = { 0x3C, 0x7E, 0x4A, 0x7E, 0x66, 0x7E, 0x7E, 0x5A };
static const uint8_t a_ghost_m[8] = { 0x3C, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x5A };
static const Sprite sp_ghost = { 8, 8, a_ghost_b, a_ghost_m };

/*
 * X.X..X.X
 * XXXXXXXX
 * .XoXXoX.
 * .XXXXXX.
 * XXXXXXXX
 * X.XXXX.X
 * ..X..X..
 * .XX..XX.
 */
static const uint8_t a_dragon_b[8] = { 0xA5, 0xFF, 0x5A, 0x7E, 0xFF, 0xBD, 0x24, 0x66 };
static const uint8_t a_dragon_m[8] = { 0xA5, 0xFF, 0x7E, 0x7E, 0xFF, 0xBD, 0x24, 0x66 };
static const Sprite sp_dragon = { 8, 8, a_dragon_b, a_dragon_m };

/*
 * ........
 * ...XX...
 * ..XooX..
 * .XoXXoX.
 * .XoXXoX.
 * ..XooX..
 * ...XX...
 * ........
 */
static const uint8_t a_gold_b[8] = { 0x00, 0x18, 0x24, 0x5A, 0x5A, 0x24, 0x18, 0x00 };
static const uint8_t a_gold_m[8] = { 0x00, 0x18, 0x3C, 0x7E, 0x7E, 0x3C, 0x18, 0x00 };
static const Sprite sp_gold = { 8, 8, a_gold_b, a_gold_m };

/*
 * ...XX...
 * ....X...
 * ..XooX..
 * .XooooX.
 * .XXXXXX.
 * .XooooX.
 * .XooooX.
 * ..XXXX..
 */
static const uint8_t a_potion_b[8] = { 0x18, 0x08, 0x24, 0x42, 0x7E, 0x42, 0x42, 0x3C };
static const uint8_t a_potion_m[8] = { 0x18, 0x08, 0x3C, 0x7E, 0x7E, 0x7E, 0x7E, 0x3C };
static const Sprite sp_potion = { 8, 8, a_potion_b, a_potion_m };

/*
 * .......X
 * ......XX
 * .....XX.
 * .X..XX..
 * ..XXX...
 * ...XX...
 * ..X.XX..
 * .X...X..
 */
static const uint8_t a_blade_b[8] = { 0x01, 0x03, 0x06, 0x4C, 0x38, 0x18, 0x2C, 0x44 };
static const uint8_t a_blade_m[8] = { 0x01, 0x03, 0x06, 0x4C, 0x38, 0x18, 0x2C, 0x44 };
static const Sprite sp_blade = { 8, 8, a_blade_b, a_blade_m };

/*
 * ..XXXX..
 * .X....X.
 * .X....X.
 * ..XXXX..
 * ...XX...
 * ..XXXX..
 * ..XooX..
 * ...XX...
 */
static const uint8_t a_amulet_b[8] = { 0x3C, 0x42, 0x42, 0x3C, 0x18, 0x3C, 0x24, 0x18 };
static const uint8_t a_amulet_m[8] = { 0x3C, 0x42, 0x42, 0x3C, 0x18, 0x3C, 0x3C, 0x18 };
static const Sprite sp_amulet = { 8, 8, a_amulet_b, a_amulet_m };

#endif /* LEIZEA_ART_H */
