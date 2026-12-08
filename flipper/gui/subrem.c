/* SPDX-License-Identifier: GPL-3.0-or-later
 * subrem - the Sub-GHz Remote app (spec Phase 7, K.8; issue #424 item 1),
 * a window app: a saved map file ties up to five saved .sub files to the
 * five pad keys (Up, Down, Left, Right, OK); pressing a key sends that
 * file through the subghz command, so the kernel's region gate (R8.2,
 * #383, off by default) and the command's own words apply unchanged.
 *
 *	Sub-GHz Remote:nobody:@subghz:=/bin/subrem	(/etc/apps)
 *
 * Map files live in /home/flipper/subghz_remote, the stock format
 * (Unleashed's SubGHz_Remote, GPLv3):
 *	Filetype: Flipper SubRem Map file
 *	Version: 1
 *	UP: /home/flipper/subghz/gate.sub
 *	ULABEL: Gate
 *	DOWN: ...            (DLABEL, LEFT/LLABEL, RIGHT/RLABEL, OK/OKLABEL)
 * The xBUTTON lines of multi-button files are ignored: subghz sends the
 * file as it is.  The user drops their own .sub and map files on the card
 * (spec D.3: none shipped).
 *
 * RAM: no stdio, no malloc; opendir's DIR while the map list is read, the
 * five paths and labels and the command's last lines in .bss.  The subghz
 * command (16 KB CHMEM) runs only while a send is in flight.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "gm.h"
#include "runwin.h"

#define SUBGHZ	"/usr/bin/subghz"
#define HOME	"/home/flipper"
#define DIRMAP	HOME "/subghz_remote"
#define DIRSUB	HOME "/subghz"
#define PATHMAX	128
#define LABELMAX 24
#define NKEY	5		/* Up, Down, Left, Right, OK */
#define NAMEMAX	24		/* a map's name */

/* The pad keys, in the order of the map file's slots. */
static const char *const keyname[NKEY] = { "up", "down", "left", "right", "ok" };
static const char *const keytag[NKEY]  = { "UP", "DOWN", "LEFT", "RIGHT", "OK" };
static const char *const keylab[NKEY]  = { "Up", "Down", "Left", "Right", "OK" };

static struct run run;
static char mapfile[PATHMAX];			/* the open map's path */
static char path[NKEY][PATHMAX];		/* each slot's .sub, "" none */
static char label[NKEY][LABELMAX];		/* each slot's label */
static char *evp;				/* main's event buffer, for the picker */
static int evn;
static int slot;				/* the key being assigned */
static char mapname[NAMEMAX + 1];		/* the map being edited */
static char orig[NAMEMAX + 1];			/* its name when opened, "" new */
static char nback = 'm';			/* where Back from a note goes */
/* m(ain) k(pick a map to edit) r(emote) u(run) d(map editor) p(.sub picker)
 * n(ote) e(rror) */
static char top = 'm';

static const char *base(const char *p)
{
	const char *s = strrchr(p, '/');

	return s ? s + 1 : p;
}

/* Trim leading spaces and a trailing newline in place. */
static char *trim(char *s)
{
	char *e;

	while (*s == ' ' || *s == '\t') s++;
	e = s + strlen(s);
	while (e > s && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' '))
		*--e = 0;
	return s;
}

/* Take one map line (NUL-terminated, trimmed of its newline) into the slots. */
static int map_line(char *p)
{
	char *val;
	int i, got = 0;

	val = strchr(p, ':');
	if (val == NULL) return 0;
	*val++ = 0;
	val = trim(val);
	for (i = 0; i < NKEY; i++) {
		if (strcmp(p, keytag[i]) == 0) {
			strncpy(path[i], val, PATHMAX - 1);
			if (val[0]) got++;
		} else {
			char lt[12];	/* "UPLABEL".."RIGHTLABEL" + NUL */
			int n = (int) strlen(keytag[i]);

			memcpy(lt, keytag[i], n);
			memcpy(lt + n, "LABEL", 6);
			/* stock's short form too: ULABEL DLABEL LLABEL RLABEL */
			if (strcmp(p, lt) == 0 || (i != 4 && p[0] == keytag[i][0]
			    && strcmp(p + 1, "LABEL") == 0))
				strncpy(label[i], val, LABELMAX - 1);
		}
	}
	return got;
}

