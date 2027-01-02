/* SPDX-License-Identifier: GPL-3.0-or-later
 * touch world [fight [pinball [street]]] - fingers on every street of the city: the buttons they
 * become have to take Loti there, by the shortest way, and never into a car; and
 * fingers on lists, and the stick.  The others: saved games in the middle of those are written there.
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
static Street v;
static int place, fx, fy, tx, ty;
static int hx, hy, car, cx, cy, strong, steered, things;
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

static void poke(int x, int y) { touch_at(FINGER_DOWN, x, y, now); touch_at(FINGER_UP, x, y, now); }

/* Touch tx, ty and press what comes of it, as the game does.  Returns the last
 * button (two steps for one when he is strong, as in lotiui.c); *how: what view_step said to it (3: into the car). */
static int go(int *how, int *steps)
{
	int k, d, last = 0, a, b, idle = 0;

	*how = -1; *steps = 0;
	hx = fx; hy = fy;
	poke(tx, ty);
	while (touch_due(now) >= 0 && idle < 60) {
		now += touch_due(now);
		if ((k = touch_key(now)) == 0) { idle++; continue; }
		last = k;
		if ((d = dir_of(k)) < 0) { *how = -1; continue; }
		a = hx + (d == CC_E) - (d == CC_W); b = hy + (d == CC_S) - (d == CC_N);
		if (car && hits(cx, cy, a, b)) { *how = 3; continue; }
		*how = view_step(&p, v, &hx, &hy, d);
		if (*how == 1 && strong && !ph_touch_walks()) (void) view_step(&p, v, &hx, &hy, d);
		if (++*steps > 200) break;
	}
	CHECK(idle < 60 && *steps <= 200);
	return last;
}

/* Is the middle of that row on the screen? */
static int seen(int row, int col)
{
	int y = 16 * row + 8 - view_top(fy), x = 16 * col + 8 - view_side(fx);

	return y >= 0 && y < 16 * VIEW_H && x >= 0 && x < 128;
}

/* The steps from fx, fy to everywhere. */
static int far[2 * VIEW_MOST - 1][2 * VIEW_MOST - 1];
static void spread(void)
{
	int more = 1, x, y, a, b, d;

	memset(far, -1, sizeof far);
	far[fy][fx] = 0;
	while (more)
		for (more = y = 0; y < 2 * view_h - 1; y++) for (x = 0; x < 2 * view_w - 1; x++)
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
		{ "Closed!|corridor. < leave your Joy for|magic   > no", 20, 51, 0 },
		{ "Closed!|corridor. < leave your Joy for|magic   > no", 10, 58, KEY_LEFT },
		{ "Closed!|corridor. < leave your Joy for|magic   > no", 44, 58, KEY_RIGHT },
		{ "< volts|^ the moon|> volts squared", 60, 43, KEY_LEFT },
		{ "< volts|^ the moon|> volts squared", 60, 50, KEY_UP },
		{ "< volts|^ the moon|> volts squared", 8, 57, KEY_RIGHT },
	};
	unsigned i;
	int k;

	ph_touch_answer("A?|< yes   > no");	/* tapping on, whatever comes up */
	now = 0; poke(8, 57);
	for (i = 0; i < 9; i++) { now += 400; poke(8, 57); CHECK(touch_due(now) < 0); }
	now += 500; poke(8, 57); CHECK(touch_due(now) >= 0);	/* a pause: he means it */
	touch_drop();
	now = 1L << 40;
	for (i = 0; i < sizeof on / sizeof on[0]; i++) {
		ph_touch_answer(on[i].text);
		now += 1000;
		tx = on[i].x; ty = on[i].y;
		poke(tx, ty);
		k = touch_due(now) >= 0 ? touch_key(now + 100) : 0;
		CHECK(k == on[i].k);
	}
	ph_touch(TOUCH_OK);
	now = 0; poke(1, 1);			/* too early: it meant the one before */
	CHECK(touch_due(now) < 0);
	now = 1L << 41;
	touch_at(FINGER_DOWN, 1, 1, now); CHECK(touch_due(now) < 0);	/* it may become a stick */
	touch_at(FINGER_UP, 1, 1, now); CHECK(touch_key(now) == KEY_OK);
	touch_at(FINGER_DOWN, 1, 1, now += 1000); touch_at(FINGER_GONE, 1, 1, now); CHECK(touch_due(now) < 0);
	touch_at(FINGER_DOWN, 1, 1, now += 1000); touch_drop(); touch_at(FINGER_UP, 1, 1, now); CHECK(touch_due(now) < 0);
	ph_touch(TOUCH_TITLE);
	now += 1000; poke(100, 52); CHECK(touch_key(now += 100) == KEY_RIGHT);
	CHECK(touch_key(now) == 0); CHECK(touch_key(now += 100) == KEY_OK);
	poke(100, 52); touch_drop(); CHECK(touch_due(now) < 0);
}

/*---- lists ---------------------------------------------------------------*/
static int sel, top, all, shown, chosen, pressed, other;
static const char *below;
static const short *kinds;		/* less than 0: a head, or 0: there are none */

static void say_list(int at_once)
{
	struct touch_list l = { 21, 7, shown, 100, &sel, top, all, at_once, below };

	ph_touch_list(&l);
	if (kinds) ph_touch_heads(kinds);
}

