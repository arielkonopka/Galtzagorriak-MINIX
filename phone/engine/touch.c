/* SPDX-License-Identifier: GPL-3.0-or-later
 * touch - see touch.h.
 */
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "touch.h"
#include "gui.h"
#include "view.h"

#define STEP_MS		90		/* as a held arrow repeats (loti_rest) */
#define WALK_MS		105		/* the stick's steps: a little slower (the user's wish 2027-01-02) */
#define FLICK_MS	250		/* the stick: from the first step to the next, so that a flick is one */
#define LIST_FIRST_MS	400		/* the same in a list, and from there on */
#define LIST_MS		150
#define LEANS		12		/* of STICK_FULL: so far from the middle it leans */
#define RESTS		8		/* and so near it does not any more */
#define MOST		10		/* presses for a step, with all that slows him down */
#define CLEARLY		21		/* so far, and twice as far as to the side, for what is done once */
#define ROW_MS		10		/* from row to row of a list */
#define FRESH_MS	250		/* a finger that meant the picture before */
#define CHOICE_MS	500		/* the same where a touch chooses: so long without one */
#define PATIENCE	12		/* steps to wait for a road to be free */

static int means, before;
static long since = -FRESH_MS;		/* when the picture came */
static struct touch_street st;
static int answer[2][2];		/* the row and column of '<' and of '>' */
static int up_row;			/* the row of a third one, '^', or -1 */
static int rows;

static struct touch_list list;
static const short *heads;		/* of its rows, or 0: all can be chosen */
static int held, held_y, held_top;	/* a finger on the list, and where it came down */
static int was;				/* 1: on the row that was lit; 2: it drags */
static int want_row = -1, want_top = -1, want_ok;
static int lit_at = -1, lit_row;		/* the last touch of a row: where, and which one of all */
static int asked_top, want_dir;		/* the drag has asked for that top; the way there, -1 or 1 */

static const int *pile;			/* TOUCH_CARDS */
static int want_pile = -1;

static int tap, tap_x, tap_y;		/* a finger that has not moved away: for when it lifts */

static int lean;			/* the arrows the stick leans to: none, one, or two on a slant */
static int lead;			/* the one of them it leans to more */
static int still;			/* it does nothing until it was in the middle */
static int holds;			/* the arrow that is down for it */
static int lean_x, lean_y;		/* how far */
static int turn, from_x, from_y;	/* on a slant: the way of the last press, and where he was */
static int presses;			/* so many of them that way */
static int busy;			/* a real button is down */
static long next_step;
static int flicked;			/* the first step of this lean is done */
static int early;			/* the arrow that this lean means, if it ends before the game asks */
static int pushed;			/* it did: that arrow */

static unsigned char queue[4];		/* buttons that wait */
static int queued;
static long due;

/* Where Loti is going, and what he does there. */
enum { NOWHERE, STAND, LEAVE, DOOR, TOUCH_CELL, TOUCH_CAR };
static int goal, goal_a, goal_b, patience;

static long clock_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long) t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* What fingers have asked for so far. */
static void forget(void)
{
	queued = 0;
	goal = NOWHERE;
	want_row = want_top = want_pile = -1;
	want_ok = 0;
}

void touch_drop(void)
{
	forget();
	held = 0;
	tap = 0;
}

/* One button more; what does not fit is left out. */
static void press(int k)
{
	if (queued < (int) sizeof queue) queue[queued++] = (unsigned char) k;
}

/* A finger's wish that is not served yet. */
static int wishes(void)
{
	return queued || goal != NOWHERE || want_row >= 0 || want_top >= 0 || want_pile >= 0 || want_ok;
}

/* The stick: something else happened, so it has to be in the middle first. */
static void rest_first(void)
{
	if (lean) still = 1;
	holds = 0;
}

void ph_touch(int how)
{
	if (how == TOUCH_BEFORE) how = before;
	if (!(how == TOUCH_STREET && means == TOUCH_STREET)) rest_first();
	before = means;
	means = how;
	since = clock_ms();
	next_step = since + FRESH_MS;
	touch_drop();
}

