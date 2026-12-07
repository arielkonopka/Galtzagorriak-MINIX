/* SPDX-License-Identifier: GPL-3.0-or-later
 * pick - the file and folder picker for window apps (#608), part of libgm
 * (gm.c includes it).  A modal loop over the folder rows of dirrow.c:
 *
 *	char p[128] = "/home/flipper";
 *	switch (gm_pick(ev, sizeof ev, p, sizeof p, "Assets", NULL,
 *			GM_PICK_DIR)) {
 *	case 1: ... p is the chosen folder (or file)
 *	case 0: ... cancelled with Back
 *	case -1: ... the desktop is gone: exit
 *	}
 *	... then draw the app's own window again.
 *
 * ev is the very buffer the app gives gm_event (events it has read ahead are
 * in it).  It starts in p (when that is not a folder this process may enter, "/"),
 * shows 8 rows a page: ".." (goes up, also above the app's own folder),
 * the folders (">"), the files of the type ext (NULL: all; GM_PICK_DIR
 * lists no files) and, for a folder pick, a first row "Use this folder".
 * One window id throughout, so going into a folder or up replaces the
 * window and Back always returns to the app: Back is the desktop's, one
 * window back.  A path that would not fit size, or a record (about 115
 * characters), makes the row refuse with a busy mark.  Stack about 300 B;
 * no static data, no malloc.
 */
#define PK_PAGE 8

static void pk_draw(const char *dir, const char *title, const char *ext,
		    int dirs, int first)
{
	char name[GM_DIRNAME + 1], key[8], lab[34];
	int n = gm_dirrow(dir, ext, -1, name, NULL), i, kind, r;

	if (n < 0) {				/* cannot read it */
		gm_win("pick", "list", title, 0, 0);
		gm_line("Cannot read the folder");
		gm_show();
		return;
	}
	n += dirs;
	if (first < 0 || first >= n)
		first = 0;
	gm_win("pick", "list", title, n, first);
	for (i = first; i < first + PK_PAGE && i < n; i++) {
		if (dirs && i == 0) {
			gm_item("u", "Use this folder", "");
			continue;
		}
		r = i - dirs;
		if (gm_dirrow(dir, ext, r, name, &kind) != 1)
			break;
		key[0] = 'e';
		key[1] = (char) ('0' + i / 1000 % 10);
		key[2] = (char) ('0' + i / 100 % 10);
		key[3] = (char) ('0' + i / 10 % 10);
		key[4] = (char) ('0' + i % 10);
		key[5] = 0;
		memcpy(lab, name, sizeof lab - 1);
		lab[sizeof lab - 1] = 0;
		gm_item(key, lab, kind == GM_DIR_FILE ? "" : ">");
	}
	gm_show();
}


int gm_pick(char *ev, int evsize, char *path, int size, const char *title,
	    const char *ext, int dirs)
{
	char name[GM_DIRNAME + 1], dir[GM_PATHMAX + 1], *f[GM_FIELDS];
	int first = 0, kind, i, l;
	struct stat st;

	dirs = dirs ? 1 : 0;
	if (dirs)
		ext = GM_ONLYDIRS;
	l = (int) strlen(path);
	if (l == 0 || l > GM_PATHMAX || FB_STAT(path, &st) < 0 || !S_ISDIR(st.st_mode))
		strcpy(dir, "/");
	else
		strcpy(dir, path);
	pk_draw(dir, title, ext, dirs, 0);
	for (;;) {
		switch (gm_event(ev, evsize, f, GM_FIELDS)) {
		case GM_CLOSE:
			return -1;
		case GM_BACK:
			return 0;
		case GM_REDRAW:
			pk_draw(dir, title, ext, dirs, first);
			break;
		case GM_PAGE:
			first = atoi(f[2]);
			pk_draw(dir, title, ext, dirs, first);
			break;
		case GM_OK:
			if (f[2][0] == 'u') {
				if ((int) strlen(dir) >= size) {
					gm_busy(0);
					break;
				}
				strcpy(path, dir);
				return 1;
			}
			i = atoi(f[2] + 1) - dirs;
			if (f[2][0] != 'e' || gm_dirrow(dir, ext, i, name, &kind) != 1) {
				gm_busy(0);
				break;
			}
			if (kind == GM_DIR_UP) {
				gm_dirup(dir);
			} else if (gm_dirjoin(dir, (int) sizeof dir, name) < 0) {
				gm_busy(0);
				break;
			} else if (kind == GM_DIR_FILE) {
				if ((int) strlen(dir) >= size) {
					gm_dirup(dir);
					gm_busy(0);
					break;
				}
				strcpy(path, dir);
				return 1;
			}
			first = 0;
			pk_draw(dir, title, ext, dirs, 0);
			break;
		default:
			break;
		}
	}
}
