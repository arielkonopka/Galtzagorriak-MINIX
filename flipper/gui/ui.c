/* ui - list, message and keyboard screens for the ported stock apps
 * (infrared, archive; spec Phase 7).  The look of the other GUI apps
 * (lfrfid.c): an inverse title bar, five rows, the selected row inverse,
 * a scroll mark on the right.  A list asks for its items one row at a
 * time (ui_item_fn), so a directory or a remote file is never held whole
 * in RAM: the caller reads the rows on screen from the file each time.
 * All on the stack: no .bss.
 */
#include <sys/types.h>
#include <fcntl.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "gui.h"
#include "ui.h"
#include "gm.h"

/* The launcher's Repeat setting (#361): a held Up/Down repeats every so
 * many ms in the lists, as in the launcher; "Repeat: off" or 0 is none.
 * Read from /etc/launcher.conf at each list (no .bss), 128 B at a time
 * without stdio (no 1 KB buffer); GUI_REP_MS when the line is missing. */
static int rep_ms(void)
{
	char b[129], *l, *e;
	int fd, n, keep = 0, ms = GUI_REP_MS;

	if ((fd = open("/etc/launcher.conf", O_RDONLY)) < 0) return ms;
	while ((n = (int) read(fd, b + keep, sizeof b - 1 - keep)) > 0) {
		n += keep;
		b[n] = 0;
		for (l = b; (e = strchr(l, '\n')) != NULL; l = e + 1) {
			*e = 0;
			if (strncmp(l, "Repeat:", 7) != 0) continue;
			for (l += 7; *l == ' ' || *l == '\t'; l++) ;
			ms = strncmp(l, "off", 3) == 0 ? 0 : atoi(l);
		}
		keep = (int) strlen(l);		/* a line cut by the 128 B */
		if (keep >= (int) sizeof b - 1) keep = 0;
		memmove(b, l, (size_t) keep);
	}
	close(fd);
	return ms < 0 ? 0 : ms;
}

int ui_list(const char *title, ui_item_fn item, void *ctx, int n, int sel,
	int right, int *key)
{
	char buf[UI_ITEM];
	int top, i, k;
	struct gui_in in;

	memset(&in, 0, sizeof in);
	in.rep_ms = (unsigned short) rep_ms();
	in.rep = in.rep_ms ? KEY_UP | KEY_DOWN : 0;	/* hold = repeat (#361) */

	if (n <= 0) return -1;
	if (sel < 0 || sel >= n) sel = 0;
	top = sel - sel % UI_ROWS;
	for (;;) {
		gui_clear();
		gui_title(title);
		for (i = 0; i < UI_ROWS && top + i < n; i++) {
			if (item(ctx, top + i, buf) < 0) strcpy(buf, "?");
			buf[UI_ITEM - 1] = 0;
			gui_text(6, 14 + i * 10, buf, top + i == sel);
		}
		if (n > UI_ROWS) {		/* where we are: a bar on the right */
			int h = 50 * UI_ROWS / n, y = 12 + 50 * top / n;

			if (h < 3) h = 3;
			gui_vline(126, y, y + h - 1, 1);
		}
		gui_flush();
		k = gui_input(&in, 0, -1) & ~KEY_LONG;
		if (k == KEY_BACK) { if (key) *key = KEY_BACK; return -1; }
		if (k == KEY_UP) sel = (sel + n - 1) % n;
		if (k == KEY_DOWN) sel = (sel + 1) % n;
		if (k == KEY_LEFT) sel = sel >= UI_ROWS ? sel - UI_ROWS : 0;
		if (k == KEY_RIGHT && !right)
			sel = sel + UI_ROWS < n ? sel + UI_ROWS : n - 1;
		if (k == KEY_OK || (k == KEY_RIGHT && right)) {
			if (key) *key = k;
			return sel;
		}
		top = sel - sel % UI_ROWS;
	}
}

struct fixed { const char *const *items; };

