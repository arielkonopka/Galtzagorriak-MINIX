/* SPDX-License-Identifier: GPL-3.0-or-later
 * espaziontziui - Espaziontzia ("the spaceship"): repair your ship's drive within
 * a week, or it blows up.  Isometric wireframe rooms.
 *
 * The story: after a failure the ship's AI restarted and put its safety
 * protocols on (bulkheads sealed, power cut, locks).  You are a robot with
 * a mind of your own; before anything else, repair the drive.  Then talk
 * the AI, at its console, into flying on without the protocols; its
 * drones are deadly until then.
 *
 * The rules and the ship generator are src/lib/espaziontzi (host-tested).
 * This file draws and reads the buttons:
 *
 *	arrows	walk (Up: up-right, Right: down-right, Down: down-left,
 *		Left: up-left); walking at a thing turns you to it
 *	OK	search or use what you face; facing nothing, wait a turn
 *	Back	the menu: resume, map, new ship, leave
 *
 * The week is a real one and runs on while the game is closed: the game
 * is kept in /home/flipper/.espaziontzia on the card, written when something
 * happens (a find, a door, a room, leaving), never while you just walk.
 * About 0.3 KB of state and the frame buffer, only while it runs.
 */
#include <sys/types.h>
#include <sys/times.h>
#include <fcntl.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "gui.h"
#include "espaziontzicore.h"

#define SAVE	"/home/flipper/.espaziontzia"
#define MAGIC	0x3252584DUL		/* "MXR2": lost and spare in minutes */
#define MAGIC1	0x3152584DUL		/* "MXR1": in seconds, a 2 h clock */

#define OX	38			/* the far corner of the floor */
#define OY	20
#define WALL	11
#define PANEL	80
#define HINT	58

static Espaziontzia game;
static struct gui_in in;
static time_t deadline;

static const int8_t dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };

static const char *const rname[MX_ROOMS] = {
	"Cabin", "Galley", "Cargo", "Lab", "Medbay", "Bridge", "Garden",
	"Stores", "Airlock"
};
static const char *const fname[] = {
	"", "crate", "bunk", "shelf", "locker", "fuse box", "drive",
	"AI console"
};

static char *cat(char *p, const char *s)
{
	while (*s) *p++ = *s++;
	return p;
}

static char *num(char *p, long n, int digits)
{
	char t[12];
	int i = 0;

	do { t[i++] = (char)('0' + n % 10); n /= 10; } while ((n && i < 11) || i < digits);
	while (i) *p++ = t[--i];
	return p;
}

static const char *iname(int bit)
{
	switch (bit) {
	case MXI_CARD: return "key card";
	case MXI_NOTE: return "note";
	case MXI_LAMP: return "lamp";
	case MXI_FUSE: return "fuse";
	case MXI_COIL: return "coil";
	case MXI_CELL: return "fuel cell";
	case MXI_LOG1: case MXI_LOG2: case MXI_LOG3: return "log";
	default: return "chip";
	}
}

/*===========================================================================*
 *				the card and the clock			     *
 *===========================================================================*/

static time_t seconds(void)
{
	return time((time_t *) 0);
}

/* The seconds to the bang; once the drive runs, what was left then. */
static long left(void)
{
	if (game.s.flags & MXS_DONE) return game.s.spare * 60L;
	return (long) (deadline - seconds()) - game.s.lost * 60L;
}

struct record {
	uint32_t magic;
	uint32_t deadline;		/* ftime32_t, good until 2106 */
	MxSave s;
};

static void save(void)
{
	struct record r;
	int fd = creat(SAVE, 0660);

	if (fd < 0) return;
	memset(&r, 0, sizeof r);
	r.magic = MAGIC;
	r.deadline = (uint32_t) deadline;
	r.s = game.s;
	write(fd, (char *) &r, sizeof r);
	close(fd);
}

