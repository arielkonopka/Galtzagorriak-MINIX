/* SPDX-License-Identifier: GPL-3.0-or-later
 * xakeui - Xake ("chess" in Basque): you against a small engine.
 *
 * The rules and the engine are src/lib/xake (host-tested, pure logic).
 * The board is 8 x 8 squares of 6 px (49 x 49 px, shared grid lines) on
 * the left; pieces are letters P N B R Q K, white ones black on white,
 * black ones white on black; empty dark squares are dotted.  The panel on
 * the right tells whose side, the level, the last move and what is under
 * the cursor.
 *
 *	arrows	move the cursor
 *	OK	take the piece under the cursor; OK on a target square moves it
 *	Back	drop the piece taken; with none taken: the menu
 *
 * Menu: Resume, New game, Level (1-4), Play (White/Black), Take back,
 * Quit.  A pawn that arrives on the last rank becomes a queen.  While the
 * engine thinks, Back stops it and it plays the best move found so far.
 * The game is kept on the card: /home/flipper/.xake is written after every
 * move (the moves, the level and the side; under 1 KB) and read at the
 * start, so a game goes on after Quit or a restart.  Up to HMAX plies;
 * a longer game is no longer saved, nor taken back.
 * About 2 KB of state and the frame buffer, only while it runs.
 */
#include <sys/types.h>
#include <sys/times.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "gui.h"
#include "xakecore.h"

#define BX	1			/* the board's top left corner */
#define BY	8
#define HMAX	400			/* plies kept for Take back and the save */
#define SAVE	"/home/flipper/.xake"

static XkPos pos;
static XkEng eng;
static uint16_t hist[HMAX];
static int nhist;
static int level = 2, black;		/* black: the player has the black pieces */
static int cx = 4, cy = 6;		/* cursor, screen column and row */
static int sel = -1;			/* square taken, or -1 */
static uint32_t tmask[2];		/* its targets (bit per square) */
static char last[16];			/* the last move */
static uint32_t seed;
static int saved = -1;			/* nhist of the file, level and side in the top bits */

/* 3x5 letters, rows of 3 bits (bit 2 left), P N B R Q K */
static const uint8_t letter[6][5] = {
	{ 6, 5, 6, 4, 4 },
	{ 5, 7, 7, 7, 5 },
	{ 6, 5, 6, 5, 6 },
	{ 6, 5, 6, 6, 5 },
	{ 2, 5, 5, 7, 3 },
	{ 5, 5, 6, 5, 5 },
};

/* level: depth, node budget, luck in centipawns */
static const struct { uint8_t depth; long nodes; uint8_t noise; } lv[4] = {
	{ 2, 1500, 60 }, { 3, 8000, 20 }, { 4, 30000, 0 }, { 6, 150000, 0 },
};

static int sqat(int c, int r)
{
	return black ? r * 8 + (7 - c) : (7 - r) * 8 + c;
}

static void name(char *b, int s)
{
	b[0] = (char) ('a' + (s & 7));
	b[1] = (char) ('1' + (s >> 3));
}

static char *cat(char *p, const char *s)
{
	while (*s) *p++ = *s++;
	return p;
}

static char *num(char *p, long n)
{
	char t[12];
	int i = 0;

	do { t[i++] = (char) ('0' + n % 10); n /= 10; } while (n && i < 11);
	while (i) *p++ = t[--i];
	return p;
}

static void cell(int c, int r, int inv)
{
	int s = sqat(c, r), pc = pos.sq[s], x = BX + c * 6 + 1, y = BY + r * 6 + 1,
	    dark = ((s & 7) + (s >> 3)) % 2 == 0, bg, ink, i, j;

	if (pc == 0) {
		for (j = 0; j < 5; j++)
			for (i = 0; i < 5; i++)
				gui_pixel(x + i, y + j,
					  (dark && !((x + i) & 1) && !((y + j) & 1)) ^ inv);
		return;
	}
	bg = pc < 0 ? 1 : 0;
	if (inv) bg = !bg;
	ink = !bg;
	gui_fill(x, y, x + 4, y + 4, bg);
	{
		const uint8_t *g = letter[(pc < 0 ? -pc : pc) - 1];

		for (j = 0; j < 5; j++)
			for (i = 0; i < 3; i++)
				if (g[j] & (4 >> i)) gui_pixel(x + 1 + i, y + j, ink);
	}
}

static int tgt(int s)
{
	return (tmask[s >> 5] >> (s & 31)) & 1;
}

static void panel(void)
{
	static const char *const pname[6] = { "Pawn", "Knight", "Bishop", "Rook", "Queen", "King" };
	char b[20], *p;
	int st = xk_status(&pos), s = sqat(cx, cy), pc = pos.sq[s];

	gui_text(54, 9, black ? "You: Black" : "You: White", 0);
	p = cat(b, "Level "); p = num(p, level); *p = 0;
	gui_text(54, 16, b, 0);
	p = cat(b, "Move "); p = num(p, pos.ply / 2 + 1); *p = 0;
	gui_text(54, 23, b, 0);
	if (last[0]) gui_text(54, 30, last, 0);
	if (st == XK_PLAYING)
		gui_text(54, 37, xk_incheck(&pos) ? "Check!" : (pos.side > 0) == !black ? "Your move" : "", 0);
	p = b; name(p, s); p += 2;
	if (pc) { *p++ = ' '; p = cat(p, pname[(pc < 0 ? -pc : pc) - 1]); }
	*p = 0;
	gui_text(54, 46, b, 0);
}

