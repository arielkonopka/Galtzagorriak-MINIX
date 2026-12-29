/* SPDX-License-Identifier: GPL-3.0-or-later
 * loti - Galtzagorriak: Loti wanders through the city.  The first of the
 * thirteen programs (loti.h) and the one the launcher starts: it reads the state
 * and, when another scene was left open, becomes that one.
 *
 * arrows walk, OK: the way up or down when he stands on it, else his things;
 * Back saves and ends.
 */
#include <sys/types.h>
#include <sys/times.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "loti.h"
#include "says.h"
#include "view.h"

static uint32_t room[PIECE_MOST / 4];	/* the one buffer for pieces */
static Piece piece;
static Street view;
static char name[LOTI_WHOSE], text[LOTI_TEXT], who[20];
static int hx, hy, left, step;
#define BLINKS	10		/* an even number of */
#define BLINK_MS	400
static int blinks;
static int under;			/* the tile where a being waits (L.s.stands) */
/* What drives through the street: its being (0: nothing does), its left top
 * corner in pixels, the way, and when it moves on.  It is not saved:
 * while Loti looks at his things it is gone. */
#define DRIVE_MS	100
#define TRAINS		3		/* while nobody touches a key */
static int drives, drive_x, drive_y, drive_dir;
static int turned;			/* the path seeker has: no path there */
static long drive_due;
/* Behind a scooter: more of the gang, and the patrol after them. */
#define GANG_GAP	20
static int gang, police;
/* The crowd: the group here (-1: none), its corner, and what it says next. */
static int area, group = -1, corner, said;
static CcFolk folk;
static int trains, lights;		/* of the metro: still to come, and in sight */
static long train_due;
/* The Wampiurs of this place (L.s.wampiurs), as hx, hy: they fly, over anything. */
#define WAMP_MS		260
static int wamp_x[3], wamp_y[3];
static long wamp_due;
static void hit(void);
/* Who runs after Loti (L.s.hunt, L.s.being): faster than he is, but it has to
 * get its breath now and then. */
#define HUNT_MS		75
#define HUNT_RUN	8		/* steps, and then a rest */
#define HUNT_REST	700
static int hunt_wait, hunt_run, hunt_dir = -1;	/* hunt_dir: the way it comes in */
static long hunt_due;
static int face = CC_BEHIND;		/* where the one stands who has caught him */
static CcTrade trade[CC_TRADES];	/* of the one who lives here */
static int trades;

/* Become another scene; Loti stands here when it is over. */
static void scene(int n)
{
	L.s.hx = (uint8_t) hx; L.s.hy = (uint8_t) hy;
	if (n != CCS_BAG && n != CCS_PLAN) L.s.hunt = 0;	/* indoors nobody follows him */
	loti_scene(n);
}

/* Triangle d as at an edge, 11 pixels by 6, its point at x, y. */
static void arrow(int d, int x, int y)
{
	int j;

	for (j = 0; j < 6; j++)
		if (d == CC_N || d == CC_S) gui_hline(x - j, x + j, d == CC_N ? y + j : y - j, 1);
		else gui_vline(d == CC_W ? x + j : x - j, y - j, y + j, 1);
}

/* The picture of the cell x, y. */
static int picture(int x, int y)
{
	int t = view[y][x];

	if (t == V_HERE) return V_FAR(L.p.poi);
	if (t == V_WAITS) return under < V_SOLID ? under : view_ground(&L.p);
	if (view_h == VIEW_H) return t;
	if (view_round(L.s.place) && x > 1 && x < 6 && y > 0 && y < 5 && (t == V_ROAD || t == V_GRASS))
		return V_ROUND + 4 * (y - 1) + x - 2;
	return t == V_ROAD ? V_ROAD_N + (y == VIEW_WAY) : t;
}

/* A small triangle at each edge that leads out of the place: much ground at the
 * edges looks open and is not.  It is dark on light ground and light on dark,
 * with a rim; on 0 puts the ground back.  Loti covers the one he stands at. */
static void ways(int on)
{
	unsigned char b[2][32];
	int d, j, w, x, y, pass, ink, dark, two, top = view_top(hy), mid = 8 * VIEW_MID + 8 - top;

	for (d = CC_N; d <= CC_W; d++) {
		if (L.p.out[d] == CC_NONE) continue;
		if (d == CC_N || d == CC_S) {	/* in the middle of two tiles */
			if (8 * hy - top == (d == CC_N ? 0 : 16 * VIEW_H - 16) && hx >= 6 && hx <= 8) continue;
			y = (top + (d == CC_N ? 0 : 16 * VIEW_H - 1)) / 16;
			if (!loti_bits(picture(3, y), b[1]) || !loti_bits(picture(4, y), b[0])) continue;
			two = 0;
		} else {			/* of one, or of two in a wide road */
			if (hx == (d == CC_W ? 0 : 2 * VIEW_W - 2) && hy >= VIEW_MID - 1 && hy <= VIEW_MID + 1) continue;
			if (mid < 5 || mid > 16 * VIEW_H - 6) continue;		/* not on the screen */
			x = d == CC_W ? 0 : VIEW_W - 1;
			if (!loti_bits(picture(x, VIEW_WAY), b[1]) || !loti_bits(picture(x, view_h / 2 - view_h / VIEW_TALL), b[0])) continue;
			two = 1;
		}
		for (dark = pass = 0; pass < 2; pass++)
			for (j = 0; j < 6; j++) for (w = -j; w <= j; w++) {
				x = d == CC_W ? j : d == CC_E ? GUI_W - 1 - j : 64 + w;
				y = d == CC_N ? j : d == CC_S ? 16 * VIEW_H - 1 - j : mid + w;
				ink = b[two ? (y + top) / 16 == VIEW_WAY : x >> 4 & 1][(y + top) % 16 * 2 + (x >> 3 & 1)] >> (7 - (x & 7)) & 1;
				if (pass == 0) { dark += ink ? 1 : -1; continue; }
				if (on) ink = (dark > 0) ^ (j > 0 && j < 5 && w > -j && w < j);
				gui_pixel(x, 7 + y, ink);
			}
	}
}

/* A step of n pixels the way dir. */
static void roll_on(int dir, int n, int *x, int *y)
{
	*x += dir == CC_E ? n : dir == CC_W ? -n : 0;
	*y += dir == CC_S ? n : dir == CC_N ? -n : 0;
}

/* Where the second car of the train is. */
static void tail(int *x, int *y)
{
	*x = drive_x; *y = drive_y;
	roll_on(drive_dir, -16, x, y);
}

/* Where number i of those who drive here is: 0 leads, then the gang, then the
 * patrol.  Its being; 0: there are not so many. */
static int convoy(int i, int *x, int *y)
{
	if (!drives || i > gang + police) return 0;
	*x = drive_x; *y = drive_y;
	roll_on(drive_dir, -GANG_GAP * i - (police && i > gang ? 8 : 0), x, y);
	return police && i > gang ? CC_PATROL : drives;
}