static int load(void)
{
	struct record r;
	int fd = open(SAVE, O_RDONLY), n;

	if (fd < 0) return 0;
	n = read(fd, (char *) &r, sizeof r);
	close(fd);
	if (n != sizeof r || (r.magic != MAGIC && r.magic != MAGIC1) || !mx_load(&game, &r.s) ||
	    (game.s.flags & MXS_FREE)) return 0;
	deadline = r.deadline;
	if (r.magic == MAGIC1) {
		/* a ship from the two-hour game gets the week too */
		deadline += MX_SECONDS - 7200;
		game.s.lost = (uint16_t)(game.s.lost / 60);
		game.s.spare = (uint16_t)((game.s.spare + 59) / 60);
	}
	/* a clock set back must not give extra time */
	if (left() > MX_SECONDS)
		deadline = seconds() + MX_SECONDS + game.s.lost * 60L;
	return 1;
}

static void fresh(void)
{
	struct tms t;
	uint32_t seed = (uint32_t) seconds() * 2654435761UL;

	seed ^= (uint32_t) times(&t) ^ ((uint32_t) getpid() << 16);
	mx_init(&game, seed);
	deadline = seconds() + MX_SECONDS;
	save();
}

/*===========================================================================*
 *				drawing					     *
 *===========================================================================*/

static void seg(int x0, int y0, int x1, int y1, int on)
{
	int ax = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
	int ay = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
	int err = ax + ay, e2;

	for (;;) {
		gui_pixel(x0, y0, on);
		if (x0 == x1 && y0 == y1) break;
		e2 = 2 * err;
		if (e2 >= ay) { err += ay; x0 += sx; }
		if (e2 <= ax) { err += ax; y0 += sy; }
	}
}

/* The screen place of the floor's grid point (tx, ty). */
static int px(int tx, int ty) { return OX + (tx - ty) * 6; }
static int py(int tx, int ty) { return OY + (tx + ty) * 3; }

/* A door in the side `dir`, from the grid point a to b of it. */
static void door(int dir, int kind)
{
	int ax, ay, bx, by, h, mx, my;

	if (kind == MXD_WALL) return;
	if (dir == MX_N) { ax = MX_DOOR; ay = 0; bx = ax + 1; by = 0; }
	else if (dir == MX_S) { ax = MX_DOOR; ay = MX_W; bx = ax + 1; by = ay; }
	else if (dir == MX_W_) { ax = 0; ay = MX_DOOR; bx = 0; by = ay + 1; }
	else { ax = MX_W; ay = MX_DOOR; bx = ax; by = ay + 1; }
	h = dir == MX_N || dir == MX_W_ ? 9 : 4;
	mx = (px(ax, ay) + px(bx, by)) / 2;
	my = (py(ax, ay) + py(bx, by)) / 2;
	seg(px(ax, ay), py(ax, ay), px(bx, by), py(bx, by), 0);
	seg(px(ax, ay), py(ax, ay), px(ax, ay), py(ax, ay) - h, 1);
	seg(px(bx, by), py(bx, by), px(bx, by), py(bx, by) - h, 1);
	if (h == 9)
		seg(px(ax, ay), py(ax, ay) - h, px(bx, by), py(bx, by) - h, 1);
	if (kind == MXD_CARD) {			/* crossed: locked */
		seg(px(ax, ay), py(ax, ay), px(bx, by), py(bx, by) - h, 1);
		seg(px(ax, ay), py(ax, ay) - h, px(bx, by), py(bx, by), 1);
	} else if (kind == MXD_DEAD) {		/* shut and dark */
		seg(px(ax, ay), py(ax, ay) - h / 2, px(bx, by), py(bx, by) - h / 2, 1);
		gui_pixel(mx, my - h + 2, 1);
		gui_pixel(mx, my - 1, 1);
	}
}

