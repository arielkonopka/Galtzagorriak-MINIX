/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotititle - Galtzagorriak: the title screen, the program the launcher
 * starts.  Go on with the saved game, in the scene it was left in, or begin a
 * new one (loti.h).
 */
#include <sys/types.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "loti.h"
#include "sync.h"

#define HOME_DIR	"/home/flipper/.loti"

/* The name, twice as large, white on the black sky. */
static void big(const char *s)
{
	int x = (GUI_W - 8 * 13) / 2, i, j, row;

	for (; *s; s++, x += 8)
		for (j = 0; j < 12; j++) {
			row = gui_glyph_row(*s, j / 2);
			for (i = 0; i < 8; i++)
				if (row & 0x80 >> i / 2) gui_pixel(x + i, 1 + j, 0);
		}
}

/* Which game this is, for the phone. */
static void version(void)
{
	char b[8];
	int n = sprintf(b, "%d.%d\n", CS_GAME >> 8, CS_GAME & 0xFF);
	int fd = open(loti_home("version"), O_WRONLY | O_CREAT | O_TRUNC, 0644);

	if (fd < 0) return;
	(void) write(fd, b, (size_t) n);
	close(fd);
}

/* A game the phone has sent (sync.h).  When it is taken, start over. */
static void inbox(int old)
{
	int r = cs_check(HOME_DIR, old ? L.s.sum : 0, L.w.places), fd;

	if (r == CS_NONE) return;
	if (r == CS_NEWER) {
		loti_popup("From the phone", "A newer game sent it.|Update loti here.");
		return;
	}
	if (r == CS_BAD) {
		loti_popup("From the phone", "It arrived damaged.|Send it again.");
		cs_drop(HOME_DIR);
		return;
	}
	if (r == CS_DONE || (r == CS_CONFLICT &&
	    (fd = loti_ask("Both games moved on.|Which one is to go on?|< phone's  > this one")) != 1)) {
		if (r == CS_DONE || fd == 2) cs_drop(HOME_DIR);
		return;			/* Back: ask again next time */
	}
	if (!cs_apply(HOME_DIR)) {
		loti_popup("From the phone", "The card is full or|cannot be written.");
		return;
	}
	loti_popup("From the phone", "The game is back.");
	gui_close();
	for (fd = 3; fd < 20; fd++) close(fd);
	execl("/usr/bin/loti", "loti", (char *) 0);
	(void) unlink(loti_home("lock"));
	_exit(1);
}

int main(void)
{
	int old = loti_start(LF_ART), sel = 0, k;
	char name[CC_NAME], line[CC_NAME + 16], *full;

	if ((full = getenv("LOTI_FULL")) != 0 && *full) {	/* lotihop.c */
		loti_popup("Not enough memory", "Close another program|and come back.");
		(void) putenv("LOTI_FULL=");
	}
	version();
	inbox(old);
	if (!cc_name(L.world, &L.w, L.p.name, name)) name[0] = 0;
	k = GUI_COLS - 7 - sprintf(line, "%u", (unsigned) L.s.steps);
	if (k < CC_NAME) name[k] = 0;		/* as much as fits on the line */
	sprintf(line, "%s, step %u", name, (unsigned) L.s.steps);
	LOTI_TOUCH(TOUCH_TITLE);
	for (;;) {
		loti_paint(loti_data("title.pbm"));
		gui_fill(0, 0, GUI_W - 1, 14, 1);
		big("Galtzagorriak");
		loti_sprite(0, 98, 29, 1, 1);
		if (old) {
			if (sel == 0) gui_fill(0, 49, 63, 56, 1);
			else gui_fill(64, 49, GUI_W - 1, 56, 1);
			gui_text(16, 50, "Continue", sel == 0);
			gui_text(78, 50, "New game", sel == 1);
			gui_center(58, sel == 0 ? line : "Somebody else oversleeps", 0);
		} else {
			gui_fill(0, 49, GUI_W - 1, 56, 1);
			gui_center(50, "New game", 1);
			sprintf(line, "%s has overslept", loti_name());
			gui_center(58, line, 0);
		}
		gui_flush();
		k = loti_key(KEY_OK | KEY_BACK, 0);
		if (k == KEY_BACK) {
			(void) unlink(loti_home("lock"));
			gui_close();
			return 0;
		}
		if (k == KEY_LEFT || k == KEY_UP) sel = 0;
		if (old && (k == KEY_RIGHT || k == KEY_DOWN)) sel = 1;
		if (k != KEY_OK) continue;
		if (sel == 1) {
			if (loti_ask("Put this game away and|begin again?|< new game   > keep playing") != 1) continue;
			loti_new();
		}
		loti_scene(L.s.scene < CCS_SCENES ? L.s.scene : CCS_WALK);
	}
}