void ph_touch_fresh(void)
{
	since = clock_ms();
	next_step = since + FRESH_MS;
	touch_drop();
}

static int quick;
void ph_touch_quick(int on) { quick = on != 0; }

int ph_touch_walks(void) { return means == TOUCH_STREET && goal != NOWHERE; }

void ph_touch_street(const struct touch_street *s)
{
	st = *s;
	ph_touch(TOUCH_STREET);
}

void ph_touch_answer(const char *t)
{
	int col = 0;

	memset(answer, 0, sizeof answer);
	up_row = -1;
	for (rows = 0; *t; t++, col++) {
		if (*t == '|') { rows++; col = -1; continue; }
		if (*t == '^') up_row = rows;
		if (*t != '<' && *t != '>') continue;
		answer[*t == '>'][0] = rows;
		answer[*t == '>'][1] = col;
	}
	rows++;
	ph_touch(TOUCH_ANSWER);
}

void ph_touch_list(const struct touch_list *l)
{
	int same = means == TOUCH_LIST && list.sel == l->sel;

	if (same && list.y != l->y) ph_touch_fresh();		/* another page of the same menu */
	if (same && list.all != l->all) since = clock_ms();	/* other things in its rows */
	list = *l;
	heads = 0;
	if (!same) ph_touch(TOUCH_LIST);	/* else it was only drawn again */
}

void ph_touch_heads(const short *row) { heads = row; }

void ph_touch_cards(const int *sel)
{
	pile = sel;
	ph_touch(TOUCH_CARDS);
}

/* The next button to the pile that is wanted, and OK there. */
static int pile_key(void)
{
	int d;

	if (want_pile < 0) return 0;
	if ((*pile ^ want_pile) & 8) return want_pile & 8 ? KEY_UP : KEY_DOWN;
	if ((d = (want_pile - *pile) & 7) != 0) return d <= 4 ? KEY_RIGHT : KEY_LEFT;
	want_pile = -1;
	return KEY_OK;
}

/*---- the way through a street ----------------------------------------------*/
#define COLS	(2 * VIEW_MOST - 1)		/* at most */
#define ROWS	COLS
#define VIEWS	(*(Street *) (uintptr_t) st.view)

static const int button[4] = { KEY_UP, KEY_RIGHT, KEY_DOWN, KEY_LEFT };	/* CC_N .. */

static void beside(int dir, int *x, int *y)
{
	*x += (dir == CC_E) - (dir == CC_W);
	*y += (dir == CC_S) - (dir == CC_N);
}

static int car_at(int x, int y)
{
	return *st.drives && st.hits(*st.vx, *st.vy, x, y);
}

/* Would the step run into somebody who waits, but not in this cell?  The game
 * looks for him first. */
static int in_between(int cell, int x, int y, int dir)
{
	int c;

	for (c = 1; c <= view_w * view_h; c++)
		if (c != cell && VIEWS[(c - 1) / view_w][(c - 1) % view_w] == V_WAITS &&
		    view_touch(c, x, y, dir)) return 1;
	return 0;
}

/* Or into anything else?  Between two things of a shop he touches both, also with
 * his head in the row above, and the game takes the one it likes. */
static int beside_it(int cell, int x, int y, int dir)
{
	int c;

	for (c = 1; c <= view_w * view_h; c++)
		if (c != cell && V_GUEST(VIEWS[(c - 1) / view_w][(c - 1) % view_w]) &&
		    (view_touch(c, x, y, dir) || (y && view_touch(c, x, y - 1, dir)))) return 1;
	return 0;
}

/* What the step the way dir from x, y does for the goal: 1 it ends there, 2 and
 * touches nothing else, which is worth a few steps more.
 * blind: as if no car was there. */