static void walls(void)
{
	int i, d;

	/* the two far walls, and the near edges of the floor */
	seg(px(0, 0), py(0, 0), px(MX_W, 0), py(MX_W, 0), 1);
	seg(px(0, 0), py(0, 0), px(0, MX_W), py(0, MX_W), 1);
	seg(px(0, 0), py(0, 0) - WALL, px(MX_W, 0), py(MX_W, 0) - WALL, 1);
	seg(px(0, 0), py(0, 0) - WALL, px(0, MX_W), py(0, MX_W) - WALL, 1);
	seg(px(0, 0), py(0, 0), px(0, 0), py(0, 0) - WALL, 1);
	seg(px(MX_W, 0), py(MX_W, 0), px(MX_W, 0), py(MX_W, 0) - WALL, 1);
	seg(px(0, MX_W), py(0, MX_W), px(0, MX_W), py(0, MX_W) - WALL, 1);
	seg(px(MX_W, 0), py(MX_W, 0), px(MX_W, MX_W), py(MX_W, MX_W), 1);
	seg(px(0, MX_W), py(0, MX_W), px(MX_W, MX_W), py(MX_W, MX_W), 1);
	/* a floor grid of dots */
	for (i = 1; i < MX_W; i++)
		for (d = 1; d < MX_W; d++)
			gui_pixel(px(i, d), py(i, d), 1);
}

/* A box on tile (tx, ty), h pixels high, with its mark. */
static void box(int tx, int ty, int kind)
{
	static const uint8_t high[] = { 0, 5, 3, 9, 10, 7, 9, 8 };
	int cx = px(tx, ty), cy = py(tx, ty) + 3, h = high[kind], i, a;

	for (i = -6; i <= 6; i++) {		/* hide what is behind */
		a = i < 0 ? -i : i;
		gui_vline(cx + i, cy - h - (6 - a) / 2, cy + (6 - a) / 2, 0);
	}
	seg(cx - 6, cy - h, cx, cy - h - 3, 1);
	seg(cx, cy - h - 3, cx + 6, cy - h, 1);
	seg(cx + 6, cy - h, cx, cy - h + 3, 1);
	seg(cx, cy - h + 3, cx - 6, cy - h, 1);
	gui_vline(cx - 6, cy - h, cy, 1);
	gui_vline(cx, cy - h + 3, cy + 3, 1);
	gui_vline(cx + 6, cy - h, cy, 1);
	seg(cx - 6, cy, cx, cy + 3, 1);
	seg(cx, cy + 3, cx + 6, cy, 1);
	switch (kind) {
	case MXF_CRATE:				/* a crossed lid */
		seg(cx - 3, cy - h - 1, cx + 3, cy - h + 1, 1);
		seg(cx - 3, cy - h + 1, cx + 3, cy - h - 1, 1);
		break;
	case MXF_BUNK:				/* a pillow */
		gui_hline(cx - 1, cx + 2, cy - h - 1, 1);
		break;
	case MXF_SHELF:				/* two boards */
		seg(cx - 6, cy - 4, cx, cy - 1, 1);
		seg(cx, cy - 1, cx + 6, cy - 4, 1);
		break;
	case MXF_LOCKER:			/* a slot and a keypad */
		gui_vline(cx - 3, cy - 7, cy - 4, 1);
		gui_fill(cx + 2, cy - 5, cx + 3, cy - 4, 1);
		break;
	case MXF_FUSEBOX:			/* a flash */
		seg(cx + 4, cy - 5, cx + 2, cy - 2, 1);
		seg(cx + 2, cy - 2, cx + 4, cy - 2, 1);
		seg(cx + 4, cy - 2, cx + 2, cy + 1, 1);
		break;
	case MXF_DRIVE:				/* rings, a core on top */
		seg(cx - 6, cy - 3, cx, cy, 1);
		seg(cx, cy, cx + 6, cy - 3, 1);
		seg(cx - 6, cy - 6, cx, cy - 3, 1);
		seg(cx, cy - 3, cx + 6, cy - 6, 1);
		gui_fill(cx - 1, cy - h - 1, cx + 1, cy - h + 1, 1);
		break;
	case MXF_CORE:				/* a screen and an eye */
		gui_fill(cx - 5, cy - 6, cx - 2, cy - 3, 1);
		gui_fill(cx + 2, cy - 5, cx + 3, cy - 4, 1);
		gui_vline(cx, cy - h - 7, cy - h - 3, 1);
		gui_fill(cx - 1, cy - h - 8, cx + 1, cy - h - 6, 1);
		break;
	}
}