/* A list as the game has it: up and down go round, and it scrolls. */
static void list_runs(int at_once, int most)
{
	int k;

	while (most-- > 0 && touch_due(now) >= 0) {
		now += touch_due(now);
		k = touch_key(now);
		if (k == KEY_UP) do sel = (sel + all - 1) % all; while (kinds && kinds[sel] < 0);
		else if (k == KEY_DOWN) do sel = (sel + 1) % all; while (kinds && kinds[sel] < 0);
		else if (k == KEY_OK) { chosen = sel; pressed++; }
		else if (k) other = k;
		if (sel < top) top = sel;
		if (kinds && sel == top && top && kinds[top - 1] < 0) top--;	/* lotibag.c */
		if (sel >= top + shown) top = sel - shown + 1;
		say_list(at_once);
	}
}

static void finger(int what, int y, int at_once, int most)
{
	touch_at(what, 20, y, now);
	list_runs(at_once, most);
}

static void a_list(int n, int seen, int s, int t)
{
	ph_touch(TOUCH_NOTHING);
	all = n; shown = seen; sel = s; top = t;
	chosen = -1; pressed = other = 0;
	below = "OK look   < leave one   Back";
	now += 1L << 20;
}

#define ROW(r)	(21 + 7 * (r) + 3)
/* The inventory and the knowledge: heads between the rows. */
static void heads(void)
{
	static const short groups[][16] = {
		{ -1, 1, -2, 2, 3, 4, 5, 6, 7, 8 }, { -3, 1, 2, 3, -4, 1, 2, -5, 1, 2 },
		{ -1, 1, -2, 2, -3, 3, -4, 4, -5, 5, 6, 7, 8, 9, 9, 9 }, { -2, 1 } };
	static const int many[] = { 10, 10, 16, 2 };
	int g, t, r, s, d;

	for (g = 0; g < 4; g++) for (t = 0; t == 0 || t <= many[g] - 5; t++) for (s = t; s < many[g] && s < t + 5; s++) {
		kinds = groups[g];
		if (kinds[s] < 0 || (s == t && t && kinds[t - 1] < 0)) continue;	/* the game shows its head too */
		for (r = 0; r < 5 && t + r < many[g]; r++) {
			a_list(many[g], 5, s, t); say_list(0);
			finger(FINGER_DOWN, ROW(r), 0, 99); CHECK(touch_due(now) < 0);
			finger(FINGER_UP, ROW(r), 0, 99); CHECK(touch_due(now) < 0);
			if (kinds[t + r] < 0) CHECK(!pressed && sel == s);	/* a head: nothing */
			else {
				CHECK(sel == t + r && pressed == (s == t + r));
				/* the same place again chooses it, also when its head has come above it */
				finger(FINGER_DOWN, ROW(r), 0, 99); finger(FINGER_UP, ROW(r), 0, 99);
				CHECK(chosen == t + r && pressed == 1 + (s == t + r));
			}
		}
		for (d = -80; d <= 80; d += 4) {	/* a drag ends, near the place it asked for */
			a_list(many[g], 5, s, t); say_list(0);
			finger(FINGER_DOWN, ROW(2), 0, 99); finger(FINGER_MOVED, ROW(2) + d / 2, 0, 99);
			finger(FINGER_MOVED, ROW(2) + d, 0, 99);
			CHECK(touch_due(now) < 0 && !pressed && kinds[sel] >= 0);
			if (many[g] > 5 && d <= -7) { r = t - d / 7 > many[g] - 5 ? many[g] - 5 : t - d / 7; CHECK(top >= r - 1 && top <= r + 1); }
			finger(FINGER_UP, ROW(2) + d, 0, 99); CHECK(!pressed || abs(d) < 14);
		}
	}
	kinds = 0;
	/* another page of the same menu, with as many rows: what the finger asked of the one
	 * before is over */
	a_list(5, 5, 2, 0); say_list(0);
	touch_at(FINGER_DOWN, 20, ROW(2), now); touch_at(FINGER_UP, 20, ROW(2), now); CHECK(touch_due(now) >= 0);
	{
		struct touch_list l = { 8, 7, 7, 100, &sel, 0, 5, 0, below };

		ph_touch_list(&l); CHECK(touch_due(now) < 0);
	}
}