/* What to call the things that are no people; in both orders the same. */
#define THING(n)	SAY_THING_##n - SAY_THING_BOTTLE
static const unsigned char things[][3] = {
	{ 19, 19, THING(BOTTLE) }, { 21, 21, THING(BATPIT) }, { 22, 22, THING(CASTLE) }, { 23, 23, THING(PALACE) }, { 28, 28,
	THING(BREAD) }, { 36, 37, THING(TRAM) }, { 38, 38, THING(JANUSZ) }, { 40, 40, THING(CLIPS)
	}, { 41, 41, THING(WIRE) }, { 42, 42, THING(BULB) }, { 44, 46, THING(DANDELION) }, { 48, 52,
	THING(GRATE) }, { 58, 58, THING(SPADE) }, { 66, 66, THING(CABINET) }, { 67, 67,
	THING(READING) }, { 68, 68, THING(MILKBAR) }, { 69, 69, THING(MUSEUM) }, { 74, 74,
	THING(FUSES) }, { 75, 75, THING(MAIN) }, { 81, 81, THING(LETTUCE) }, { 89, 89, THING(SHIP)
	}, { 96, 96, THING(BAR) }, { 97, 97, THING(RESTAURANT) }, { 98, 98, THING(CAFE) }, { 99, 99,
	THING(SHOP) }, { 100, 100, THING(PHARMACY) }, { 101, 101, THING(TRAM) }, { 102, 102,
	THING(CULTURE) }, { 104, 104, THING(SAUCER) }, { 106, 106, THING(TICKETS) }, { 107, 107,
	THING(BEAMER) }, { 111, 111, THING(SHELTER) }, { 118, 118, THING(PARL) }, { 119, 120,
	THING(PIGEON) }, { 160, 162, THING(SLAB) }, { 183, 183, THING(SPHINX) }, { 195, 195,
	THING(HOOK) }, { 209, 213, THING(NEIGH) }, { 214, 214, THING(POSTBOX) }, { 215, 215,
	THING(HUSH) }, { 217, 217, THING(HAUNT) }, { 218, 218, THING(BOOTH) }, { 220, 220, THING(BEES) }, { 221, 221, THING(RISEN) }, { 222, 222,
	THING(LEMMINGS) }, { 223, 223, THING(REMOTE) }, { 224, 224, THING(SHELTER) }, { 225, 225,
	THING(LABDOOR) }, { 226, 226, THING(BOX) }, { 227, 227, THING(BEAR) }, { 228, 228,
	THING(LAMP) }, { 229, 229, THING(BEAR) }
};

static void call(int who)
{
	CcBeing b;
	char t[LOTI_TEXT];
	int i;

	if (who >= CCM_BEING && who < CCM_KNIGHT) {
		if (cc_being(L.beings, (unsigned) (who - CCM_BEING), &b))
			strcat(strcpy(name, b.name[0] >= 'a' ? "A " : ""), b.name);
		return;
	}
	for (i = 0; who < CCM_BEING && i < (int) (sizeof things / sizeof things[0]); i++)
		if (who >= things[i][0] && who <= things[i][1]) {
			loti_say(SAY_THING_BOTTLE + things[i][2], t);
			t[sizeof name - 1] = 0;
			strcpy(name, t);
			return;
		}
	(void) loti_who(who, name);
}

/* Is who, at x, y in half tiles, nearer to Loti than the best so far? */
static void closer(int who, int x, int y, int *best, int *far)
{
	int n = (x < hx ? hx - x : x - hx) + (y < hy ? hy - y : y - hy);

	if (n < *far) { *far = n; *best = who; }
}

/* The top line: the one nearest to Loti.  With nobody about it is empty where a
 * post tells the streets, and elsewhere it is the name of the place. */
#define FOLK_NAME	1000			/* and which of the three */
static int called = -1, called_at = -1;
static void title(void)
{
	int best = 0, far = 99, i, x, y, n;

	if (L.p.poi >= CC_SIREN) closer(L.p.poi, 10, 2 * VIEW_UP, &best, &far);
	if (L.s.stands) closer(CCM_BEING + L.s.being, 2 * ((L.s.stands - 1) % VIEW_W), 2 * ((L.s.stands - 1) / VIEW_W), &best, &far);
	if (L.s.hunt && L.s.hunt_at != CC_BEHIND) closer(CCM_BEING + L.s.being, L.s.hunt_at & 15, L.s.hunt_at >> 4, &best, &far);
	for (i = 0; (n = convoy(i, &x, &y)) != 0; i++) closer(CCM_BEING + n, x / 8, y / 8, &best, &far);
	for (i = 0; i < (L.s.wampiurs & 3); i++)
		closer(L.p.kind == CC_ROOF ? CCM_SPACE : CCM_WAMPIUR, wamp_x[i], wamp_y[i], &best, &far);
	for (i = 0; corner && i < 3; i++)
		closer(FOLK_NAME + i, 2 * ((corner - 1) % VIEW_W + i), 2 * ((corner - 1) / VIEW_W), &best, &far);
	if (best == called && called_at == L.s.place) return;	/* the card is read once for each */
	called = best; called_at = L.s.place;
	memset(name, 0, sizeof name);
	if (best >= FOLK_NAME) strcpy(name, folk.name[best - FOLK_NAME]);
	else if (best) call(best);
	else if (!CC_POSTED(&L.p)) cc_name(L.world, &L.w, L.p.name, name);
}

static void draw(int being)
{
	int x, y, n, sky;

	title();
	sky = 7 - view_top(hy);		/* where the first row is */
	gui_clear();
	gui_title(name);
	for (y = 0; y < view_h; y++)
		for (x = 0; x < VIEW_W && sky + 16 * y > -9 && sky + 16 * y < 56; x++)
			loti_tile(picture(x, y), 16 * x, sky + 16 * y);
	if (CC_POSTED(&L.p)) loti_tile(V_POST, 16 * ((VIEW_POST - 1) % VIEW_W), sky + 16 * ((VIEW_POST - 1) / VIEW_W));
	for (x = 0; corner && x < 3; x++)
		loti_tile(V_FOLK + folk.look[x], 16 * ((corner - 1) % VIEW_W + x), sky + 16 * ((corner - 1) / VIEW_W));
	if (L.s.stands) {
		x = (L.s.stands - 1) % VIEW_W; y = (L.s.stands - 1) / VIEW_W;
		loti_being(L.s.being, 16 * x, sky + 16 * y, 1, 2 * x > hx);
	}
	if (drives == CC_WAGON) {
		n = drive_dir == CC_E || drive_dir == CC_W ? SPRITE_BEINGS + CC_WAGON : SPRITE_FRONT;
		tail(&x, &y);
		loti_sprite(n, x, sky + y, 1, 0);
		loti_sprite(n, drive_x, sky + drive_y, 1, 0);
	} else if (drives)
		for (n = 0; convoy(n, &x, &y); n++) loti_being(convoy(n, &x, &y), x, sky + y, 1, drive_dir == CC_W);
	if (lights && !drives) {		/* it comes from there */
		x = drive_dir == CC_E ? 0 : drive_dir == CC_W ? GUI_W - 3 : 58;
		y = drive_dir == CC_S ? 7 : drive_dir == CC_N ? 52 : 26;
		n = drive_dir == CC_E || drive_dir == CC_W;
		gui_fill(x, y, x + 2, y + 2, 1);
		gui_fill(x + (n ? 0 : 9), y + (n ? 9 : 0), x + (n ? 2 : 11), y + (n ? 11 : 2), 1);
	}
	if (L.s.hunt && L.s.hunt_at != CC_BEHIND)
		loti_being(L.s.being, 8 * (L.s.hunt_at & 15), sky + 8 * (L.s.hunt_at >> 4), 1,
			    (L.s.hunt_at & 15) > hx);
	for (n = 0; n < (L.s.wampiurs & 3); n++)
		loti_sprite(SPRITE_WAMPIUR + (L.p.kind == CC_ROOF), 8 * wamp_x[n], sky + 8 * wamp_y[n], 1, wamp_x[n] < hx);
	/* before the barrier, not in it */
	x = hx >= 7 ? 32 : L.p.look == CC_BORDER ? 48 : 80;
	y = view_h == VIEW_H ? 24 : sky + 8 * hy;
	if (face != CC_BEHIND) { x = 8 * (face & 15); y = sky + 8 * (face >> 4); }
	if (being >= 0) loti_being(being, x, y, 1, face != CC_BEHIND ? x > 8 * hx : hx >= 7);
	loti_sprite(step, 8 * hx, sky + 8 * hy, 1, left);
	if (drives || view_h > VIEW_H) gui_title(name);	/* they come in under it */
	if (view_h > VIEW_H) gui_fill(0, 7 + 16 * VIEW_H, GUI_W - 1, 7 + 16 * VIEW_H, 0);
	ways(1);
	blinks += blinks & 1;		/* the last blink leaves them on */
	loti_status();
	gui_flush();
}