/* The robot: an antenna, a head with two eyes, a body and its tracks. */
static void hero(int tx, int ty)
{
	int cx = px(tx, ty), cy = py(tx, ty) + 4;

	gui_fill(cx - 3, cy - 11, cx + 3, cy, 0);
	gui_pixel(cx, cy - 11, 1);
	gui_pixel(cx, cy - 10, 1);
	gui_fill(cx - 2, cy - 9, cx + 2, cy - 6, 1);	/* head */
	gui_pixel(cx - 1, cy - 8, 0);
	gui_pixel(cx + 1, cy - 8, 0);
	gui_frame(cx - 3, cy - 5, cx + 3, cy - 2);	/* body */
	gui_pixel(cx, cy - 4, 1);
	gui_hline(cx - 3, cx - 1, cy, 1);		/* tracks */
	gui_hline(cx + 1, cx + 3, cy, 1);
	gui_hline(cx - 2, cx + 2, cy - 1, 1);
}

/* A drone: two rotors over an eye, and its shadow on the floor. */
static void drone(int tx, int ty)
{
	int cx = px(tx, ty), cy = py(tx, ty) + 3;

	gui_hline(cx - 2, cx + 2, cy + 1, 1);		/* shadow */
	gui_fill(cx - 4, cy - 10, cx + 4, cy - 4, 0);
	gui_hline(cx - 5, cx - 2, cy - 10, 1);		/* rotors */
	gui_hline(cx + 2, cx + 5, cy - 10, 1);
	gui_vline(cx - 3, cy - 9, cy - 8, 1);
	gui_vline(cx + 3, cy - 9, cy - 8, 1);
	gui_fill(cx - 3, cy - 7, cx + 3, cy - 5, 1);	/* body and eye */
	gui_pixel(cx, cy - 6, 0);
	gui_pixel(cx, cy - 4, 1);
}

static void title(const char *name)
{
	char b[14], *p = b;
	long t = left();

	gui_fill(0, 0, GUI_W - 1, 6, 1);
	gui_text(2, 1, name, 1);
	if (game.s.flags & MXS_DONE) {
		gui_text(GUI_W - 34, 1, "drive OK", 1);
		return;
	}
	if (t < 0) t = 0;
	if (t >= 86400L) {
		p = num(p, t / 86400L, 1); p = cat(p, "d ");
		t %= 86400L;
	}
	p = num(p, t / 3600, 1); *p++ = ':';
	p = num(p, t / 60 % 60, 2); *p++ = ':';
	p = num(p, t % 60, 2); *p = 0;
	gui_text(GUI_W - 2 - (int)(p - b) * 4, 1, b, 1);
}

/* The piece of furniture in front, or NULL. */
static const MxFurn *facing(void)
{
	const MxSave *s = &game.s;
	int i = mx_furn_at(&game, s->room, s->x + dx[s->face], s->y + dy[s->face]);

	return i < 0 ? 0 : &game.ship.furn[s->room][i];
}