static int ends(int x, int y, int dir, int blind)
{
	int a = x, b = y, r = view_step(st.place, VIEWS, &a, &b, dir), car;

	a = x; b = y;
	beside(dir, &a, &b);
	car = car_at(a, b);			/* the game looks for it first */
	if (goal == TOUCH_CAR) return car;
	car &= !blind;
	if (goal == LEAVE) return !car && r == 2 && dir == goal_a;
	if (goal != TOUCH_CELL || car || r != 0 || !view_touch(goal_a, x, y, dir) ||
	    in_between(goal_a, x, y, dir)) return 0;
	return 1 + !beside_it(goal_a, x, y, dir);
}

/* The shortest ways from Loti to everywhere: how many steps, or -1; first: the
 * way of the first step.  A car in the way is a wall unless blind. */
static void ways(int blind, int dist[ROWS][COLS], int first[ROWS][COLS])
{
	int list[ROWS * COLS], n = 0, i, d, x, y, a, b;

	memset(dist, -1, ROWS * sizeof dist[0]);
	x = *st.hx; y = *st.hy;
	dist[y][x] = 0; first[y][x] = -1;
	list[n++] = y * COLS + x;
	for (i = 0; i < n; i++)
		for (d = 0; d < 4; d++) {
			a = x = list[i] % COLS; b = y = list[i] / COLS;
			if (view_step(st.place, VIEWS, &a, &b, d) != 1 || dist[b][a] >= 0 ||
			    (!blind && car_at(a, b))) continue;
			dist[b][a] = dist[y][x] + 1;
			first[b][a] = i ? first[y][x] : d;
			list[n++] = b * COLS + a;
		}
}

/* The next button on the way: 0 he is there or cannot get there, -1 a car is in
 * the way. */
static int walk(void)
{
	int dist[ROWS][COLS], first[ROWS][COLS];
	int blind, x, y, d, e, sure, best, how;

	for (blind = 0; blind < 2; blind++) {
		ways(blind, dist, first);
		best = how = -1;
		sure = 0;
		for (y = 0; y < ROWS; y++) for (x = 0; x < COLS; x++) {
			if (dist[y][x] < 0 || (best >= 0 && sure != 1 && dist[y][x] >= best)) continue;
			if (goal == STAND ? x == goal_a && y == goal_b :
			    goal == DOOR && view_door(st.place, x, y)) {
				best = dist[y][x];
				how = best ? button[first[y][x]] : goal == DOOR ? KEY_OK : 0;
			}
			for (d = 0; d < 4; d++) {
				e = ends(x, y, d, blind);
				if (e < sure || !e || (e == sure && dist[y][x] >= best)) continue;
				sure = e;
				best = dist[y][x];
				how = button[best ? first[y][x] : d];
			}
		}
		if (best < 0) continue;
		if (blind) return -1;
		if (best == 0) goal = NOWHERE;		/* the last one */
		return how;
	}
	return 0;
}

/* The place to stand that is nearest to the finger. */
static void stand_near(int x, int y)
{
	int dist[ROWS][COLS], first[ROWS][COLS], a, b, dx, dy, best = -1;

	ways(1, dist, first);
	for (b = 0; b < ROWS; b++) for (a = 0; a < COLS; a++) {
		if (dist[b][a] < 0) continue;
		dx = 8 * a + 8 - x; dy = 8 * b + 12 - y;	/* his feet */
		if (best >= 0 && dx * dx + dy * dy >= best) continue;
		best = dx * dx + dy * dy;
		goal = STAND; goal_a = a; goal_b = b;
	}
}

/* Loti covers the triangle he stands at.  Then the rim of the picture is left for
 * it: the outermost pixels, the street's name or the bottom line. */
