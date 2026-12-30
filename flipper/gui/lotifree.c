/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotifree - Galtzagorriak: the cards behind the wheels of Bierut's safe, a game of
 * FreeCell (src/lib/galtzcity/freecore.h).  A part of lotigong, not a scene.
 *
 * The screen has two shades and a card has a colour, so the black suits are white on
 * black.  A long column shows its last six cards, and Up looks at those above them.
 */
#include <sys/types.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "loti.h"
#include "freecore.h"
#include "says.h"

#define TOP		10		/* where the columns begin */
#define SHOWN		7		/* strips of a column, */
#define STRIP		7		/* so high */
#define PAGE		5		/* cards that one Up goes back */
#define HOP		60		/* ms: a card that goes home by itself */

static Free f;
static int sel, hold, off;		/* the pile he is at, the one he took from or -1; cards above the picture */

/*---- the table on the memory card ----------------------------------------*/

/* A table that is won is as good: he may have lost his way to the pistol with the
 * last of the battery. */
static int load(int deal)
{
	int fd = open(loti_home("cards"), O_RDONLY), ok;

	memset(&f, 0, sizeof f);
	if (fd < 0) return 0;
	ok = read(fd, (char *) &f.t, sizeof f.t) == (int) sizeof f.t && f.t.deal == deal && free_sound(&f.t);
	close(fd);
	return ok;
}

/* After each move: he may be called away.  A card that is full loses only this. */
static void keep(void)
{
	int fd = open(loti_home("cards"), O_WRONLY | O_CREAT, 0600);

	if (fd < 0) return;
	(void) !write(fd, (char *) &f.t, sizeof f.t);
	close(fd);
}

int loti_dealt(int deal) { return load(deal); }

/*---- the picture ---------------------------------------------------------*/

static void suit(int s, int x, int y, int on)
{
	static const unsigned char pic[4][5] = {	/* rows of 5, the left is bit 4 */
		{ 0x0E, 0x0E, 0x1B, 0x1F, 0x04 },
		{ 0x04, 0x0E, 0x1F, 0x0E, 0x04 },
		{ 0x0A, 0x1F, 0x1F, 0x0E, 0x04 },
		{ 0x04, 0x0E, 0x1F, 0x1F, 0x04 },
	};
	int i, j;

	for (j = 0; j < 5; j++) for (i = 0; i < 5; i++)
		if (pic[s][j] >> (4 - i) & 1) gui_pixel(x + i, y + j, on);
}

/* A card's strip, 15 wide, its upper line at y and h down to the next one.  line: 1 that
 * line is to be seen, 2 dotted, below a card of the same colour (it must not run into
 * the rank).  A card in his hand has the half with the suit turned over. */
static void strip(int c, int x, int y, int h, int line, int held)
{
	static const char rank[13][3] = { "A", "2", "3", "4", "5", "6", "7", "8", "9", "1O", "J", "Q", "K" };
	int dark = !FREE_RED(c), r = FREE_RANK(c), i;

	gui_fill(x, y, x + 14, y + h - 1, dark);
	if (!dark) { gui_vline(x, y, y + h - 1, 1); gui_vline(x + 14, y, y + h - 1, 1); }
	for (i = dark; line && i < 15 - dark; i += line) gui_pixel(x + i, y, !dark);
	gui_text(x + (r == 9 ? 1 : 2), y + 1, rank[r], dark);
	if (held) gui_fill(x + 9, y + 1, x + 13, y + h - 1, !dark);
	suit(FREE_SUIT(c), x + 9, y + 1, dark == held);
}

/* An arrow under a column, hollow when what he holds may not go there. */
static void arrow(int x, int y, int full)
{
	int i;

	for (i = 0; i < 4; i++) {
		if (full || i == 3) gui_hline(x + 7 - i, x + 7 + i, y + i, 1);
		else { gui_pixel(x + 7 - i, y + i, 1); gui_pixel(x + 7 + i, y + i, 1); }
	}
}

static void column(int p)
{
	int n = f.t.n[p], x = 16 * p, y = TOP, first = n > SHOWN ? n - SHOWN + 1 : 0, last = n, i, c, was = -1;
	int run = hold == p ? free_run(&f, p) : 0;
	char t[16];

	if (p == sel && n > SHOWN) {
		first = off;
		last = first + SHOWN - (first > 0);
		if (last < n) last--;
	}
	if (!n) gui_frame(x, y, x + 14, y + 7);
	if (first) {
		sprintf(t, "+%d", first);
		gui_text(x + 3, y, t, 0);
		y += STRIP;
	}
	for (i = first; i < last; i++, y += STRIP) {
		c = f.t.col[p][i];
		strip(c, x, y, STRIP, was < 0 ? FREE_RED(c) : was == FREE_RED(c) ? 2 : 0, i >= n - run);
		was = FREE_RED(c);
	}
	if (n) gui_hline(x, x + 14, y, 1);
	if (last < n) {
		sprintf(t, "+%d", n - last);
		gui_text(x + 3, y + 1, t, 0);
		y += STRIP;
	}
	if (p == sel) arrow(x, y + 2 > GUI_H - 4 ? GUI_H - 4 : y + 2, hold < 0 || hold == p || free_can(&f, hold, p) > 0);
}