static void draw(const char *msg)
{
	const MxSave *s = &game.s;
	const MxFurn *f;
	int d, t, x, y, i, row, blind, r = s->room, ex = -1, ey = -1;
	int bots;
	char b[34], *p;

	gui_clear();
	title("Espaziontzia");
	blind = mx_dark(&game, r) && !(s->items & MXI_LAMP);
	if (!blind) walls();
	for (d = 0; d < 4; d++) door(d, mx_door(&game, r, d));
	bots = mx_drone(&game, r, &ex, &ey);
	/* back to front */
	for (t = 0; t <= 2 * (MX_W - 1); t++)
		for (x = 0; x < MX_W; x++) {
			y = t - x;
			if (y < 0 || y >= MX_W) continue;
			i = mx_furn_at(&game, r, x, y);
			if (i >= 0 && !blind) box(x, y, game.ship.furn[r][i].kind);
			if (x == s->x && y == s->y) hero(x, y);
			if (bots && x == ex && y == ey) drone(x, y);
		}
	/* where you look */
	x = s->x + dx[s->face];
	y = s->y + dy[s->face];
	f = blind ? 0 : facing();
	if (f) {
		i = px(f->x, f->y);
		t = py(f->x, f->y) - 13;
		if (t < 8) t = 8;
		gui_hline(i - 2, i + 2, t, 1);
		gui_hline(i - 1, i + 1, t + 1, 1);
		gui_pixel(i, t + 2, 1);
	} else if (x >= 0 && x < MX_W && y >= 0 && y < MX_W) {
		gui_hline(px(x, y) - 1, px(x, y) + 1, py(x, y) + 3, 1);
	}
	/* the panel: where, and what you carry */
	gui_text(PANEL, 9, r == game.ship.drive_room ? "Engine" : rname[r], 0);
	gui_hline(PANEL, GUI_W - 1, 15, 1);
	row = 0;
	for (i = MXI_CARD; i <= MXI_FUSE; i <<= 1)
		if (s->items & i) {
			gui_text(PANEL, 18 + row * 6, iname(i), 0);
			row++;
		}
	for (i = MXI_COIL, d = 0, t = 0; i <= MXI_LOG3; i <<= 1)
		if (s->items & i) {
			if (i & MXI_PARTS) d++;
			else t++;
		}
	p = cat(b, "part "); p = num(p, d, 1); p = cat(p, "/3"); *p = 0;
	gui_text(PANEL, 18 + row * 6, b, 0);
	row++;
	/* logs, and the bodies left, on one line */
	p = cat(b, "log "); p = num(p, t, 1); p = cat(p, "/3 *");
	p = num(p, MX_BODIES - s->hits, 1); *p = 0;
	gui_text(PANEL, 18 + row * 6, b, 0);
	if (!msg) {
		if (blind) msg = "Too dark. You need a lamp.";
		else if (f) {
			p = cat(b, "OK: ");
			p = cat(p, f->kind == MXF_DRIVE ? "the drive" : fname[f->kind]);
			*p = 0;
			msg = b;
		} else msg = "arrows walk  Back menu";
	}
	gui_text(1, HINT, msg, 0);
	gui_flush();
}

/*===========================================================================*
 *				the small screens			     *
 *===========================================================================*/

#define IDLE_S	(5 * 60)	/* no key for so long: draw less often */
static long touched;		/* the last key, in seconds() */

/* A key, or 0 after ms (-1: wait). */
static int key(int ms)
{
	int k = gui_input(&in, KEY_BACK | KEY_OK, ms) & ~KEY_LONG;

	if (k != 0) touched = seconds();
	return k;
}

/* A key, or 0 when it is time to draw the countdown again: every second,
 * but once a minute after IDLE_S without a key, so that a game left open
 * lets the Flipper sleep (the user, 2026-12-23).  Never past the deadline. */
static int tick(void)
{
	long t = 1;

	if (seconds() - touched >= IDLE_S) {
		t = 60;
		if (!(game.s.flags & MXS_DONE) && left() < t) t = left();
		if (t < 1) t = 1;
	}
	return key((int) (t * 1000));
}

static void note(const char *l1, const char *l2, const char *l3, const char *l4)
{
	gui_clear();
	title("Espaziontzia");
	gui_center(14, l1, 0);
	gui_center(23, l2, 0);
	gui_center(32, l3, 0);
	gui_center(41, l4, 0);
	gui_center(HINT, "OK", 0);
	gui_flush();
	in.rep = 0;
	for (;;) {
		int k = key(-1);

		if (k == KEY_OK || k == KEY_BACK) return;
	}
}

static void intro(void)
{
	note("SHIP AI: restart complete.", "Failure detected.",
	     "Safety protocols: ON.", "Bulkheads sealed.");
	note("You are the ship's robot.", "You think for yourself, and",
	     "you know what is at stake:", "the drive blows in a week.");
	note("First, repair the drive.", "It needs a coil, a fuel cell",
	     "and a chip.", "Go.");
}

