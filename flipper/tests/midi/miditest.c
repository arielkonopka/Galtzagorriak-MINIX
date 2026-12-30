/* The midi app's generators on the PC. */
#include <stdio.h>
#include "gen.h"

static int fails;
#define CHECK(c, what) do { if (c) printf("ok   %s\n", what); \
	else { printf("FAIL %s\n", what); fails++; } } while (0)

static int period(int r)
{
	struct gen g = { GEN_LOGISTIC, 0, 0, 0, 0, 0, 0 };
	unsigned long v[64];
	int i, p;

	g.r = (unsigned short) r;
	gen_reset(&g);
	for (i = 0; i < 2000; i++) (void) gen_next(&g);
	for (i = 0; i < 64; i++) {
		(void) gen_next(&g);
		v[i] = g.x >> 12;		/* settled: rounding apart */
	}
	for (p = 1; p < 32; p++) {
		for (i = p; i < 64 && v[i] == v[i - p]; i++) ;
		if (i == 64) return p;
	}
	return 0;
}

int main(void)
{
	struct gen g = { GEN_EUCLID, 90, 4, 0, 250, 0, 0 };
	int i, n, ok;

	CHECK(period(250) == 1, "logistic r=2.50: one note");
	CHECK(period(320) == 2, "r=3.20: two");
	CHECK(period(350) == 4, "r=3.50: four");
	CHECK(period(390) == 0, "r=3.90: no short period");

	g.kind = GEN_LOGISTIC;
	g.r = 400;
	gen_reset(&g);
	for (i = 0, ok = 1; i < 100000; i++) {
		n = gen_next(&g);
		if (n < 48 || n > gen_scale(14) || g.x == 0) ok = 0;
	}
	CHECK(ok, "r=4.00 stays in the scale and alive");

	g.kind = GEN_EUCLID;
	gen_reset(&g);
	for (i = 0, ok = 1; i < 16; i++) {
		n = gen_next(&g);
		if ((i % 4 == 0) != (n == GEN_KICK)) ok = 0;
		if ((i % 4 == 2) != (n == GEN_HAT)) ok = 0;
	}
	CHECK(ok, "Euclid 4: a kick on every beat, hats between");
	g.hits = 3;
	for (i = 0, n = 0; i < 16; i++) n += gen_next(&g) == GEN_KICK;
	CHECK(n == 3, "Euclid 3: three kicks");

	g.kind = GEN_RULE;
	gen_reset(&g);
	for (i = 0, n = 0; i < 16; i++) n += gen_next(&g) != GEN_REST;
	CHECK(n == 1 && g.cells == (1 << 7 | 1 << 9), "rule 90: two children");
	g.rule = 0;
	for (i = 0; i < 16; i++) (void) gen_next(&g);
	CHECK(g.cells == 1 << 8, "a dead row starts again");

	printf("%d failed\n", fails);
	return fails != 0;
}
