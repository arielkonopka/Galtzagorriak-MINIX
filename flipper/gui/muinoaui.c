/* SPDX-License-Identifier: GPL-3.0-or-later
 * muinoaui - Muinoa ("the hill"): two self-propelled howitzers shell each
 * other over a hill; against the computer, or two players passing one
 * Flipper.
 *
 * The rules are src/lib/muinoa (host-tested, integer only).  This file
 * draws the field and reads the buttons:
 *
 *	Up/Down		elevation
 *	Left/Right	powder charge
 *	OK		fire
 *	Back		the menu: resume, drive, a new hill, leave
 *
 * A black title bar with the name and the wind, the field under it, the
 * keys on the bottom line.  About 0.2 KB of state and the frame buffer,
 * only while it runs; no files, no flash writes.
 */
#include <sys/types.h>
#include <sys/times.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "gui.h"
#include "muinoacore.h"

#define BASE	56		/* the screen row of world height 0 */
#define HINT	58

#define M_EASY	0		/* against the computer */
#define M_HARD	1
#define M_TWO	2

static Muinoa game;
static unsigned long seed;
static struct gui_in in;
static int mode;
static int spread;		/* the computer's error: it ranges in */

static uint16_t rng(void *ctx, uint16_t n)
{
	(void) ctx;
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return (uint16_t)((seed >> 3) % (n ? n : 1));
}

static char *cat(char *p, const char *s)
{
	while (*s) *p++ = *s++;
	return p;
}

static char *num(char *p, int n)
{
	char t[8];
	int i = 0;

	do { t[i++] = (char)('0' + n % 10); n /= 10; } while (n && i < 8);
	while (i) *p++ = t[--i];
	return p;
}

static long now(void)
{
	struct tms t;

	return (long) times(&t);
}

/* Wait ms, swallowing the keys pressed meanwhile. */
static void nap(int ms)
{
	long end = now() + ((long) ms * CLK_TCK + 999) / 1000;
	long left;

	while ((left = end - now()) > 0)
		gui_input(&in, KEY_BACK, (int)(left * 1000 / CLK_TCK) + 1);
}

static int computer(void)
{
	return mode != M_TWO && game.turn == 1;
}

static const char *who(int g)
{
	if (mode == M_TWO) return g ? "P2" : "P1";
	return g ? "CPU" : "You";
}

static void howitzer(int g)
{
	const MuGun *a = &game.gun[g];
	int x = a->x, y = BASE - mu_base(&game, g), dir = g ? -1 : 1;
	int c = mu_cos(a->angle), s = mu_sin(a->angle), i;

	if (a->hp <= 0) {		/* a wreck */
		for (i = -3; i <= 3; i += 2) gui_pixel(x + i, y - 1, 1);
		gui_hline(x - 4, x + 4, y, 1);
		return;
	}
	for (i = -4; i <= 4; i += 2) gui_pixel(x + i, y, 1);	/* tracks */
	gui_hline(x - 4, x + 4, y - 1, 1);			/* hull */
	gui_hline(x - 2, x + 2, y - 2, 1);			/* turret */
	gui_hline(x - 1, x + 1, y - 3, 1);
	for (i = 2; i <= 7; i++)				/* barrel */
		gui_pixel(x + dir * ((c * i + 127) / 255),
			  y - 3 - (s * i + 127) / 255, 1);
}

/* The field and both guns; `status` in the middle of the second line (NULL:
 * the angle and charge of a human's gun), `hint` at the bottom.  No flush. */