static void lists(void)
{
	int n, s, r, q, t, quick, was, i, y;

	for (n = 1; n <= 5; n++) for (s = 0; s < n; s++) for (r = 0; r < n; r++)
		for (q = 0; q < n; q++) for (quick = 0; quick < 2; quick++) {
			a_list(n, 5, s, 0); say_list(1);	/* one touch chooses */
			finger(FINGER_DOWN, ROW(r), 1, quick ? 0 : 99);
			CHECK(!pressed && (quick || sel == r));
			finger(FINGER_MOVED, ROW(q), 1, quick ? 1 : 99);
			finger(FINGER_UP, ROW(q), 1, 99);
			CHECK(pressed == 1 && chosen == q && sel == q);
			a_list(n, 5, s, 0); say_list(1);	/* it slides off */
			finger(FINGER_DOWN, ROW(r), 1, 99);
			finger(FINGER_MOVED, 5, 1, 99);
			finger(FINGER_UP, 5, 1, 99);
			CHECK(!pressed);
			finger(FINGER_DOWN, ROW(r), 1, 99);	/* the system took it */
			finger(FINGER_GONE, ROW(r), 1, 99);
			CHECK(!pressed);
		}
	for (n = 1; n <= 12; n++) for (t = 0; t == 0 || t <= n - 5; t++) for (s = t; s < n && s < t + 5; s++) {
		for (r = 0; r < 5 && t + r < n; r++) {	/* the second touch chooses */
			a_list(n, 5, s, t); say_list(0);
			finger(FINGER_DOWN, ROW(r), 0, 99); finger(FINGER_UP, ROW(r), 0, 99);
			CHECK(sel == t + r && top == t && pressed == (s == t + r));
			pressed = 0;
			finger(FINGER_DOWN, ROW(r), 0, 99); finger(FINGER_UP, ROW(r), 0, 99);
			CHECK(pressed == 1 && chosen == t + r);
		}
		for (r = -40; r <= 40; r += 5) {	/* dragged along, in small or big moves */
			for (quick = 1; quick < 99; quick += 97) {
				a_list(n, 5, s, t); say_list(0);
				y = ROW(2) > 21 + 7 * n ? ROW(0) : ROW(2);
				finger(FINGER_DOWN, y, 0, quick);
				for (i = 0; i != r; i += r < 0 ? -1 : 1) finger(FINGER_MOVED, y + i, 0, quick);
				finger(FINGER_MOVED, y + r, 0, quick);
				finger(FINGER_UP, y + r, 0, 99);
				was = t - r / 7;
				if (was > n - 5) was = n - 5;
				if (was < 0) was = 0;
				CHECK(top == was);
				CHECK(!pressed || (abs(r) < 7 && s == t + (y - 21) / 7));
			}
		}
	}
	for (i = 0; i < 31; i++) {			/* the line below the list */
		a_list(8, 5, 2, 0); say_list(0);
		poke(1 + 4 * i + 2, 60); list_runs(0, 99);
		CHECK(i < 10 ? pressed == 1 && !other :
		      other == (i < 24 ? KEY_LEFT : i < 29 ? KEY_BACK : 0) && !pressed);
	}
	a_list(8, 5, 2, 0); say_list(0);
	touch_at(FINGER_DOWN, 110, ROW(1), now); CHECK(touch_due(now) < 0);
	finger(FINGER_UP, ROW(1), 0, 99); CHECK(!pressed);	/* came down elsewhere */
	finger(FINGER_DOWN, ROW(2), 0, 99); touch_drop();	/* a button meanwhile */
	finger(FINGER_UP, ROW(2), 0, 99); CHECK(!pressed);
	a_list(4, 5, 0, 0); say_list(1);		/* off to the side */
	finger(FINGER_DOWN, ROW(2), 1, 99); touch_at(FINGER_MOVED, 110, ROW(2), now);
	touch_at(FINGER_UP, 110, ROW(2), now); list_runs(1, 99); CHECK(!pressed);
	a_list(4, 5, 0, 0); say_list(0);		/* what was there is gone */
	all = 3; say_list(0); now = 1; finger(FINGER_DOWN, ROW(0), 0, 99);
	finger(FINGER_UP, ROW(0), 0, 99); CHECK(!pressed);
	now = 1L << 50;
	a_list(12, 5, 0, 0); say_list(0);		/* it gets shorter while it scrolls */
	finger(FINGER_DOWN, ROW(4), 0, 99); finger(FINGER_MOVED, ROW(0), 0, 2);
	all = 6; if (sel >= all) sel = all - 1;
	say_list(0); list_runs(0, 200);
	CHECK(touch_due(now) < 0);
}

/* A saved game in the middle of a fight, for play.py. */
static void saved(const CcWorld *w, const char *name, int scene)
{
	CcState s;
	int fd = open(name, O_RDWR | O_CREAT | O_TRUNC, 0644);

	cc_new(&s, w, 9);
	s.scene = (uint8_t) scene;
	s.coins = 5;
	s.being = 1;
	s.foe_hp = 5;
	cc_ready(&s);
	if (fd < 0 || !cc_save(fd, &s)) fails++;
}

/* The card game: from any of the sixteen piles to any other, and OK there; high: a
 * long column takes so many more Ups before it lets him go. */
static void cards(void)
{
	int sel, from, to, high, up, k, n, row;

	for (from = 0; from < 16; from++) for (to = 0; to < 16; to++) for (high = 0; high < 3; high++) for (row = 0; row < 2; row++) {
		sel = from; up = high;
		ph_touch_cards(&sel);
		touch_at(FINGER_DOWN, 16 * (to & 7) + (row ? 15 : 0), to & 8 ? row * 9 : 10 + row * 53, now += 1000);
		touch_at(FINGER_UP, 0, 0, now);
		for (n = 0; n < 12; n++) {
			CHECK(touch_due(now) >= 0);
			k = touch_key(now += 100);
			if (k == KEY_OK) break;
			if (k == KEY_UP) { CHECK(sel < 8); if (up) up--; else sel += 8; }
			else if (k == KEY_DOWN) { CHECK(sel >= 8); sel -= 8; }
			else if (k == KEY_LEFT) sel = (sel & 8) | ((sel + 7) & 7);
			else if (k == KEY_RIGHT) sel = (sel & 8) | ((sel + 1) & 7);
			else CHECK(0);
		}
		CHECK(k == KEY_OK && sel == to && n <= 5 + high && touch_due(now) < 0);
	}
	ph_touch(TOUCH_NOTHING);
}

