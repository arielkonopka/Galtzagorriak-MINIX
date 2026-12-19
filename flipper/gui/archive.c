/* SPDX-License-Identifier: GPL-3.0-or-later
 * archive - the stock Archive (file browser) on Galtzagorriak MINIX (spec
 * Phase 7; issue #389), a window app (spec K.8): the launcher draws, the
 * app only describes, with the same TSV records as the other window apps.
 *
 * Tabs as in stock: Favourites, Infrared (.ir), Sub-GHz (.sub), 125 kHz
 * RFID (.rfid), NFC (.nfc), iButton (.ibtn), Text (.txt) and the Browser
 * (every file under /home/flipper, folders too).  OK on a file: its
 * actions: Open, Name (rename), Favourite, Delete.  Favourites are
 * /home/flipper/favorites.txt, one path a line (stock's favorites.txt).
 *
 * One swap-friendly list: a tab's files are never held in memory.  The
 * desktop asks for a page (8 rows, `page`) and the app reads just that
 * page from the directory; a list's length is one counting pass.
 *
 * Open: a .txt file is shown here (its first lines); the other types are
 * opened by their apps: a "run" record (issue #413) asks the launcher to
 * start the app of /etc/apps with that label (Infrared, Sub-GHz, RFID,
 * iButton) with the file as its argument; this app ends then, and the
 * launcher starts it again when that app ends (#419).
 *
 *	Archive:nobody:@file:=/bin/archive	(/etc/apps)
 *
 * A small file manager (#609): Info (owner, mode, size, time), Permissions
 * (nine switches and Save, for what Archive's own user owns; else the mode as
 * text), a new folder, and a folder's own actions (Info, Permissions, Name,
 * Delete when empty) from the "This folder" row of the Browser.  A file
 * can be copied or moved into any folder the picker (gm_pick, #608) shows:
 * the copy goes through a 64 B stack buffer, the new file keeps the mode.
 *
 * RAM: no stdio, no libfuri; opendir's 1 KB DIR while a list is read;
 * the paths of the current folder and file in .bss (2 x 128 B).  The names
 * of owners are read from /etc/passwd and /etc/group a byte at a time (no
 * getpwuid: its buffers would break the budget).
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>		/* rename() only: no stdio streams */
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>
#include "gm.h"

#define HOME	"/home/flipper"
#define FAVS	HOME "/favorites.txt"
#define FAVTMP	HOME "/.favorites.tmp"
#define PATHMAX	128
#define PAGE	8			/* rows of a page */
#define NAMEMAX	40			/* longest name the keyboard edits */

static const struct tab {
	const char *key, *label, *dir, *ext;	/* ext NULL: every file */
	const char *app;			/* opens it, or NULL */
} tabs[] = {
	{ "fav", "Favourites", NULL, NULL, NULL },
	{ "ir", "Infrared", HOME "/infrared", ".ir", "Infrared" },
	{ "sub", "Sub-GHz", HOME "/subghz", ".sub", "Sub-GHz" },
	{ "rfid", "125 kHz RFID", HOME "/lfrfid", ".rfid", "RFID" },
	{ "nfc", "NFC", HOME "/nfc", ".nfc", "NFC" },
	{ "ibtn", "iButton", HOME "/ibutton", ".ibtn", "iButton" },
	{ "txt", "Text", HOME, ".txt", "Archive" },
	{ "all", "Browser", HOME, NULL, NULL },
};
#define NTABS	(int) (sizeof tabs / sizeof tabs[0])
#define T_FAV	0
#define T_ALL	(NTABS - 1)

static char dir[PATHMAX];		/* the folder listed */
static char file[PATHMAX];		/* the file whose actions are shown */
static int tab = -1;			/* the tab listed */
static int depth;			/* Browser: folders below HOME */
static char top;			/* window on top: m l f c t */
static int lfirst;			/* the list's page */
static int isdirf;			/* file is a folder */
static int pbits;			/* Permissions: the nine bits as set */
#define NFIX	2			/* Browser: "New folder", "This folder" */
#define FIXN()	(tab == T_ALL ? NFIX : 0)

/* ---- small things ---- */

static int ends(const char *s, const char *ext)
{
	size_t l = strlen(s), e = strlen(ext);

	return l > e && strcmp(s + l - e, ext) == 0;
}