/* Read the map file into path[]/label[]; return the number of keys with a
 * file, or -1 if the file cannot be read.  The file is read in pieces and
 * handled line by line, so its length does not matter; a line longer than
 * the line buffer is cut (its tail is dropped). */
static int load_map(const char *file)
{
	int fd, i, got = 0, n, ll = 0, skip = 0;
	char chunk[64], line[PATHMAX + 32];

	for (i = 0; i < NKEY; i++) { path[i][0] = 0; label[i][0] = 0; }
	if ((fd = open(file, O_RDONLY)) < 0) return -1;
	while ((n = (int) read(fd, chunk, sizeof chunk)) > 0) {
		for (i = 0; i < n; i++) {
			if (chunk[i] == '\n') {
				line[ll] = 0;
				if (!skip) got += map_line(line);
				ll = 0;
				skip = 0;
			} else if (ll < (int) sizeof line - 1)
				line[ll++] = chunk[i];
			else
				skip = 1;
		}
	}
	close(fd);
	if (n < 0) return -1;
	if (ll > 0 && !skip) {		/* last line without a newline */
		line[ll] = 0;
		got += map_line(line);
	}
	return got;
}

/* ---- windows ---- */

/* The menu: open a map, a new one, edit one.  Maps are chosen with the
 * shared picker (#608), from any folder this app may read. */
static void w_main(void)
{
	top = 'm';
	gm_win("main", "list", "Sub-GHz Remote", 3, 0);
	gm_item("@open", "Open a map", "");
	gm_item("@new", "+ New map", "");
	gm_item("@edit", "Edit a map", "");
	gm_show();
}

static void note(const char *l1, const char *l2, char back)
{
	gm_win("note", "text", "Sub-GHz Remote", 0, 0);
	gm_line(l1);
	if (l2) gm_line(l2);
	gm_show();
	nback = back;
	top = 'n';
}

/* ---- the map editor: assign saved .sub files to the keys, no computer ---- */

static void w_ed(void)
{
	char k[3];
	int i;

	top = 'd';
	gm_win("ed", "list", "Edit map", 0, 0);
	for (i = 0; i < NKEY; i++) {
		k[0] = 'k';
		k[1] = (char) ('0' + i);
		k[2] = 0;
		gm_item(k, keylab[i], label[i][0] ? label[i]
			: path[i][0] ? base(path[i]) : "(none)");
	}
	gm_input("name", "Map name", mapname, NAMEMAX);
	gm_action("save", "Save");
	gm_show();
}

static void new_map(void)
{
	int i;

	for (i = 0; i < NKEY; i++) { path[i][0] = 0; label[i][0] = 0; }
	strcpy(mapname, "Remote");
	orig[0] = 0;
	mapfile[0] = 0;
	w_ed();
}

static void edit_map(const char *file)
{
	const char *b = base(file);
	size_t l = strlen(b);

	if (l < 5 || l - 4 > NAMEMAX) {
		note("Name over 24 characters:", "rename the file first", 'm');
		return;
	}
	strcpy(mapfile, file);
	if (load_map(mapfile) < 0) {
		note("Cannot read the map file", NULL, 'm');
		return;
	}
	memcpy(mapname, b, l - 4);
	mapname[l - 4] = 0;
	strcpy(orig, mapname);
	w_ed();
}

static void open_map(const char *file);

/* Choose a map: the folder of the map last used, else DIRMAP.  edit: the
 * editor takes it, else the remote. */