static const char *whom;		/* who is talking to him, or 0 */

static void say(int n, int being)
{
	draw(being);
	loti_say(n, text);
	if (text[0]) loti_popup(whom, text);
	draw(being);
}

/* Loti and somebody face to face: a cat or a person who came up to him, or one
 * he walked into. */
static void meet(int n)
{
	CcBeing b;
	PieceEnv e;
	int k;

	if (n < 0 || !cc_being(L.beings, n & 0xFF, &b)) return;
	strcat(strcpy(who, b.name[0] >= 'a' ? "A " : ""), b.name);
	(void) loti_met(CCM_BEING + (n & 0xFF));
	if (n & CC_PASSED) {
		if (n & CC_LURED) { say(SAY_CAP_LURED, n & 0xFF); return; }
		draw(n & 0xFF);
		loti_popup(who, L.s.favour == CCF_UNSEEN ? "It looks right through you." :
			"Sparks! It turns away.");
		return;
	}
	if ((n & 0xFF) == CC_LOST) {		/* he does not know where he is */
		k = cc_roll(&L.s, 5);
		if (k == 5 && L.s.pebbles < 0xFFFF) L.s.pebbles++;
		say(SAY_LOST_1 + k - 1, CC_LOST);
		return;
	}
	if (b.flags & CCB_FRIEND) {
		L.s.being = (uint8_t) n;
		scene(CCS_TALK);
	}
	if (CC_IS_CORE(&L.s, &L.p)) { say(SAY_MIRROR_CORE, n); return; }
	/* what makes no sense is hard to fight */
	if (b.flags & CCB_COMES && L.s.absurd && cc_roll(&L.s, 10) <= L.s.absurd) {
		say(SAY_ABSURD_PASS, n);
		return;
	}
	/* a person in the way, and the mole's trumpet */
	if (CC_PERSON(b.flags) && CC_CAN_TOOT(&L.s)) {
		draw(n);
		loti_say(SAY_TRUMPET_ASKS, text);
		if (loti_ask(text) == 1 && cc_trumpet(&L.s)) {
			cc_mark(L.graph, L.s.place, CCG_CLEAR);
			say(SAY_TRUMPET_TUNE, n);
			return;
		}
	}
	/* or somebody who owes Loti a favour */
	if (L.s.known & CCK_ALLY && CC_PERSON(b.flags)) {
		draw(n);
		loti_popup(who, "It is in your way.");
		L.s.known &= (uint8_t) ~CCK_ALLY;
		cc_mark(L.graph, L.s.place, CCG_CLEAR);
		say(SAY_LUCE_HELPS, CC_LUCE);
		return;
	}
	memset(&e, 0, sizeof e);
	e.s = &L.s; e.roll = cc_roll; e.being = b.flags; e.event = PE_MEET;
	e.arg = face != CC_BEHIND;		/* it ran after him */
	piece_place(&L.f, &piece, &e, L.s.place);
	draw(n);
	if (e.say) loti_say(e.say, text);
	loti_popup(who, e.say ? text : b.flags & CCB_COMES ? "It is in your way." :
		"You walked right into it.");
	if (!(e.what & PW_PASS)) scene(CCS_FIGHT);
}

/* The being at L.s.stands takes its place. */
static void waits(void)
{
	uint8_t *t;

	if (!L.s.stands) return;
	if (L.s.stands > VIEW_W * view_h) { L.s.stands = 0; return; }
	t = &view[(L.s.stands - 1) / VIEW_W][(L.s.stands - 1) % VIEW_W];
	under = *t;
	*t = V_WAITS;
}

/* Would the vehicle at vx, vy be where Loti's feet at x, y are? */
static int run_over(int vx, int vy, int x, int y)
{
	return 8 * x < vx + 16 && vx < 8 * x + 16 && 8 * y + 8 < vy + 16 && vy < 8 * y + 16;
}

/* Would any of those who drive here be there, n pixels on? */
static int blocked(int n)
{
	int i, x, y;

	for (i = 0; convoy(i, &x, &y); i++) {
		roll_on(drive_dir, n, &x, &y);
		if (run_over(x, y, hx, hy)) return 1;
	}
	return 0;
}

static int in_view(int x, int y)
{
	return x > -16 && x < GUI_W && y > -16 && y < 16 * view_h;
}

/* May something drive out the way dir?  It comes in at the other end; when that
 * is closed it starts in the middle, and before Loti when he is on its way. */
static int road(int dir)
{
	int along = dir == CC_E || dir == CC_W, x, y;

	if (L.p.out[dir] == CC_NONE || (view_h > VIEW_H && view_round(L.s.place))) return 0;
	drive_x = 56; drive_y = 8 * VIEW_MID;
	if (along ? hy >= VIEW_MID - 1 - (view_h > VIEW_H) && hy <= VIEW_MID + (view_h > VIEW_H) : hx > 5 && hx < 9) {
		drive_x = along ? 8 * hx : 56; drive_y = along ? 8 * VIEW_MID : 8 * hy;
		roll_on(dir, 24, &drive_x, &drive_y);
		if (!in_view(drive_x, drive_y)) return 0;
	} else if (L.p.out[dir ^ 2] != CC_NONE)
		roll_on(dir ^ 2, along ? 72 : 16 * view_h - 8 * VIEW_MID, &drive_x, &drive_y);
	/* all of its way has to be free */
	for (x = drive_x, y = drive_y; in_view(x, y); roll_on(dir, 8, &x, &y))
		if (x >= 0 && x <= GUI_W - 16 && y >= 0 && y <= 16 * (view_h - 1) &&
		    (view[y / 16][x / 16] >= V_SOLID || view[(y + 15) / 16][(x + 15) / 16] >= V_SOLID))
			return 0;
	return 1;
}