static void box(const char *l1, const char *l2)
{
	gui_fill(14, 18, 113, 45, 0);
	gui_frame(14, 18, 113, 45);
	gui_center(22, l1, 0);
	gui_center(30, l2, 0);
	gui_center(38, "OK new game", 0);
}

static void draw(int thinking)
{
	int c, r, st = xk_status(&pos);

	gui_clear();
	gui_fill(0, 0, GUI_W - 1, 6, 1);
	gui_text(2, 1, "Xake", 1);
	for (r = 0; r < 8; r++)
		for (c = 0; c < 8; c++) {
			int s = sqat(c, r);

			cell(c, r, s == sel);
			if (sel >= 0 && tgt(s)) {
				int x = BX + c * 6 + 1, y = BY + r * 6 + 1;

				if (pos.sq[s] == 0 && !(s == pos.ep && (pos.sq[sel] == 1 || pos.sq[sel] == -1))) {
					gui_fill(x + 2, y + 2, x + 3, y + 3, 1);
				} else {
					int bg = pos.sq[s] < 0;

					gui_pixel(x, y, !bg); gui_pixel(x + 4, y, !bg);
					gui_pixel(x, y + 4, !bg); gui_pixel(x + 4, y + 4, !bg);
				}
			}
		}
	gui_frame(BX + cx * 6, BY + cy * 6, BX + cx * 6 + 6, BY + cy * 6 + 6);
	panel();
	if (thinking) {
		gui_text(2, 58, "Thinking...  Back: play now", 0);
	} else if (sel >= 0) {
		gui_text(2, 58, "OK: move here   Back: drop", 0);
	} else {
		gui_text(2, 58, "^v<> move  OK take  Back menu", 0);
	}
	if (st != XK_PLAYING && !thinking) {
		int won = st == XK_MATE && (pos.side > 0) == black;

		if (st == XK_MATE) box(won ? "XAKE-MATE!" : "XAKE-MATE", won ? "You win" : "The engine wins");
		else box("BERDINKETA", st == XK_STALEMATE ? "Stalemate" : st == XK_DRAW50 ? "50 moves" : "Too few pieces");
	}
	gui_flush();
}

static void mkmove(uint16_t m, int by_you)
{
	XkUndo u;
	char *p = last;
	int mp = pos.sq[XK_FROM(m)], cap;

	cap = pos.sq[XK_TO(m)] != 0 || ((mp == XK_P || mp == -XK_P) && XK_TO(m) == pos.ep);

	p = cat(p, by_you ? "You " : "Xake ");
	name(p, XK_FROM(m)); p += 2;
	*p++ = cap ? 'x' : '-';
	name(p, XK_TO(m)); p += 2;
	*p = 0;
	if (nhist < HMAX) hist[nhist] = m;
	nhist++;
	xk_make(&pos, m, &u);
}

static int stop_poll(void *ctx)
{
	(void) ctx;
	return gui_key_nowait() == KEY_BACK;
}

static int engine_turn(void)
{
	uint16_t m;

	draw(1);
	eng.poll = stop_poll;
	m = xk_think(&eng, &pos, lv[level - 1].depth, lv[level - 1].nodes,
		     lv[level - 1].noise, seed + pos.ply * 2654435761u);
	if (m) mkmove(m, 0);
	return m != 0;
}

static void newgame(void)
{
	xk_start(&pos);
	nhist = 0;
	sel = -1;
	tmask[0] = tmask[1] = 0;
	last[0] = 0;
	cx = 4;
	cy = 6;
}

/* The file: "XK", 1, level, side, 0, the ply count (2 bytes), the moves. */
static void save(void)
{
	uint8_t h[8];
	int fd, key = nhist | level << 12 | black << 15;
	unsigned len = (unsigned) nhist * sizeof hist[0];

	if (key == saved || nhist > HMAX) return;
	h[0] = 'X'; h[1] = 'K'; h[2] = 1; h[3] = (uint8_t) level;
	h[4] = (uint8_t) black; h[5] = 0;
	h[6] = (uint8_t) nhist; h[7] = (uint8_t) (nhist >> 8);
	if ((fd = open(SAVE ".new", O_WRONLY | O_CREAT | O_TRUNC, 0660)) < 0) return;
	if (write(fd, h, 8) == 8 && write(fd, hist, len) == (int) len
	    && close(fd) == 0 && rename(SAVE ".new", SAVE) == 0)
		saved = key;
	else {
		close(fd);
		unlink(SAVE ".new");
	}
}