static int fixed_item(void *ctx, int i, char *buf)
{
	strncpy(buf, ((struct fixed *) ctx)->items[i], UI_ITEM - 1);
	buf[UI_ITEM - 1] = 0;
	return 0;
}

int ui_menu(const char *title, const char *const *items, int n)
{
	struct fixed f;

	f.items = items;
	return ui_list(title, fixed_item, &f, n, 0, 0, NULL);
}

void ui_msg(const char *l1, const char *l2)
{
	gui_clear();
	gui_center(22, l1, 0);
	if (l2) gui_center(36, l2, 0);
	gui_flush();
}

void ui_note(const char *l1, const char *l2)
{
	ui_msg(l1, l2);
	gui_key();
}

/* ---- the folder picker ----
 * The look and the keys of libgm's gm_pick (winsrv draws that one): the
 * title in capitals with a/b at the right, eight rows of 6 pixels, the
 * selected row a full bar with ">" before it, ">" at the right of a folder
 * and of "..", a scroll mark in the last column, a rule and the hint line.
 * Up and Down move (no wrap), OK opens or chooses, Back cancels: ".." is
 * the way up, as in the window apps. */

#define PK_PATH 128
#define PK_VIS 8
#define PK_ROWY(i) (7 + (i) * 6)
#define PK_HINTY 58

struct pick { char dir[PK_PATH]; const char *ext; int dirs; };

static void pick_draw(const struct pick *p, const char *title, int n, int sel,
		      int top)
{
	char t[27], name[GM_DIRNAME + 1], pos[12], *q;
	int i, y, kind, room, b, a;

	for (i = 0; i < 26 && title[i] != 0; i++)
		t[i] = (char) (title[i] >= 'a' && title[i] <= 'z' ? title[i] - 32
								  : title[i]);
	t[i] = 0;
	gui_clear();
	gui_title(t);
	if (n > PK_VIS) {			/* "a/b" at the right */
		q = pos + 11;
		*q = 0;
		for (b = n; ; b /= 10) { *--q = (char) ('0' + b % 10); if (b < 10) break; }
		*--q = '/';
		for (a = sel + 1; ; a /= 10) { *--q = (char) ('0' + a % 10); if (a < 10) break; }
		gui_text(GUI_W - (int) strlen(q) * 4 - 1, 1, q, 1);
	}
	for (i = 0; i < PK_VIS && top + i < n; i++) {
		y = PK_ROWY(i);
		if (gm_pickrow(p->dir, p->ext, p->dirs, top + i, name, &kind) != 1)
			break;
		if (top + i == sel) {
			gui_fill(0, y - 1, GUI_W - 1, y + 5, 1);
			gui_text(1, y, ">", 1);
		}
		room = kind == GM_DIR_FILE || kind == GM_DIR_USE ? 29 : 27;
		if ((int) strlen(name) > room) name[room] = 0;
		gui_text(6, y, name, top + i == sel);
		if (kind != GM_DIR_FILE && kind != GM_DIR_USE)
			gui_text(GUI_W - 6, y, ">", top + i == sel);
	}
	if (n > PK_VIS) {			/* the scroll mark at x = 127 */
		int h6 = PK_VIS * 6, len = h6 * PK_VIS / n, off = h6 * top / n;
		int sy = PK_ROWY(sel - top);

		if (len < 2) len = 2;
		for (i = 6 + off; i < 6 + off + len && i < 55; i++)
			if (i > 6) gui_pixel(GUI_W - 1, i, i < sy - 1 || i > sy + 5);
	}
	gui_hline(0, GUI_W - 1, PK_HINTY - 2, 1);
	gui_text(1, PK_HINTY, n > 0 ? "OK Open  Back" : "Back", 0);
	gui_flush();
}