/* Two vehicles of three are on their way somewhere, if a road is open.  0: this
 * one stands. */
static int drive(int being)
{
	CcBeing b;
	int i, d;

	if (!cc_being(L.beings, (unsigned) being, &b) || !CC_DRIVES(b.flags) ||
	    CC_ON_BRIDGE(&L.p) || cc_roll(&L.s, 3) == 1) return 0;
	d = cc_roll(&L.s, 4);
	for (i = 0; i < 4; i++) {
		drive_dir = (d + i) % 4;
		if (!road(drive_dir)) continue;
		drives = being;
		gang = police = 0;
		/* a gang needs room behind it: only on a road that goes through */
		if (being == CC_SCOOTER && !in_view(drive_x, drive_y)) {
			gang = cc_roll(&L.s, 3) - 1;
			police = L.s.posted & CCL_TOLD || (!(L.s.posted & CCL_LIED) && cc_roll(&L.s, 2) == 1);
		}
		turned = 0;
		drive_due = 0;
		return 1;
	}
	return 0;
}

/* Who stands about here, and is it one of the silent streets? */
static void crowd(void)
{
	int fd = open(loti_data("folk"), O_RDONLY);

	area = CCA_NOWHERE; group = -1; corner = 0;
	if (fd < 0) return;
	area = cc_area(fd, &L.s, L.s.place, &group);
	if (group >= 0 && cc_folk(fd, group, &folk)) corner = view_folk(&L.p, L.s.place, view);
	close(fd);
	if (corner && !view_free(view, hx, hy)) view_enter(-1, &hx, &hy);	/* he has shouted */
}

/* Loti walks into one of them: 1, and the next thing is said, whoever says it. */
static int chat(int dir)
{
	CcFolkLine l;
	int i, fd;

	for (i = 0; corner && i < 3 && !view_touch(corner + i, hx, hy, dir); i++) ;
	if (!corner || i == 3 || (fd = open(loti_data("folk"), O_RDONLY)) < 0) return 0;
	i = cc_folk_line(fd, group, said, &l);
	close(fd);
	if (!i || l.who > 2) return 0;
	(void) loti_met(CCM_FOLK);
	draw(-1);
	if (said == 0 && L.s.letter & CCL_SHOUTED && group % 3 == 0) loti_say(SAY_FOLK_HEARD + group / 3 % 3, text);
	else strcpy(text, l.text);
	said = (said + 1) % CC_FOLK_LINES;
	loti_popup(folk.name[l.who], text);
	return 1;
}

static void look(void)
{
	CcPlace q;
	int below = 0;

	blinks = BLINKS;
	lights = 0; train_due = 0;
	loti_place();
	trains = L.p.look == CC_RAILWAY ? TRAINS : 0;
	L.p.poi = (uint8_t) cc_poi(&L.s, &L.p);
	if (L.p.out[CC_V] != CC_NONE && cc_place(L.world, &L.w, L.p.out[CC_V], &q))
		below = q.kind;
	view_make(&L.p, L.s.place, below, view);
	crowd();
	waits();
	called = -1;
	trades = 0;
	if (L.p.poi >= CC_FURMAN && L.p.poi <= CC_UNIQUE) {
		int fd = open(loti_data("trades"), O_RDONLY);	/* few places need it */

		if (fd >= 0) { trades = cc_trades(fd, L.p.poi, trade); close(fd); }
	}
}

/* His life is over: he wakes up at home. */
static void home(int tale)
{
	cc_home(&L.s, &L.w);
	L.s.tale = (uint8_t) tale;
	loti_scene(CCS_TALE);
}

/* What a place gives: the next of three levels from lo on, or anything. */
static int gift(int lo)
{
	int n;

	for (n = lo; lo && n < lo + 3; n++) if (!cc_owns(&L.s, n)) return n;
	return loti_fresh(1, CC_GIFTS);
}

/* Loti gets what the pieces promised him, before anybody speaks of it: on the
 * phone the game can end at any message. */
static int got;

static void take(PieceEnv *e)
{
	int n;

	if (!(e->what & PW_GIFT)) return;
	e->what &= (uint8_t) ~PW_GIFT;
	if ((n = gift(e->arg)) == 0) return;
	cc_give(&L.s, n);
	got = n;
}

/* And this is what it was. */
static void given(void)
{
	int n = got;

	if (n == 0) return;
	got = 0;
	loti_given(n);
	draw(-1);
}

/* The pieces of this place hear of e, and Loti answers when one asks. */
static void happen(PieceEnv *e)
{
	e->trade = trade;
	e->trades = (uint8_t) trades;
	piece_place(&L.f, &piece, e, L.s.place);
	if (!(e->what & PW_ASK)) { take(e); return; }
	if (trades && trade[e->thing].take < CCI_KINDS)
		sprintf(text, "Give this away: %s?|< yes|> no", loti_things[trade[e->thing].take]);
	else loti_say(e->say, text);
	e->arg = (uint8_t) loti_asks(whom, text);
	e->what = e->say = 0;
	if (e->arg) piece_place(&L.f, &piece, e, L.s.place);
	take(e);
}

/* One who has more to say than fits goes on (Merry Romek). */
static void more(PieceEnv *e)
{
	int n;

	/* five verses, or five floors and the end: on a card that forgets he would
	 * begin for ever */
	for (n = 0; e->what & PW_MORE && n < 5; n++) {
		e->event = PE_THING;
		e->what = e->arg = 0;
		e->say = 0;
		happen(e);			/* he may ask again */
		if (e->say) say(e->say, -1);
	}
}

static void attack(int n)
{
	CcBeing b;

	if (!cc_being(L.beings, (unsigned) n, &b)) return;
	L.s.being = (uint8_t) n;
	L.s.stands = 0;
	L.s.foe_hp = b.hp;
	if (n == CC_PAFNUCY && !view_near(10, 2 * VIEW_UP, hx, hy)) {	/* Loti has a chance to run */
		L.s.hunt = CC_CHASE;
		L.s.hunt_at = (uint8_t) (10 | 2 * VIEW_UP << 4);
		hunt_run = 0; hunt_due = 0; hunt_wait = 600; hunt_dir = -1;
		look();				/* his corner is empty */
		draw(-1);
		return;
	}
	scene(CCS_FIGHT);
}

/* The cracked megaphone up on a roof: a skill in use goes off for nothing. */
static void echo(void)
{
	int i, n = 0, cost;

	for (i = 0; i < CC_USED; i++) n += L.s.worn[i] != 0;
	if (n == 0) return;
	n = cc_roll(&L.s, n);
	for (i = 0; i < CC_USED; i++) if (L.s.worn[i] && --n == 0) break;
	if (!piece_head(L.f.reg, L.s.worn[i], &piece)) return;
	cost = CC_COST(&L.s, piece.h.cost);
	if (cost == 0 || cost > L.s.mp) return;		/* nothing to wake */
	L.s.mp = (uint8_t) (L.s.mp - cost);
	say(SAY_ECHO, -1);
}