static void load(void)
{
	uint8_t h[8];
	int fd, n;

	if ((fd = open(SAVE, O_RDONLY)) < 0) return;
	if (read(fd, h, 8) == 8 && h[0] == 'X' && h[1] == 'K' && h[2] == 1
	    && h[3] >= 1 && h[3] <= 4 && h[4] <= 1
	    && (n = h[6] | h[7] << 8) <= HMAX
	    && read(fd, hist, (unsigned) n * sizeof hist[0]) == (int) (n * sizeof hist[0])
	    && xk_replay(&pos, hist, n) == 0) {
		level = h[3];
		black = h[4];
		nhist = n;
		saved = nhist | level << 12 | black << 15;
	}
	close(fd);
}

static void takeback(void)
{
	int n = nhist, i, keep;
	XkUndo u;

	if (n > HMAX) return;
	/* undo up to the player's last move: 2 plies, or 1 if the engine has not answered */
	keep = n - ((pos.side > 0) == !black ? 2 : 1);
	if (keep < 0) return;	/* nothing of the player's to undo */
	if (keep == n) return;
	xk_start(&pos);
	for (i = 0; i < keep; i++) xk_make(&pos, hist[i], &u);
	nhist = keep;
	last[0] = 0;
	sel = -1;
}

static void select_sq(int s)
{
	uint16_t mv[224];
	int n = xk_moves(&pos, mv, 224), i;

	sel = s;
	tmask[0] = tmask[1] = 0;
	for (i = 0; i < n; i++)
		if (XK_FROM(mv[i]) == s) tmask[XK_TO(mv[i]) >> 5] |= 1u << (XK_TO(mv[i]) & 31);
	if (!tmask[0] && !tmask[1]) sel = -1;
}

/* The menu; returns 1 to quit. */
static int menu(struct gui_in *in)
{
	static const char *const row[6] = { "Resume", "New game", "Level ", "Play ", "Take back", "Quit" };
	int cur = 0, i, k;
	char b[20], *p;

	for (;;) {
		gui_clear();
		gui_fill(0, 0, GUI_W - 1, 6, 1);
		gui_text(2, 1, "Xake", 1);
		for (i = 0; i < 6; i++) {
			p = cat(b, row[i]);
			if (i == 2) p = num(p, level);
			if (i == 3) p = cat(p, black ? "Black" : "White");
			*p = 0;
			if (i == cur) gui_fill(0, 9 + i * 8, GUI_W - 1, 16 + i * 8, 1);
			gui_text(6, 10 + i * 8, b, i == cur);
		}
		gui_text(2, 58, "OK select  Back resume", 0);
		gui_flush();
		k = gui_input(in, KEY_BACK, -1) & ~KEY_LONG;
		if (k == KEY_BACK) return 0;
		if (k == KEY_UP) cur = cur ? cur - 1 : 5;
		else if (k == KEY_DOWN) cur = cur < 5 ? cur + 1 : 0;
		else if (k == KEY_OK) {
			switch (cur) {
			case 0: return 0;
			case 1: newgame(); return 2;
			case 2: level = level % 4 + 1; break;
			case 3: black = !black; newgame(); return 2;
			case 4: takeback(); return 0;
			case 5: return 1;
			}
		}
	}
}

int main(void)
{
	struct gui_in in;
	struct tms t;
	int k, s, r;

	if (gui_open() < 0) return 1;
	seed = (uint32_t) times(&t) ^ ((uint32_t) getpid() << 16);
	if (seed == 0) seed = 0x2468ACEu;
	memset(&in, 0, sizeof in);
	in.rep = KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT;
	in.rep_ms = 170;
	newgame();
	load();
	for (;;) {
		if (xk_status(&pos) == XK_PLAYING && (pos.side > 0) == black) {
			engine_turn();
			memset(&in, 0, sizeof in);
			in.rep = KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT;
			in.rep_ms = 170;
		}
		save();
		draw(0);
		k = gui_input(&in, KEY_BACK, -1) & ~KEY_LONG;
		if (xk_status(&pos) != XK_PLAYING) {
			if (k == KEY_OK) { newgame(); continue; }
			if (k != KEY_BACK) continue;
		}
		if (k == KEY_BACK) {
			if (sel >= 0) { sel = -1; continue; }
			r = menu(&in);
			memset(&in, 0, sizeof in);
			in.rep = KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT;
			in.rep_ms = 170;
			if (r == 1) { save(); break; }
			continue;
		}
		if (k == KEY_UP && cy > 0) cy--;
		else if (k == KEY_DOWN && cy < 7) cy++;
		else if (k == KEY_LEFT && cx > 0) cx--;
		else if (k == KEY_RIGHT && cx < 7) cx++;
		else if (k == KEY_OK) {
			s = sqat(cx, cy);
			if (sel >= 0 && tgt(s)) {
				uint16_t m = xk_find(&pos, sel, s, XK_Q);

				sel = -1;
				if (m) mkmove(m, 1);
			} else if (pos.sq[s] != 0 && (pos.sq[s] > 0) == (pos.side > 0))
				select_sq(s);
			else
				sel = -1;
		}
	}
	gui_close();
	return 0;
}