static int known(const char *name)	/* a type of a tab (not Browser) */
{
	int i;

	for (i = 1; i < T_ALL; i++) if (ends(name, tabs[i].ext)) return i;
	return -1;
}

static int isdir(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int join(char *out, const char *d, const char *name)
{
	if (strlen(d) + 1 + strlen(name) >= PATHMAX) return -1;
	strcpy(out, d);
	strcat(out, "/");
	strcat(out, name);
	return 0;
}

static const char *base(const char *p)
{
	const char *s = strrchr(p, '/');

	return s ? s + 1 : p;
}

/* ---- favourites: one path a line, read a byte at a time (no stdio) ---- */

/* Line i of the favourites into out; 0, or -1 when there is none.  With
 * i < 0: the number of lines. */
static int fav_line(int i, char *out)
{
	char c;
	int fd = open(FAVS, O_RDONLY), n = 0, k = 0;

	if (fd < 0) return i < 0 ? 0 : -1;
	while (read(fd, &c, 1) == 1) {
		if (c == '\n') {
			if (k > 0) {
				if (n == i) {
					out[k < PATHMAX ? k : PATHMAX - 1] = 0;
					close(fd);
					return 0;
				}
				n++;
			}
			k = 0;
			continue;
		}
		if (k < PATHMAX - 1 && out) out[k] = c;
		k++;
	}
	if (k > 0) {
		if (n == i) { out[k < PATHMAX ? k : PATHMAX - 1] = 0; close(fd); return 0; }
		n++;
	}
	close(fd);
	return i < 0 ? n : -1;
}

static int is_fav(const char *path)
{
	char l[PATHMAX];
	int i;

	for (i = 0; fav_line(i, l) == 0; i++) if (!strcmp(l, path)) return 1;
	return 0;
}

/* Remove path from the favourites (into a new file, then rename); with
 * to != NULL put that in its place (a rename). */
static void fav_drop(const char *path, const char *to)
{
	char l[PATHMAX];
	int i, fd = open(FAVTMP, O_WRONLY | O_CREAT | O_TRUNC, 0644);

	if (fd < 0) return;
	for (i = 0; fav_line(i, l) == 0; i++) {
		if (!strcmp(l, path)) {
			if (!to) continue;
			strcpy(l, to);
		}
		(void) write(fd, l, strlen(l));
		(void) write(fd, "\n", 1);
	}
	close(fd);
	(void) rename(FAVTMP, FAVS);
}

static void fav_add(const char *path)
{
	int fd;

	if (is_fav(path)) return;
	if ((fd = open(FAVS, O_WRONLY | O_CREAT | O_APPEND, 0644)) < 0) return;
	(void) write(fd, path, strlen(path));
	(void) write(fd, "\n", 1);
	close(fd);
}

/* ---- a list's entries, read from the folder page by page ---- */

/* Does entry e of the folder belong to the list? */
static int wanted(const char *name)
{
	char p[PATHMAX];

	if (name[0] == '.') return 0;		/* ., .., hidden */
	if (tab == T_ALL) return 1;
	if (tabs[tab].ext == NULL || !ends(name, tabs[tab].ext)) return 0;
	return join(p, dir, name) == 0 && !isdir(p);
}

/* Entry i (or the count, i < 0) into out. */
static int entry(int i, char *out)
{
	DIR *d;
	struct dirent *e;
	int n = 0;

	if (tab == T_FAV) return fav_line(i, out);
	if ((d = opendir(dir)) == NULL) return i < 0 ? 0 : -1;
	while ((e = readdir(d)) != NULL) {
		if (!wanted(e->d_name)) continue;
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

/* ---- windows ---- */

static void w_main(void)
{
	int i;

	gm_win("main", "list", "Archive", 0, 0);
	for (i = 0; i < NTABS; i++) gm_item(tabs[i].key, tabs[i].label, "");
	gm_show();
	top = 'm';
}

static void w_list(int first)
{
	char id[4], key[6], name[PATHMAX], p[PATHMAX], lab[34];
	const char *title;
	int n = entry(-1, NULL) + FIXN(), i, fx = FIXN();

	id[0] = 'l';
	id[1] = (char) ('0' + depth % 10);	/* a folder deeper: a child */
	id[2] = 0;
	title = depth ? base(dir) : tabs[tab].label;
	if (first < 0 || first >= n) first = 0;
	lfirst = first;
	if (n == 0) {
		gm_win(id, "list", title, 0, 0);
		gm_line(tab == T_FAV ? "No favourites yet" : "No files");
		gm_show();
		top = 'l';
		return;
	}
	gm_win(id, "list", title, n, first);
	for (i = first; i < first + PAGE && i < n; i++) {
		if (i >= fx && entry(i - fx, name) < 0) break;
		key[0] = 'f';
		key[1] = (char) ('0' + i / 1000 % 10);
		key[2] = (char) ('0' + i / 100 % 10);
		key[3] = (char) ('0' + i / 10 % 10);
		key[4] = (char) ('0' + i % 10);
		key[5] = 0;
		if (i < fx) {			/* the fixed rows of the Browser */
			gm_item(key, i == 0 ? "+ New folder" : ". This folder", "");
			continue;
		}
		strncpy(lab, tab == T_FAV ? base(name) : name, sizeof lab - 1);
		lab[sizeof lab - 1] = 0;
		if (tab == T_ALL && join(p, dir, name) == 0 && isdir(p))
			gm_item(key, lab, ">");
		else gm_item(key, lab, "");
	}
	gm_show();
	top = 'l';
}

static void w_file(void)
{
	char name[NAMEMAX + 1];
	int home = strcmp(file, HOME) == 0;

	isdirf = isdir(file);
	strncpy(name, base(file), NAMEMAX);
	name[NAMEMAX] = 0;
	gm_win("file", "list", name, 0, 0);
	if (!isdirf) gm_item("open", "Open", "");
	if (!home) gm_input("name", "Name", name, NAMEMAX);
	if (!isdirf) gm_bool("fav", "Favourite", is_fav(file));
	gm_item("info", "Info", "");
	gm_item("perm", "Permissions", "");
	if (!isdirf) {
		gm_item("copy", "Copy to...", "");
		gm_item("move", "Move to...", "");
	}
	if (!home) gm_item("del", "Delete", "");
	gm_show();
	top = 'f';
}

/* The owner's or group's name for id from /etc/passwd or /etc/group (the
 * id is the third field of both); the number as text when not found. */
static void idname(const char *path, unsigned id, char *out)
{
	char l[48], c;
	int fd = open(path, O_RDONLY), k = 0;
	unsigned v;
	char *p, *q;

	sprintf(out, "%u", id);
	if (fd < 0) return;
	while (read(fd, &c, 1) == 1) {
		if (c != '\n' && k < (int) sizeof l - 1) { l[k++] = c; continue; }
		l[k] = 0;
		k = 0;
		if ((p = strchr(l, ':')) == NULL || (p = strchr(p + 1, ':')) == NULL)
			continue;
		v = (unsigned) atoi(p + 1);
		if (v == id && (q = strchr(l, ':')) != NULL) {
			*q = 0;
			strncpy(out, l, 15);
			out[15] = 0;
			break;
		}
	}
	close(fd);
}

static void rwx(char *o, unsigned m)
{
	o[0] = m & 4 ? 'r' : '-';
	o[1] = m & 2 ? 'w' : '-';
	o[2] = m & 1 ? 'x' : '-';
}

static void modestr(char *o, unsigned m)
{
	rwx(o, (m >> 6) & 7);
	rwx(o + 3, (m >> 3) & 7);
	rwx(o + 6, m & 7);
	o[9] = 0;
}

/* Info: path (wrapped), size or entries, owner:group, mode, time. */
static void w_info(void)
{
	struct stat st;
	char l[34], on[16], gn[16], ms[10];
	int i, len = (int) strlen(file);
	struct tm *tm;

	gm_win("info", "text", isdirf ? "Folder" : "File", 0, 0);
	if (stat(file, &st) < 0) {
		gm_line("cannot read it");
		gm_show();
		top = 't';
		return;
	}
	for (i = 0; i < len; i += 30) {
		strncpy(l, file + i, 30);
		l[30] = 0;
		gm_line(l);
	}
	if (isdirf) {
		DIR *d = opendir(file);
		struct dirent *e;
		int n = 0;

		if (d != NULL) {
			while ((e = readdir(d)) != NULL)
				if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) n++;
			closedir(d);
		}
		sprintf(l, "Entries: %d", n);
	} else sprintf(l, "Size: %ld", (long) st.st_size);
	gm_line(l);
	idname("/etc/passwd", (unsigned) st.st_uid, on);
	idname("/etc/group", (unsigned) st.st_gid, gn);
	sprintf(l, "Owner: %s:%s", on, gn);
	gm_line(l);
	modestr(ms, (unsigned) st.st_mode);
	sprintf(l, "Mode: %s %04o", ms, (unsigned) st.st_mode & 07777);
	gm_line(l);
	tm = localtime(&st.st_mtime);
	sprintf(l, "%04d-%02d-%02d %02d:%02d", tm->tm_year + 1900, tm->tm_mon + 1,
		tm->tm_mday, tm->tm_hour, tm->tm_min);
	gm_line(l);
	gm_show();
	top = 't';
}

static const char *const pnames[9] = {
	"Owner read", "Owner write", "Owner run", "Group read", "Group write",
	"Group run", "Others read", "Others write", "Others run"
};
static const char pkeys[9][3] = { "p0", "p1", "p2", "p3", "p4", "p5", "p6", "p7", "p8" };

/* Permissions: nine switches and Save for what we own (the kernel lets
 * only the owner and root chmod); else the mode as text. */
static void w_perm(void)
{
	struct stat st;
	char l[34], on[16], ms[10];
	int i;

	gm_win("perm", "list", base(file), 0, 0);
	if (stat(file, &st) < 0) {
		gm_line("cannot read it");
		gm_show();
		top = 't';
		return;
	}
	pbits = (int) (st.st_mode & 0777);
	if (st.st_uid == geteuid() || geteuid() == 0) {
		for (i = 0; i < 9; i++)
			gm_bool(pkeys[i], pnames[i], (pbits >> (8 - i)) & 1);
		gm_item("save", "Save", "");
	} else {
		idname("/etc/passwd", (unsigned) st.st_uid, on);
		modestr(ms, pbits);
		sprintf(l, "Owned by %s", on);
		gm_line(l);
		sprintf(l, "Owner:  %c%c%c", ms[0], ms[1], ms[2]);
		gm_line(l);
		sprintf(l, "Group:  %c%c%c", ms[3], ms[4], ms[5]);
		gm_line(l);
		sprintf(l, "Others: %c%c%c", ms[6], ms[7], ms[8]);
		gm_line(l);
		gm_line("Only the owner can");
		gm_line("change it.");
	}
	gm_show();
	top = 'p';
}

/* New folder: a name, made when the window is left (like Name). */
static void w_newd(void)
{
	int max = gm_namemax(dir);

	if (max < 1 || max > NAMEMAX) max = NAMEMAX;
	gm_win("newd", "list", "New folder", 0, 0);
	gm_input("nn", "Name", "", max);
	gm_show();
	top = 'n';
}

static void w_confirm(void)
{
	gm_win("delq", "confirm", isdirf ? "Delete folder" : "Delete", 0, 0);
	gm_line(base(file));
	gm_action("yes", "Delete");
	gm_show();
	top = 'c';
}

static void w_note(const char *l1, const char *l2)
{
	gm_win("note", "text", base(file), 0, 0);
	gm_line(l1);
	if (l2) gm_line(l2);
	gm_show();
	top = 't';
}

/* A text file: its first lines, cut to the screen. */
static void w_text(void)
{
	char l[31], c;
	int fd = open(file, O_RDONLY), k = 0, n = 0;

	gm_win("text", "text", base(file), 0, 0);
	if (fd < 0) gm_line("cannot read the file");
	while (fd >= 0 && n < 12 && read(fd, &c, 1) == 1) {
		if (c == '\n' || k == 30) {
			l[k] = 0;
			gm_line(k ? l : " ");
			n++;
			k = 0;
			if (c == '\n') continue;
		}
		if (c == '\t') c = ' ';
		if ((unsigned char) c >= 0x20 && c != 0x7F) l[k++] = c;
	}
	if (k > 0 && n < 12) { l[k] = 0; gm_line(l); }
	if (fd >= 0) close(fd);
	gm_show();
	top = 't';
}

static void redraw(void)
{
	if (top == 'l') w_list(lfirst);
	else if (top == 'n') w_newd();
	else if (top == 'p') w_perm();
	else if (top == 'f' || top == 'c' || top == 't') w_file();
	else w_main();
}

/* ---- events ---- */

static void open_entry(int i)
{
	char name[PATHMAX], p[PATHMAX];

	if (i < FIXN()) {			/* the Browser's fixed rows */
		if (i == 0) w_newd();
		else {
			strcpy(file, dir);
			w_file();
		}
		return;
	}
	i -= FIXN();
	if (entry(i, name) < 0) { w_list(lfirst); return; }
	if (tab == T_FAV) strcpy(p, name);
	else if (join(p, dir, name) < 0) { gm_busy(0); return; }
	if (tab == T_ALL && isdir(p)) {		/* into the folder */
		strcpy(dir, p);
		depth++;
		w_list(0);
		return;
	}
	strcpy(file, p);
	w_file();
}

static void do_open(void)
{
	int t = known(base(file));

	if (t == 6) { w_text(); return; }	/* .txt: here */
	if (t < 0 || tabs[t].app == NULL) {
		w_note("No app opens", "this type yet.");
		return;
	}
	if (gm_run(tabs[t].app, file) < 0) w_note("Open it in the app:",
						   tabs[t].app);
}

static void do_rename(const char *to)
{
	char p[PATHMAX], d[PATHMAX], *s;
	const char *ext = isdirf ? NULL : strrchr(base(file), '.');

	if (!to[0] || strchr(to, '/') || to[0] == '.') return;
	strcpy(d, file);
	if ((s = strrchr(d, '/')) == NULL) return;
	*s = 0;
	if (join(p, d, to) < 0) return;
	if (ext && !strrchr(to, '.') && strlen(p) + strlen(ext) < PATHMAX)
		strcat(p, ext);			/* keep the type */
	if (access(p, F_OK) == 0) return;	/* never over another file */
	if (rename(file, p) == 0) {
		if (is_fav(file)) fav_drop(file, p);
		strcpy(file, p);
		if (isdirf && !strcmp(file, dir)) strcpy(dir, p);
	}
}

/* A new folder in the Browser's folder. */
static void do_mkdir(const char *name)
{
	char p[PATHMAX];

	if (!name[0] || strchr(name, '/') || name[0] == '.') return;
	if (join(p, dir, name) < 0) return;
	(void) mkdir(p, 0777);
}

/* Copy the file into the folder to (a file of that name must not be
 * there); 0, or an errno. */
static int copy_to(const char *to)
{
	char b[64];
	struct stat st;
	int in, out, n, e = 0;

	if ((in = open(file, O_RDONLY)) < 0) return errno;
	if (fstat(in, &st) < 0) st.st_mode = 0644;
	out = open(to, O_WRONLY | O_CREAT | O_EXCL, st.st_mode & 0777);
	if (out < 0) { e = errno; close(in); return e; }
	while ((n = read(in, b, sizeof b)) > 0)
		if (write(out, b, (size_t) n) != n) { e = errno ? errno : ENOSPC; break; }
	if (n < 0) e = errno;
	close(in);
	if (close(out) < 0 && !e) e = errno;
	if (e) (void) unlink(to);		/* never a half copy */
	return e;
}

/* Copy or move the file: the picker chooses the folder (ev: the event
 * buffer the picker reuses). */
static void xfer(char *ev, int evsize, int move)
{
	char p[PATHMAX], d[PATHMAX];
	int r, max, e;

	strcpy(p, file);
	gm_dirup(p);
	r = gm_pick(ev, evsize, p, sizeof p, move ? "Move to" : "Copy to", NULL,
		    GM_PICK_DIR);
	if (r < 0) exit(0);
	if (r == 0) { w_file(); return; }
	if (join(d, strcmp(p, "/") ? p : "", base(file)) < 0) {
		w_note("The path is too long.", NULL);
		return;
	}
	max = gm_namemax(p);
	if (strcmp(d, file) == 0) w_note("It is already there.", NULL);
	else if (max > 0 && (int) strlen(base(file)) > max)
		w_note("The name is too long", "for that folder.");
	else if (access(d, F_OK) == 0) w_note("A file of that name", "is there already.");
	else {
		e = 0;
		if (move) {
			if (rename(file, d) < 0) {
				e = errno;
				if (e == EXDEV && (e = copy_to(d)) == 0
				    && unlink(file) < 0) { e = errno; (void) unlink(d); }
			}
		} else e = copy_to(d);
		if (e) {
			w_note(e == EROFS ? "The card is read-only." :
			       e == ENOSPC ? "The card is full." : "Not done:",
			       e == EROFS || e == ENOSPC ? NULL :
			       e == EACCES || e == EPERM ? "not allowed there." :
			       "cannot do it.");
			return;
		}
		if (move) {
			if (is_fav(file)) fav_drop(file, d);
			strcpy(file, d);
		}
		w_note(move ? "Moved." : "Copied.", NULL);
	}
}

static void submit(char **f)
{
	char *k, *v;
	int i;

	for (i = 2; i < GM_FIELDS && f[i] != NULL; i++) {
		k = gm_kv(f[i], &v);
		if (!strcmp(k, "fav")) {
			if (v[0] == '1') fav_add(file);
			else fav_drop(file, NULL);
		} else if (!strcmp(k, "name")) do_rename(v);
		else if (!strcmp(k, "nn")) do_mkdir(v);
		else if (k[0] == 'p' && k[1] >= '0' && k[1] <= '8' && k[2] == 0) {
			int bit = 1 << (8 - (k[1] - '0'));

			if (v[0] == '1') pbits |= bit;	/* only stored: Save changes it */
			else pbits &= ~bit;
		}
	}
}

static void ok(const char *win, const char *key, char *ev, int evsize)
{
	int i;

	if (!strcmp(win, "main")) {
		for (i = 0; i < NTABS; i++) if (!strcmp(key, tabs[i].key)) break;
		if (i == NTABS) { gm_busy(0); return; }
		tab = i;
		depth = 0;
		strcpy(dir, tabs[i].dir ? tabs[i].dir : HOME);
		w_list(0);
	} else if (win[0] == 'l' && key[0] == 'f') open_entry(atoi(key + 1));
	else if (!strcmp(key, "open")) do_open();
	else if (!strcmp(key, "info")) w_info();
	else if (!strcmp(key, "perm")) w_perm();
	else if (!strcmp(key, "copy")) xfer(ev, evsize, 0);
	else if (!strcmp(key, "move")) xfer(ev, evsize, 1);
	else if (!strcmp(key, "save")) {
		struct stat st;

		if (stat(file, &st) < 0
		    || chmod(file, (st.st_mode & 07000) | (mode_t) pbits) < 0) {
			w_note(errno == EROFS ? "The card is read-only." :
			       "Not changed:", errno == EROFS ? NULL :
			       errno == EPERM ? "not yours to change." : "cannot do it.");
			return;
		}
		w_note("Permissions saved.", NULL);
	} else if (!strcmp(key, "del")) w_confirm();
	else if (!strcmp(key, "yes")) {
		if (isdirf) {
			if (rmdir(file) < 0) {
				w_note("Not deleted:", errno == ENOTEMPTY || errno == EEXIST
				       ? "the folder is not empty." : "cannot do it.");
				return;
			}
		} else if (unlink(file) == 0) fav_drop(file, NULL);
		w_list(lfirst);			/* the folder again */
	} else gm_busy(0);
}

/* Back from win: the window under it is on top now. */
static void back(const char *win)
{
	char *s;

	if (win[0] == 'l') {
		if (depth > 0 && (s = strrchr(dir, '/')) != NULL) {
			*s = 0;
			depth--;
			top = 'l';
		} else top = 'm';
	} else if (!strcmp(win, "file") || !strcmp(win, "newd")) top = 'l';
	else top = 'f';
}

int main(void)
{
	char buf[128], ev[128], *f[GM_FIELDS];

	if (gm_init(buf, sizeof buf) < 0) {
		(void) write(2, "archive: start it from the launcher\n", 36);
		return 1;
	}
	mkdir(HOME, 0755);
	w_main();
	for (;;) {
		switch (gm_event(ev, sizeof ev, f, GM_FIELDS)) {
		case GM_OK: ok(f[1], f[2], ev, sizeof ev); break;
		case GM_SUBMIT: submit(f); break;
		case GM_BACK: back(f[1]); break;
		case GM_PAGE: w_list(atoi(f[2])); break;
		case GM_REDRAW: redraw(); break;
		case GM_CLOSE: return 0;
		}
	}
}