/*---- the stick -----------------------------------------------------------*/
static void lean(int dx, int dy, int here) { touch_stick(dx, dy, here, now); }

/* What the stick presses in so many ms, one digit for each: 1 up, 2 right, 3 down, 4 left. */
static const char *presses(int ms)
{
	static char did[40];
	long end = now + ms;
	int n = 0, k;

	while (touch_due(now) >= 0 && now + touch_due(now) < end && n < 39) {
		now += touch_due(now);
		if ((k = touch_key(now)) != 0) did[n++] = (char) (dir_of(k) < 0 ? 'o' : '1' + (dir_of(k) == CC_N ? 0 : dir_of(k) == CC_E ? 1 : dir_of(k) == CC_S ? 2 : 3));
	}
	did[n] = 0;
	if (now < end) now = end;
	return did;
}
#define PRESSES(ms, what)	CHECK(!strcmp(presses(ms), what))

/* A thumb that goes this way, a point every 20 ms, stays, and lifts. */
static void thumb(const char *what, int n, const int (*way)[2], int ms)
{
	char did[80] = "";
	int i;

	for (i = 0; i < n; i++) { lean(way[i][0], way[i][1], 0); strcat(did, presses(20)); }
	strcat(did, presses(ms));
	lean(0, 0, 0); CHECK(touch_due(now) < 0 && !touch_hold());
	CHECK(!strcmp(did, what));
	if (strcmp(did, what)) printf("\"%s\" and not \"%s\"\n", did, what);
}

/* In a game of its own the stick is an arrow that is held. */
static void holding(void)
{
	static const struct { int dx, dy, k; } to[] = {
		{ 31, 0, KEY_RIGHT }, { -31, 0, KEY_LEFT }, { 0, 31, KEY_DOWN }, { 0, -31, KEY_UP },
		{ 12, 0, KEY_RIGHT }, { 11, 0, 0 }, { 0, 0, 0 }, { 5, -9, 0 }, { 28, -10, KEY_RIGHT }, { -10, 28, KEY_DOWN },
		{ 25, -18, KEY_RIGHT }, { -18, -25, KEY_UP }, { 9, -9, 0 }, { -11, 14, 0 } };
	unsigned i;

	for (i = 0; i < sizeof to / sizeof to[0]; i++) {
		ph_touch(TOUCH_NOTHING); now = (1L << 52) + 10000L * i;
		lean(to[i].dx, to[i].dy, 0);
		CHECK(touch_hold() == to[i].k && touch_due(now) < 0);
		if (!to[i].k) { lean(0, 0, 0); continue; }
		lean(to[i].dx / 2, to[i].dy / 2, 0);		/* half way back it still leans, if it was far out */
		CHECK(touch_hold() == (abs(to[i].dx) + abs(to[i].dy) > 20 ? to[i].k : 0));
		lean(0, 0, 0); CHECK(!touch_hold() && !touch_leans());
	}
	/* round and round: one arrow at a time, and near a slant it does not jump about */
	ph_touch(TOUCH_NOTHING);
	lean(22, -22, 0); CHECK(touch_hold() == KEY_RIGHT);
	lean(21, -23, 0); CHECK(touch_hold() == KEY_RIGHT);
	lean(19, -25, 0); CHECK(touch_hold() == KEY_UP);
	lean(23, -21, 0); CHECK(touch_hold() == KEY_UP);
	/* a real button, another picture: it lets go, and nothing before it was in the middle */
	touch_real(1); CHECK(!touch_hold()); touch_real(0); CHECK(!touch_hold());
	lean(-31, 0, 0); CHECK(!touch_hold()); lean(2, 3, 0); lean(-20, 3, 0); CHECK(touch_hold() == KEY_LEFT);
	/* a touch means nothing here, so another finger does not take the arrow away */
	now += 1000; poke(9, 9); CHECK(touch_hold() == KEY_LEFT);
	ph_touch(TOUCH_OK); CHECK(!touch_hold()); PRESSES(2000, ""); ph_touch(TOUCH_BEFORE); CHECK(!touch_hold());
	lean(0, 0, 0); lean(-20, 3, 0); CHECK(touch_hold() == KEY_LEFT); lean(0, 0, 0); (void) touch_hold();
	/* two arrows at once are not for a stick */
	ph_touch(TOUCH_BOTH); CHECK(touch_both()); lean(31, 0, 0); CHECK(!touch_hold()); PRESSES(2000, ""); lean(0, 0, 0);
	ph_touch(TOUCH_OK); CHECK(!touch_both());
	/* it leant before this program began */
	ph_touch(TOUCH_NOTHING);
	touch_wait(); lean(31, 0, 0); CHECK(!touch_hold()); lean(0, 0, 0); lean(31, 0, 0); CHECK(touch_hold() == KEY_RIGHT);
	lean(0, 0, 0); (void) touch_hold();
}