/* Does something he has on keep the roofs quiet? */
static int hush(void)
{
	PieceEnv e;

	memset(&e, 0, sizeof e);
	e.s = &L.s; e.roll = cc_roll; e.event = PE_FLY;
	piece_loti(&L.f, &piece, &e);
	return e.what & PW_PASS;
}

/* Being n runs after Loti, who came the way dir: from another side when there is
 * one, else from behind. */
static void hunt(int n, int dir)
{
	int i, d, x, y;

	L.s.being = (uint8_t) n;
	L.s.hunt = CC_CHASE;
	L.s.hunt_at = CC_BEHIND;
	hunt_run = 0; hunt_due = 0; hunt_wait = 1200; hunt_dir = dir;
	if (n == CC_UTOPIEC) {			/* out of the water */
		L.s.hunt_at = 12 | 2 << 4;
		if (!view_near(12, 2, hx, hy) && view_free(view, 12, 2)) { hunt_wait = 900; return; }
		L.s.hunt_at = CC_BEHIND;
	}
	d = cc_roll(&L.s, 4);
	for (i = 0; i < 4; i++, d++) {
		d &= 3;
		if (L.p.out[d] == CC_NONE || (dir >= 0 && dir < CC_V && d == (dir ^ 2))) continue;
		view_enter(d ^ 2, &x, &y);
		if (!view_free(view, x, y) || view_near(x, y, hx, hy)) continue;
		L.s.hunt_at = (uint8_t) (x | y << 4);
		hunt_wait = 600;
		return;
	}
}

/* It takes a step, or comes in where Loti did. */
static void prowl(void)
{
	int x = L.s.hunt_at & 15, y = L.s.hunt_at >> 4, d = hunt_dir;

	hunt_wait = HUNT_MS;
	if (L.s.hunt_at == CC_BEHIND) {
		if (d < 0) for (d = 0; d < CC_V && L.p.out[d ^ 2] == CC_NONE; d++) ;
		view_enter(d, &x, &y);
		if (!view_free(view, x, y)) { L.s.hunt = 0; return; }
		hunt_wait = 2 * HUNT_MS;
	} else if (!view_hunt(view, &x, &y, hx, hy)) { L.s.hunt = 0; return; }
	else if (++hunt_run >= HUNT_RUN) { hunt_run = 0; hunt_wait = HUNT_REST; }
	L.s.hunt_at = (uint8_t) (x | y << 4);
}

static int caught(void)
{
	return L.s.hunt && L.s.hunt_at != CC_BEHIND && view_near(L.s.hunt_at & 15, L.s.hunt_at >> 4, hx, hy);
}

/* The Wampiurs take their places, away from Loti.  Who is unseen by the living
 * or can pay for a skill that hides him is not noticed. */
static void flock(void)
{
	int i;

	for (i = 0; i < 3; i++) {
		wamp_x[i] = hx < 8 ? 14 - i % 2 : i % 2;
		wamp_y[i] = i == 0 ? 0 : i == 1 ? 4 : 2;
	}
	wamp_due = 0;
	if (L.s.favour == CCF_UNSEEN) L.s.wampiurs |= CC_HIDDEN;
	for (i = 0; i < CC_USED && !(L.s.wampiurs & CC_HIDDEN); i++) {
		int n = L.s.worn[i], cost;

		if (n < CC_HIDES || n >= CC_HIDES + 3 || !piece_head(L.f.reg, n, &piece)) continue;
		cost = CC_COST(&L.s, piece.h.cost);
		if (cost > L.s.mp) continue;
		L.s.mp = (uint8_t) (L.s.mp - cost);
		L.s.wampiurs |= CC_HIDDEN;
	}
}

/* One of them has him.  Nobody beats a Wampiur. */
static void bitten(void)
{
	int n = L.s.wampiurs & 3, i;

	L.s.wampiurs = 0;
	if (L.s.immortal) { say(SAY_WAMP_IMMORTAL, -1); return; }
	if (L.s.pack[CCI_WINE] >= n && !CC_FROZEN(&L.s, CCI_WINE)) {
		for (i = 0; i < n; i++) (void) CC_TAKE(&L.s, CCI_WINE);
		say(SAY_WAMP_WINE, -1);
		return;
	}
	L.s.wampiurs = (uint8_t) n;		/* the phone may end at the message */
	say(SAY_WAMP_DEAD, -1);
	L.s.wampiurs = 0;
	home(CCT_DOWN);
}

/* Each comes nearer by a step; 1: one of them touches Loti. */
static int swoop(int move)
{
	int i, j, x, y, dx, dy, got_him = 0;

	for (i = 0; i < (L.s.wampiurs & 3); i++) {
		x = wamp_x[i]; y = wamp_y[i];
		dx = hx - x; dy = hy - y;
		if (move) {
			if ((dx < 0 ? -dx : dx) >= (dy < 0 ? -dy : dy)) x += dx > 0 ? 1 : -1;
			else y += dy > 0 ? 1 : -1;
			for (j = 0; j < (L.s.wampiurs & 3); j++)
				if (j != i && wamp_x[j] == x && wamp_y[j] == y) break;
			if (j == (L.s.wampiurs & 3)) { wamp_x[i] = x; wamp_y[i] = y; }
			dx = hx - wamp_x[i]; dy = hy - wamp_y[i];
		}
		if (dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1) got_him = 1;
	}
	return got_him;
}