static void scene(const char *status, const char *hint)
{
	char b[34], *p;
	int i, w;

	gui_clear();
	gui_fill(0, 0, GUI_W - 1, 6, 1);
	gui_text(2, 1, "Muinoa", 1);
	p = cat(b, "wind ");
	w = game.wind;
	if (w == 0) p = cat(p, "-");
	for (i = 0; i < w; i++) *p++ = '>';
	for (i = 0; i < -w; i++) *p++ = '<';
	*p = 0;
	gui_text(GUI_W - 2 - (int)(p - b) * 4, 1, b, 1);
	/* each side's hit points */
	p = cat(b, who(0)); *p++ = ' '; p = num(p, game.gun[0].hp); *p = 0;
	gui_text(1, 8, b, 0);
	p = cat(b, who(1)); *p++ = ' '; p = num(p, game.gun[1].hp); *p = 0;
	gui_text(GUI_W - 1 - (int)(p - b) * 4, 8, b, 0);
	if (!status) {
		const MuGun *g = &game.gun[game.turn];

		p = num(b, g->angle); p = cat(p, "deg ");
		p = num(p, g->charge); *p++ = '%'; *p = 0;
		status = b;
	}
	gui_center(8, status, 0);
	for (i = 0; i < MU_W; i++)
		if (game.ground[i])
			gui_vline(i, BASE - game.ground[i] + 1, BASE, 1);
	howitzer(0);
	howitzer(1);
	if (game.winner < 0) {		/* whose turn: a mark over the gun */
		int x = game.gun[game.turn].x;
		int y = BASE - mu_base(&game, game.turn) - 12;

		if (y < 15) y = 15;
		gui_hline(x - 2, x + 2, y, 1);
		gui_hline(x - 1, x + 1, y + 1, 1);
		gui_pixel(x, y + 2, 1);
	}
	gui_text(1, HINT, hint, 0);
}

static const char *aim_hint(void)
{
	return "^/v aim </> load OK fire";
}

/* The shell's flight, the burst, then what it did. */
static void fire(void)
{
	MuShell s;
	int r, n = 0, dmg[2], x, y, i, k;
	char b[24], *p;

	mu_fire(&game, &s);
	for (;;) {
		r = mu_step(&game, &s);
		if (r != MU_FLY) break;
		if (++n & 1) continue;
		scene(0, "");
		x = s.x >> 8;
		y = BASE - (s.y >> 8);
		if (y < 15) {		/* above the screen: show where */
			gui_pixel(x, 15, 1);
			gui_hline(x - 1, x + 1, 16, 1);
		} else
			gui_fill(x, y, x + 1, y + 1, 1);
		gui_flush();
		nap(20);
	}
	if (r == MU_GONE) {
		scene("Gone!", "");
		gui_flush();
		nap(900);
		return;
	}
	x = s.x >> 8;
	y = BASE - (s.y < 0 ? 0 : s.y >> 8);
	for (k = 2; k <= MU_BLAST; k += 2) {		/* a growing ring */
		scene(0, "");
		for (i = 0; i < 360 / 15; i++) {
			int a = i * 15, q = a % 90;
			int cx = mu_cos(q), cy = mu_sin(q);
			int dx = a < 90 ? cx : a < 180 ? -cy : a < 270 ? -cx : cy;
			int dy = a < 90 ? cy : a < 180 ? cx : a < 270 ? -cy : -cx;

			gui_pixel(x + dx * k / 255, y - dy * k / 255, 1);
		}
		gui_flush();
		nap(60);
	}
	mu_land(&game, &s, dmg);
	p = b;
	if (dmg[0] || dmg[1]) {
		for (i = 0; i < 2; i++)
			if (dmg[i]) {
				p = cat(p, who(i)); p = cat(p, " -");
				p = num(p, dmg[i]); *p++ = ' ';
			}
	} else p = cat(p, "Miss");
	*p = 0;
	scene(b, "");
	gui_flush();
	nap(1200);
}

/* The computer's turn: now and then it moves first, then ranges in. */
static void cpu_turn(void)
{
	MuGun *g = &game.gun[1];
	int i, dir, angle, charge;

	scene("CPU aims...", "");
	gui_flush();
	if (g->hp < MU_HP && g->fuel && rng(0, 3) == 0) {	/* scoot */
		dir = rng(0, 2) ? 1 : -1;
		for (i = 0; i < 5 && mu_drive(&game, dir); i++) {
			scene("CPU moves", "");
			gui_flush();
			nap(60);
		}
		spread += 3;
	}
	mu_aim(&game, spread);
	angle = g->angle;
	charge = g->charge;
	spread -= mode == M_HARD ? 3 : 2;
	if (spread < (mode == M_HARD ? 0 : 4)) spread = mode == M_HARD ? 0 : 4;
	g->angle = (uint8_t) angle;
	g->charge = (uint8_t) charge;
	scene(0, "CPU is about to fire");
	gui_flush();
	nap(700);
	fire();
}

