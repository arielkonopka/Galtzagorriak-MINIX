/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotipeople - Galtzagorriak: whom Loti has met, and the story of each (scene of
 * loti.h; the people file is made by flipper/tools/mkpeople.py).  To one who lives
 * somewhere the triangle can lead him, as to the goal of a quest (lotiquests.c).
 */
#include <sys/types.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "loti.h"

#define ROWS	6
#define HINT	"OK their story   Back"
#define PAGE	"< > another one   Back"
#define LEAD	"< > another   OK to them   Back"

static uint8_t met[8 * CC_MET];		/* their numbers */
static int count, all, file;
static CcPerson who;
static uint8_t home_of[256];		/* the person of each who lives in a place */

static int person(int n)
{
	return lseek(file, (off_t) (CC_PEOPLE_AT + (long) sizeof who * n), SEEK_SET) >= 0 &&
	       read(file, (char *) &who, sizeof who) == (int) sizeof who;
}

static void begin(void)
{
	uint8_t bits[CC_MET];
	int n, fd = open(loti_home("rats"), O_RDONLY);
	long end = (long) lseek(file, (off_t) 0, SEEK_END);

	memset(home_of, CC_NOBODY, sizeof home_of);
	if (lseek(file, (off_t) 0, SEEK_SET) >= 0) (void) !read(file, (char *) home_of, sizeof home_of);

	all = (int) ((end - CC_PEOPLE_AT) / (long) sizeof who);
	if (all < 0) all = 0;
	if (all > CC_NOBODY) all = CC_NOBODY;
	memset(bits, 0, sizeof bits);
	if (fd < 0) return;
	if (lseek(fd, (off_t) CC_MET_AT, SEEK_SET) >= 0) (void) read(fd, (char *) bits, sizeof bits);
	close(fd);
	for (n = 0; n < all; n++) if (bits[n / 8] >> n % 8 & 1) met[count++] = (uint8_t) n;
}

static void list(int sel, int top)
{
	char line[GUI_COLS + 1];
	int i;

	gui_clear();
	sprintf(line, "People met: %d", count);	/* not how many there are */
	gui_title(line);
	if (count == 0) {
		gui_center(24, "Nobody yet.", 0);
		gui_center(32, "Walk into somebody.", 0);
	}
	for (i = 0; i < ROWS && top + i < count; i++) {
		if (!person(met[top + i])) continue;
		if (top + i == sel) gui_fill(0, 9 + 8 * i, GUI_W - 1, 16 + 8 * i, 1);
		gui_text(4, 10 + 8 * i, who.name, top + i == sel);
	}
	gui_text(1, 58, count ? HINT : "Back", 0);
	gui_flush();
}

static void picture(int n, int x)
{
	if (n == 0xFFFF) return;
	if (n & 0x8000) loti_sprite(n & 0x7FFF, x, 9, 1, 0);
	else loti_tile(n, x, 9);
}

/* Has the person a place to be found at? */
static int lives(int n)
{
	int i;

	for (i = 1; i < (int) sizeof home_of; i++) if (home_of[i] == n) return 1;
	return 0;
}

static void page(int sel)
{
	char line[GUI_COLS + 1], story[sizeof who.story + 40];
	const char *t;
	int n, x, y = 27;

	gui_clear();
	if (person(met[sel])) {
		gui_title(who.name);
		picture(who.picture[0], 2);
		picture(who.picture[1], 18);
		x = who.picture[1] == 0xFFFF ? 22 : 38;
		/* a long one goes on below */
		for (n = (GUI_W - x) / 4; n < (int) strlen(who.where) && who.where[n] != ' '; n--) ;
		if (n < (int) strlen(who.where)) { gui_text(x, 18, who.where + n + 1, 0); who.where[n] = 0; }
		gui_text(x, 11, who.where, 0);
		loti_tell(story, who.story, sizeof story);
		for (t = story; *t && y < 57; y += 6) {
			for (n = 0; *t && *t != '|'; t++) if (n < GUI_COLS) line[n++] = *t;
			line[n] = 0;
			if (*t) t++;
			gui_text(2, y, line, 0);
		}
	}
	gui_text(1, 58, lives(met[sel]) ? LEAD : PAGE, 0);
	gui_flush();
}

int main(void)
{
	int k, sel = 0, top = 0, reading = 0;

	loti_start(LF_ART);
	if ((file = open(loti_data("people"), O_RDONLY)) >= 0) begin();
	for (;;) {
		if (sel < top) top = sel;
		if (sel >= top + ROWS) top = sel - ROWS + 1;
		if (reading) {
			page(sel);
			LOTI_TOUCH(TOUCH_OK);
			k = loti_key(KEY_OK | KEY_BACK, KEY_LEFT | KEY_RIGHT | KEY_UP | KEY_DOWN);
			LOTI_TOUCH(TOUCH_BEFORE);
		} else {
			list(sel, top);
			LOTI_TOUCH_LIST(9, 8, ROWS, GUI_W, &sel, top, count, 0, HINT);
			k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		}
		if (k == KEY_OK && reading && count && lives(met[sel]) &&
		    loti_asks(who.name, "Shall the triangle lead " LOTI_HIM "|there?|< yes   > no") == 1) {
			L.s.follow = (uint16_t) (CC_TOWARDS + met[sel]);
			L.s.tale = CCT_NEWS;
			loti_scene(CCS_QUESTS);
		}
		if (k == KEY_BACK && !reading) loti_scene(CCS_BAG);
		if (k == KEY_BACK || k == KEY_OK) { reading = !reading && count; continue; }
		if (count == 0) continue;
		if (k == KEY_UP || k == KEY_LEFT) sel = (sel + count - 1) % count;
		if (k == KEY_DOWN || k == KEY_RIGHT) sel = (sel + 1) % count;
	}
}
