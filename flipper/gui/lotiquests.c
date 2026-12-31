/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotiquests - Galtzagorriak: what Loti has to do (scene of loti.h, quests.txt).
 *
 * From his things it is a list: the active quest first in the eye, those that are over at
 * the end, and below the hint of the chosen one.  OK makes a quest the active one: the
 * triangle that leads to its goal does not blink (lotiui.c).  The way is worked out here
 * for every place at once and kept in a file (waycore.h).
 *
 * The walk comes here too (CCT_NEWS), when something has changed that a quest depends on:
 * a new one is told of, a goal that has moved gets its way, and back he goes.
 */
#include <sys/types.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "loti.h"
#include "questcore.h"
#include "says.h"
#include "waycore.h"

#define ROWS	5
#define PERSON	0			/* a row: on the way to somebody */
#define NEARER	10			/* by so much, and the phone booth is worth a word */

static Quests q;
static uint8_t row[QUESTS + 1];
static int many;
static uint8_t dist[4096], next[2049];
static char text[QUEST_LINE + 40], title[QUEST_LINE + 8];

static void line(int n, char *to)	/* QUEST_LINE bytes */
{
	int fd = open(loti_data("quests"), O_RDONLY);

	to[0] = 0;
	if (fd < 0) return;
	if (lseek(fd, (off_t) n * QUEST_LINE, SEEK_SET) < 0 || read(fd, to, QUEST_LINE) != QUEST_LINE) to[0] = 0;
	to[QUEST_LINE - 1] = 0;
	close(fd);
}

/* What the list says of quest n. */
static void hint(int n, char *to)
{
	int goal;

	line(quest_done(&q, n) ? QUESTS + n - 1 : quest_step(&q, n, &goal), to);
}

/* The name of the person that L.s.follow means. */
static void person(char *to)
{
	int i;

	to[0] = 0;
	for (i = 1; i < 256; i++)
		if (q.index[i] == L.s.follow - CC_TOWARDS && loti_who(i, to)) return;
}

/* Loti above a message. */
static void alone(void)
{
	gui_clear();
	loti_sprite(0, GUI_W / 2 - 16, 1, 2, 0);
}

/* A quest begins, 1: he wants to follow it. */
static int begins(int n)
{
	strcpy(title, "New: ");
	line(n - 1, title + 5);
	hint(n, text);
	strcat(text, "|< follow it   > later");
	alone();
	return loti_asks(title, text) == 1;
}

static void ends(int n)
{
	strcpy(title, "Over: ");
	line(n - 1, title + 6);
	line(QUESTS + n - 1, text);
	alone();
	loti_popup(title, text);
}

/* How far it is, and from which booth that he knows it would be much nearer. */
static void far(void)
{
	char street[LOTI_TEXT];
	int i, at, best = -1, here = dist[L.s.place];

	if (here == 0) {			/* also a stop, as the secret tram's */
		alone();
		loti_popup(title, "It is here, or the way goes|on from here.");
		return;
	}
	sprintf(text, "About %d streets from here.|The triangle that does not|blink shows the way.", here);
	alone();
	loti_popup(title, text);
	for (i = 0; i < CC_BOOTHS; i++) {
		at = (int) cc_booth_at(i);
		if (!(L.s.booths[i / 8] >> i % 8 & 1) || at == L.s.place || dist[at] + NEARER > here) continue;
		if (best < 0 || dist[at] < dist[cc_booth_at(best)]) best = i;
	}
	if (best < 0) return;
	loti_say(SAY_BOOTH_1 + best, street);
	sprintf(text, "By phone booth it is nearer:|%.28s,|and then %d.", street, dist[cc_booth_at(best)]);
	alone();
	loti_popup(title, text);
}

/* The way to the goal of what he follows, if it is not in the file already.  tell: say
 * how far, or that nobody knows. */
