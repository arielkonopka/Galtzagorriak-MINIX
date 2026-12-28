/* SPDX-License-Identifier: GPL-3.0-or-later
 * touch world - fingers on every street of the city: the buttons they become
 * have to take Loti there, by the shortest way, and never into a car.
 */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "touch.h"
#include "gui.h"
#include "view.h"

static int total, fails;
#define CHECK(c) do { total++; if (!(c)) { if (fails++ < 20) \
	printf("FAIL line %d: %s (place %d, Loti %d %d, finger %d %d)\n", __LINE__, #c, \
		place, fx, fy, tx, ty); } } while (0)

static CcPlace p;
static View v;
static int place, fx, fy, tx, ty;
static int hx, hy, car, cx, cy;
static long now = 1L << 40;		/* ms: long after every picture came */

static int hits(int vx, int vy, int x, int y)
{
	return 8 * x < vx + 16 && vx < 8 * x + 16 && 8 * y + 8 < vy + 16 && vy < 8 * y + 16;
}

static int dir_of(int k)
{
	return k == KEY_UP ? CC_N : k == KEY_RIGHT ? CC_E : k == KEY_DOWN ? CC_S :
	       k == KEY_LEFT ? CC_W : -1;
}

/* Touch tx, ty and press what comes of it, as the game does.  Returns the last
 * button; *how: what view_step said to it (3: into the car). */
static int go(int *how, int *steps)
{
	int k, d, last = 0, a, b, idle = 0;

	*how = -1; *steps = 0;
	hx = fx; hy = fy;
	touch_at(tx, ty, now);
	while (touch_due(now) >= 0 && idle < 60) {
		now += touch_due(now);
		if ((k = touch_key(now)) == 0) { idle++; continue; }
		last = k;
		if ((d = dir_of(k)) < 0) { *how = -1; continue; }
		a = hx + (d == CC_E) - (d == CC_W); b = hy + (d == CC_S) - (d == CC_N);
		if (car && hits(cx, cy, a, b)) { *how = 3; continue; }
		*how = view_step(&p, v, &hx, &hy, d);
		++*steps;
	}
	CHECK(idle < 60);
	return last;
}

/* The steps from fx, fy to everywhere. */
static int far[5][15];
static void spread(void)
{
	int more = 1, x, y, a, b, d;

	memset(far, -1, sizeof far);
	far[fy][fx] = 0;
	while (more)
		for (more = y = 0; y < 5; y++) for (x = 0; x < 15; x++)
			for (d = 0; d < 4 && far[y][x] >= 0; d++) {
				a = x; b = y;
				if (view_step(&p, v, &a, &b, d) != 1) continue;
				if (far[b][a] >= 0 && far[b][a] <= far[y][x] + 1) continue;
				far[b][a] = far[y][x] + 1; more = 1;
			}
}

static void answers(void)
{
	static const struct { const char *text; int x, y, k; } on[] = {
		{ "A?|< yes   > no", 8, 57, KEY_LEFT }, { "A?|< yes   > no", 50, 57, KEY_RIGHT },
		{ "A?|< yes   > no", 120, 63, KEY_RIGHT }, { "A?|< yes   > no", 8, 50, 0 },
		{ "A?|< yes   > no", 8, 20, 0 },
		{ "A?|< give it away|> keep it, of course", 100, 50, KEY_LEFT },
		{ "A?|< give it away|> keep it, of course", 8, 58, KEY_RIGHT },
		{ "Closed!|corridor. < leave your Joy for|magic   > no", 90, 51, KEY_LEFT },
		{ "Closed!|corridor. < leave your Joy for|magic   > no", 10, 58, KEY_LEFT },
		{ "Closed!|corridor. < leave your Joy for|magic   > no", 44, 58, KEY_RIGHT },
	};
	unsigned i;
	int k;

	for (i = 0; i < sizeof on / sizeof on[0]; i++) {
		ph_touch_answer(on[i].text);
		now += 1000;
		tx = on[i].x; ty = on[i].y;
		touch_at(tx, ty, now);
		k = touch_due(now) >= 0 ? touch_key(now + 100) : 0;
		CHECK(k == on[i].k);
	}
	ph_touch(TOUCH_OK);
	touch_at(1, 1, now = 0);		/* too early: it meant the one before */
	CHECK(touch_due(now) < 0);
	now = 1L << 41;
	touch_at(1, 1, now); CHECK(touch_key(now) == KEY_OK);
	ph_touch(TOUCH_TITLE);
	touch_at(100, 52, now += 1000); CHECK(touch_key(now += 100) == KEY_RIGHT);
	CHECK(touch_key(now) == 0); CHECK(touch_key(now += 100) == KEY_OK);
	touch_at(100, 52, now); touch_drop(); CHECK(touch_due(now) < 0);
}