static void map_pick(int edit)
{
	char p[PATHMAX], *s;
	int r;

	mkdir(HOME, 0755);
	mkdir(DIRMAP, 0755);
	strcpy(p, DIRMAP);
	if (mapfile[0] && (s = strrchr(mapfile, '/')) != NULL && s != mapfile) {
		strcpy(p, mapfile);
		p[s - mapfile] = 0;
	}
	r = gm_pick(evp, evn, p, sizeof p, edit ? "Edit which map" : "Open a map",
		    ".txt", GM_PICK_FILE);
	if (r < 0) _exit(0);
	if (r == 0) {
		w_main();
		return;
	}
	if (edit) edit_map(p);
	else open_map(p);
}

/* The key slot: choose a .sub with the picker, or none. */
static void w_pick(void)
{
	top = 'p';
	gm_win("sub", "list", keylab[slot], 2, 0);
	gm_item("sel", "Choose a file", ">");
	gm_item("none", "(none)", "");
	gm_show();
}

static void sub_pick(void)
{
	char p[PATHMAX], *s;
	int r;

	mkdir(HOME, 0755);
	mkdir(DIRSUB, 0755);
	strcpy(p, DIRSUB);
	if (path[slot][0] && (s = strrchr(path[slot], '/')) != NULL
	    && s != path[slot]) {
		strcpy(p, path[slot]);
		p[s - path[slot]] = 0;
	}
	r = gm_pick(evp, evn, p, sizeof p, keylab[slot], ".sub", GM_PICK_FILE);
	if (r < 0) _exit(0);
	if (r == 0) {
		w_pick();
		return;
	}
	strcpy(path[slot], p);
	strncpy(label[slot], base(p), LABELMAX - 1);
	label[slot][LABELMAX - 1] = 0;
	if (strlen(label[slot]) > 4
	    && !strcmp(label[slot] + strlen(label[slot]) - 4, ".sub"))
		label[slot][strlen(label[slot]) - 4] = 0;
	w_ed();
}

static void put(int fd, const char *s)
{
	(void) write(fd, s, strlen(s));
}