/* Loti has come to a place, the way dir. */
static void arrive(int dir)
{
	PieceEnv e;
	int marks, n, falls = 0, quiet, blind;

	for (;;) {
		drives = 0;
		said = 0;
		n = area;			/* where he comes from */
		LOTI_TOUCH_FRESH();
		look();
		view_enter(dir, &hx, &hy);
		if (!view_free(view, hx, hy)) view_enter(-1, &hx, &hy);	/* from Praga */
		marks = cc_marks(L.graph, L.s.place);
		cc_mark(L.graph, L.s.place, CCG_SEEN);
		draw(-1);
		memset(&e, 0, sizeof e);
		e.s = &L.s; e.roll = cc_roll; e.event = PE_ENTER;
		if (L.s.venom) {
			if (cc_venom(&L.s)) home(CCT_VENOM);
			draw(-1);
		}
		if (L.s.straw & CCZ_OUT) {
			L.s.straw &= (uint8_t) ~CCZ_OUT;
			say(SAY_ZEAL_OUT, -1);
		}
		quiet = L.p.kind == CC_ROOF && hush();
		if (L.p.kind == CC_ROOF && dir == CC_V && !quiet && L.s.pack[CCI_MEGAPHONE] &&
		    !CC_FROZEN(&L.s, CCI_MEGAPHONE)) echo();
		if (L.p.kind == CC_ROOF && dir == CC_V && !quiet && cc_hum(&L.s)) say(SAY_HUM, -1);
		happen(&e);
		if (area == CCA_SILENT && dir >= 0) {
			if (L.s.hunt) { L.s.hunt = 0; say(SAY_HUSH_STOP, -1); }
			else if (n != CCA_SILENT) say(SAY_HUSH_IN, -1);
			else if (!e.say && L.s.steps % 3 == 0) e.say = (uint16_t) (SAY_HUSH_IN2 + L.s.steps / 3 % 3);
		}
		if (e.say) say(e.say, -1);
		more(&e);
		if (e.what & PW_FIGHT) attack(e.being);	/* the place itself */
		given();
		if (!(e.what & PW_FALL) || falls++ || !cc_go(&L.s, &L.p, CC_V)) break;
		dir = CC_V;
	}
	blind = L.s.radek & CCK_STEPS && dir >= 0;	/* Radek's art: others are none of his business */
	if (blind) {
		L.s.radek--; L.s.hunt = 0;
		if (!(L.s.radek & CCK_STEPS)) say(SAY_RADEK_OVER, -1);
	}
	if (area == CCA_SILENT) { draw(-1); return; }	/* nobody comes, and nothing drives */
	if (L.p.kind == CC_VAULT && !(L.s.quest & CCQ_APPLE)) {
		L.s.quest |= CCQ_APPLE;
		L.s.tale = CCT_APPLE;
		scene(CCS_TALE);
	}
	if (L.s.place == L.w.forge && cc_sparks(&L.s)) say(SAY_SPARKS, -1);
	if (L.s.place == L.w.forge && !(L.s.quest & CCQ_DONE)) {
		if (!(L.s.quest & CCQ_APPLE)) { say(SAY_FORGE, -1); return; }
		L.s.quest |= CCQ_DONE;
		L.s.tale = CCT_END;
		scene(CCS_TALE);
	}
	if (blind) { draw(-1); return; }
	if ((L.p.kind == CC_SEWER || L.p.kind == CC_ROOF) && !L.p.poi && !L.s.hunt &&
	    L.s.steps >= 100 && cc_roll(&L.s, 23) == 1) {
		L.s.wampiurs = (uint8_t) (L.p.kind == CC_ROOF ? 1 : 1 + cc_roll(&L.s, 2));
		flock();
		(void) loti_met(L.p.kind == CC_ROOF ? CCM_SPACE : CCM_WAMPIUR);
		say(L.s.wampiurs & CC_HIDDEN ? SAY_WAMP_BLIND : L.s.angel == CCG_NOSTALGIA ? SAY_WAMP_CALM :
		    L.p.kind == CC_ROOF ? SAY_WAMP_ROOF : SAY_WAMP_SEWER, -1);
		return;
	}
	if (e.say == 0 && (n = cc_pebble(&L.s, &L.p)) != 0) {
		draw(-1);
		loti_say(SAY_PEBBLE1 + n - 1, text);
		loti_popup("A pebble!", text);
	}
	if (L.s.place != L.w.home && L.s.place != L.w.forge && !quiet) {
		CcBeing b;

		if (L.s.hunt) { draw(-1); return; }	/* one at a time */
		n = cc_meet(&L.s, L.beings, &L.p, marks);
		if (n >= 0 && !(n & CC_PASSED) && cc_being(L.beings, n & 0xFF, &b)) {
			if (drive(n & 0xFF)) { draw(-1); return; }
			/* with Nostalgia nobody begins, no cat troubles a secret, and a calm one sits */
			if (L.s.angel != CCG_NOSTALGIA && !(b.flags & CCB_TEMPER && piece_calm(&L.f, L.s.place)) &&
			    (b.flags & CCB_COMES ?
			    CC_PERSON(b.flags) ? !(L.s.posted & CCL_TOLD) : CC_END(&L.s) != CCE_SECRET :
			    b.flags & CCB_SPRINGS && (CC_END(&L.s) == CCE_JOKE || cc_roll(&L.s, 3) == 1))) {
				hunt(n & 0xFF, dir);
				draw(-1);
				return;
			}
			L.s.stands = (uint8_t) view_spot(&L.p, view, hx, hy, (unsigned) cc_roll(&L.s, 2 * VIEW_W));
			waits();
		} else meet(n);
	}
	draw(-1);
}

/* The train has Loti: it does not fight, it goes on, and he is by the wall. */
static void hit(void)
{
	int n = 4 + cc_roll(&L.s, 6);

	drives = 0;
	if (L.s.hp <= n && !L.s.immortal) home(CCT_DOWN);
	L.s.hp = (uint8_t) (L.s.hp > n ? L.s.hp - n : 1);
	if (drive_dir == CC_E || drive_dir == CC_W) hy = view_free(view, hx, 4) ? 4 : 0;
	else hx = view_free(view, 4, hy) ? 4 : 10;
	L.s.hx = (uint8_t) hx; L.s.hy = (uint8_t) hy;
	say(SAY_METRO_HIT, -1);
}

/* Loti walks into what drives here: 1, and it is gone after that. */
static int crash(int dir)
{
	CcBeing b;
	int n = drives, x, y, i;

	x = drive_x; y = drive_y;
	for (i = 1; i <= gang + police && !run_over(x, y, hx + (dir == CC_E) - (dir == CC_W),
						    hy + (dir == CC_S) - (dir == CC_N)); i++) n = convoy(i, &x, &y);
	if (n == CC_WAGON && !run_over(x, y, hx + (dir == CC_E) - (dir == CC_W),
				       hy + (dir == CC_S) - (dir == CC_N))) tail(&x, &y);
	if (!n || !run_over(x, y, hx + (dir == CC_E) - (dir == CC_W),
			    hy + (dir == CC_S) - (dir == CC_N)) ||
	    !cc_being(L.beings, (unsigned) n, &b)) return 0;
	if (n == CC_WAGON) { hit(); return 1; }
	drives = 0;
	L.s.being = (uint8_t) n;
	L.s.foe_hp = (uint8_t) (CC_RIDES(n) ? drive_dir + 1 : b.hp);	/* which way they ride */
	meet(n | cc_pass(&L.s, &b));
	return 1;
}

/* Loti walks into the being that waits here: 1, and it is gone after that. */
static int bump(int dir)
{
	CcBeing b;

	if (!view_touch(L.s.stands, hx, hy, dir) || !cc_being(L.beings, L.s.being, &b)) return 0;
	view[(L.s.stands - 1) / VIEW_W][(L.s.stands - 1) % VIEW_W] = (uint8_t) under;
	L.s.stands = 0;
	L.s.foe_hp = b.hp;
	meet(L.s.being | cc_pass(&L.s, &b));
	return 1;
}

/* Loti walks into the one who lives here (view_make puts them at VIEW_HOME,
 * and those who need more room right of it too). */