/* The locker's three digits; -1 on Back. */
static int keypad(void)
{
	int d[3] = { 0, 0, 0 }, at = 0, k, i;
	char c[2];

	c[1] = 0;
	for (;;) {
		gui_clear();
		title("Locker");
		for (i = 0; i < 3; i++) {
			c[0] = (char)('0' + d[i]);
			gui_frame(34 + i * 22, 16, 50 + i * 22, 36);
			gui_text_big(39 + i * 22, 20, c, 2);
		}
		gui_fill(36 + at * 22, 39, 48 + at * 22, 40, 1);
		if (game.s.items & MXI_NOTE) {
			char b[24], *p = cat(b, "Your note says ");

			p = num(p, game.ship.code, 3);
			*p = 0;
			gui_center(46, b, 0);
		} else gui_center(46, "You do not know the code.", 0);
		gui_center(HINT, "^/v digit </> next OK try", 0);
		gui_flush();
		in.rep = KEY_UP | KEY_DOWN;
		k = tick();
		if (k == KEY_BACK) return -1;
		if (k == KEY_OK) return d[0] * 100 + d[1] * 10 + d[2];
		if (k == KEY_UP) d[at] = (d[at] + 1) % 10;
		if (k == KEY_DOWN) d[at] = (d[at] + 9) % 10;
		if (k == KEY_LEFT) at = (at + 2) % 3;
		if (k == KEY_RIGHT) at = (at + 1) % 3;
		if (!(game.s.flags & MXS_DONE) && left() <= 0) return -1;
	}
}

/* The drive's tuning board; 1 when all the lamps are lit. */
static int tuning(void)
{
	int at = 4, k, i, x, y;

	for (;;) {
		gui_clear();
		title("Tune the drive");
		for (i = 0; i < 9; i++) {
			x = 46 + i % 3 * 13;
			y = 11 + i / 3 * 13;
			gui_frame(x, y, x + 10, y + 10);
			if (game.s.tune & (1 << i)) gui_fill(x + 3, y + 3, x + 7, y + 7, 1);
			if (i == at) gui_frame(x - 2, y - 2, x + 12, y + 12);
		}
		gui_center(HINT, "Light all nine.  OK press", 0);
		gui_flush();
		in.rep = 0;
		k = tick();
		if (k == KEY_BACK || left() <= 0) return 0;
		if (k == KEY_UP) at = (at + 6) % 9;
		if (k == KEY_DOWN) at = (at + 3) % 9;
		if (k == KEY_LEFT) at = at / 3 * 3 + (at + 2) % 3;
		if (k == KEY_RIGHT) at = at / 3 * 3 + (at + 1) % 3;
		if (k == KEY_OK) {
			long t = left();

			if (mx_tune(&game, at).ev == MXE_DONE) {
				game.s.spare = (uint16_t)(t > 60 ? t / 60 : 1);
				return 1;
			}
		}
	}
}

static const char *const ask[MX_QUESTIONS][2] = {
	{ "AI: Protocols keep us safe.", "Why should I drop them?" },
	{ "AI: My drones guard the", "ship against intruders." },
	{ "AI: The crew sleeps.", "Their safety comes first." }
};
static const char *const reply[MX_QUESTIONS][3] = {	/* [0] is right */
	{ "The fault is found and fixed", "Because I say so",
	  "Safety is overrated" },
	{ "They only ever hit our own", "Intruders are friendly",
	  "Turn off, I will guard" },
	{ "Their pods fail if we wait", "They will not mind",
	  "Wake them and ask" }
};

/* Answer the AI until it is won over, refuses, or you leave. */
static MxResult talk(void)
{
	MxResult r;
	int sel = 0, k, i, q, right, other, y;

	for (;;) {
		q = game.s.talk;
		right = mx_right(&game, q);
		gui_clear();
		title("Ship AI");
		gui_text(2, 9, ask[q][0], 0);
		gui_text(2, 16, ask[q][1], 0);
		gui_hline(0, GUI_W - 1, 24, 1);
		for (i = 0, other = 1; i < 3; i++) {
			y = 28 + i * 9;
			if (i == sel) gui_fill(1, y - 1, GUI_W - 2, y + 6, 1);
			gui_text(4, y, reply[q][i == right ? 0 : other++],
				 i == sel);
		}
		gui_text(1, HINT, "OK say  Back leave", 0);
		gui_flush();
		in.rep = 0;
		k = key(-1);
		if (k == KEY_BACK) {
			r.ev = MXE_NONE;
			r.val = 0;
			return r;
		}
		if (k == KEY_UP) sel = (sel + 2) % 3;
		if (k == KEY_DOWN) sel = (sel + 1) % 3;
		if (k == KEY_OK) {
			r = mx_say(&game, sel);
			if (r.ev != MXE_TALK) return r;
			sel = 0;
		}
	}
}

