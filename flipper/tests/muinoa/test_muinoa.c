/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests of src/lib/muinoa: the generated hills, the shell's flight,
 * bursts and craters, driving, and the computer's aim over many seeds. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "muinoacore.h"

static int fails, total;
#define CHECK(c) do { total++; if (!(c)) { fails++; \
	printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static uint32_t st = 1;
static uint16_t rng(void *ctx, uint16_t n)
{
	(void) ctx;
	st ^= st << 13; st ^= st >> 17; st ^= st << 5;
	return (uint16_t) ((st >> 8) % n);
}

static void flat(Muinoa *m)
{
	mu_init(m, rng, 0);
	memset(m->ground, 10, sizeof m->ground);
	m->gun[0].x = 10; m->gun[1].x = 110;
	m->turn = 0; m->wind = 0; m->winner = -1;
}

/* Fire and follow; returns the column it ended in, or -1. */
static int shoot(Muinoa *m, int angle, int charge, int *apex)
{
	MuShell s;
	int r, top = 0;

	m->gun[m->turn].angle = (uint8_t) angle;
	m->gun[m->turn].charge = (uint8_t) charge;
	mu_fire(m, &s);
	while ((r = mu_step(m, &s)) == MU_FLY)
		if ((s.y >> 8) > top) top = s.y >> 8;
	if (apex) *apex = top;
	return r == MU_HIT ? s.x >> 8 : -1;
}

static void hills(void)
{
	int seed, i, bad = 0, peak;
	Muinoa m;

	for (seed = 1; seed <= 500; seed++) {
		st = (uint32_t) seed * 2654435761u | 1;
		mu_init(&m, rng, 0);
		peak = 0;
		for (i = 0; i < MU_W; i++) {
			if (m.ground[i] < 1 || m.ground[i] > MU_TOP) bad++;
			if (i > 35 && i < 93 && m.ground[i] > peak) peak = m.ground[i];
		}
		/* a hill between the guns, both on the field */
		if (peak < mu_base(&m, 0) + 8 || peak < mu_base(&m, 1) + 8) bad++;
		if (m.gun[0].x < MU_HALF || m.gun[1].x >= MU_W - MU_HALF) bad++;
		if (m.gun[0].hp != MU_HP || m.gun[0].fuel != MU_FUEL) bad++;
		if (m.wind < -MU_WIND || m.wind > MU_WIND || m.winner != -1) bad++;
	}
	CHECK(bad == 0);
}

static void flight(void)
{
	Muinoa m;
	int a, b, apex, apex2;

	flat(&m);
	CHECK(mu_sin(0) == 0 && mu_sin(90) == 255 && mu_cos(0) == 255);
	a = shoot(&m, 45, 60, &apex);
	b = shoot(&m, 45, 80, 0);
	CHECK(a > 40 && a < 80 && b > a);		/* more charge, further */
	shoot(&m, 70, 60, &apex2);
	CHECK(apex2 > apex);				/* higher, higher */
	CHECK(shoot(&m, 45, 100, 0) == -1 || shoot(&m, 45, 100, 0) > 125);
	m.wind = 3;
	CHECK(shoot(&m, 45, 60, 0) > a + 8);		/* the wind carries */
	m.wind = -3;
	CHECK(shoot(&m, 45, 60, 0) < a - 8);
	/* the right gun mirrors the left one */
	m.wind = 0;
	m.turn = 1;
	b = shoot(&m, 45, 60, 0);
	CHECK(abs((110 - b) - (a - 10)) <= 2);
}

static void bursts(void)
{
	Muinoa m;
	MuShell s;
	int dmg[2], h;

	flat(&m);
	s.x = 60 * 256; s.y = 10 * 256;
	mu_land(&m, &s, dmg);
	CHECK(dmg[0] == 0 && dmg[1] == 0);
	CHECK(m.ground[60] == 10 - MU_BLAST && m.ground[60 + MU_BLAST + 1] == 10);
	CHECK(m.ground[60 - 4] < 10 && m.ground[60 - 4] > m.ground[60]);
	/* a direct hit hurts a lot, a near one less */
	s.x = 110 * 256; s.y = (10 + 2) * 256;
	mu_land(&m, &s, dmg);
	CHECK(dmg[0] == 0 && dmg[1] == 60 && m.gun[1].hp == 40);
	h = mu_base(&m, 1);
	CHECK(h < 10);					/* dropped into it */
	s.x = (10 + MU_HALF + 4) * 256; s.y = 10 * 256;
	mu_land(&m, &s, dmg);
	CHECK(dmg[0] > 0 && dmg[0] < 40);
	s.x = 110 * 256; s.y = (h + 2) * 256;
	mu_land(&m, &s, dmg);
	CHECK(m.gun[1].hp == 0 && m.winner == 0);
	/* a burst at the edge stays inside the field */
	s.x = 0; s.y = 0;
	mu_land(&m, &s, dmg);
	CHECK(m.ground[0] >= 1);
}

static void driving(void)
{
	Muinoa m;
	int i;

	flat(&m);
	CHECK(mu_drive(&m, 1) == 1 && m.gun[0].x == 11 && m.gun[0].fuel == MU_FUEL - 1);
	for (i = 0; i < 40; i++) mu_drive(&m, 1);
	CHECK(m.gun[0].fuel == 0 && m.gun[0].x == 10 + MU_FUEL);
	flat(&m);
	m.ground[15] = 20;				/* a wall */
	CHECK(mu_drive(&m, 1) == 0 && m.gun[0].x == 10);
	for (i = 0; i < 40; i++) mu_drive(&m, -1);
	CHECK(m.gun[0].x == MU_HALF);			/* the field's edge */
	flat(&m);
	m.gun[1].x = 20;
	CHECK(mu_drive(&m, 1) == 0);			/* the other gun */
	mu_next(&m);
	CHECK(m.turn == 1 && abs(m.wind) <= MU_WIND);
}

static void computer(void)
{
	Muinoa m;
	MuShell s;
	int seed, dmg[2], hits = 0, self = 0, r, t;

	for (seed = 1; seed <= 100; seed++) {
		st = (uint32_t) seed * 2654435761u | 1;
		mu_init(&m, rng, 0);
		t = m.turn;
		mu_aim(&m, 0);
		mu_fire(&m, &s);
		while ((r = mu_step(&m, &s)) == MU_FLY) ;
		if (r != MU_HIT) continue;
		mu_land(&m, &s, dmg);
		hits += dmg[t ^ 1] > 0;
		self += dmg[t] > 0;
	}
	printf("computer's best shot hits %d of 100 hills, itself %d\n", hits, self);
	CHECK(hits >= 90 && self == 0);
}

int main(void)
{
	hills();
	flight();
	bursts();
	driving();
	computer();
	printf("%d checks, %d failed\n", total, fails);
	return fails != 0;
}