static int rim(int x, int y)
{
	const CcPlace *p = st.place;
	int mx = abs(x + view_side(*st.hx) - 8 * VIEW_MIDX - 8) <= 12, my = abs(y + view_top(*st.hy) - 8 * VIEW_MID - 8) <= 12;
	int across = *st.hx >= VIEW_MIDX - 1 && *st.hx <= VIEW_MIDX + 1, along = *st.hy >= VIEW_MID - 1 && *st.hy <= VIEW_MID + 1;

	if (p->out[CC_W] != CC_NONE && along && *st.hx == 0 && my && x < 2) return CC_W;
	if (p->out[CC_E] != CC_NONE && along && *st.hx == 2 * view_w - 2 && my && x >= GUI_W - 2) return CC_E;
	if (p->out[CC_N] != CC_NONE && across && *st.hy == 0 && mx && y < 0) return CC_N;
	if (p->out[CC_S] != CC_NONE && across && *st.hy == 2 * view_h - 2 && mx && y >= 16 * VIEW_H) return CC_S;
	return -1;
}

/* The edge that leads on where the finger is, or -1.  In a corner two triangles can
 * lie over each other: the nearer one. */
static int edge(int x, int y)
{
	const CcPlace *p = st.place;
	int midx = 8 * VIEW_MIDX + 8 - view_side(*st.hx), mid = 8 * VIEW_MID + 8 - view_top(*st.hy);
	/* only where the triangles are on the screen (lotiui.c) */
	int mx = midx > 4 && midx < GUI_W - 5 && abs(x - midx) <= 12, my = mid > 4 && mid < 16 * VIEW_H - 5 && abs(y - mid) <= 12;

	int d, a, b, far, best = 0, got = -1;

	for (d = CC_N; d <= CC_W; d++) {
		if (p->out[d] == CC_NONE || !(d == CC_W ? my && x < 12 : d == CC_E ? my && x >= GUI_W - 12 :
		    d == CC_N ? mx && y < 10 : mx && y >= 16 * VIEW_H - 10)) continue;
		a = d == CC_W ? 3 : d == CC_E ? GUI_W - 4 : midx;
		b = d == CC_N ? 3 : d == CC_S ? 16 * VIEW_H - 4 : mid;
		far = (x - a) * (x - a) + (y - b) * (y - b);
		if (got < 0 || far < best) { got = d; best = far; }
	}
	return got;
}

static void street(int x, int y)
{
	const CcPlace *p = st.place;
	int t, d;

	y -= 7;					/* the name of the street */
	patience = PATIENCE;
	if ((d = rim(x, y)) >= 0) {
		goal = LEAVE; goal_a = d;
		return;
	}
	if (y < 0 || y >= 16 * VIEW_H) return;
	d = edge(x, y);
	x += view_side(*st.hx);			/* from the screen into the street */
	y += view_top(*st.hy);
	t = VIEWS[y / 16][x / 16];
	if (V_GUEST(t) || t == V_WAITS || (d < 0 && V_POSTERS(p, t))) {	/* somebody, or notices */
		goal = TOUCH_CELL; goal_a = 1 + x / 16 + y / 16 * view_w;
	} else if (x >= 8 * *st.hx && x < 8 * *st.hx + 16 && y >= 8 * *st.hy && y < 8 * *st.hy + 16)
		press(KEY_OK);
	else if (d >= 0) {	/* before a car that drives out there */
		goal = LEAVE; goal_a = d;
	} else if (*st.drives && x >= *st.vx && x < *st.vx + 16 && y >= *st.vy && y < *st.vy + 16)
		goal = TOUCH_CAR;
	else if (p->out[CC_V] != CC_NONE && y / 16 == VIEW_WAY && x / 16 == VIEW_DOOR)
		goal = DOOR;
	else
		stand_near(x, y);
}

/*---- fingers and buttons ---------------------------------------------------*/
static void answers(int x, int y)
{
	int row = (y - (GUI_H - 2 - 7 * rows)) / 7, col = x / 4 - 1;	/* loti.c, box() */

	if (y < GUI_H - 2 - 7 * rows || row < answer[0][0] ||
	    (row == answer[0][0] && col < answer[0][1] - 1)) return;	/* the question itself */
	if (row >= rows) row = rows - 1;
	if (row == up_row) { press(KEY_UP); return; }
	press(row > answer[1][0] || (row == answer[1][0] && col >= answer[1][1] - 1) ?
		KEY_RIGHT : KEY_LEFT);
}