static void poke(int dir)
{
	int x = hx + (dir == CC_E) - (dir == CC_W);
	int y = hy + (dir == CC_S) - (dir == CC_N);
	unsigned was = L.s.place;
	PieceEnv e;

	if (L.p.poi < CC_SIREN || y < 0 || (y + 1) / 2 != VIEW_UP || x < 9 || x > (view[VIEW_UP][6] >= V_SIREN && !V_PLAIN(view[VIEW_UP][6]) ? 13 : 11)) return;
	if (L.p.poi == CC_REMOTE) {	/* no piece knows where it lies */
		L.s.cab |= CCX_BLIP | CCX_REMOTE;
		look();
		say(SAY_REMOTE, -1);
		return;
	}
	whom = L.p.poi == CC_BATPIT ? (char *) 0 : loti_met(L.p.poi);	/* she is inside */
	/* a pigeon says its own name, and the neighbours have too many */
	if (L.p.poi == CC_PIGEON || L.p.poi == CC_PIGEON2 || (L.p.poi >= CC_NEIGH && L.p.poi != CC_RADEK)) whom = (char *) 0;
	memset(&e, 0, sizeof e);
	e.s = &L.s; e.roll = cc_roll; e.event = PE_THING;
	happen(&e);
	if (e.say == SAY_SHIP_FABULOUS) {	/* what is inside nobody sees */
		gui_clear();
		gui_fill(0, 0, GUI_W - 1, GUI_H - 1, 1);
		gui_flush();
		sleep(2);
	}
	if (L.s.place != was) {		/* the secret tram: what drove here stays */
		cc_moved(&L.s);
		drives = 0;
	}
	look();				/* it may have changed */
	if (e.say) say(e.say, -1);
	if (L.s.place != was) { arrive(-1); return; }	/* the secret tram, the others, the booth */
	if (e.what & PW_MORE) {
		more(&e);
		look();			/* the bear goes with his last word */
	}
	given();
	if (e.what & PW_FIGHT) attack(e.being);
	if (e.what & PW_SCENE) scene(e.arg);
	if (e.what & PW_RIDE && cc_go(&L.s, &L.p, e.arg)) arrive(e.arg);
}

static void leave(int dir)
{
	int who = L.s.being, left_on = L.s.hunt, far = 0;
	CcBeing b;
	CcPlace q;

	if (left_on && L.s.hunt_at != CC_BEHIND) {
		far = (L.s.hunt_at & 15) - hx;
		if (far < 0) far = -far;
	}
	cc_mark(L.graph, L.s.place, 1U << dir);
	if (!cc_go(&L.s, &L.p, dir)) return;
	/* not down a ladder, not to where it never is, not home */
	if (left_on > 1 && dir != CC_V && L.s.place != L.w.home && L.s.place != L.w.forge &&
	    cc_being(L.beings, (unsigned) who, &b) && cc_place(L.world, &L.w, L.s.place, &q) &&
	    b.where >> q.kind & 1 && (q.poi != CC_HOLE || L.s.haunt & CCG_DRILL)) {
		L.s.hunt = (uint8_t) (left_on - 1);
		L.s.being = (uint8_t) who;
		L.s.hunt_at = CC_BEHIND;
		hunt_run = 0; hunt_due = 0; hunt_dir = dir;
		hunt_wait = 300 + far * HUNT_MS;
	}
	arrive(dir);
}

/* The guard on the bridge: 1 when Loti walks into his booth or his barrier.
 * With the mossy passport he goes on to Praga; back nobody asks. */
static int guard(int dir)
{
	if (L.p.look != CC_BORDER || !(view_touch(VIEW_BOOTH, hx, hy, dir) ||
	    view_touch(VIEW_BARRIER, hx, hy, dir))) return 0;
	draw(-1);
	loti_say(L.s.pack[CCI_PASSPORT] ? SAY_BORDER_MOSS : SAY_BORDER, text);
	loti_popup("Border control", text);
	if (L.s.pack[CCI_PASSPORT]) leave(CC_E);
	return 1;
}

/* The post: which street each way out is. */
static int post(int dir)
{
	uint16_t way[4];
	char street[CC_NAME];
	CcExtra extra[CC_EXTRAS];
	int i, k, d, y = 10, more, sel = -1, tall, first;

	if (!CC_POSTED(&L.p) || !view_touch(VIEW_POST, hx, hy, dir)) return 0;
	(void) cc_ways(L.world, &L.w, L.s.place, way);
	more = cc_extra(L.world, &L.w, L.s.place, extra);
	tall = more > 1 ? 7 : more ? 9 : 11;
	draw(-1);
	gui_fill(4, 7, GUI_W - 5, 55, 0);
	gui_frame(4, 7, GUI_W - 5, 55);
	for (i = 0; i < 4; i++) {
		d = "\0\3\1\2"[i];		/* as they lie on the picture, from its top */
		if (way[d] == CC_NONE || !cc_name(L.world, &L.w, way[d], street)) continue;
		arrow(d, d == CC_W ? 11 : d == CC_E ? 16 : 13, y + (d == CC_N ? 2 : d == CC_S ? 7 : 5));
		gui_text(23, y + 2, street, 0);
		y += tall;
	}
	first = y + 1;
	loti_settle();			/* he may still be walking against it */
	do {				/* the streets with no side of the screen: from here */
		for (i = 0; i < more; i++) {
			(void) cc_name(L.world, &L.w, extra[i].name, street);
			gui_fill(6, first + i * tall, GUI_W - 7, first + i * tall + 6, i == sel);
			gui_text(13, first + i * tall + 1, "+", i == sel);
			gui_text(23, first + i * tall + 1, street, i == sel);
		}
		gui_fill(0, 56, GUI_W - 1, GUI_H - 1, 0);
		loti_say(sel >= 0 ? SAY_POST_GO : more ? SAY_POST_MORE : SAY_POST_KEYS, text);
		gui_center(57, text, 0);
		gui_flush();
		if (more) { LOTI_TOUCH_LIST(first, tall, more, GUI_W, &sel, 0, more, 1, 0); }
		else { LOTI_TOUCH(TOUCH_OK); }
		k = loti_key(KEY_OK | KEY_BACK | KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT, 0);
		if (k == KEY_DOWN && sel < more - 1) { sel++; continue; }
		if (k == KEY_UP && sel >= 0) { sel--; continue; }
		if (k == KEY_DOWN && more) continue;
		break;
	} while (1);
	LOTI_TOUCH(TOUCH_BEFORE);
	if (k == KEY_OK && sel < 0) scene(CCS_PLAN);
	if (k == KEY_OK) {		/* like a stair, but in the street */
		L.p.out[CC_V] = extra[sel].to;
		if (cc_go(&L.s, &L.p, CC_V)) arrive(-1);
	}
	return 1;
}

/* The next key.  What drives moves on meanwhile; it brakes for Loti, and then
 * only a key can change anything.  The ways out blink for a while; after that
 * nothing wakes the processor until a key does. */