int main(int argc, char **argv)
{
	CcWorld w;
	CcPlace q;
	struct touch_street at = { &p, v, &hx, &hy, &car, &cx, &cy, hits };
	int fd, below, k, how, steps, d, n, cell, left = 0, doors = 0, met = 0, cars = 0, stood = 0, live = 0;

	if (argc < 2 || (fd = open(argv[1], O_RDONLY)) < 0 || !cc_world(fd, &w)) return 2;
	answers();
	ph_touch_street(&at);
	srand(1);
	for (place = 0; place < w.places; place++) {
		if (!cc_place(fd, &w, (unsigned) place, &p)) return 2;
		below = p.out[CC_V] != CC_NONE && cc_place(fd, &w, p.out[CC_V], &q) ? q.kind : 0;
		view_make(&p, (unsigned) place, below, v);
		do { fx = rand() % 15; fy = rand() % 5; } while (!view_free(v, fx, fy));
		if (place & 1) view_enter(place / 2 % 5, &fx, &fy);
		if (!view_free(v, fx, fy)) continue;
		car = 0;
		cell = view_spot(&p, v, fx, fy, (unsigned) rand());
		if (cell) v[(cell - 1) / VIEW_W][(cell - 1) % VIEW_W] = V_WAITS;
		spread();
		/* the triangles */
		for (d = 0; d < 4; d++) {
			if (p.out[d] == CC_NONE) continue;
			tx = d == CC_W ? 3 : d == CC_E ? 124 : 64;
			ty = 7 + (d == CC_N ? 3 : d == CC_S ? 44 : 24);
			for (n = k = 0; k < 15; k++) n |= d == CC_N ? far[0][k] >= 0 :
				d == CC_S ? far[4][k] >= 0 : k < 5 && far[k][d == CC_W ? 0 : 14] >= 0;
			k = go(&how, &steps);
			if (!n) { CHECK(k == 0); continue; }
			CHECK(how == 2 && dir_of(k) == d);
			left++;
		}
		if (cell) {				/* the one who waits */
			tx = (cell - 1) % VIEW_W * 16 + 8; ty = 7 + (cell - 1) / VIEW_W * 16 + 8;
			k = go(&how, &steps);
			CHECK(how == 0 && view_touch(cell, hx, hy, dir_of(k)));
			met++;
		}
		if (v[0][5] >= V_APPLE && v[0][5] < V_BOARD) {	/* who lives here */
			tx = 88; ty = 15;
			k = go(&how, &steps);
			CHECK(how == 0 && view_touch(1 + 5, hx, hy, dir_of(k)));
			live++;
		}
		if (p.out[CC_V] != CC_NONE) {
			tx = VIEW_DOOR * 16 + 8; ty = 7 + 24;
			k = go(&how, &steps);
			if (k) { CHECK(k == KEY_OK && (view_door(&p, hx, hy) || (hx == fx && hy == fy))); doors++; }
		}
		/* anywhere */
		for (n = 0; n < 12; n++) {
			tx = rand() % 128; ty = rand() % 64;
			car = n & 1;
			do { cx = 8 * (rand() % 15); cy = 16 * (rand() % 3); } while (car && hits(cx, cy, fx, fy));
			k = go(&how, &steps);
			if (car) {
				if (how == 3) {
					CHECK(tx >= cx && tx < cx + 16 && ty - 7 >= cy && ty - 7 < cy + 16);
					cars++;
				}
				continue;
			}
			if (how != 1) continue;
			CHECK(steps == far[hy][hx]);
			stood++;
			CHECK(abs(8 * hx + 8 - tx) <= 8 * 15);
		}
	}
	printf("touch: %d checks, %d failed: %d ways out, %d met, %d at home, %d doors, %d walks, %d cars\n",
		total, fails, left, met, live, doors, stood, cars);
	return fails != 0;
}
