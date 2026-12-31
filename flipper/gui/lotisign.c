/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotisign - Galtzagorriak: what stands in the street and has more to it than
 * one line (scene of loti.h): locks, and the notices on advertising columns.
 *
 * The street (lotiui.c) is the largest program of the game and needs its memory
 * in one piece, so what one looks at on purpose is here.  CcState.foe_hp says
 * which: CC_SIGN_LOCK or CC_SIGN_NOTES.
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

#define BIG	3			/* the picture, times larger */

static void draw(int tile)
{
	unsigned char b[32];
	int x, y;

	gui_clear();
	if (loti_bits(tile, b))
		for (y = 0; y < 16; y++) for (x = 0; x < 16; x++)
			if (b[2 * y + x / 8] & 0x80 >> x % 8)
				gui_fill(GUI_W / 2 + BIG * (x - 8), BIG * y, GUI_W / 2 + BIG * (x - 8) + BIG - 1, BIG * y + BIG - 1, 1);
	loti_status();
	gui_flush();
}

static void say(const char *title, int n)
{
	char text[LOTI_TEXT];

	loti_say(n, text);
	loti_popup(title, text);
	draw(L.s.foe_hp == CC_SIGN_NOTES ? V_COLUMN : V_LOCKED);
}

static void lock(void)
{
	static const char *const what[] = { "A door", "A chest", "A safe" };
	static const unsigned short said[] = { SAY_LOCK_NOHAND, SAY_LOCK_HARD, SAY_LOCK_SLIPS, 0, SAY_LOCK_EMPTY };
	CcLock l;
	char title[GUI_COLS], text[LOTI_TEXT], *n;
	int i = cc_lock(L.s.place, &l), r;

	if (i < 0) return;
	draw(V_LOCKED);
	sprintf(title, "%s, lock %s", what[l.kind], loti_levels[l.grade - 1]);
	if (!(L.s.opened[i / 8] >> i % 8 & 1)) say(title, SAY_LOCK_DOOR + l.kind);
	r = cc_pick(&L.s, L.s.place);
	if (r != CCO_OPENS) { say(title, said[r]); return; }
	loti_say(l.kind == CCQ_DOOR ? SAY_LOCK_ROOM : SAY_LOCK_COINS, text);
	if ((n = strstr(text, "##")) != 0) {
		n[0] = (char) (CC_IN_LOCK(l) > 9 ? '0' + CC_IN_LOCK(l) / 10 : ' ');
		n[1] = (char) ('0' + CC_IN_LOCK(l) % 10);
	}
	draw(V_LOCKED);			/* with the new coins below */
	loti_popup(title, text);
}

/* The notices on a column are from different times: each look finds one of them. */
static void notices(void)
{
	char note[NOTICE_SIZE + 1];
	struct tms t;
	unsigned n;
	int k = -1, fd;

	draw(V_COLUMN);
	if (CC_ALFRED(&L.s) == CCA_FOUND) {	/* this time it is he who has something to tell */
		cc_alfred(&L.s, CCA_WRITTEN);
		L.s.coins = (uint8_t) (L.s.coins > 255 - CC_FINDER ? 255 : L.s.coins + CC_FINDER);
		say((char *) 0, SAY_ALFRED_WRITE);
		say((char *) 0, SAY_ALFRED_COINS);
		return;
	}
	n = 1 + (unsigned) (times(&t) + time((time_t *) 0)) % (NOTICES - 1);
	if (!CC_ALFRED(&L.s) && n % 5 == 0) n = 0;	/* the snake: one of five until he has read it */
	if ((fd = open(loti_data("notices"), O_RDONLY)) >= 0) {
		if (lseek(fd, (off_t) n * NOTICE_SIZE, SEEK_SET) >= 0) k = read(fd, note, NOTICE_SIZE);
		close(fd);
	}
	if (k <= 0) return;
	note[k] = 0;
	if (n == 0 && !CC_ALFRED(&L.s)) cc_alfred(&L.s, CCA_READ);
	loti_popup("Advertising column", note);
}

int main(void)
{
	loti_start(LF_ART);
	if (L.s.foe_hp == CC_SIGN_NOTES) notices();
	else if (L.p.poi == CC_LOCKED) lock();
	loti_scene(CCS_WALK);
	return 0;
}