static int key(void)
{
	struct tms t;
	long now, pace;
	int k, x, y;

again:
	while (L.s.wampiurs && !(L.s.wampiurs & CC_HIDDEN)) {
		if (swoop(0)) { bitten(); continue; }
		if (L.s.angel == CCG_NOSTALGIA) break;	/* they do not begin */
		now = (long) times(&t);
		if (wamp_due == 0) wamp_due = now + CLK_TCK;
		if (now < wamp_due) {
			k = loti_rest(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT,
				      (int) ((wamp_due - now) * 1000 / CLK_TCK) + 1);
			if (k) return k;
			continue;
		}
		swoop(1);
		wamp_due = now + WAMP_MS * CLK_TCK / 1000;
		draw(-1);
	}
	while (L.s.hunt) {
		if (caught()) return 0;
		now = (long) times(&t);
		if (hunt_due == 0) hunt_due = now + (long) hunt_wait * CLK_TCK / 1000;
		if (now < hunt_due) {
			k = loti_rest(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT,
				      (int) ((hunt_due - now) * 1000 / CLK_TCK) + 1);
			if (k) return k;
			continue;
		}
		prowl();
		hunt_due = now + (long) hunt_wait * CLK_TCK / 1000;
		draw(-1);
	}
	while (drives) {
		x = drive_x; y = drive_y;
		roll_on(drive_dir, 4, &x, &y);
		if (drives == CC_WAGON) {
			roll_on(drive_dir, 4, &x, &y);
			k = run_over(x, y, hx, hy) || run_over(drive_x, drive_y, hx, hy);
		} else if (blocked(4)) break;
		else k = 0;
		if (drives == CC_SCOOTER) {
			if (!blocked(8)) roll_on(drive_dir, 4, &x, &y);
		} else if (drives == CC_COURIER) {	/* twice as fast, and brakes as well */
			roll_on(drive_dir, 4, &x, &y);
			if (run_over(x, y, hx, hy)) roll_on(drive_dir, -4, &x, &y);
		}
		pace = drives == CC_CARGO || drives == CC_WALKER || drives == CC_OFFICER ? 2 * DRIVE_MS : DRIVE_MS;
		now = (long) times(&t);
		if (drive_due == 0) drive_due = now + pace * CLK_TCK / 1000;
		if (now < drive_due) {
			k = loti_rest(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT,
				      (int) ((drive_due - now) * 1000 / CLK_TCK) + 1);
			if (k) return k;
			continue;
		}
		drive_due = now + pace * CLK_TCK / 1000;
		drive_x = x; drive_y = y;
		if (drives == CC_WAGON) {
			if (k) { hit(); continue; }
			tail(&x, &y);
		}
		if (gang + police) {		/* the last one has to be through */
			convoy(gang + police, &x, &y);
			if (drive_dir == CC_E ? x < 0 : drive_dir == CC_W ? x > 0 : drive_dir == CC_S ? y < 0 : y > 0) x = y = 0;
		}
		if (!in_view(x, y) && !in_view(drive_x, drive_y)) {
			if (drives == CC_SEEKER && !turned && L.p.out[drive_dir ^ 2] != CC_NONE) { turned = 1; drive_dir ^= 2; }
			else drives = 0;
		}
		draw(-1);
	}
	while (blinks) {
		k = loti_rest(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT, BLINK_MS);
		if (k) return k;
		ways(!(--blinks & 1));
		gui_flush();
	}
	while (trains) {			/* the metro; after three it is night, until a key */
		now = (long) times(&t);
		if (train_due == 0) train_due = now + CLK_TCK;
		if (now < train_due) {
			k = loti_rest(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT,
				      (int) ((train_due - now) * 1000 / CLK_TCK) + 1);
			if (k) return k;
			continue;
		}
		if (!lights) {
			lights = 1;
			drive_dir = (L.p.out[CC_E] != CC_NONE || L.p.out[CC_W] != CC_NONE) + 2 * (cc_roll(&L.s, 2) - 1);
			train_due = now + CLK_TCK;
			draw(-1);
			continue;
		}
		lights = 0;
		trains--;
		train_due = now + 6L * CLK_TCK;
		drives = CC_WAGON;
		gang = police = 0;
		drive_due = 0;
		drive_x = drive_dir == CC_E ? -8 : drive_dir == CC_W ? GUI_W - 8 : 56;
		drive_y = drive_dir == CC_S ? -8 : drive_dir == CC_N ? 16 * VIEW_H - 8 : 16;
		draw(-1);
		goto again;
	}
	return loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
}

/* King Gong's strength is one of the five. */
static int strong(void)
{
	int i;

	for (i = 0; i < CC_USED; i++) if (L.s.worn[i] == CC_STRENGTH) return 1;
	return 0;
}

int main(void)
{
	int k, dir, half = 0;

	loti_start(LF_BEINGS | LF_ART | LF_PIECES | LF_GRAPH);
	piece.code = (uint8_t *) room;
	piece.room = sizeof room;
	cc_hide(&L.s, L.world, &L.w);
	look();
	hx = L.s.hx; hy = L.s.hy;
	if (!view_free(view, hx, hy)) view_enter(-1, &hx, &hy);
	if (L.s.wampiurs) flock();		/* he only looked at his things */
#ifdef LOTI_TOUCH_STREET
	LOTI_TOUCH_STREET(&L.p, view, &hx, &hy, &drives, &drive_x, &drive_y, run_over);
#endif
	draw(-1);
	if (L.s.tale == CCT_STARS) {		/* out of the phone booth */
		L.s.tale = CCT_START;
		whom = "Loti";
		say(SAY_SKY, -1);
		whom = (char *) 0;
		k = L.s.booths[0] | L.s.booths[1] << 8;
		if (!(k & (k - 1))) say(SAY_BOOTH_LAMP, -1);	/* the first one */
	}
	/* a jump from the roof may end in the forge */
	if (L.s.place == L.w.forge && (L.s.quest & (CCQ_APPLE | CCQ_DONE)) == CCQ_APPLE) arrive(-1);
	for (;;) {
		L.s.hx = (uint8_t) hx; L.s.hy = (uint8_t) hy;
		k = key();
		if (L.p.look == CC_RAILWAY) trains = TRAINS;
		if (k == 0) {			/* it has him */
			CcBeing b;

			face = L.s.hunt_at;
			L.s.hunt = 0;
			if (cc_being(L.beings, L.s.being, &b)) {
				L.s.foe_hp = b.hp;
				meet(L.s.being | cc_pass(&L.s, &b));
			}
			face = CC_BEHIND;
			draw(-1);
			continue;
		}
		if (k == KEY_BACK) loti_quit();
		if (k == KEY_OK) {
			if (view_door(&L.p, hx, hy)) leave(CC_V);
			else scene(CCS_BAG);
			continue;
		}
		dir = k == KEY_UP ? CC_N : k == KEY_RIGHT ? CC_E :
		      k == KEY_DOWN ? CC_S : k == KEY_LEFT ? CC_W : -1;
		if (dir < 0) continue;
		if (dir == CC_W) left = 1;
		if (dir == CC_E) left = 0;
		if (crash(dir)) { draw(-1); continue; }
		step ^= 1;
		if (L.s.angel == CCG_NOSTALGIA) {	/* his thoughts are in Lerga: two for one */
			int x = hx, y = hy;

			if (view_step(&L.p, view, &x, &y, dir) == 1 && (half ^= 1)) { draw(-1); continue; }
		}
		k = view_step(&L.p, view, &hx, &hy, dir);
		if (k == 2) { leave(dir); continue; }
		if (k == 1 && strong() && !LOTI_TOUCH_WALKS()) {	/* two steps in one, but not out of the place */
			int x = hx, y = hy;

			if (view_step(&L.p, view, &x, &y, dir) == 1 && !(drives && run_over(drive_x, drive_y, x, y))) {
				hx = x; hy = y;
			}
		}
		if (k == 0) {
			blinks = BLINKS;	/* no way here: look where they are */
			if (!bump(dir) && !guard(dir) && !chat(dir) && !post(dir)) { poke(dir); whom = (char *) 0; }
		}
		draw(-1);
	}
}