/* In menus, questions and messages it presses an arrow, and only one that is clearly meant. */
static void choosing(void)
{
	static const int down[][2] = { { 0, 8 }, { 0, 16 }, { 0, 31 } }, arc[][2] = { { -9, 9 }, { -11, 14 }, { -10, 20 }, { -5, 31 } },
		left[][2] = { { -10, 0 }, { -22, 4 }, { -31, 5 } }, bent[][2] = { { -6, -7 }, { -9, -11 }, { -15, -14 }, { -22, -16 }, { -29, -13 } },
		slant[][2] = { { 12, 12 }, { 22, -22 } }, near[][2] = { { -14, 0 }, { -18, 2 } }, round[][2] = { { 0, 31 }, { -20, 24 }, { -31, 0 } };
	static int pile;
	int i;

	now = 1L << 53;
	for (i = 0; i < 2; i++) {			/* a list, with one touch or two */
		a_list(8, 5, 2, 0); say_list(i);
		thumb("3", 3, down, 200); thumb("333333", 3, down, 1000);
		thumb("3", 4, arc, 200);		/* not Left first: that would leave a thing behind */
		thumb("4", 3, left, 2000);		/* once, however long */
		thumb("", 2, near, 1000);
		thumb("3", 3, round, 300);		/* down, and then Left does not come after it */
	}
	ph_touch_answer("A?|< yes|^ deal|> no"); now += 5000;
	thumb("4", 3, left, 2000); thumb("4", 5, bent, 2000); thumb("", 2, slant, 1000); thumb("", 2, near, 1000);
	/* too soon after it came: that was for the street */
	ph_touch_answer("A?|< yes   > no"); touch_stick(31, 0, 0, 0); PRESSES(3000, ""); lean(0, 0, 0);
	lean(31, 0, 0); PRESSES(3000, "2"); lean(0, 0, 0);
	ph_touch(TOUCH_OK); now += 1000; thumb("4", 3, left, 2000); thumb("333333", 3, down, 1000);	/* the map; the lift */
	/* the finger that leans it is no tap, but one that hardly moves is */
	touch_at(FINGER_DOWN, 9, 9, now); lean(12, 0, 1); touch_at(FINGER_UP, 9, 9, now); lean(0, 0, 0); CHECK(touch_due(now) < 0);
	touch_at(FINGER_DOWN, 9, 9, now); lean(6, 0, 1); touch_at(FINGER_UP, 9, 9, now); lean(0, 0, 0); PRESSES(1000, "o");
	/* another finger taps while it leans: that counts, and the stick rests */
	lean(5, 31, 0); poke(9, 9); PRESSES(2000, "o"); lean(0, 0, 0);
	a_list(8, 5, 4, 0); say_list(1); lean(0, 31, 0);
	touch_at(FINGER_DOWN, 20, ROW(0), now); list_runs(1, 99); touch_at(FINGER_UP, 20, ROW(0), now); list_runs(1, 99);
	CHECK(chosen == 0 && pressed == 1); PRESSES(2000, ""); lean(0, 0, 0);
	/* a finger that was on a row before another one leant: its row counts, once, and the stick rests */
	for (i = 0; i < 2; i++) {
		a_list(8, 5, 4, 0); say_list(1); now += 5000;
		touch_at(FINGER_DOWN, 20, ROW(1), now); lean(0, 31, 0);
		if (i) { touch_at(FINGER_MOVED, 20, ROW(2), now); touch_at(FINGER_MOVED, 20, ROW(1), now); }
		touch_at(FINGER_UP, 20, ROW(1), now); list_runs(1, 99); CHECK(chosen == 1);
		PRESSES(2000, ""); lean(0, 0, 0);
	}
	pile = 1; ph_touch_cards(&pile); now += 5000;
	touch_at(FINGER_DOWN, 20, 30, now); lean(-31, 0, 0); touch_at(FINGER_UP, 20, 30, now);
	PRESSES(1000, "o"); lean(0, 0, 0); touch_drop();
	/* pushes while the game is busy wait, as those of a button do */
	a_list(8, 5, 2, 0); say_list(0); now += 5000;
	for (i = 0; i < 3; i++) { lean(0, 16, 0); lean(0, 31, 0); CHECK(!touch_pushed()); lean(0, 0, 0); CHECK(touch_pushed() == KEY_DOWN && !touch_pushed()); }
	PRESSES(2000, "");
	lean(0, 31, 0); PRESSES(100, "3"); lean(0, 0, 0); CHECK(!touch_pushed());	/* it was asked for in time */
	ph_touch_cards(&pile); now += 5000;
	for (i = 0; i < 2; i++) { lean(31, 0, 0); lean(0, 0, 0); CHECK(touch_pushed() == KEY_RIGHT); }
	lean(12, 12, 0); lean(0, 0, 0); CHECK(!touch_pushed());
	ph_touch_answer("A?|< yes   > no"); touch_stick(31, 0, 0, 0); touch_stick(0, 0, 0, 0); CHECK(!touch_pushed()); PRESSES(2000, "");	/* too soon after it came */
	/* the finger on the rows moves them, beside them it is a stick */
	a_list(8, 5, 2, 0); say_list(0);
	touch_at(FINGER_DOWN, 20, ROW(3), now); list_runs(0, 99); lean(0, 31, 1); CHECK(sel == 3); PRESSES(1000, "");
	touch_at(FINGER_UP, 20, ROW(3), now); lean(0, 0, 0);
	touch_at(FINGER_DOWN, 120, ROW(3), now); lean(0, 31, 1); PRESSES(100, "3");
	touch_at(FINGER_UP, 120, ROW(3), now); lean(0, 0, 0); CHECK(!touch_hold() && touch_due(now) < 0);
}