static void list(const char *title, const char *const *item, int n, int sel)
{
	int i, y;

	gui_clear();
	gui_fill(0, 0, GUI_W - 1, 6, 1);
	gui_text(2, 1, title, 1);
	for (i = 0; i < n; i++) {
		y = 11 + i * 11;
		if (i == sel) gui_fill(2, y - 2, GUI_W - 3, y + 7, 1);
		gui_text(8, y, item[i], i == sel);
	}
	gui_text(1, HINT, "OK choose  Back leave", 0);
	gui_flush();
}

/* The chosen item, or -1 on Back. */
static int menu(const char *title, const char *const *item, int n)
{
	int sel = 0, k;

	for (;;) {
		list(title, item, n, sel);
		in.rep = 0;
		k = gui_input(&in, KEY_BACK | KEY_OK, -1) & ~KEY_LONG;
		if (k == KEY_BACK) return -1;
		if (k == KEY_OK) return sel;
		if (k == KEY_UP) sel = (sel + n - 1) % n;
		if (k == KEY_DOWN) sel = (sel + 1) % n;
	}
}

static void start(void)
{
	mu_init(&game, rng, 0);
	spread = mode == M_HARD ? 9 : 16;
}

static void drive(void)
{
	char b[24], *p;
	int k;

	for (;;) {
		p = cat(b, "fuel "); p = num(p, game.gun[game.turn].fuel); *p = 0;
		scene(b, "</> drive   OK done");
		gui_flush();
		in.rep = KEY_LEFT | KEY_RIGHT;
		in.rep_ms = 90;
		k = gui_input(&in, KEY_BACK | KEY_OK, -1) & ~KEY_LONG;
		if (k == KEY_OK || k == KEY_BACK) return;
		if (k == KEY_LEFT) mu_drive(&game, -1);
		if (k == KEY_RIGHT) mu_drive(&game, 1);
	}
}

static void end_screen(void)
{
	const char *l;

	if (game.winner == 2) l = "BERDINKETA! (draw)";
	else if (mode == M_TWO) l = game.winner ? "P2 IRABAZI!" : "P1 IRABAZI!";
	else l = game.winner ? "GALDU! (you lost)" : "IRABAZI! (you won)";
	scene(0, "OK new hill   Back menu");
	gui_fill(18, 17, 109, 29, 0);
	gui_frame(18, 17, 109, 29);
	gui_center(21, l, 0);
	gui_flush();
}

static const char *const modes[3] = {
	"Against the computer", "Against a sharp computer", "Two players, one Flipper"
};
static const char *const pauses[4] = { "Resume", "Drive", "New hill", "Leave" };

int main(void)
{
	int k, m;

	if (gui_open() < 0) return 1;
	memset(&in, 0, sizeof in);
	seed = (unsigned long) now() ^ ((unsigned long) getpid() << 16);
	if (seed == 0) seed = 0x2468ACEu;
pick:
	mode = menu("Muinoa", modes, 3);
	if (mode < 0) goto out;
	start();
	for (;;) {
		if (game.winner >= 0) {
			end_screen();
			in.rep = 0;
			k = gui_input(&in, KEY_BACK | KEY_OK, -1) & ~KEY_LONG;
			if (k == KEY_BACK) goto pick;
			if (k == KEY_OK) start();
			continue;
		}
		if (computer()) {
			cpu_turn();
			if (game.winner < 0) mu_next(&game);
			continue;
		}
		scene(0, aim_hint());
		gui_flush();
		in.rep = KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT;
		in.rep_ms = 90;
		k = gui_input(&in, KEY_BACK | KEY_OK, -1) & ~KEY_LONG;
		{
			MuGun *g = &game.gun[game.turn];

			if (k == KEY_UP && g->angle < MU_AMAX) g->angle++;
			else if (k == KEY_DOWN && g->angle > MU_AMIN) g->angle--;
			else if (k == KEY_RIGHT && g->charge < MU_CMAX) g->charge++;
			else if (k == KEY_LEFT && g->charge > MU_CMIN) g->charge--;
		}
		if (k == KEY_OK) {
			fire();
			if (game.winner < 0) mu_next(&game);
		} else if (k == KEY_BACK) {
			m = menu("Muinoa", pauses, 4);
			if (m == 1) drive();
			else if (m == 2) goto pick;
			else if (m == 3) break;
		}
	}
out:
	gui_close();
	return 0;
}