int ui_pick(const char *title, char *path, int size, const char *ext, int dirs)
{
	struct pick p;
	char name[GM_DIRNAME + 1];
	int n, sel = 0, top = 0, k, r;
	struct gui_in in;

	memset(&in, 0, sizeof in);
	in.rep_ms = (unsigned short) rep_ms();
	in.rep = in.rep_ms ? KEY_UP | KEY_DOWN : 0;	/* hold = repeat (#361) */
	gm_pickdir(p.dir, sizeof p.dir, path);
	p.ext = ext;
	p.dirs = dirs ? 1 : 0;
	for (;;) {
		n = gm_pickrow(p.dir, p.ext, p.dirs, -1, name, NULL);
		if (n < 0) n = 0;
		if (sel >= n) sel = n > 0 ? n - 1 : 0;
		if (sel < top) top = sel;
		if (sel >= top + PK_VIS) top = sel - PK_VIS + 1;
		pick_draw(&p, title, n, sel, top);
		k = gui_input(&in, 0, -1) & ~KEY_LONG;
		if (k == KEY_BACK) return 0;
		if (k == KEY_UP && sel > 0) sel--;
		else if (k == KEY_DOWN && sel + 1 < n) sel++;
		else if (k == KEY_OK && n > 0) {
			r = gm_pickstep(p.dir, sizeof p.dir, p.ext, p.dirs, sel,
					path, size);
			if (r > 0) return 1;
			if (r < 0) ui_note("path too long", NULL);
			else sel = top = 0;
		}
	}
}

/* As lfrfid's keyboard: three rows of ten characters (the current case),
 * then Shift (lower, UPPER, digits and symbols), Bksp, Del, Ret. */
#define KB_COLS		10
#define KB_FKEYS	4
int ui_text(const char *title, char *buf, int max)
{
	static const char *const cs[3] = {	/* exactly 30 each */
		"abcdefghijklmnopqrstuvwxyz .-_",
		"ABCDEFGHIJKLMNOPQRSTUVWXYZ .-_",
		"0123456789@#$%&()+=,.!?*-_ :;~"
	};
	static const char *const fn[KB_FKEYS] = { "Shift", "Bksp", "Del", "Ret" };
	int mode = 0, cx = 0, cy = 0, k, len = strlen(buf), r, c, w;
	struct gui_in in;

	memset(&in, 0, sizeof in);	/* the arrows repeat when held (#361) */
	in.rep_ms = (unsigned short) rep_ms();
	in.rep = in.rep_ms ? KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT : 0;
	for (;;) {
		gui_clear();
		gui_title(title);
		gui_text(2, 10, buf, 0);
		gui_vline(2 + len * 4, 8, 15, 1);
		for (r = 0; r < 3; r++)
			for (c = 0; c < KB_COLS; c++) {
				char s[2];

				s[0] = cs[mode][r * KB_COLS + c];
				s[1] = 0;
				gui_text(4 + c * 12, 22 + r * 10, s,
					r == cy && c == cx);
			}
		for (c = 0; c < KB_FKEYS; c++)
			gui_text(3 + c * 31, 54, fn[c], cy == 3 && c == cx);
		gui_flush();
		w = (cy < 3) ? KB_COLS : KB_FKEYS;
		k = gui_input(&in, 0, -1) & ~KEY_LONG;
		if (k == KEY_BACK) return 0;
		if (k == KEY_UP) cy = (cy + 3) % 4;
		if (k == KEY_DOWN) cy = (cy + 1) % 4;
		if (k == KEY_LEFT) cx = (cx + w - 1) % w;
		if (k == KEY_RIGHT) cx = (cx + 1) % w;
		if (cy == 3) { if (cx >= KB_FKEYS) cx = KB_FKEYS - 1; }
		else if (cx >= KB_COLS) cx = KB_COLS - 1;
		if (k != KEY_OK) continue;
		if (cy < 3) {
			if (len < max - 1) {
				buf[len++] = cs[mode][cy * KB_COLS + cx];
				buf[len] = 0;
			}
		} else switch (cx) {
		case 0: mode = (mode + 1) % 3; break;
		case 1: if (len > 0) buf[--len] = 0; break;
		case 2: len = 0; buf[0] = 0; break;
		case 3: return len > 0;
		}
	}
}