/* Write DIRMAP/NAME.txt in the stock map format (SD card, no flash). */
static void save_map(void)
{
	char f[PATHMAX], *dir;
	int fd, i;

	if (!mapname[0] || strchr(mapname, '/') || mapname[0] == '.') {
		note("Bad map name", NULL, 'd');
		return;
	}
	strcpy(f, DIRMAP);
	if (orig[0] && (dir = strrchr(mapfile, '/')) != NULL && dir != mapfile
	    && (size_t) (dir - mapfile) + strlen(mapname) + 6 < sizeof f) {
		memcpy(f, mapfile, dir - mapfile);	/* where it was opened */
		f[dir - mapfile] = 0;
	}
	strcat(f, "/");
	strcat(f, mapname);
	strcat(f, ".txt");
	if (access(f, F_OK) == 0 && strcmp(mapname, orig) != 0) {
		note("A map of that name", "is there already", 'd');
		return;
	}
	mkdir(HOME, 0755);
	mkdir(DIRMAP, 0755);
	if ((fd = open(f, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) {
		note("Cannot write the map", NULL, 'd');
		return;
	}
	put(fd, "Filetype: Flipper SubRem Map file\nVersion: 1\n");
	for (i = 0; i < NKEY; i++) {
		if (!path[i][0]) continue;
		put(fd, keytag[i]);
		put(fd, ": ");
		put(fd, path[i]);
		put(fd, "\n");
		if (label[i][0]) {		/* stock's short ULABEL ... */
			if (i < 4) { char c[2] = { keytag[i][0], 0 }; put(fd, c); }
			else put(fd, keytag[i]);
			put(fd, "LABEL: ");
			put(fd, label[i]);
			put(fd, "\n");
		}
	}
	if (close(fd) < 0) {
		note("Write failed", NULL, 'd');
		return;
	}
	strcpy(orig, mapname);
	strcpy(mapfile, f);
	note("Saved", mapname, 'd');
}

static void w_remote(void)
{
	int i;

	top = 'r';
	gm_win_pad("remote", "Remote", 0);
	gm_line(base(mapfile));
	for (i = 0; i < NKEY; i++) {
		char line[48];
		const char *l = label[i][0] ? label[i]
			      : path[i][0] ? base(path[i]) : "(none)";

		strcpy(line, keylab[i]);
		strcat(line, ": ");
		strncat(line, l, 40);
		gm_line(line);
	}
	if (gm_show() < 0) _exit(0);
}

static void w_run(const char *title)
{
	top = 'u';
	gm_win("run", "text", title, 0, 0);
	run_lines(&run);
	if (run.status > 0)
		gm_line("(not sent)");
	else if (run.status == 0)
		gm_line("sent");
	gm_show();
}

/* Send slot i's file, show the subghz command's words. */
static void send(int i)
{
	char *av[4];

	if (!path[i][0]) return;
	av[0] = "subghz";
	av[1] = "tx_from_file";
	av[2] = path[i];
	av[3] = NULL;
	(void) run_sync(&run, SUBGHZ, av);
	w_run(label[i][0] ? label[i] : keylab[i]);
}

static void open_map(const char *file)
{
	strcpy(mapfile, file);
	if (load_map(mapfile) < 0) {
		gm_win("err", "text", "Sub-GHz Remote", 0, 0);
		gm_line("Cannot read the map file");
		gm_show();
		top = 'e';
		return;
	}
	w_remote();
}

static void redraw(void)
{
	switch (top) {
	case 'r': w_remote(); break;
	case 'u': w_run("Send"); break;
	case 'd': w_ed(); break;
	case 'p': w_pick(); break;
	default:  w_main(); break;
	}
}

int main(int argc, char **argv)
{
	char buf[160], ev[256], *f[GM_FIELDS];

	run.fd = -1;
	run.pid = 0;
	if (gm_init(buf, sizeof buf) < 0) {
		(void) write(2, "subrem: start Sub-GHz Remote from the launcher\n",
			     47);
		return 1;
	}
	evp = ev;
	evn = sizeof ev;
	if (argc > 1 && strlen(argv[1]) < PATHMAX) {	/* Archive's Open */
		strncpy(mapfile, argv[1], PATHMAX - 1);
		if (load_map(mapfile) >= 0) w_remote();
		else w_main();
	} else
		w_main();
	for (;;) {
		switch (gm_event(ev, sizeof ev, f, GM_FIELDS)) {
		case GM_OK:
			if (f[2] == NULL) break;
			if (top == 'm') {
				if (!strcmp(f[2], "@new")) new_map();
				else if (!strcmp(f[2], "@edit")) map_pick(1);
				else map_pick(0);
			} else if (top == 'd') {
				if (!strcmp(f[2], "save")) save_map();
				else if (f[2][0] == 'k' && f[2][1] >= '0'
					 && f[2][1] < '0' + NKEY) {
					slot = f[2][1] - '0';
					w_pick();
				}
			} else if (top == 'p') {
				if (!strcmp(f[2], "sel")) sub_pick();
				else {
					path[slot][0] = 0;
					label[slot][0] = 0;
					w_ed();
				}
			}
			break;
		case GM_SUBMIT:
			if (top == 'd') {
				int j;

				for (j = 2; j < GM_FIELDS && f[j] != NULL; j++) {
					char *v, *k = gm_kv(f[j], &v);

					if (!strcmp(k, "name")) {
						strncpy(mapname, v, NAMEMAX);
						mapname[NAMEMAX] = 0;
					}
				}
			}
			break;
		case GM_KEY:
			if (top == 'r' && f[1] != NULL && f[2] != NULL
			    && strcmp(f[2], "press") == 0) {
				int i;

				for (i = 0; i < NKEY; i++)
					if (strcmp(f[1], keyname[i]) == 0) {
						send(i);
						break;
					}
			}
			break;
		case GM_PAGE:
		case GM_REDRAW:
			redraw();
			break;
		case GM_BACK:
			if (top == 'r' || top == 'e') {
				w_main();
			} else if (top == 'u') w_remote();
			else if (top == 'd') w_main();
			else if (top == 'p') w_ed();
			else if (top == 'n') {
				if (nback == 'd') w_ed();
				else w_main();
			}
			break;
		case GM_CLOSE:
			return 0;
		}
	}
}