/* The hint names buttons: which of them is at x? */
static void hint(int x)
{
	const char *t = list.hint;
	int col = (x - 1) / 4, i, k = 0;

	if (col > (int) strlen(t)) return;
	for (i = 0; t[i] && i <= col; i++)
		if (i == 0 || t[i - 1] == ' ') {
			if (!strncmp(t + i, "OK", 2)) k = KEY_OK;
			else if (t[i] == '<') k = KEY_LEFT;
			else if (!strncmp(t + i, "Back", 4)) k = KEY_BACK;
			else if (t[i] == '*') k = 0;
		}
	if (k) press(k);
}

/* The row under y, of those that are shown, or -1. */
static int row_at(int y)
{
	int n = list.all - list.top, r;

	if (n > list.shown) n = list.shown;
	if (y < list.y - 2 || y >= list.y + n * list.step + 2) return -1;
	r = (y - list.y) / list.step;
	return r < 0 ? 0 : r >= n ? n - 1 : r;
}

/* The row of the whole list that a finger there means, or -1: none, or a head. */
static int choice(int row)
{
	return row < 0 || (heads && heads[list.top + row] < 0) ? -1 : list.top + row;
}

static void rows_at(int what, int x, int y)
{
	int row = x > list.right ? -1 : row_at(y), most = list.all - list.shown, to;

	/* the first row that is shown was touched, and the list went down by one, for the head
	 * above it: the same place still means that row */
	if (row >= 0 && row == lit_at && choice(row) < 0 && list.top + row + 1 == lit_row && lit_row == *list.sel) row++;
	else if (what == FINGER_DOWN) { lit_at = row; lit_row = choice(row); }
	if (what == FINGER_DOWN) {
		if (list.hint && y >= 56) { tap = 1; tap_x = x; return; }
		if (row < 0) return;
		held = 1; held_y = y; held_top = list.top; asked_top = -1;
		was = list.top + row == *list.sel;
		want_row = choice(row);
	} else if (tap) {
		if (what == FINGER_UP) hint(tap_x);
		if (what != FINGER_MOVED) tap = 0;
	} else if (held && what == FINGER_UP) {
		held = 0;
		if (choice(row) < 0 || !(list.at_once || was == 1)) return;
		if (list.at_once) want_row = choice(row);
		want_ok = 1;
	} else if (held && what == FINGER_GONE) {
		forget();
		held = 0;
	} else if (held && list.at_once) {	/* it slides to another row */
		want_row = choice(row);
	} else if (held && (was == 2 || abs(y - held_y) >= list.step)) {
		was = 2;			/* it drags the list along */
		want_row = -1;
		to = held_top + (held_y - y) / list.step;
		if (to > most) to = most;
		if (to < 0) to = 0;
		if (to != asked_top) { want_top = asked_top = to; want_dir = 0; }
	}
}

/* The next button for the list: to the row that is wanted, or until the list
 * begins with the row that is wanted there. */
static int row_key(void)
{
	if (want_top > list.all - list.shown) want_top = -1;	/* it got shorter */
	/* over a head the list goes on by two rows: past the wanted one is near enough */
	if (want_top >= 0 && want_top != list.top && want_dir != (want_top > list.top ? -1 : 1)) {
		want_dir = want_top > list.top ? 1 : -1;
		return want_dir > 0 ? KEY_DOWN : KEY_UP;
	}
	want_top = -1;
	if (want_row >= 0 && want_row < list.all && want_row != *list.sel)
		return want_row > *list.sel ? KEY_DOWN : KEY_UP;
	want_row = -1;
	if (!want_ok) return 0;
	want_ok = 0;
	return KEY_OK;
}