static void map(void)
{
	int r, d, n, x, y;

	gui_clear();
	title("Map");
	for (r = 0; r < MX_ROOMS; r++) {
		if (!(game.s.seen & (1 << r))) continue;
		x = 36 + r % 3 * 20;
		y = 10 + r / 3 * 16;
		gui_frame(x, y, x + 14, y + 11);
		if (r == game.s.room) gui_fill(x + 5, y + 3, x + 9, y + 8, 1);
		else if (r == game.ship.drive_room) gui_text(x + 5, y + 3, "E", 0);
		for (d = 0; d < 4; d++) {
			n = mx_door(&game, r, d);
			if (n == MXD_WALL) continue;
			if (d == MX_N) gui_vline(x + 7, y - 4, y, 1);
			if (d == MX_S) gui_vline(x + 7, y + 11, y + 15, 1);
			if (d == MX_W_) gui_hline(x - 5, x, y + 5, 1);
			if (d == MX_E) gui_hline(x + 14, x + 19, y + 5, 1);
			if (n != MXD_OPEN) {		/* locked: a bar */
				if (d == MX_N) gui_hline(x + 4, x + 10, y - 2, 1);
				if (d == MX_S) gui_hline(x + 4, x + 10, y + 13, 1);
				if (d == MX_W_) gui_vline(x - 3, y + 2, y + 8, 1);
				if (d == MX_E) gui_vline(x + 17, y + 2, y + 8, 1);
			}
		}
	}
	gui_text(1, HINT, "OK back", 0);
	gui_flush();
	in.rep = 0;
	for (;;) {
		n = key(-1);
		if (n == KEY_OK || n == KEY_BACK) return;
	}
}

static const char *const items[4] = { "Resume", "Map", "New ship", "Leave" };

static int menu(void)
{
	int sel = 0, k, i, y;

	for (;;) {
		gui_clear();
		title("Espaziontzia");
		for (i = 0; i < 4; i++) {
			y = 11 + i * 11;
			if (i == sel) gui_fill(2, y - 2, GUI_W - 3, y + 7, 1);
			gui_text(8, y, items[i], i == sel);
		}
		gui_text(1, HINT, "OK choose  Back resume", 0);
		gui_flush();
		in.rep = 0;
		k = tick();
		if (k == KEY_BACK) return 0;
		if (k == KEY_OK) return sel;
		if (k == KEY_UP) sel = (sel + 3) % 4;
		if (k == KEY_DOWN) sel = (sel + 1) % 4;
	}
}

/*===========================================================================*
 *				the game				     *
 *===========================================================================*/

/* What just happened, for the bottom line; NULL: nothing to say. */
static const char *tell(MxResult r)
{
	static char b[34];
	char *p = b;
	int i;

	switch (r.ev) {
	case MXE_LOCKED: return "SAFETY: sealed. Card needed.";
	case MXE_UNLOCKED: return "Card accepted. Seal open.";
	case MXE_DEAD: return "SAFETY: power cut here.";
	case MXE_DARK: return "Too dark to search.";
	case MXE_NOTHING: return "Nothing there.";
	case MXE_NEEDFUSE: return "The fuse holder is empty.";
	case MXE_POWER: return "Power restored. A door hums.";
	case MXE_WRONG: return "SAFETY: lockout. 3 h lost.";
	case MXE_NOTYET: return "SHIP AI: repair the drive first.";
	case MXE_PROOF: return "SHIP AI: prove it. Find a log.";
	case MXE_NOPE: return "SHIP AI: not convincing.";
	case MXE_FOUND:
		if (r.val == MXI_LOG1) return "Log: a burnt coil did it.";
		if (r.val == MXI_LOG2) return "Log: drones only hit crew.";
		if (r.val == MXI_LOG3) return "Log: cryo pods are fading.";
		if (r.val == MXI_NOTE) {
			p = cat(p, "A note: the code is ");
			p = num(p, game.ship.code, 3);
		} else {
			p = cat(p, "You found the ");
			p = cat(p, iname(r.val));
			*p++ = '!';
		}
		break;
	case MXE_NEEDPARTS:
		p = cat(p, "Missing:");
		for (i = MXI_COIL; i <= MXI_CHIP; i <<= 1)
			if (r.val & i) {
				*p++ = ' ';
				p = cat(p, i == MXI_CELL ? "cell" : iname(i));
			}
		break;
	default:
		return 0;
	}
	*p = 0;
	return b;
}