static int open_to(int d)
{
	int a = hx, b = hy;

	return view_step(&p, v, &a, &b, d) == 1 && !(car && hits(cx, cy, a, b));
}

/* In a street: one step at once, the next after a while, then as fast as a held arrow. */
static void steering(void)
{
	static const int dx[8] = { 0, 22, 31, 22, 0, -22, -31, -22 }, dy[8] = { -31, -22, 0, 22, 31, 22, 0, -22 };
	int way, n, k, d, h, u, last;

	for (way = 0; way < 8; way++) {
		hx = fx; hy = fy; now += 5000;
		car = way & 1 && rand() & 1;
		do { cx = 8 * (rand() % (2 * view_w - 1)); cy = 16 * (rand() % view_h); } while (car && hits(cx, cy, fx, fy));
		h = dx[way] < 0 ? CC_W : CC_E; u = dy[way] < 0 ? CC_N : CC_S;
		lean(dx[way], dy[way], 0);
		CHECK(touch_due(now) == 0 && !touch_hold());
		for (n = 0, last = -1; n < 70; n++) {
			CHECK(touch_due(now) == (n == 0 ? 0 : n == 1 ? 250 : 105));
			CHECK(!n || !touch_key(now));
			now += touch_due(now);
			k = touch_key(now); d = dir_of(k);
			if (!(way & 1)) CHECK(d == (dx[way] ? h : u));
			else {
				CHECK(d == h || d == u);
				CHECK(open_to(d) || (!open_to(h) && !open_to(u)));	/* past what is in the way */
				CHECK(last < 0 || d != last || !open_to(d == h ? u : h));	/* in turns */
			}
			last = d;
			if (!open_to(d)) break;
			(void) view_step(&p, v, &hx, &hy, d);
			steered++;
		}
		CHECK(n < 70);
		lean(0, 0, 0); CHECK(touch_due(now) < 0);
	}
	car = 0; hx = fx; hy = fy;
	/* a finger that is there when another one leans the stick begins no way when it lifts */
	now += 5000; touch_at(FINGER_DOWN, rand() % 128, rand() % 64, now); lean(-31, 0, 0); touch_at(FINGER_UP, 1, 1, now);
	CHECK(!ph_touch_walks() && touch_key(now) == KEY_LEFT); lean(0, 0, 0); CHECK(touch_due(now) < 0);
	/* each step takes two presses, or up to ten: on a slant he still goes both ways */
	for (k = 2; k <= 10; k++) {
		now += 5000; hx = fx; hy = fy; lean(22, 22, 0);
		for (n = 0; n < 8 * k; n++) {
			now += touch_due(now); d = dir_of(touch_key(now));
			if (!open_to(d)) break;
			if (n % k) CHECK(d == last);
			else CHECK(!n || d != last || !open_to(d == CC_E ? CC_S : CC_E));
			if (n % k == k - 1) (void) view_step(&p, v, &hx, &hy, d);
			last = d;
		}
		lean(0, 0, 0);
	}
	hx = fx; hy = fy;
	/* a finger's way ends when it leans, and a touch meanwhile is none */
	now += 5000; poke(rand() % 128, rand() % 64); lean(31, 0, 0); CHECK(touch_key(now) == KEY_RIGHT);
	poke(rand() % 128, rand() % 64); CHECK(!ph_touch_walks()); lean(0, 0, 0); CHECK(touch_due(now) < 0);
	/* he met somebody: what is said waits for a finger, and he does not walk on by himself */
	lean(31, 0, 0); (void) touch_key(now); ph_touch(TOUCH_OK); CHECK(touch_due(now) < 0 && !touch_hold());
	ph_touch(TOUCH_BEFORE); CHECK(touch_due(now) < 0 && !touch_hold());
	lean(0, 0, 0); now += 1000; lean(31, 0, 0); CHECK(touch_due(now) == 0); (void) touch_key(now);
	ph_touch_fresh(); CHECK(touch_due(now) >= 0);			/* but into the next street he does */
	lean(0, 0, 0); touch_drop();
}

/* The shops (lotisnail.c, and Grasshoper in lotipub.c): a finger on a thing opens that
 * one, not the one beside it or above it.  What opens: meets() there. */
static const char letters[] = "KNEabSCTxtPpLFdDHhGQMRfA0123456789:";
static const struct { const char *map, *first; } shop[] = {
	{ "FfFfFfSA" "        " "Hh GH hG" "        " "RTC    a" "BKB     ", "aKTCRASFfHhG0123456789:" },
	{ "01234567" "        " " 89  :  " "        " "CTC    a" "BKB     ", "aKTCRASFfHhG0123456789:" },
	{ "HGhHHhGH" "        " "GhQ HhG " "    b   " " QHG hHQ" "        " "R    MK " "QQ    aH", "KNEabRMCTHhGQ" } };

static int is(const char *map, int x, int y, int c)
{
	return x >= 0 && y >= 0 && x < view_w && y < view_h && map[y * view_w + x] == c;
}