/*---- the stick -------------------------------------------------------------*/
static int flick(void);
static int stepping(void) { return lean && !still && !busy && (means == TOUCH_STREET || flick()); }

/* The arrow that the stick presses in a list, a question or a message, or 0. */
static int flick(void)
{
	int ax = abs(lean_x), ay = abs(lean_y), far = ax > ay ? ax : ay, h = lean_x < 0 ? KEY_LEFT : KEY_RIGHT, v = lean_y < 0 ? KEY_UP : KEY_DOWN;

	if (means == TOUCH_STREET || means == TOUCH_NOTHING || means == TOUCH_BOTH) return 0;
	if (means == TOUCH_LIST && ay >= LEANS - 2 && ay >= ax) return v;
	if (far < CLEARLY || far < 2 * (ax > ay ? ay : ax)) return 0;
	if (means == TOUCH_LIST && flicked) return 0;	/* it went along the rows before */
	return ax > ay ? h : v;
}


/* Can he go there, with nobody and nothing in the way? */
static int open_way(int k)
{
	int a = *st.hx, b = *st.hy, d;

	for (d = 0; button[d] != k; d++) ;
	return view_step(st.place, VIEWS, &a, &b, d) == 1 && !car_at(a, b);
}

/* The next step.  On a slant he goes around a corner, along a wall and past people; where
 * it goes on neither way, he does what the stick leans to more. */
static int stick_step(void)
{
	int other = lean & ~lead, k;

	if (!other) return turn = lead;
	/* some steps take two presses or more: then the same way again until he has moved */
	if ((turn == lead || turn == other) && *st.hx == from_x && *st.hy == from_y && open_way(turn) && ++presses < MOST) return turn;
	presses = 0;
	from_x = *st.hx; from_y = *st.hy;
	k = turn == lead ? other : lead;
	if (!open_way(k)) k ^= lean;
	if (!open_way(k)) k = lead;
	return turn = k;
}

void touch_stick(int dx, int dy, int here, long ms)
{
	int ax = abs(dx), ay = abs(dy), h = dx < 0 ? KEY_LEFT : KEY_RIGHT, v = dy < 0 ? KEY_UP : KEY_DOWN;
	int was = lean, slant = (lean & (lean - 1)) != 0, rest = lean ? RESTS : LEANS;

	lean_x = dx; lean_y = dy;
	if (ax * ax + ay * ay < rest * rest) {
		/* it was pushed and let go while the game was busy: like a button's, that push waits */
		if (lean && !still && !busy && !flicked && early && ms - since >= FRESH_MS) pushed = early;
		lean = lead = still = turn = early = flicked = 0;
		return;
	}
	if (lead & (KEY_LEFT | KEY_RIGHT)) lead = 5 * ay > 6 * ax ? v : h;
	else if (lead) lead = 5 * ax > 6 * ay ? h : v;
	else lead = ax >= ay ? h : v;
	/* a slant is what is nearer to one than to an arrow, and a little more to begin it */
	lean = 100 * (ax < ay ? ax : ay) > (slant ? 36 : 47) * (ax < ay ? ay : ax) ? h | v : lead;
	if (here) {
		if (means == TOUCH_LIST && held) still = 1;	/* that finger moves the list */
		else tap = 0;
	}
	if (!was) early = flicked = 0;
	if (!early) early = flick();
	if (was) return;
	/* what he did before must not go on into a question or a list */
	if ((means == TOUCH_LIST || means == TOUCH_ANSWER) && ms - since < CHOICE_MS) still = 1;
	if (still) return;
	if (means == TOUCH_STREET) touch_drop();	/* no finger's way any more, nor a tap that would begin one */
	if (next_step < ms || ms - since >= FRESH_MS) next_step = ms;
}

int touch_held(void) { return holds; }
int touch_pushed(void) { int k = pushed; pushed = 0; return k; }
int touch_leans(void) { return lean != 0; }
int touch_both(void) { return means == TOUCH_BOTH; }
void touch_real(int down)
{
	busy = down != 0;
	if (down) rest_first();
}
void touch_wait(void) { still = 1; lean = lead = KEY_UP; }	/* whichever: the next one tells */

