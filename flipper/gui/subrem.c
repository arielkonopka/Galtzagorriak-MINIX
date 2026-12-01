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
#include <dirent.h>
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
static int lfirst;				/* the map list's first row */
static int pfirst;				/* the .sub picker's first row */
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

static int ends(const char *s, const char *ext)
{
	size_t a = strlen(s), b = strlen(ext);

	return a > b && strcmp(s + a - b, ext) == 0;
}

/* Entry i of the files ending in ext in dir (or their count, i < 0) into
 * out. */
static int entry(const char *dir, const char *ext, int i, char *out)
{
	DIR *d;
	struct dirent *e;
	int n = 0;

	if ((d = opendir(dir)) == NULL) return i < 0 ? 0 : -1;
	while ((e = readdir(d)) != NULL) {
		if (e->d_name[0] == '.' || !ends(e->d_name, ext)) continue;
		if (n++ == i) {
			strncpy(out, e->d_name, PATHMAX - 1);
			out[PATHMAX - 1] = 0;
			closedir(d);
			return 0;
		}
	}
	closedir(d);
	return i < 0 ? n : -1;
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

/* The map list: "New map" and "Edit a map" first, then every map.  With
 * pick set the list is the maps only, to choose the one to edit. */
static void w_main(void)
{
	char name[PATHMAX];
	int n, i, pre;

	top = 'm';
	n = entry(DIRMAP, ".txt", -1, name);
	pre = 2;
	gm_win("main", "list", "Sub-GHz Remote", n + pre, lfirst);
	if (n == 0)
		gm_line("No map in " DIRMAP);
	for (i = lfirst; i < lfirst + 8 && i < n + pre; i++) {
		if (i == 0) gm_item("@new", "+ New map", "");
		else if (i == 1) gm_item("@edit", "Edit a map", "");
		else if (entry(DIRMAP, ".txt", i - pre, name) == 0) {
			name[strlen(name) - 4] = 0;	/* drop ".txt" */
			gm_item(name, name, "");
		}
	}
	gm_show();
}

static void w_pickmap(void)
{
	char name[PATHMAX];
	int n, i;

	top = 'k';
	n = entry(DIRMAP, ".txt", -1, name);
	gm_win("pickmap", "list", "Edit which map", n, lfirst);
	if (n == 0)
		gm_line("No map to edit");
	for (i = lfirst; i < lfirst + 8 && i < n; i++)
		if (entry(DIRMAP, ".txt", i, name) == 0) {
			name[strlen(name) - 4] = 0;
			gm_item(name, name, "");
		}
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
	w_ed();
}

static void edit_map(const char *name)
{
	if (strlen(name) > NAMEMAX) {
		note("Name over 24 characters:", "rename the file first", 'm');
		return;
	}
	strcpy(mapfile, DIRMAP "/");
	strncat(mapfile, name, PATHMAX - (int) strlen(mapfile) - 5);
	strcat(mapfile, ".txt");
	if (load_map(mapfile) < 0) {
		note("Cannot read the map file", NULL, 'm');
		return;
	}
	strncpy(mapname, name, NAMEMAX);
	mapname[NAMEMAX] = 0;
	strcpy(orig, mapname);
	w_ed();
}

/* Pick a saved .sub for the key slot: row 0 is "(none)". */
static void w_pick(void)
{
	char name[PATHMAX], lab[LABELMAX + 1];
	char key[6];
	int n, i;

	top = 'p';
	n = entry(DIRSUB, ".sub", -1, name) + 1;
	if (pfirst < 0 || pfirst >= n) pfirst = 0;
	gm_win("sub", "list", keylab[slot], n, pfirst);
	for (i = pfirst; i < pfirst + 8 && i < n; i++) {
		key[0] = 's';
		key[1] = (char) ('0' + i / 100 % 10);
		key[2] = (char) ('0' + i / 10 % 10);
		key[3] = (char) ('0' + i % 10);
		key[4] = 0;
		if (i == 0) {
			gm_item(key, "(none)", "");
		} else if (entry(DIRSUB, ".sub", i - 1, name) == 0) {
			strncpy(lab, name, LABELMAX);
			lab[LABELMAX] = 0;
			if (ends(lab, ".sub")) lab[strlen(lab) - 4] = 0;
			gm_item(key, lab, "");
		}
	}
	gm_show();
}

static void assign(int i)
{
	char name[PATHMAX];

	if (i <= 0) {
		path[slot][0] = 0;
		label[slot][0] = 0;
	} else if (entry(DIRSUB, ".sub", i - 1, name) == 0
		   && strlen(DIRSUB) + strlen(name) + 2 < PATHMAX) {
		strcpy(path[slot], DIRSUB "/");
		strcat(path[slot], name);
		strncpy(label[slot], name, LABELMAX - 1);
		label[slot][LABELMAX - 1] = 0;
		if (ends(label[slot], ".sub"))
			label[slot][strlen(label[slot]) - 4] = 0;
	}
	w_ed();
}

static void put(int fd, const char *s)
{
	(void) write(fd, s, strlen(s));
}

/* Write DIRMAP/NAME.txt in the stock map format (SD card, no flash). */
static void save_map(void)
{
	char f[PATHMAX];
	int fd, i;

	if (!mapname[0] || strchr(mapname, '/') || mapname[0] == '.') {
		note("Bad map name", NULL, 'd');
		return;
	}
	strcpy(f, DIRMAP "/");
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

static void open_map(const char *name)
{
	int got;

	strcpy(mapfile, DIRMAP "/");
	strncat(mapfile, name, PATHMAX - (int) strlen(mapfile) - 5);
	strcat(mapfile, ".txt");
	got = load_map(mapfile);
	if (got < 0) {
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
	case 'k': w_pickmap(); break;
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
				else if (!strcmp(f[2], "@edit")) {
					lfirst = 0;
					w_pickmap();
				} else open_map(f[2]);
			} else if (top == 'k')
				edit_map(f[2]);
			else if (top == 'd') {
				if (!strcmp(f[2], "save")) save_map();
				else if (f[2][0] == 'k' && f[2][1] >= '0'
					 && f[2][1] < '0' + NKEY) {
					slot = f[2][1] - '0';
					pfirst = 0;
					w_pick();
				}
			} else if (top == 'p' && f[2][0] == 's')
				assign(atoi(f[2] + 1));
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
			if ((top == 'm' || top == 'k') && f[2] != NULL) {
				lfirst = atoi(f[2]);
				redraw();
			} else if (top == 'p' && f[2] != NULL) {
				pfirst = atoi(f[2]);
				w_pick();
			}
			break;
		case GM_REDRAW:
			redraw();
			break;
		case GM_BACK:
			if (top == 'r' || top == 'e' || top == 'k') {
				lfirst = 0;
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