static int opens(int k, int x, int y, int dir)
{
	const char *c, *m = shop[k].map;

	x += (dir == CC_E) - (dir == CC_W); y += (dir == CC_S) - (dir == CC_N);
	if (x < 0 || y < 0) return 0;
	for (c = shop[k].first; *c; c++)
		if (is(m, x / 2, (y + 1) / 2, *c) || is(m, (x + 1) / 2, (y + 1) / 2, *c) ||
		    is(m, x / 2, y / 2, *c) || is(m, (x + 1) / 2, y / 2, *c)) return *c;
	return 0;
}

static void shops(void)
{
	const char *c;
	int i, n, k, d, x, y, how, steps, best;

	memset(&p, 0, sizeof p);
	for (i = 0; i <= CC_V; i++) p.out[i] = i == CC_S ? 0 : CC_NONE;
	car = strong = 0;
	for (k = 0; k < 3; k++) {
		view_w = 8; view_h = (int) strlen(shop[k].map) / 8;
		for (n = 0; n < view_w * view_h; n++) {
			c = strchr(letters, shop[k].map[n]);
			v[n / 8][n % 8] = (unsigned char) (c ? V_ZOGG + (c - letters) : shop[k].map[n] == 'B' ? V_BRICK : V_FLOOR);
		}
		for (fy = 0; fy < 2 * view_h - 1; fy++) for (fx = 0; fx < 15; fx++) {
			if (!view_open(v, fx, fy)) continue;
			spread();
			for (n = 0; n < view_w * view_h; n++) {
				if (!V_GUEST(v[n / 8][n % 8]) || !seen(n / 8, n % 8)) continue;
				best = -1;	/* the fewest steps to where it opens */
				for (y = 0; y < 2 * view_h - 1; y++) for (x = 0; x < 15; x++) for (d = 0; d < 4; d++)
					if (far[y][x] >= 0 && view_touch(n + 1, x, y, d) && opens(k, x, y, d) == shop[k].map[n] &&
					    (best < 0 || far[y][x] < best)) best = far[y][x];
				if (best < 0) continue;
				tx = n % 8 * 16 + 8; ty = 7 + n / 8 * 16 + 8 - view_top(fy);
				i = dir_of(go(&how, &steps));
				CHECK(how == 0 && view_touch(n + 1, hx, hy, i) && opens(k, hx, hy, i) == shop[k].map[n]);
				CHECK(steps <= best + 5);
				things++;
			}
		}
	}
}

