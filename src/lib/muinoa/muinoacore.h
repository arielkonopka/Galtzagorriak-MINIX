/* SPDX-License-Identifier: GPL-3.0-or-later
 * muinoacore - Muinoa ("the hill"): two self-propelled howitzers shell
 * each other over a hill (Galtzagorriak MINIX).  Pure integer code: no
 * float, no malloc, no globals; the caller owns the state and draws it.
 *
 * The world is MU_W columns; ground[x] is the height of the ground in
 * pixels above the bottom of the field, and a shell flies in the same
 * units (y up).  A turn is: aim and fire (mu_fire, mu_step until it
 * lands, mu_land), or drive a little (mu_drive), then mu_next.
 */
#ifndef MUINOA_CORE_H
#define MUINOA_CORE_H

#include <stdint.h>

#define MU_W		128
#define MU_TOP		40	/* the highest ground */
#define MU_HALF		4	/* half a howitzer's width: 9 pixels */
#define MU_GUN_H	4	/* its hull above the ground */
#define MU_BLAST	7	/* radius of a burst */
#define MU_HP		100
#define MU_FUEL		16	/* pixels a gun may drive in a battle */
#define MU_AMIN		15	/* elevation, degrees */
#define MU_AMAX		85
#define MU_CMIN		20	/* powder charge, per cent */
#define MU_CMAX		100
#define MU_WIND		3

typedef uint16_t (*mu_rng)(void *ctx, uint16_t n);

typedef struct {
	int16_t x;
	int8_t hp;
	uint8_t angle, charge, fuel;
} MuGun;

typedef struct {
	uint8_t ground[MU_W];
	MuGun gun[2];		/* 0 on the left, 1 on the right */
	int8_t wind;		/* -MU_WIND..MU_WIND, + blows to the right */
	uint8_t turn;		/* whose shot */
	int8_t winner;		/* -1 while both stand, 2 when both fell */
	mu_rng rng;
	void *ctx;
} Muinoa;

typedef struct {
	int32_t x, y, vx, vy;	/* Q8 pixels and pixels a step */
	uint16_t steps;
} MuShell;

/* What a step of the shell found. */
#define MU_FLY		0
#define MU_HIT		1	/* the ground or a howitzer: mu_land */
#define MU_GONE		2	/* left the field: a miss */

/* A new battle: a new hill, both guns whole and fuelled. */
void mu_init(Muinoa *m, mu_rng rng, void *ctx);
/* The ground a howitzer rests on: the highest under its hull. */
int mu_base(const Muinoa *m, int g);
/* The shell as it leaves the barrel of the gun whose turn it is. */
void mu_fire(const Muinoa *m, MuShell *s);
int mu_step(const Muinoa *m, MuShell *s);
/* Burst where the shell is: damage, crater and, if a gun fell, the winner
 * (the guns drop with the ground).  dmg[0..1] get the hit points lost. */
void mu_land(Muinoa *m, const MuShell *s, int dmg[2]);
/* The other side's turn, with a new wind. */
void mu_next(Muinoa *m);
/* Drive the gun whose turn it is one pixel (dir -1 or 1).  1 when it
 * moved: no fuel, the field's edge, a climb steeper than 2 pixels or the
 * other gun stop it. */
int mu_drive(Muinoa *m, int dir);
/* The computer's aim: sets the angle and charge of the gun whose turn it
 * is to the best shot it finds, spoiled by up to `spread` per cent of
 * charge either way (0: its best). */
void mu_aim(Muinoa *m, int spread);
/* sin and cos of 0..90 degrees, 0..255. */
int mu_sin(int deg);
int mu_cos(int deg);

#endif /* MUINOA_CORE_H */