int touch_hold(void)
{
	int ax = abs(lean_x), ay = abs(lean_y);

	if (busy || !lean || still || means != TOUCH_NOTHING) return holds = 0;
	/* it begins when it is clear which one is meant, or when it leans far */
	if (holds || 3 * (ax < ay ? ax : ay) < 2 * (ax < ay ? ay : ax) || ax * ax + ay * ay > 24 * 24) holds = lead;
	return holds;
}

static void finger_at(int what, int x, int y, long ms)
{
	if (what == FINGER_DOWN) {
		if (means == TOUCH_LIST || means == TOUCH_ANSWER) {
			/* tapping a message away must not go on into a fight */
			if (ms - since < CHOICE_MS) { since = ms; return; }
		} else if (ms - since < FRESH_MS)
			return;
		touch_drop();
		if (means == TOUCH_STREET && stepping()) return;	/* he is on his way */
		/* another finger than the stick's; where a touch means nothing, it is nothing */
		if (means != TOUCH_NOTHING) rest_first();
		if (means != TOUCH_LIST) { tap = 1; tap_x = x; tap_y = y; return; }
	} else if (means != TOUCH_LIST) {		/* where it came down, when it lifts */
		if (what == FINGER_MOVED || !tap) return;
		tap = 0;
		if (what == FINGER_GONE) return;
		x = tap_x; y = tap_y;
	}
	switch (means) {
	case TOUCH_LIST:
		rows_at(what, x, y);
		break;
	case TOUCH_OK:
		press(KEY_OK);
		break;
	case TOUCH_ANSWER:
		answers(x, y);
		break;
	case TOUCH_TITLE:
		if (y < 45) break;
		press(x < 64 ? KEY_LEFT : KEY_RIGHT);
		press(KEY_OK);
		break;
	case TOUCH_CARDS:
		want_pile = x / 16 + (y < 10 ? 8 : 0);
		break;
	case TOUCH_STREET:
		street(x, y);
		break;
	}
}

void touch_at(int what, int x, int y, long ms)
{
	finger_at(what, x, y, ms);
	if (what != FINGER_DOWN && means != TOUCH_STREET && wishes()) rest_first();	/* it was there before the stick leant */
}

int touch_due(long ms)
{
	if (!wishes()) {
		if (!stepping()) return -1;
		return next_step > ms ? (int) (next_step - ms) : 0;
	}
	return due > ms ? (int) (due - ms) : 0;
}

int touch_key(long ms)
{
	int k = 0;

	if (touch_due(ms) != 0) return 0;
	if (!wishes() && stepping()) {
		if (means == TOUCH_STREET) {
			next_step = ms + (flicked ? WALK_MS : FLICK_MS);
			flicked = 1;
			return stick_step();
		}
		k = flick();
		next_step = ms + (flicked ? LIST_MS : LIST_FIRST_MS);
		flicked = 1;
		/* once, but for the rows of a list, the floors of a lift and the piles of cards */
		if (means != TOUCH_CARDS && !(means != TOUCH_ANSWER && k & (KEY_UP | KEY_DOWN))) still = 1;
		return k;
	}
	if (queued) {
		k = queue[0];
		memmove(queue, queue + 1, (size_t) --queued);
	} else if (means == TOUCH_LIST)
		k = row_key();
	else if (means == TOUCH_CARDS)
		k = pile_key();
	else if (means == TOUCH_STREET && (k = walk()) < 0) {
		k = 0;
		if (--patience <= 0) goal = NOWHERE;
	} else if (k == 0)
		goal = NOWHERE;
	due = ms + (means == TOUCH_LIST || means == TOUCH_CARDS ? ROW_MS : means == TOUCH_STREET && quick ? STEP_MS / 2 : STEP_MS);
	return k;
}