int main(int argc, char **argv)
{
	CcWorld w;
	CcPlace q;
	struct touch_street at = { &p, v, &hx, &hy, &car, &cx, &cy, hits };
	int fd, below, k, how, steps, d, n, cell, left = 0, doors = 0, met = 0, cars = 0, stood = 0, live = 0, waited = 0;

	if (argc < 2 || (fd = open(argv[1], O_RDONLY)) < 0 || !cc_world(fd, &w)) return 2;
	answers();
	lists();
	heads();
	cards();
	holding();
	choosing();
	if (argc > 2) saved(&w, argv[2], CCS_FIGHT);
	if (argc > 3) saved(&w, argv[3], CCS_PIN);
	if (argc > 4) saved(&w, argv[4], CCS_WALK);
	ph_touch_street(&at);
	shops();
	srand(1);
	for (place = 0; place < w.places; place++) {
		if (!cc_place(fd, &w, (unsigned) place, &p)) return 2;
		below = p.out[CC_V] != CC_NONE && cc_place(fd, &w, p.out[CC_V], &q) ? q.kind : 0;
		view_make(&p, (unsigned) place, below, v);
		do { fx = rand() % (2 * view_w - 1); fy = rand() % (2 * view_h - 1); } while (!view_open(v, fx, fy));
		if (place & 1) view_enter(place / 2 % 5, &fx, &fy);
		if (!view_open(v, fx, fy)) continue;
		car = 0;
		strong = place >> 1 & 1;
		cell = view_spot(&p, v, fx, fy, (unsigned) rand());
		if (cell) v[(cell - 1) / view_w][(cell - 1) % view_w] = V_WAITS;
		spread();
		steering();
		/* the triangles */
		for (d = 0; d < 4; d++) {
			if (p.out[d] == CC_NONE) continue;
			tx = d == CC_W ? 3 : d == CC_E ? 124 : 8 * VIEW_MIDX + 8 - view_side(fx);
			ty = 7 + (d == CC_N ? 3 : d == CC_S ? 44 : 8 * VIEW_MID + 8 - view_top(fy));
			if (ty < 12 || ty > 7 + 43) { if (d == CC_E || d == CC_W) continue; }	/* not on the screen */
			if (tx < 5 || tx > 122) { if (d == CC_N || d == CC_S) continue; }
			for (n = k = 0; k < 2 * VIEW_MOST - 1; k++) n |= d == CC_N ? far[0][k] >= 0 :
				d == CC_S ? far[2 * view_h - 2][k] >= 0 : k < 2 * view_h - 1 && far[k][d == CC_W ? 0 : 2 * view_w - 2] >= 0;
			if (tx >= 8 * fx - view_side(fx) && tx < 8 * fx - view_side(fx) + 16 && ty - 7 >= 8 * fy - view_top(fy) && ty - 7 < 8 * fy - view_top(fy) + 16) {
				k = go(&how, &steps);	/* he covers it: his things, */
				CHECK(k == KEY_OK && !steps);
				if (d == CC_W) tx = 0;	/* or the rim */
				if (d == CC_E) tx = 127;
				if (d == CC_N) ty = 2;
				if (d == CC_S) ty = 60;
			}
			k = go(&how, &steps);
			if (!n) { CHECK(k == 0); continue; }
			CHECK(how == 2 && dir_of(k) == d);
			left++;
		}
		/* a car that drives out before him is waited for */
		if (p.out[CC_N] != CC_NONE && p.kind == CC_STREET && !p.look && p.size < CC_ROUND_S) {
			int x = fx, y = fy, moves;

			fx = VIEW_MIDX; fy = 3; tx = 8 * VIEW_MIDX + 8 - view_side(fx); ty = 9;
			hx = fx; hy = fy;
			car = 1; cx = 8 * VIEW_MIDX; cy = -4;
			poke(tx, ty);
			for (moves = 0, how = 1; moves < 40 && touch_due(now) >= 0; moves++) {
				now += 100;
				if (moves > 3) car = 0;
				k = touch_key(now);
				if (!k) continue;
				CHECK(!car || !hits(cx, cy, hx, hy - (k == KEY_UP)));
				how = view_step(&p, v, &hx, &hy, dir_of(k));
			}
			CHECK(how == 2);
			car = 0; fx = x; fy = y;
			waited++;
		}
		if (cell && seen((cell - 1) / view_w, (cell - 1) % view_w)) {	/* the one who waits */
			tx = (cell - 1) % view_w * 16 + 8 - view_side(fx); ty = 7 + (cell - 1) / view_w * 16 + 8 - view_top(fy);
			k = go(&how, &steps);
			CHECK(how == 0 && view_touch(cell, hx, hy, dir_of(k)));
			met++;
		}
		if (V_GUEST(v[VIEW_UP][VIEW_LEFT + 5]) && seen(VIEW_UP, VIEW_LEFT + 5) && seen(VIEW_UP, VIEW_LEFT + 6)) {	/* who lives here */
			tx = 16 * VIEW_LEFT + 88 - view_side(fx); ty = 15 + 16 * VIEW_UP - view_top(fy);
			k = go(&how, &steps);
			/* unless the one who waits has him in a corner */
			for (n = d = 0; d < 4; d++) for (steps = 0; steps < 31 * (2 * view_h - 1); steps++)
				n |= far[steps / 31][steps % 31] >= 0 && view_touch(VIEW_HOME, steps % 31, steps / 31, d);
			if (!n) { CHECK(k == 0); continue; }	/* or he began in a yard */
			CHECK(how == 0 && view_touch(VIEW_HOME, hx, hy, dir_of(k)));
			for (n = 0; n < view_w * view_h; n++) CHECK(!V_POSTERS(&p, v[n / view_w][n % view_w]) || !view_touch(n + 1, hx, hy, dir_of(k)));
			CHECK(!cell || !view_touch(cell, hx, hy, dir_of(k)));	/* he comes first */
			if (V_PLAIN(v[VIEW_UP][VIEW_LEFT + 6])) {		/* only a house beside the door */
				tx = 16 * VIEW_LEFT + 104 - view_side(fx);
				k = go(&how, &steps);
				CHECK(k == 0 || how != 0);
			} else if (V_GUEST(v[VIEW_UP][VIEW_LEFT + 6]) && v[VIEW_UP][VIEW_LEFT + 6] >= V_SIREN) {
				tx = 16 * VIEW_LEFT + 104 - view_side(fx);
				k = go(&how, &steps);
				CHECK(k == 0 || (how == 0 && view_touch(VIEW_HOME + 1, hx, hy, dir_of(k)) &&
						 (!cell || !view_touch(cell, hx, hy, dir_of(k)))));
			}
			live++;
		}
		tx = VIEW_DOOR * 16 + 8 - view_side(fx);
		if (p.out[CC_V] != CC_NONE && seen(VIEW_WAY, VIEW_DOOR) &&	/* and not under a triangle */
		    !(tx < 12 && p.out[CC_W] != CC_NONE) && !(tx >= GUI_W - 12 && p.out[CC_E] != CC_NONE)) {
			ty = 7 + 16 * VIEW_WAY + 8 - view_top(fy);
			k = go(&how, &steps);
			if (k) { CHECK(k == KEY_OK && (view_door(&p, hx, hy) || (hx == fx && hy == fy))); doors++; }
		}
		/* anywhere */
		for (n = 0; n < 12; n++) {
			tx = rand() % 128; ty = rand() % 64;
			car = n & 1;
			do { cx = 8 * (rand() % (2 * view_w - 1)); cy = 16 * (rand() % view_h); } while (car && hits(cx, cy, fx, fy));
			k = go(&how, &steps);
			if (car) {
				if (how == 3) {
					CHECK(tx + view_side(fx) >= cx && tx + view_side(fx) < cx + 16 && ty - 7 + view_top(fy) >= cy && ty - 7 + view_top(fy) < cy + 16);
					cars++;
				}
				continue;
			}
			if (how != 1) continue;
			CHECK(steps == far[hy][hx]);
			stood++;
			CHECK(abs(8 * hx + 8 - tx - view_side(fx)) <= 8 * 15);
		}
	}
	printf("touch: %d checks, %d failed: %d ways out, %d met, %d at home, %d doors, %d walks, %d cars, %d waits, %d steps by the stick, %d in the shops\n",
		total, fails, left, met, live, doors, stood, cars, waited, steered, things);
	return fails != 0;
}
