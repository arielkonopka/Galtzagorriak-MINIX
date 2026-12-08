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

/* The picker's one logic, shared by the window picker below and libgui's
 * ui_pick (RFID, Infrared): rows, the first folder, and what OK does.  The
 * two callers only draw and read keys. */

/* The folder to start in: path if it is a folder this process may enter and
 * fits dsize, else "/". */
void gm_pickdir(char *dir, int dsize, const char *path)
{
	struct stat st;
	int l = (int) strlen(path);

	if (l == 0 || l >= dsize || l > GM_PATHMAX || FB_STAT(path, &st) < 0
	    || !S_ISDIR(st.st_mode))
		strcpy(dir, "/");
	else
		strcpy(dir, path);
}

/* Rows of the picker in dir: dirs adds a first "Use this folder" row
 * (GM_DIR_USE) and lists no files.  n < 0: the row count (-1: unreadable);
 * else row n into name (GM_DIRNAME + 1 bytes) and *kind; 1 found, 0 none. */
int gm_pickrow(const char *dir, const char *ext, int dirs, int n, char *name,
	       int *kind)
{
	if (dirs) ext = GM_ONLYDIRS;
	if (n < 0) {
		int c = gm_dirrow(dir, ext, -1, name, NULL);

		return c < 0 ? -1 : c + (dirs ? 1 : 0);
	}
	if (dirs) {
		if (n == 0) {
			strcpy(name, "Use this folder");
			*kind = GM_DIR_USE;
			return 1;
		}
		n--;
	}
	return gm_dirrow(dir, ext, n, name, kind);
}

/* OK on row n of dir (dsize bytes, changed in place).  1: chosen, path
 * (size bytes) holds the folder or file; 0: dir changed (up or into a
 * folder: show it from the top); -1: refused (a path that does not fit, or
 * the row is gone): the caller says so. */
int gm_pickstep(char *dir, int dsize, const char *ext, int dirs, int n,
		char *path, int size)
{
	char name[GM_DIRNAME + 1];
	int kind;

	if (gm_pickrow(dir, ext, dirs, n, name, &kind) != 1)
		return -1;
	if (kind == GM_DIR_USE)
		goto take;
	if (kind == GM_DIR_UP) {
		gm_dirup(dir);
		return 0;
	}
	if (gm_dirjoin(dir, dsize, name) < 0)
		return -1;
	if (kind == GM_DIR_FOLDER)
		return 0;
take:
	if ((int) strlen(dir) >= size) {
		if (kind != GM_DIR_USE) gm_dirup(dir);
		return -1;
	}
	strcpy(path, dir);
	return 1;
}

static void pk_draw(const char *dir, const char *title, const char *ext,
		    int dirs, int first)
{
	char name[GM_DIRNAME + 1], key[8], lab[34];
	int n = gm_pickrow(dir, ext, dirs, -1, name, NULL), i, kind;

	if (n < 0) {				/* cannot read it */
		gm_win("pick", "list", title, 0, 0);
		gm_line("Cannot read the folder");
		gm_show();
		return;
	}
	if (first < 0 || first >= n)
		first = 0;
	gm_win("pick", "list", title, n, first);
	for (i = first; i < first + PK_PAGE && i < n; i++) {
		if (gm_pickrow(dir, ext, dirs, i, name, &kind) != 1)
			break;
		key[0] = 'e';
		key[1] = (char) ('0' + i / 1000 % 10);
		key[2] = (char) ('0' + i / 100 % 10);
		key[3] = (char) ('0' + i / 10 % 10);
		key[4] = (char) ('0' + i % 10);
		key[5] = 0;
		memcpy(lab, name, sizeof lab - 1);
		lab[sizeof lab - 1] = 0;
		gm_item(key, lab, kind == GM_DIR_FILE || kind == GM_DIR_USE
				  ? "" : ">");
	}
	gm_show();
}

int gm_pick(char *ev, int evsize, char *path, int size, const char *title,
	    const char *ext, int dirs)
{
	char dir[GM_PATHMAX + 1], *f[GM_FIELDS];
	int first = 0, r;

	dirs = dirs ? 1 : 0;
	gm_pickdir(dir, sizeof dir, path);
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
			if (f[2][0] != 'e') {
				gm_busy(0);
				break;
			}
			r = gm_pickstep(dir, sizeof dir, ext, dirs, atoi(f[2] + 1),
					path, size);
			if (r > 0)
				return 1;
			if (r < 0) {
				gm_busy(0);
				break;
			}
			first = 0;
			pk_draw(dir, title, ext, dirs, 0);
			break;
		default:
			break;
		}
	}
}