static void the_end(int won)
{
	char b[24], *p;
	long t = left();
	int i;

	unlink(SAVE);
	if (won) {
		p = cat(b, "Drive fixed with ");
		p = num(p, t / 3600, 1);
		p = cat(p, " h.");
		*p = 0;
		note("KONPONDUTA!", "SHIP AI: protocols off.",
		     "We fly on. Well done, robot.", b);
		return;
	}
	if (game.s.hits >= MX_BODIES) {
		note("HIL ZARA!", "The drones took your last", "body. The ship drifts on.",
		     "Try another one.");
		return;
	}
	for (i = 0; i < 8; i++) {		/* the flash */
		gui_fill(0, 0, GUI_W - 1, GUI_H - 1, i & 1);
		gui_flush();
		key(120);
	}
	note("DANBA!", "The drive blew up.", "Ship and robot are stardust.",
	     "Try another one.");
}

/* One game to its end; 1 to start another, 0 to leave. */
static int play(void)
{
	const char *msg = 0;
	long until = 0;
	MxResult r;
	int k, d, code, items;

	for (;;) {
		if (!(game.s.flags & MXS_DONE) && left() <= 0) {
			the_end(0);
			return 1;
		}
		if (msg && seconds() > until) msg = 0;
		draw(msg);
		in.rep = KEY_UP | KEY_RIGHT | KEY_DOWN | KEY_LEFT;
		in.rep_ms = 140;
		k = tick();
		if (k == 0) continue;
		d = k == KEY_UP ? MX_N : k == KEY_RIGHT ? MX_E :
		    k == KEY_DOWN ? MX_S : k == KEY_LEFT ? MX_W_ : -1;
		if (d >= 0) {
			r = mx_move(&game, d);
			if (r.ev == MXE_ROOM || r.ev == MXE_UNLOCKED) {
				msg = 0;
				save();
			}
		} else if (k == KEY_OK) {
			items = game.s.items;
			r = mx_act(&game);
			if (r.ev == MXE_NONE) {		/* nothing there: wait */
				r = mx_wait(&game);
				if (r.ev == MXE_NONE) msg = "You wait.";
				until = seconds() + 1;
			}
			if (r.ev == MXE_TALK) {
				save();
				r = talk();
				if (r.ev == MXE_FREE) {
					the_end(1);
					return 1;
				}
				save();
			}
			if (r.ev == MXE_ASKCODE) {
				code = keypad();
				if (code < 0) continue;
				r = mx_code(&game, code);
			}
			if (r.ev == MXE_TUNE) {
				save();
				if (tuning()) {
					save();
					note("The drive hums again.",
					     "Now talk the ship AI out of",
					     "its safety protocols, at its",
					     "console. Bring proof: logs.");
				}
				msg = 0;
				continue;
			}
			if (r.ev == MXE_POWER || r.ev == MXE_WRONG ||
			    items != game.s.items)
				save();
		} else if (k == KEY_BACK) {
			switch (menu()) {
			case 1: map(); break;
			case 2: return 1;
			case 3: save(); return 0;
			}
			continue;
		} else continue;
		if (r.ev == MXE_LOST) {
			the_end(0);
			return 1;
		}
		if (r.ev == MXE_KILLED) {
			save();
			msg = 0;
			note("A drone got you.", "The ship builds a new robot",
			     "in your cabin. It takes",
			     "seven hours.");
			continue;
		}
		if (tell(r)) {
			msg = tell(r);
			until = seconds() + 2;
		} else if (r.ev == MXE_STEP || r.ev == MXE_BLOCKED) msg = 0;
	}
}

int main(void)
{
	if (gui_open() < 0) return 1;
	memset(&in, 0, sizeof in);
	touched = seconds();
	if (!load()) {
		fresh();
		intro();
	}
	while (play()) {
		fresh();
		intro();
	}
	gui_close();
	return 0;
}