static void aim(void)
{
	WayHead h, was;
	int fd = open(loti_home("way"), O_RDWR | O_CREAT, 0644), goal, old, fresh, found = 0, kept = 0;
	unsigned home;
	int in;

	memset(&was, 0, sizeof was);
	old = fd >= 0 && way_head(fd, &L.w, &was);
	fresh = L.s.follow && (!old || was.follow != L.s.follow);
	h.places = L.w.places;
	h.how = L.s.pack[CCI_PASSPORT] ? WAY_PAPERS : 0;
	h.goal = CC_NONE;
	if (L.s.follow >= CC_TOWARDS) {
		h.goal = (uint16_t) quest_person(&q, L.s.follow - CC_TOWARDS);
		home = quest_home(&q, L.s.follow - CC_TOWARDS, &in);
		if (h.goal == home && in) h.how |= WAY_HOME;
		person(title);
		if (h.goal == CC_NONE || (home == L.s.place && in)) {		/* he is with them, or nobody knows */
			if (h.goal == CC_NONE && title[0]) {
				alone();
				loti_popup(title, "Nobody can say how to get|there from here.");
			}
			L.s.follow = 0;
			h.goal = CC_NONE;
			fresh = 0;
		}
	} else if (L.s.follow) {
		(void) quest_step(&q, L.s.follow, &goal);
		h.goal = (uint16_t) quest_place(&q, goal);
		line(L.s.follow - 1, title);
		if (h.goal == CC_NONE && fresh) {
			alone();
			loti_popup(title, "Where that is, nobody has|told " LOTI_HIM " yet.");
		}
	}
	h.follow = L.s.follow;
	h.sig = (uint16_t) quest_sig(&L.s);
	if (h.goal != CC_NONE && L.w.places <= sizeof dist && (fresh || !old || was.goal != h.goal || (was.how ^ h.how) & WAY_PAPERS)) {
		gui_clear();
		gui_title(title);
		loti_tell(text, LOTI_CAP_HE " looks for the way...", sizeof text);
		gui_center(28, text, 0);
		gui_flush();
		found = way_find(L.world, &L.w, h.goal, h.how & WAY_PAPERS, dist, next);
		if (!found) h.goal = CC_NONE;
	}
	if (fd >= 0) {
		kept = way_write(fd, &h, found ? next : (uint8_t *) 0);
		if (close(fd) < 0) kept = 0;
	}
	if (!kept) {			/* a full card: no triangle, but the game goes on */
		L.s.ask = 2;
		if (L.s.follow) {
			alone();
			loti_popup("The card is full", LOTI_CAP_HE " cannot note the way|down: no triangle to follow.");
			L.s.follow = 0;
		}
	} else if (found && fresh) far();
}

/* What has begun since the last time, and is the active one over? */
static void news(void)
{
	int n, fresh = 0, first = 0, second = 0;

	L.s.ask = 0;
	if (L.s.pack[CCI_PASSPORT]) L.s.once |= CC_ONCE_PASS;
	if (L.s.haunt & CCG_SHOTS) L.s.once |= CC_ONCE_SHOT;
	for (n = 1; n <= QUESTS; n++) {
		if (L.s.news[(n - 1) / 8] >> (n - 1) % 8 & 1 || !quest_known(&q, n)) continue;
		if (n == 1 || quest_done(&q, n)) continue;
		fresh++;
		if (fresh == 1) first = n;
		if (fresh == 2) second = n;
	}
	if (L.s.follow && L.s.follow < CC_TOWARDS && (L.s.follow > QUESTS || quest_done(&q, L.s.follow))) {
		if (L.s.follow <= QUESTS) ends(L.s.follow);
		L.s.follow = 0;
	}
	if (fresh > 2) {			/* so many only in a game from before the list */
		sprintf(text, "%d things that " LOTI_HE " has begun|are on the new page Quests,|among " LOTI_HIS " things.", fresh);
		alone();
		loti_popup("Quests", text);
	} else {
		if (fresh && begins(first)) L.s.follow = (uint16_t) first;
		if (fresh == 2 && begins(second)) L.s.follow = (uint16_t) second;
	}
	/* last, or who leaves the game at a message (the phone saves then) would never see it */
	for (n = 1; n <= QUESTS; n++) if (quest_known(&q, n)) L.s.news[(n - 1) / 8] |= (uint8_t) (1 << (n - 1) % 8);
}