static void draw(void)
{
	int p, c, x;

	gui_clear();
	for (p = FREE_CELL; p < FREE_PILES; p++) {
		x = 16 * (p - FREE_CELL);
		c = p < FREE_HOME ? f.t.cell[p - FREE_CELL] : f.t.home[p - FREE_HOME] ? 4 * (f.t.home[p - FREE_HOME] - 1) + p - FREE_HOME : FREE_NONE;
		if (c != FREE_NONE) {
			strip(c, x, 0, 7, FREE_RED(c), hold == p);
			gui_hline(x, x + 14, 6, 1);
		} else {
			gui_frame(x, 0, x + 14, 6);
			if (p >= FREE_HOME) suit(p - FREE_HOME, x + 5, 1, 1);
		}
		if (p != sel) continue;
		if (hold < 0 || hold == p || free_can(&f, hold, p)) gui_fill(x, 8, x + 14, 8, 1);
		else for (c = 0; c < 15; c += 2) gui_pixel(x + c, 8, 1);
	}
	for (p = 0; p < FREE_COLS; p++) column(p);
	gui_flush();
}

/*---- his moves -----------------------------------------------------------*/

static void at(int p)
{
	sel = p;
	off = p < FREE_COLS && f.t.n[p] > SHOWN ? f.t.n[p] - SHOWN + 1 : 0;
}

static void settle(void);

/* The cards as they are dealt, and what goes home from there is no move. */
static void begin(int deal)
{
	free_deal(&f, (unsigned) deal);
	at(0);
	settle();
	f.logs = 0;
}

/* What nobody will miss goes home, a card at a time.  The keys of that time wait. */
static void settle(void)
{
	hold = -1;
	at(sel);
	draw();
	while (free_auto(&f)) {
		at(sel);
		draw();
		(void) poll((struct pollfd *) 0, 0, HOP);
	}
	if (free_won(&f)) loti_settle();	/* but none may take the good news away */
	keep();
}

static void put(int to)
{
	char t[LOTI_TEXT];
	int n = free_can(&f, hold, to), k;

	if (!n) return;
	if (n > 1 && !f.t.n[to]) {		/* an empty column takes any number of them */
		loti_say(SAY_CARDS_MANY, t);
		if ((k = loti_ask(t)) == 0) return;
		if (k == 2) n = 1;
	}
	free_move(&f, hold, to, n);
	settle();
}

/* OK twice on the same card: home, or else out of the way. */
static void away(void)
{
	int p = FREE_HOME;

	if (!free_can(&f, hold, p))
		for (p = FREE_CELL; p < FREE_HOME && !free_can(&f, hold, p); p++) ;
	if (p < FREE_HOME || free_can(&f, hold, p)) put(p);
	else hold = -1;
}

static void tell(int n)
{
	char t[LOTI_TEXT];

	loti_say(n, t);
	loti_popup((char *) 0, t);
}

/* The game with this number, as it was left or from the start.  1: he has won, 0: he
 * has gone, and it stays as it is. */
int loti_cards(int deal)
{
	char t[LOTI_TEXT];
	int k;

	hold = -1;
	if (load(deal)) at(0);
	else {
		tell(SAY_CARDS_FIRST); tell(SAY_CARDS_RULES); tell(SAY_CARDS_KEYS);
		begin(deal);
	}
	LOTI_TOUCH_CARDS(&sel);
	while (!free_won(&f)) {
		draw();
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
		if (k == KEY_LEFT) at((sel & 8) | ((sel + 7) & 7));
		if (k == KEY_RIGHT) at((sel & 8) | ((sel + 1) & 7));
		if (k == KEY_UP && sel < FREE_COLS) {
			if (off > 0) off = off > PAGE ? off - PAGE : 0;
			else at(sel + 8);
		} else if (k == KEY_DOWN) {
			if (sel >= FREE_COLS) at(sel - 8);
			else if (f.t.n[sel] > SHOWN && (off += PAGE) > f.t.n[sel] - SHOWN + 1) at(sel);
		}
		if (k == KEY_OK) {
			if (hold < 0) { if (free_top(&f, sel) != FREE_NONE) hold = sel; at(sel); }
			else if (hold == sel) away();
			else put(sel);
		}
		if (k != KEY_BACK) continue;
		if (hold >= 0) { hold = -1; continue; }
		loti_say(SAY_CARDS_BACK, t);
		k = loti_ask(t);
		if (k == 2) break;
		if (k == 1 && free_undo(&f)) { at(sel); keep(); }
		if (k == 3) begin(deal);
	}
	LOTI_TOUCH(TOUCH_NOTHING);
	return free_won(&f);
}