static void collect(void)
{
	int n, over;

	many = 0;
	if (L.s.follow >= CC_TOWARDS) row[many++] = PERSON;
	for (over = 0; over < 2; over++) for (n = 1; n <= QUESTS; n++)
		if (quest_known(&q, n) && quest_done(&q, n) == over) row[many++] = (uint8_t) n;
}

static const char *keys(int n)
{
	return n == PERSON || n == L.s.follow ? "OK stop following   Back" : quest_done(&q, n) ? "Back" : "OK follow it   Back";
}

static void draw(int sel, int top)
{
	int i, j, n, y, on;

	gui_clear();
	gui_title("Quests");
	for (i = 0; i < ROWS && top + i < many; i++) {
		n = row[top + i]; y = 8 + 7 * i; on = top + i == sel;
		if (on) gui_fill(0, y, GUI_W - 1, y + 6, 1);
		if (n == PERSON) { strcpy(title, "To "); person(title + 3); }
		else line(n - 1, title);
		gui_text(11, y + 1, title, on);
		if (n == PERSON || n == L.s.follow)		/* the triangle */
			for (j = 0; j < 3; j++) gui_vline(3 + j, y + 1 + j, y + 5 - j, !on);
		else if (quest_done(&q, n))			/* a tick */
			for (j = 0; j < 6; j++) gui_vline(2 + j, y + (j < 2 ? 3 + j : 6 - j), y + (j < 2 ? 4 + j : 7 - j) - (j == 5), !on);
	}
	for (i = 0; i < 3; i++) {				/* there is more */
		if (top + ROWS < many) gui_hline(121 + i, 125 - i, 39 + i, sel != top + ROWS - 1);
		if (top) gui_hline(123 - i, 123 + i, 10 + i, sel != top);
	}
	gui_hline(0, GUI_W - 1, 43, 1);
	if (row[sel] == PERSON) strcpy(text, "Until " LOTI_HE " is there.");
	else hint(row[sel], text);
	loti_lines(45, text);
	gui_text(1, 59, keys(row[sel]), 0);
	gui_flush();
}

int main(void)
{
	int sel = 0, top = 0, i, k, n, people, walk;

	loti_start(LF_ART | LF_GRAPH | LF_RATS);
	people = open(loti_data("people"), O_RDONLY);
	(void) quest_open(&q, &L.s, L.world, &L.w, L.graph, L.ratmem, people);
	walk = L.s.tale == CCT_NEWS;
	news();
	aim();
	if (walk) {
		L.s.tale = CCT_START;
		loti_scene(CCS_WALK);
	}
	collect();
	for (i = 0; i < many; i++) if (row[i] == L.s.follow) sel = i;
	for (;;) {
		if (sel >= many) sel = many - 1;
		if (sel < top) top = sel;
		if (sel >= top + ROWS) top = sel - ROWS + 1;
		draw(sel, top);
		LOTI_TOUCH_LIST(8, 7, ROWS, GUI_W, &sel, top, many, 0, keys(row[sel]));
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_BACK) loti_scene(CCS_BAG);
		if (k == KEY_UP) sel = (sel + many - 1) % many;
		if (k == KEY_DOWN) sel = (sel + 1) % many;
		if (k != KEY_OK) continue;
		n = row[sel];
		if (n == PERSON || n == L.s.follow) L.s.follow = 0;
		else if (quest_done(&q, n)) continue;
		else L.s.follow = (uint16_t) n;
		aim();
		if (n == PERSON) { collect(); sel = top = 0; }
	}
}
