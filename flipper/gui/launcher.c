/* launcher - the main screen of Galtzagorriak MINIX.
 *
 * Started as root by /etc/rc; it takes over the LCD from the boot screen
 * and shows the apps listed in /etc/apps, one per line:
 *
 *	Label:user:/path/to/program arg ...
 *	Label:user:icon:/path/to/program arg ...	(spec R5.6a.1)
 *
 * UP/DOWN choose, OK starts.  The app runs as the given user (e.g.
 * "nobody"), in group "gui" so it may use the screen and buttons; only
 * apps marked "root" keep root's rights.  The launcher waits until the app
 * exits (BACK in every app), then redraws.
 *
 * A window app ("=" before its program, spec K.8) does not get the screen:
 * it describes its windows on a pipe and the launcher draws them and
 * moves through them itself (winsrv.c), so the app needs no GUI code and
 * an open one costs about 4 KB.
 *
 * Pages (R5.6a.4, spec K.6): in a row, SETTINGS <- APPS -> HOME -> NOTES
 * -> RUNNING.  APPS is the app list; SETTINGS the system groups (K.7) and
 * the launcher's own (icons, hints, battery, /etc/launcher.conf); HOME the
 * tiles of the desktop's modules; NOTES the last 8 notifications (T23c:
 * OK opens one, Back clears it); RUNNING the parked apps (R12.20, not
 * there yet: the page says so).  A page is
 * an entry of pages[]: its name, hint text and neighbours.  Left and
 * Right act on the release of a key pressed alone (gui_input), so the
 * backlight gesture Left+Up (R6.10) never turns a page.  The look is spec
 * R5.6a.7 ("Pine meets modern UX").
 *
 * The desktop (spec K.6, T23a): the title bar is the status line - the
 * battery on the left, the page's name, and on the right the time, the
 * unread notifications and a module's status.  It is redrawn only when
 * something changes: a key, a record, the minute (a poll() timeout, only
 * while the screen is on: with the light off the launcher sleeps with no
 * timeout).  Modules write records to the FIFO /var/run/gui (desktop.c,
 * guimod); the launcher reads it when poll() says so, keys first.
 *
 *	launcher [-a apps] [-c conf]	other files, for the QEMU tests
 */
#include <lib.h>
#include <minix/callnr.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/times.h>
#include <minix/fg.h>
#include <minix/usbfiles.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "gui.h"
#include "appline.h"
#include "winsrv.h"
#include "desktop.h"
#include "launcher_stock.h"

#define MAXARGS	8
#define CMDMAX	APP_CMDMAX
#define ROW_Y(i)	(7 + (i) * 6)
#define HINT_Y	58			/* the hint line; its rule at 56 */
#define NOTE_MS	2000			/* a notice on the message line */

/* /etc/apps is not read into a table: no limit on the entries (the 20,
 * 32 and 48 of the earlier tables are gone).  Every screen reads the file
 * again, from the offset where the last row ended (rc), so a redraw costs
 * one pass over the lines it shows; the lock screen's lookup of Ordua and
 * Archive's lookup of an app by its label are passes of their own.  The
 * strings of the entry in use live on the stack (struct lent), the three
 * a started app needs in struct runapp (100 B, for as long as it runs).
 * Folders (#461): the shown entries are those of the folder `cur` (its
 * name, "" the top level); `nview` of them, found by a scan. */
struct app {
	char *label;
	char *user;
	char *cmd;
};
struct lent {				/* one entry as read */
	char line[160];
	struct app_ent e;
};
struct runapp {				/* what starting one needs */
	char label[24], user[12], cmd[APP_CMDMAX];
};
static const char *apps_path = "/etc/apps";
static char cur[DIR_KEY];		/* the folder shown, "" the top level */
static unsigned short nview;
static char fsck_err;	/* /etc/rc found errors on the card (spec N.3) */
/* Where the next row of the shown list starts: the entry after the last
 * one found (idx), the file offset of its line, the folder open there. */
static struct {
	long off;
	unsigned short idx;
	char ok;
	char dir[DIR_KEY];
} rc;
/* Folders found (res 1) or not (0) by name: a "Folder/Label" line shows on
 * the top level only when no folder of that name is in the file. */
#define FX_N	3
static struct {
	char key[DIR_KEY];
	signed char res;		/* -1: free */
} fx[FX_N];
static unsigned char fx_next;
static unsigned char opt;		/* OPT_* below */
/* Repeat (#361): the period of a held Up/Down in the lists, in ms; 0 is
 * off.  rep_lvl indexes rep_tab; 5 (152 ms) is the owner's default. */
static const unsigned short rep_tab[] = { 0, 350, 300, 250, 200, 152, 120, 90 };
#define REP_N	((int) (sizeof rep_tab / sizeof rep_tab[0]))
#define REP_DEF	5
static unsigned char rep_lvl = REP_DEF;
/* The Repeat period in ms (0: off), for the desktop's lists (winsrv.c). */
int launcher_rep_ms(void)
{
	return rep_tab[rep_lvl];
}
#define OPT_ICONS	1
#define OPT_HINTS	2
#define OPT_BATT	4
#define OPT_LOG		8		/* GuiLog: on (spec K.3, K.8) */
#define OPT_STOCK	16		/* Style: stock (spec R5.6b) */
/* The battery on the title bar (owner 2026-11-17): the charge in percent
 * (BAT_NONE: not read yet or no gauge) and BAT_CHG while charging, read
 * from /dev/power at a redraw when the last reading is a minute old - so
 * the launcher never wakes for it. */
static unsigned char bat;
static unsigned short bat_t;		/* seconds (mod 2^16) of that reading */
#define BAT_CHG		0x80
#define BAT_NONE	0x7F
/* The desktop (spec K.3, K.6): the module table, the FIFO (read end, and
 * a write end of our own so that it never reads as closed), the light. */
static struct desk desk;
static int dk_rfd = -1, dk_wfd = -1, bl_fd = -1;
static char dk_skip;			/* the rest of an overlong record */
static unsigned char dk_new;		/* notifications in the last desk_read */
static char clock_shown;		/* the frame on the LCD has the time */
static time_t shown_min;		/* and this minute (time() / 60) */

/* The next entry of the file (an app or a folder). */
static int next_ent(FILE *f, struct app_scan *sc, struct lent *x)
{
	while (fgets(x->line, sizeof x->line, f) != NULL)
		if (app_scan_line(sc, x->line, &x->e)) return 1;
	return 0;
}

/* Is there a folder of this name in the file?  A pass with a small buffer
 * of its own (the caller has the file open), the last answers kept. */
static int dir_exists(const char *key)
{
	char b[48], sb[64];
	FILE *f;
	int i, res = 0, cont = 0, n, m;

	for (i = 0; i < FX_N; i++)
		if (fx[i].res >= 0 && strcmp(fx[i].key, key) == 0) return fx[i].res;
	if ((f = cfopen(apps_path, "r")) != NULL) {
		setvbuf(f, sb, _IOFBF, sizeof sb);
		m = (int) strlen(key);
		while (!res && fgets(b, sizeof b, f) != NULL) {
			i = !cont;			/* the start of a line */
			cont = strchr(b, '\n') == NULL;
			if (!i || b[0] != '[') continue;
			n = (int) strcspn(b + 1, ":]\n");
			if (n > DIR_KEY - 1) n = DIR_KEY - 1;
			if (n == m && strncmp(b + 1, key, (size_t) n) == 0
			    && (cont || strchr(b, ']') != NULL)) res = 1;
		}
		fclose(f);
	}
	i = fx_next++ % FX_N;
	strcpy(fx[i].key, key);
	fx[i].res = (signed char) res;
	return res;
}

/* Is the entry in the list shown now? */
static int shown(const struct app_ent *e)
{
	if (cur[0] != 0) return strcmp(e->in, cur) == 0;
	return e->in[0] == 0 || (e->pref && !dir_exists(e->in));
}

/* Forget what was learned of the file (it may have changed). */
static void apps_changed(void)
{
	int i;

	rc.ok = 0;
	for (i = 0; i < FX_N; i++) fx[i].res = -1;
}

/* The i-th entry of the list shown, into *x: 1, or 0 past the end.  The
 * pass starts where the last one ended when that was before i. */
static int ent_at(int i, struct lent *x)
{
	FILE *f;
	struct app_scan sc;
	int v = 0;

	if ((f = cfopen(apps_path, "r")) == NULL) return 0;
	sc.dir[0] = 0;
	if (rc.ok && rc.idx <= i && fseek(f, rc.off, SEEK_SET) == 0) {
		v = rc.idx;
		strcpy(sc.dir, rc.dir);
	}
	while (next_ent(f, &sc, x))
		if (shown(&x->e) && v++ == i) {
			rc.ok = 1;
			rc.idx = (unsigned short) (i + 1);
			rc.off = ftell(f);
			strcpy(rc.dir, sc.dir);
			fclose(f);
			return 1;
		}
	fclose(f);
	return 0;
}

/* An entry that is not there: empty strings. */
static void ent_none(struct lent *x)
{
	memset(x, 0, sizeof *x);
	x->e.f.label = x->e.f.user = x->e.f.cmd = x->line;
}

/* The first app (not a folder) with this label, or else this command. */
static int ent_find(const char *label, const char *cmd, struct lent *x)
{
	FILE *f;
	struct app_scan sc;

	if ((f = cfopen(apps_path, "r")) == NULL) return 0;
	sc.dir[0] = 0;
	while (next_ent(f, &sc, x))
		if (!x->e.isdir && (label != NULL ? strcmp(x->e.f.label, label) == 0
				    : strcmp(x->e.f.cmd, cmd) == 0)) {
			fclose(f);
			return 1;
		}
	fclose(f);
	return 0;
}

/* The three strings an app needs, kept (the line they came from is gone). */
static void app_keep(const struct lent *x, struct runapp *r, struct app *a)
{
	strcpy(r->label, x->e.f.label);
	strcpy(r->user, x->e.f.user);
	strcpy(r->cmd, x->e.f.cmd);
	a->label = r->label;
	a->user = r->user;
	a->cmd = r->cmd;
}

/* The apps and folders shown now. */
static void count_view(void)
{
	FILE *f;
	struct app_scan sc;
	struct lent x;
	unsigned n = 0;

	if ((f = cfopen(apps_path, "r")) != NULL) {
		sc.dir[0] = 0;
		while (next_ent(f, &sc, &x))
			if (shown(&x.e) && n < 0xFFFF) n++;
		fclose(f);
	}
	nview = (unsigned short) n;
}

static void load_apps(void)
{
	struct lent x;

	fsck_err = access("/etc/.fsck-errors", F_OK) == 0;
	apps_changed();
	/* the card's copy, else the default in /rom (spec L.3): cfopen */
	if (cur[0] != 0) {		/* the folder is still there? */
		FILE *f;
		struct app_scan sc;
		int found = 0;

		if ((f = cfopen(apps_path, "r")) != NULL) {
			sc.dir[0] = 0;
			while (!found && next_ent(f, &sc, &x))
				found = x.e.isdir && strcmp(x.e.key, cur) == 0;
			fclose(f);
		}
		if (!found) cur[0] = 0;
	}
	count_view();
}

#define NOINLINE __attribute__((noinline))	/* the 210 B line is released */

/* Entry i of the list shown: 1 if it is a folder (and enter it), else 0
 * with the app's strings in *r, *a (0 and a == NULL label: not there). */
static NOINLINE int pick_shown(int i, struct runapp *r, struct app *a)
{
	struct lent x;

	a->label = NULL;
	if (!ent_at(i, &x)) return 0;
	if (x.e.isdir) {
		strcpy(cur, x.e.key);
		rc.ok = 0;
		count_view();
		return 1;
	}
	app_keep(&x, r, a);
	return 0;
}

/* The app with this label, or else this command (lookups of the lock
 * screen and of Archive's Open). */
static NOINLINE int pick_find(const char *label, const char *cmd,
			      struct runapp *r, struct app *a)
{
	struct lent x;

	if (!ent_find(label, cmd, &x)) return 0;
	app_keep(&x, r, a);
	return 1;
}

/* /etc/launcher.conf: "Icons: on|off", "Hints: on|off", "Battery: on|off"
 * (stock Key: value; missing file or key: on), "GuiLog: on|off" (off
 * when missing): the window apps' records and events on the console, and
 * "Style: pine|stock" (pine when missing; spec R5.6b.1). */
static void load_conf(const char *conf_file)
{
	FILE *f;
	char line[40];

	opt = OPT_ICONS | OPT_HINTS | OPT_BATT;
	rep_lvl = REP_DEF;
	if ((f = cfopen(conf_file, "r")) == NULL) return;
	while (fgets(line, sizeof line, f) != NULL) {
		int bit = strncmp(line, "Icons:", 6) == 0 ? OPT_ICONS
			: strncmp(line, "Hints:", 6) == 0 ? OPT_HINTS
			: strncmp(line, "Battery:", 8) == 0 ? OPT_BATT
			: strncmp(line, "GuiLog:", 7) == 0 ? OPT_LOG
			: strncmp(line, "Style:", 6) == 0 ? OPT_STOCK : 0;
		char *v = strchr(line, ':') + 1;

		if (strncmp(line, "Repeat:", 7) == 0) {	/* ms, or off */
			int ms, j, best = REP_DEF;

			while (*v == ' ' || *v == '\t') v++;
			ms = strncmp(v, "off", 3) == 0 ? 0 : atoi(v);
			if (ms <= 0) best = 0;
			else for (j = 1; j < REP_N; j++)	/* the nearest step */
				if (abs(ms - (int) rep_tab[j])
				    < abs(ms - (int) rep_tab[best == 0 ? j : best]))
					best = j;
			rep_lvl = best;
			continue;
		}
		if (bit == 0) continue;
		while (*v == ' ' || *v == '\t') v++;
		if (bit == OPT_STOCK) {
			if (strncmp(v, "stock", 5) == 0) opt |= bit;
			else if (strncmp(v, "pine", 4) == 0) opt &= ~bit;
			continue;
		}
		if (strncmp(v, "off", 3) == 0) opt &= ~bit;
		else if (strncmp(v, "on", 2) == 0) opt |= bit;
	}
	fclose(f);
}

static void save_conf(const char *conf_file)
{
	FILE *f;

	if ((f = fopen(conf_file, "w")) == NULL) return;
	fprintf(f, "Icons: %s\nHints: %s\nBattery: %s\n",
		opt & OPT_ICONS ? "on" : "off", opt & OPT_HINTS ? "on" : "off",
		opt & OPT_BATT ? "on" : "off");
	if (opt & OPT_LOG) fprintf(f, "GuiLog: on\n");
	fprintf(f, "Style: %s\n", opt & OPT_STOCK ? "stock" : "pine");
	if (rep_lvl == 0) fprintf(f, "Repeat: off\n");
	else fprintf(f, "Repeat: %u\n", rep_tab[rep_lvl]);
	fclose(f);
}

/*===========================================================================*
 *				Pages					     *
 *===========================================================================*/
/* A page: its title, hint line, and the pages Left and Right lead to.
 * No pointers, so the table stays in flash (a PIC program's pointers
 * would be relocated into RAM); the rows are drawn by page number. */
struct page {
	char title[10];
	char hints[32];
	signed char left, right;		/* page index, -1: none */
};

#define PG_APPS	0
#define PG_SYS	1			/* SETTINGS: the groups (K.7) */
#define PG_SET	2			/* the launcher's own settings */
#define PG_HOME	3			/* the modules' tiles (K.6) */
#define PG_NOTES 4			/* the notifications (T23c) */
#define PG_RUN	5			/* the parked apps (R12.20) */
#define PG_NOTE	6			/* one notification, opened */
/* Pages drawn in the Stock style (R5.6b); the desktop's NOTES, RUNNING
 * and NOTE pages (T23c) keep the Pine drawing for now. */
#define STOCK_PG(pg)	((opt & OPT_STOCK) && (pg) <= PG_HOME)
static const struct page pages[] = {
	{ "APPS", "<Settings OK Run >Home", PG_SYS, PG_HOME },
	{ "SETTINGS", "OK Open  Back Done", -1, -1 },
	{ "LAUNCHER", "OK Toggle  Back Done", -1, -1 },
	{ "HOME", "<Apps  >Notes", PG_APPS, PG_NOTES },
	{ "NOTES", "<Home OK Open Back Clear >Run", PG_HOME, PG_RUN },
	{ "RUNNING", "<Notes OK Stop", PG_NOTES, -1 },
	{ "NOTE", "OK Keep  Back Clear", -1, -1 },
};
static int nsel;			/* PG_NOTE: the notification shown */
#define NOTE_COLS	31		/* characters on a row of PG_NOTE */

/* The SETTINGS page (spec K.7): every group but Launcher is a program run
 * like an app, the groups of setgroup as window apps ("=", K.8: the
 * launcher draws them); "" = not there yet.  Power is today's app (the
 * battery, T24c); its delays are the "Auto off" group (#419).  Auto off and
 * Region come after Launcher so the rows above keep their places. */
static const struct {
	char name[10];
	char user[7];
	char cmd[28];
} sys_tab[] = {
	{ "Display", "root", "=/bin/setgroup display" },
	{ "Sound", "root", "=/bin/setgroup sound" },
	{ "LED", "root", "=/bin/setgroup led" },
	{ "Time", "root", "=/bin/setgroup time" },
	{ "Power", "nobody", "/bin/power" },
	{ "Storage", "root", "=/bin/setgroup storage" },
	{ "Gestures", "", "" },
	{ "Launcher", "", "" },
	{ "Auto off", "root", "=/bin/setgroup power" },
	{ "Region", "root", "=/bin/setgroup region" },
	{ "About", "root", "=/bin/setgroup about" },
	{ "Bluetooth", "root", "=/bin/setgroup bluetooth" },
	{ "Lock keys", "", "" },
	{ "USB files", "root", "=/bin/setgroup usb" },
	{ "Update", "root", "/bin/updask -f" },
};
#define SYS_N		(int) (sizeof(sys_tab) / sizeof(sys_tab[0]))
#define SYS_LAUNCHER	7
#define SYS_LOCK	12		/* "Lock keys": locks at once (no program) */
#define SYS_LATER(i)	(sys_tab[i].cmd[0] == 0 && (i) != SYS_LAUNCHER \
							&& (i) != SYS_LOCK)

#define SET_N	5			/* rows of the launcher's own page */
#define SET_REP	4			/* the Repeat row */

/* "HH:MM" of hm (hour * 60 + minute) into b[6]. */
static char *hm_text(char *b, unsigned hm)
{
	b[0] = (char) ('0' + hm / 600);
	b[1] = (char) ('0' + hm / 60 % 10);
	b[2] = ':';
	b[3] = (char) ('0' + hm % 60 / 10);
	b[4] = (char) ('0' + hm % 10);
	b[5] = 0;
	return b;
}

/* The RUNNING page (#632): the programs with a status record, the jiggler
 * first.  run_idx: the row's entry of desk.t[], or -1. */
static int run_idx(int row)
{
	int pass, i, n = 0;

	for (pass = 0; pass < 2; pass++)
		for (i = 0; i < DK_NTILES; i++)
			if (desk.t[i].kind == DV_STATUS
			    && (strcmp(desk.t[i].name, "jiggle") == 0) == (pass == 0)
			    && n++ == row)
				return i;
	return -1;
}

static int run_count(void)
{
	int i, n = 0;

	for (i = 0; i < DK_NTILES; i++)
		if (desk.t[i].kind == DV_STATUS) n++;
	return n;
}

static int run_arm = -1;		/* the entry that OK has asked about */
static char run_note[40];

/* Stops the program of a record: its own way (jiggle -k), else SIGINT, then
 * SIGKILL after about 2 s each.  The launcher is root, so the work is done by
 * a grandchild (init reaps it) that first becomes the record's user and
 * group: the record names a pid and a uid, and kill() as that uid cannot
 * touch init or another user's program (EPERM). */
static void run_stop(const struct dk_tile *t)
{
	pid_t c, g, w;
	int pid = t->pid, i, ok;

	if (pid <= 1) return;			/* never init or the kernel */
	if ((c = fork()) < 0) return;
	if (c > 0) {
		(void) waitpid(c, (int *) 0, 0);
		return;
	}
	if ((g = fork()) != 0) _exit(0);
	if (t->uid != 0) {
		if (setgid(99) < 0 || setuid(t->uid) < 0) _exit(1);
	}
	if (strcmp(t->name, "jiggle") == 0) {
		if ((w = fork()) == 0) {
			execl("/bin/jiggle", "jiggle", "-k", (char *) 0);
			_exit(127);
		}
		if (w > 0) (void) waitpid(w, (int *) 0, 0);
	} else
		(void) kill(pid, SIGINT);
	for (ok = 0; ok < 2; ok++) {
		for (i = 0; i < 20; i++) {	/* up to 2 s */
			if (kill(pid, 0) < 0 && errno == ESRCH) _exit(0);
			(void) poll((struct pollfd *) 0, 0, 100);
		}
		if (ok == 0 && strcmp(t->name, "jiggle") == 0)
			(void) kill(pid, SIGINT);
		else
			(void) kill(pid, SIGKILL);
	}
	_exit(0);
}

static int page_rows(int pg)
{
	return pg == PG_APPS ? nview : pg == PG_SYS ? SYS_N
		: pg == PG_HOME ? dk_tiles(&desk) : pg == PG_NOTES ? desk.notes
		: pg == PG_RUN ? run_count() : pg == PG_NOTE ? 2 + ((int) strlen(
			desk.n[nsel].body) + NOTE_COLS - 1) / NOTE_COLS : SET_N;
}

static const char set_name[SET_N][8] = { "Icons", "Hints", "Battery", "Style",
									"Repeat" };
static const unsigned char set_bit[SET_N] = { OPT_ICONS, OPT_HINTS, OPT_BATT,
					     OPT_STOCK, 0 };

/* The value of row i of the settings page ("[on]", "[pine]", "[152ms]"). */
static const char *set_value(int i, char *b)
{
	int on = opt & set_bit[i];

	if (i == SET_REP) {
		if (rep_lvl == 0) return "[off]";
		sprintf(b, "[%ums]", (unsigned) rep_tab[rep_lvl]);
		return b;
	}
	return set_bit[i] == OPT_STOCK ? (on ? "[stock]" : "[pine]")
		: on ? "[on]" : "[off]";
}

/* Draw row i of page pg at y. */
static void page_row(int pg, int i, int y, int inv)
{
	int on;

	if (pg == PG_HOME)
		gui_text(6, y, dk_tile(&desk, i)->text, inv);
	else if (pg == PG_RUN) {	/* "jiggle  J" */
		const struct dk_tile *e = &desk.t[run_idx(i)];

		gui_text(gui_text(6, y, e->name, inv) + 6, y, e->text, inv);
	} else if (pg == PG_NOTES) {	/* "* Title          12:34" */
		const struct dk_note *e = &desk.n[i];
		char b[6];

		if (e->unread) gui_text(6, y, "*", inv);
		gui_text(11, y, e->title, inv);
		gui_text(GUI_W - 22, y, hm_text(b, e->hm), inv);
	} else if (pg == PG_NOTE) {	/* from, title, the text wrapped */
		const struct dk_note *e = &desk.n[nsel];
		char b[NOTE_COLS + 1];

		if (i == 0) {
			gui_text(gui_text(1, y, e->name, 0) + 5, y,
				 hm_text(b, e->hm), 0);
		} else if (i == 1)
			gui_text(1, y, e->title, 0);
		else {
			strncpy(b, e->body + (i - 2) * NOTE_COLS, NOTE_COLS);
			b[NOTE_COLS] = 0;
			gui_text(1, y, b, 0);
		}
	}
	else if (pg == PG_SYS) {
		gui_text(6, y, sys_tab[i].name, inv);
		if (SYS_LATER(i)) gui_text(50, y, "(later)", inv);
	} else if (pg == PG_SET) {
		char vb[10];

		gui_text(6, y, set_name[i], inv);
		gui_text(42, y, set_value(i, vb), inv);
	} else {
		char lb[28];
		struct lent x;
		unsigned char rows[ICON_H];

		if (!ent_at(i, &x)) ent_none(&x);
		strcpy(lb, x.e.f.label);
		if (x.e.isdir) strcat(lb, "/");		/* a folder (#461) */
		if (opt & OPT_ICONS) {
			if (x.e.f.icon != NULL
			    && icon_parse(x.e.f.icon, rows, gui_glyph_row))
				gui_bits8(6, y, rows, ICON_H, inv);
			gui_text(16, y, lb, inv);
		} else
			gui_text(6, y, lb, inv);
	}
}

/* The rows for the Stock style (launcher_stock.c, R5.6b): the same
 * contents, one function per page (no state kept for it). */
static void stock_app(int i, struct stock_row *r)
{
	struct lent x;

	if (!ent_at(i, &x)) ent_none(&x);
	strcpy(r->text, x.e.f.label);
	if (x.e.isdir) strcat(r->text, "/");	/* a folder (#461) */
	r->label = r->text;
	r->icon6 = x.e.f.icon != NULL
		&& icon_parse(x.e.f.icon, r->rows, gui_glyph_row) ? r->rows : NULL;
	r->icon10 = x.e.f.icon != NULL && icon10_parse(x.e.f.icon, r->rows10)
		? r->rows10 : r->icon6 != NULL ? icon10_of(r->icon6) : NULL;
	if (!(opt & OPT_ICONS)) r->icon6 = r->icon10 = NULL;
}

static void stock_sys(int i, struct stock_row *r)
{
	strcpy(r->text, sys_tab[i].name);
	if (SYS_LATER(i)) strcat(r->text, " (later)");
	r->label = r->text;
}

static void stock_set(int i, struct stock_row *r)
{
	char vb[10];

	strcpy(r->text, set_name[i]);
	strcat(r->text, " ");
	strcat(r->text, set_value(i, vb));
	r->label = r->text;
}

static void stock_home(int i, struct stock_row *r)
{
	r->label = dk_tile(&desk, i)->text;
}

static void stock_draw(int pg, int sel, int top, const char *note)
{
	int n = page_rows(pg);

	clock_shown = 0;		/* no time on this frame: else the main
					 * loop redraws it for ever once the
					 * light goes off */
	if (pg == PG_APPS) {
		stock_menu(n, sel, stock_app);
		if (fsck_err) gui_title("CARD HAS ERRORS: STORAGE");
	} else
		stock_submenu(pages[pg].title, n, sel, pg == PG_SYS ? stock_sys
			      : pg == PG_SET ? stock_set : stock_home);
	if (note != NULL) stock_popup(note);
	gui_flush();
}

/* /dev/power's "soc=N ... chg=C": the charge, and charging (the charger's
 * status 1 pre-charge or 2 fast charge, BQ25896). */
static void bat_read(void)
{
	char b[120], *p;
	int fd, n, soc = -1, chg = 0;
	struct tms tm;
	long t = (long) times(&tm);

	if ((unsigned short) (t / CLK_TCK - bat_t) < 60) return;
	bat = BAT_NONE;
	bat_t = (unsigned short) (t / CLK_TCK);
	if ((fd = open("/dev/power", O_RDONLY)) < 0) return;
	n = read(fd, b, sizeof b - 1);
	close(fd);
	if (n <= 0) return;
	b[n] = 0;
	for (p = b; *p != 0; p++) {	/* "soc=N", "chg=C": by hand (no
					 * strstr/atoi: GOT slots in RAM) */
		int *v = p[0] == 's' && p[1] == 'o' && p[2] == 'c' && p[3] == '='
			? &soc : p[0] == 'c' && p[1] == 'h' && p[2] == 'g'
			&& p[3] == '=' ? &chg : NULL;

		if (v == NULL) continue;
		for (*v = 0, p += 4; *p >= '0' && *p <= '9'; p++)
			*v = *v * 10 + *p - '0';
		p--;
	}
	if (soc < 0 || soc > 100) return;
	bat = (unsigned char) soc | (chg == 1 || chg == 2 ? BAT_CHG : 0);
}

/* Read again at the next frame (start, an app ran). */
static void bat_stale(void)
{
	struct tms tm;

	bat_t = (unsigned short) ((long) times(&tm) / CLK_TCK - 60);
}

/* On the black title bar, left: a battery 11x5 (and its tip) filled
 * with the charge from the right, the percentage, a bolt while charging
 * (orange on black). */
static void bat_draw(void)
{
	static const unsigned char bolt[5] = { 0x20, 0x40, 0xE0, 0x40, 0x80 };
	char t[6], *q = t + 5;
	int soc = bat & ~BAT_CHG, w, x;

	if (soc == BAT_NONE) return;
	gui_hline(1, 11, 1, 0);
	gui_hline(1, 11, 5, 0);
	gui_vline(1, 1, 5, 0);
	gui_vline(11, 1, 5, 0);
	gui_vline(12, 2, 4, 0);
	/* inside x 2..10, y 2..4: full is solid; the charge empties it
	 * from the left (owner 2026-11-17) */
	w = (soc * 9 + 50) / 100;
	if (w > 0) gui_fill(11 - w, 2, 10, 4, 0);
	*q = 0;
	*--q = '%';
	do *--q = (char) ('0' + soc % 10); while ((soc /= 10) > 0);
	x = 15 + gui_text(15, 1, q, 1);
	if (bat & BAT_CHG) gui_bits8(x + 1, 1, bolt, 5, 1);
}

/* "n/m" into p (no sprintf: it would bring stdio's data along). */
static char *pos_text(char *p, int n, int m)
{
	char *q = p + 11;

	*q = 0;
	do *--q = (char) ('0' + m % 10); while ((m /= 10) > 0);
	*--q = '/';
	do *--q = (char) ('0' + n % 10); while ((n /= 10) > 0);
	return q;
}

/* The screen is lit (/dev/backlight, HAL_BL_OFF clear); no device: yes. */
static int screen_on(void)
{
	unsigned long st;

	if (bl_fd < 0) return 1;
	lseek(bl_fd, 0L, SEEK_SET);
	if (read(bl_fd, (char *) &st, 4) != 4) return 1;
	return !(st & 0x08000000UL);
}

/* The right of the status line, right to left while there is room (x0:
 * the first column free right of the title): the time (only while the
 * screen is lit: after a dark spell it would be old until the next key),
 * the unread notifications, a module's status, the position on the list. */
static void status_right(int x0, int pg, int sel, int n)
{
	char b[12], *t;
	int x = GUI_W - 1, part, w;

	clock_shown = 0;
	for (part = 0; part < 4; part++) {
		t = NULL;
		if (part == 0 && screen_on()) {
			time_t now = time((time_t *) NULL);
			struct tm *tm = localtime(&now);

			shown_min = now / 60;
			clock_shown = 1;
			b[0] = (char) ('0' + tm->tm_hour / 10);
			b[1] = (char) ('0' + tm->tm_hour % 10);
			b[2] = ':';
			b[3] = (char) ('0' + tm->tm_min / 10);
			b[4] = (char) ('0' + tm->tm_min % 10);
			b[5] = 0;
			t = b;
		} else if (part == 1 && dk_unread(&desk) > 0) {
			t = pos_text(b, 0, dk_unread(&desk)) + 2;
			*--t = '*';		/* "*3": over "0/3" */
		} else if (part == 2 && desk.st >= 0) {
			memcpy(b, desk.t[(int) desk.st].text, DK_STATUS);
			b[DK_STATUS] = 0;
			t = b;
		} else if (part == 3 && (opt & OPT_HINTS) && n > 0
			   && (pg == PG_APPS || pg == PG_NOTES))
			t = pos_text(b, sel + 1, n);
		else if (part == 3 && (opt & OPT_HINTS) && pg == PG_NOTE)
			t = pos_text(b, nsel + 1, desk.notes);
		if (t == NULL || *t == 0) continue;
		w = (int) strlen(t) * 4;
		if (x - w < x0 + 2) continue;
		x -= w;
		gui_text(x, 1, t, 1);
		x -= 4;
	}
}

/* Draw a page: the status line (title bar), rows, the scroll mark, and
 * the hint line or a notice in its place. */
static void draw(int pg, int sel, int top, const char *note)
{
	const struct page *p = &pages[pg];
	int hints = (opt & OPT_HINTS) != 0;
	int vis = GUI_ROWS - 1 - hints, n = page_rows(pg), i, y;
	const char *title = fsck_err && pg == PG_APPS
				? "CARD HAS ERRORS: STORAGE"
				: pg == PG_APPS && cur[0] != 0 ? cur
				: p->title;

	if (STOCK_PG(pg)) {
		stock_draw(pg, sel, top, note);
		return;
	}
	gui_clear();
	gui_title(title);
	if (opt & OPT_BATT) {
		bat_read();
		bat_draw();
	}
	status_right((GUI_W + (int) strlen(title) * 4) / 2, pg, sel, n);
	if (pg == PG_NOTE) sel = -1;		/* text: no selection */
	for (i = 0; i < vis && top + i < n; i++) {
		y = ROW_Y(i);
		if (top + i == sel) gui_fill(0, y - 1, GUI_W - 1, y + 5, 1);
		page_row(pg, top + i, y, top + i == sel);
		if (top + i == sel) gui_text(1, y, ">", 1);
	}
	if (n > vis) {			/* the scroll mark at x = 127 */
		int h = vis * 6, len = h * vis / n, off = h * top / n;

		if (len < 2) len = 2;
		for (i = 6 + off; i < 6 + off + len; i++)	/* on the selected
							 * row's bar: inverted;
							 * y 6 is the title's */
			if (i > 6) gui_pixel(GUI_W - 1, i, i < ROW_Y(sel - top) - 1
						|| i > ROW_Y(sel - top) + 5);
	}
	if (pg == PG_APPS && n == 0) gui_center(30, "no apps in /etc/apps", 0);
	if (pg == PG_HOME && n == 0) gui_center(30, "no tiles", 0);
	if (pg == PG_NOTES && n == 0) gui_center(30, "no notifications", 0);
	if (pg == PG_RUN && n == 0) gui_center(30, "nothing running", 0);
	if (hints) {
		gui_hline(0, GUI_W - 1, HINT_Y - 2, 1);
		gui_text(1, HINT_Y, note != NULL ? note : p->hints, 0);
	}
	gui_flush();
}

/*===========================================================================*
 *				Running an app				     *
 *===========================================================================*/
/* The gid of group "want" in /etc/group, or -1.  Read in small pieces on
 * the stack: getgrnam() would keep 1.3 KB of buffers in .bss for this one
 * number (the room the desktop's tiles take, spec K.6). */
static int group_gid(const char *want)
{
	int wl = (int) strlen(want);
	char b[64], ch;
	int fd = open("/etc/group", O_RDONLY), n, i, col = 0, field = 0;
	int match = 1, digits = 0;
	long gid = 0;

	if (fd < 0) return -1;
	while ((n = read(fd, b, sizeof b)) > 0) {
		for (i = 0; i < n; i++) {
			ch = b[i];
			if (ch == '\n') {
				if (field == 2 && match && digits > 0) break;
				col = field = digits = 0;
				match = 1;
				gid = 0;
			} else if (ch == ':') {
				if (field == 0 && col != wl) match = 0;
				if (++field == 3 && match && digits > 0) {
					close(fd);
					return (int) gid;
				}
				col = 0;
			} else if (field == 0) {
				if (col >= wl || ch != want[col]) match = 0;
				col++;
			} else if (field == 2 && match) {
				if (ch < '0' || ch > '9' || gid > 30000) match = 0;
				else {
					gid = gid * 10 + ch - '0';
					digits++;
				}
			}
		}
		if (i < n) break;		/* "gui:*:10" with no members */
	}
	close(fd);
	return field == 2 && match && digits > 0 ? (int) gid : -1;
}

int gui_gid(void)
{
	return group_gid("gui");
}

/* The Bluetooth keyboard on demand (the user's choice 2026-12-06): an app
 * whose user is in group usb may type (Teklatua, Slides, Bad USB: the HID
 * files).  "ble hid" before it (with Bluetooth on it starts blehid, exit
 * 0) and "ble hid end [1]" after it (the HID way back to auto, blehid
 * ended, or kept for the jiggler): the logic is ble's, on the card, not
 * here in the base flash.  0: not such an app; else 2, and 1 added when
 * blehid is this app's. */
static int ble_hid(const char *a, const char *b)
{
	int st;
	pid_t p;

	if ((p = vfork()) == 0) {	/* the child only execs (R2c.2) */
		execl("/bin/ble", "ble", "hid", a, b, (char *) 0);
		_exit(127);
	}
	if (p < 0) return 1;
	while (waitpid(p, &st, 0) < 0) ;
	return !WIFEXITED(st) || WEXITSTATUS(st) != 0;
}

static int hid_up(const struct passwd *pw)
{
	int g = group_gid("usb");

	if (g < 0 || pw->pw_gid != (gid_t) g) return 0;
	return 2 | !ble_hid((char *) 0, (char *) 0);
}

static void hid_down(int h)
{
	if (h & 2) (void) ble_hid("end", h & 1 ? "1" : (char *) 0);
}

/* The child's environment (R5.6b, K.2): the launcher's own, with
 * FURI_STYLE set to the current Style, so libfuri apps draw in it.  Built
 * on the stack, no heap and no putenv (the shared libc does not export it);
 * entries past ENVMAX - 2 are dropped. */
#define ENVMAX	16
extern char **environ;
/* exec said ENOMEM: 20 characters, the notice line's width */
#define NOTE_NOMEM	"no RAM: close an app"

static void style_env(char **env)
{
	char **e;
	int n = 0;

	for (e = environ; e != NULL && *e != NULL && n < ENVMAX - 2; e++)
		if (strncmp(*e, "FURI_STYLE=", 11) != 0) env[n++] = *e;
	env[n++] = opt & OPT_STOCK ? "FURI_STYLE=stock" : "FURI_STYLE=pine";
	env[n] = NULL;
}

/* Run an app as its user and wait for it.  NULL, or a notice to show.
 * extra: one more argument, the file a window app asked to open in this
 * app (its "run" record, issue #413), or NULL. */
static char *run_arg2(struct app *ap, char *extra, struct passwd *pw);

static char *run_arg(struct app *ap, char *extra)
{
	struct passwd *pw;
	char *r;
	int hid;

	if ((pw = getpwnam(ap->user)) == NULL) {
		if (opt & (OPT_HINTS | OPT_STOCK)) return "unknown user";
		gui_clear();			/* the old full-screen notice */
		gui_center(24, "unknown user:", 0);
		gui_center(32, ap->user, 0);
		gui_flush();
		sleep(2);
		return NULL;
	}
	hid = hid_up(pw);
	r = run_arg2(ap, extra, pw);
	hid_down(hid);
	return r;
}

static char *run_arg2(struct app *ap, char *extra, struct passwd *pw)
{
	char cmd[CMDMAX], *argv[MAXARGS + 1], *env[ENVMAX], *p;
	int argc = 0, st, fg, gid;
	pid_t pid;

	strcpy(cmd, ap->cmd);
	for (p = strtok(cmd, " "); p != NULL && argc < MAXARGS; p = strtok(NULL, " "))
		argv[argc++] = p;
	if (argc == 0) return NULL;
	if (extra != NULL && argc < MAXARGS) argv[argc++] = extra;
	argv[argc] = NULL;

	if (ap->cmd[0] == '=') {	/* a window app: the launcher draws */
		char *note, *l, *f;

		/* Archive's Open (#413), Sub-GHz's Frequency analyzer (#419):
		 * only an app of /etc/apps, by its label, as its own user; one
		 * hop (an opened app cannot).  When it ends, the app that
		 * asked starts again (stock: Back returns to it); a loop, so
		 * going back and forth never deepens the stack. */
		for (;;) {
			note = win_run(ap->label, ap->cmd + 1, pw,
				       (opt & OPT_LOG) != 0, extra);
			if (!win_next(&l, &f) || extra != NULL) return note;
			{
				struct runapp rr;
				struct app nx;

				if (strcmp(l, ap->label) == 0
				    || !pick_find(l, NULL, &rr, &nx))
					return "no such app";
				if ((note = run_arg(&nx, f)) != NULL) return note;
			}
		}
	}
	win_reap(1);			/* a closed window app still alive */
	gui_close();			/* the app opens the devices itself */
	fg = open("/dev/lcd", O_RDONLY);	/* R4b.8: the hand-over */
	gid = gui_gid();		/* before: the child only execs */
	style_env(env);
	{	/* R12.22: the app goes low in RAM, idle images stay high, so a
		 * swapped one finds its addresses free again; never swapped */
		message m;

		m.m1_i2 = MI_FGEXEC;
		(void) _syscall(MM, MEMINFO, &m);
	}
	if ((pid = vfork()) == 0) {	/* R2c.2; the child only sets ids,
					 * changes directory and execs */
		if (pw->pw_uid != 0) {
			if (setgid(gid >= 0 ? (gid_t) gid : pw->pw_gid) < 0
			    || setuid(pw->pw_uid) < 0)
				_exit(126);	/* never run with root rights */
		}
		chdir(pw->pw_dir[0] != 0 ? pw->pw_dir : "/");
		execve(argv[0], argv, env);
		/* 125: no RAM for it (a program that is not in flash needs
		 * room for its text too); the notice says what to do */
		_exit(errno == ENOMEM ? 125 : 127);
	}
	/* The app owns the screen and buttons now: long Back ends it.  (Its
	 * first frames, before this, are not dropped: nobody owned them.) */
	if (pid > 0 && fg >= 0) (void) ioctl(fg, FGIOCSET, &pid);
	if (pid > 0) while (waitpid(pid, &st, 0) < 0) ;
	if (fg >= 0) {
		int none = 0;

		(void) ioctl(fg, FGIOCSET, &none);	/* the app is gone */
		close(fg);
	}
	if (gui_open() < 0) exit(1);
	if (pid < 0) return "cannot start";
	if (WIFEXITED(st) && WEXITSTATUS(st) == 125) return NOTE_NOMEM;
	if (WIFEXITED(st) && WEXITSTATUS(st) == 127) return "not found";
	if (WIFSIGNALED(st) && WTERMSIG(st) != SIGTERM
	    && WTERMSIG(st) != SIGKILL) return "app crashed";
	return NULL;
}

/* ---- Auto lock (Settings > Auto off > Auto lock, spec K.7) ---- */
#define POWER_CONF	"/etc/flipper/power.conf"
static unsigned char lock_min;		/* idle minutes before the lock; 0: never */
static unsigned char lock_big;		/* the locked screen is the desk clock */
static long idle_t;			/* now_ticks() of the last key */
static long now_ticks(void);

/* Auto lock from power.conf ("Auto lock: 5 min" / "never"). */
static void load_lock(void)
{
	FILE *f = fopen(POWER_CONF, "r");
	char line[40];

	lock_min = lock_big = 0;
	if (f == NULL) return;
	while (fgets(line, sizeof line, f) != NULL)
		if (strncmp(line, "Auto lock:", 10) == 0)
			lock_min = (unsigned char) atoi(line + 10);	/* "never": 0 */
		else if (strncmp(line, "Lock clock:", 11) == 0)
			lock_big = strstr(line + 11, "small") == NULL;	/* desk clock, watch, custom */
	fclose(f);
}

/* lock_min LOCK_RELOAD: read power.conf again once the app that ran has
 * really ended.  A window app (Settings' "Auto off" group) writes the file
 * when it gets "close", after its window is gone and win_run() returned:
 * read at once, the old value came back and the lock never came. */
#define LOCK_RELOAD	0xFF

static char *run(struct app *ap)
{
	char *r = run_arg(ap, NULL);

	lock_min = LOCK_RELOAD;		/* the app may have been Settings */
	idle_t = now_ticks();
	return r;
}

/* Start entry i of the list shown, or enter it if it is a folder. */
static char *run_shown(int i, int *entered)
{
	struct runapp r;
	struct app a;

	*entered = pick_shown(i, &r, &a);
	if (*entered || a.label == NULL) return NULL;
	return run(&a);
}

/*===========================================================================*
 *				The desktop's FIFO			     *
 *===========================================================================*/
/* /var/run/gui (spec K.6): a FIFO, root's, 0620, group gui; made or fixed
 * here (written only when it is not so already).  Opened without
 * blocking, and once more for writing, so that a FIFO with no module
 * never reads as closed (a read is EAGAIN until a record comes). */
static void desk_open(void)
{
	struct stat st;
	int g = gui_gid();
	gid_t gid = g >= 0 ? (gid_t) g : 0;

	desk.st = -1;
	if ((bl_fd = open("/dev/backlight", O_RDONLY)) >= 0)
		(void) fcntl(bl_fd, F_SETFD, FD_CLOEXEC);
	(void) mkdir("/var/run", 0755);
	if (stat(DK_PATH, &st) == 0 && !S_ISFIFO(st.st_mode))
		(void) unlink(DK_PATH);
	if (stat(DK_PATH, &st) < 0) {
		if (mkfifo(DK_PATH, 0600) < 0 || stat(DK_PATH, &st) < 0) return;
	}
	if (st.st_uid != 0 || st.st_gid != gid) (void) chown(DK_PATH, 0, gid);
	if ((st.st_mode & 07777) != 0620) (void) chmod(DK_PATH, 0620);
	if ((dk_rfd = open(DK_PATH, O_RDONLY | O_NONBLOCK)) < 0) return;
	if ((dk_wfd = open(DK_PATH, O_WRONLY | O_NONBLOCK)) < 0) {
		close(dk_rfd);
		dk_rfd = -1;
		return;
	}
	(void) fcntl(dk_rfd, F_SETFD, FD_CLOEXEC);	/* not the apps' */
	(void) fcntl(dk_wfd, F_SETFD, FD_CLOEXEC);
}

static int alive(int pid)
{
	return kill(pid, 0) == 0 || errno == EPERM;
}

/* "USB files" are on (Settings > USB, usbfiles on): the PC may have them.
 * O_RDONLY: an open for writing would cut a file on its way to the PC. */
static int files_on(void)
{
	int fd = open("/dev/mtpline", O_RDONLY), v = 0;

	if (fd < 0) return 0;
	if (ioctl(fd, USBIOCGFILES, &v) < 0) v = 0;
	close(fd);
	return v;
}

/* A program of the RUNNING page is still there (the jiggler), or the USB
 * files are on: the desk clock's colon blinks (winsrv.c), while there is
 * light to see it.  In ms: how soon to look again; no key and no event
 * says that the light is back. */
int clock_blinks(void)
{
	int i;

	for (i = 0; i < DK_NTILES; i++)
		if (desk.t[i].kind == DV_STATUS && alive(desk.t[i].pid)) break;
	if (i == DK_NTILES && !files_on()) return 0;
	return screen_on() ? BLINK_MS : 3 * BLINK_MS;
}

/* Read the records waiting in the FIFO: what changed (DC_* bits).  A
 * tile or status of a module that has exited is dropped (a notification
 * is not: it owns nothing, and its sender may be gone already).  A
 * record is written whole (one write() of at most 128 B), so a read that
 * ends inside one finds its rest in the FIFO at once: the line buffer is
 * on the stack, nothing is kept between calls but the "overlong" mark.
 * At most 4 reads at a record's end, then back to poll() (keys first). */
static int desk_read(void)
{
	char buf[2 * DK_LINE], *p, *nl;
	int n, len = 0, c = 0, reads = 0;
	struct dk_rec r;

	for (;;) {
		n = read(dk_rfd, buf + len, sizeof buf - 1 - len);
		if (n <= 0) break;		/* EAGAIN: empty */
		len += n;
		p = buf;
		while ((nl = memchr(p, '\n', (size_t) (buf + len - p))) != NULL) {
			*nl = 0;
			if (dk_skip)
				dk_skip = 0;
			else if (dk_parse(p, &r) > 0 && (r.verb == DV_NOTIFY
				 || r.verb == DV_CLOSE || alive(r.pid))) {
				c |= dk_apply(&desk, &r);	/* else dropped */
				if (r.verb == DV_NOTIFY) {	/* its time */
					time_t now = time((time_t *) NULL);
					struct tm *tm = localtime(&now);

					desk.n[0].hm = (unsigned short)
						(tm->tm_hour * 60 + tm->tm_min);
					if (dk_new < DK_NNOTES) dk_new++;
				}
			}
			p = nl + 1;
		}
		len -= (int) (p - buf);
		memmove(buf, p, (size_t) len);
		if (len >= DK_LINE) {		/* overlong: up to its '\n' */
			dk_skip = 1;
			len = 0;
		}
		if (len == 0 && ++reads >= 4) break;
	}
	return c & ~DC_FULL;
}

/* ms until the clock's next minute: only while it is on the screen and
 * the screen is lit (else -1: no wake-ups for it). */
static int minute_ms(void)
{
	time_t now;

	if (!clock_shown || !screen_on()) return -1;
	now = time((time_t *) NULL);
	if (now / 60 != shown_min) return 0;
	return (int) (60 - now % 60) * 1000;
}

static long now_ticks(void)
{
	struct tms tm;

	return (long) times(&tm);
}

/* The keys are locked: the time and a hint; Back, OK, Back in a row
 * unlocks (the user's choice, so that a pocket does not unlock it: two
 * different keys in order; stock uses Back three times).  A wrong key
 * starts again (a Back counts as the first).  Records from modules are
 * read and dropped from the screen's point of view, so their FIFO never
 * fills. */
#define LK_MS	1500		/* the gap allowed between the 3 keys */

static void lock_screen(struct gui_in *in)
{
	static const int seq[3] = { KEY_BACK, KEY_OK, KEY_BACK };
	int step = 0, k;
	char b[8];

	/* "Lock clock: desk clock" (the user's wish): Ordua's desk clock is
	 * the lock screen, a window app run locked (winsrv: no key reaches
	 * it, the unlock keys close it).  Without Ordua, or if it ends by
	 * itself, the screen below stays, with the time in segment digits. */
	if (lock_big) {
		struct passwd *pw;
		struct runapp ra;
		struct app al;

		if (pick_find(NULL, "=/usr/bin/alarm", &ra, &al)
		    && (pw = getpwnam(al.user)) != NULL
		    && win_run(al.label, al.cmd + 1, pw, WIN_LOCKED,
			       "-c") == win_unlocked)
			return;
	}

	for (;;) {
		time_t now = time((time_t *) NULL);
		struct tm *tm = localtime(&now);

		b[0] = (char) ('0' + tm->tm_hour / 10);
		b[1] = (char) ('0' + tm->tm_hour % 10);
		b[2] = ':';
		b[3] = (char) ('0' + tm->tm_min / 10);
		b[4] = (char) ('0' + tm->tm_min % 10);
		b[5] = 0;
		gui_clear();
		gui_title("LOCKED");
		if (lock_big) gui_text_seg(24, 16, b);	/* no Ordua: our own */
		else gui_center(26, b, 0);
		gui_center(52, holiday_today(), 0);
		gui_flush();
		in->rep = 0;
		k = gui_wait(in, 0, (int) (60 - now % 60) * 1000, dk_rfd);
		if (k == GUI_FD) { (void) desk_read(); continue; }
		if (k == 0) continue;
		step = k == seq[step] ? step + 1 : k == KEY_BACK ? 1 : 0;
		if (step == 3) return;
	}
}

int main(int argc, char **argv)
{
	struct gui_in in;
	int pg = PG_APPS, sel = 0, top = 0, k, n, vis, i, m, c;
	int was = 0, was2 = 0, saved = 0, dirty = 1, entered;
	long note_t = 0, lk_t = 0, wait_t;
	char *note = NULL;
	char lk = 0;			/* hand lock: 1 after Back, 2 after OK */
	char *conf_file = "/etc/launcher.conf";

	/* An update the user said OK to before this start: it needs the memory,
	 * and nobody should start an app now.  updask -g comes back here with
	 * arguments when there is nothing (more) to install. */
	if (argc == 1 && access("/home/flipper/.update-go", F_OK) == 0)
		execl("/bin/updask", "updask", "-g", (char *) 0);
	for (i = 1; i + 1 < argc; i += 2) {
		if (strcmp(argv[i], "-a") == 0) apps_path = argv[i + 1];
		else if (strcmp(argv[i], "-c") == 0) conf_file = argv[i + 1];
	}
	signal(SIGHUP, SIG_IGN);
	signal(SIGINT, SIG_IGN);
	if (gui_open() < 0) {
		fprintf(stderr, "launcher: cannot open /dev/lcd or /dev/buttons\n");
		return 1;
	}
	load_conf(conf_file);
	load_lock();
	idle_t = now_ticks();
	load_apps();
	desk_open();
	bat_stale();				/* read at the first frame */
	memset(&in, 0, sizeof in);
	for (;;) {
		n = page_rows(pg);
		vis = !STOCK_PG(pg) ? GUI_ROWS - 1 - ((opt & OPT_HINTS) != 0)
			: pg == PG_APPS ? (n > 0 ? n : 1) : STOCK_SUB_ROWS;
		if (sel >= n) sel = n > 0 ? n - 1 : 0;
		if (sel < top) top = sel;
		if (sel >= top + vis) top = sel - vis + 1;
		if (top > 0 && top + vis > n) top = n > vis ? n - vis : 0;
		/* a frame only when something changed (spec K.6) */
		if (dirty) draw(pg, sel, top, note);
		dirty = 0;
		/* the next thing to do without a key: a closed window app's
		 * SIGTERM, the end of a notice, the clock's minute */
		win_reap(0);
		i = win_pending();
		if (note != NULL) {
			m = NOTE_MS - (int) ((now_ticks() - note_t) * 1000 / CLK_TCK);
			if (m < 0) m = 0;
			if (i < 0 || m < i) i = m;
		}
		if ((m = minute_ms()) >= 0 && (i < 0 || m < i)) i = m;
		if (lock_min == LOCK_RELOAD && win_pending() < 0) {	/* gone */
			load_lock();
			idle_t = now_ticks();
		}
		if (lock_min && lock_min != LOCK_RELOAD) {	/* idle ms left */
			m = (int) (lock_min * 60000L - (now_ticks() - idle_t)
							* 1000L / CLK_TCK);
			if (m <= 0) {
				lock_screen(&in);
				memset(&in, 0, sizeof in);
				idle_t = now_ticks();
				dirty = 1;
				continue;
			}
			if (i < 0 || m < i) i = m;
		}
		if (i < 0 && clock_shown) {	/* the light went off: no old
						 * time when it comes back */
			dirty = 1;
			continue;
		}
		in.rep = rep_lvl ? KEY_UP | KEY_DOWN : 0;	/* hold = repeat (#361) */
		in.rep_ms = rep_tab[rep_lvl];
		wait_t = now_ticks();
		k = gui_wait(&in, KEY_LEFT | KEY_RIGHT, i, dk_rfd);
		if (k == GUI_FD) {		/* records from modules */
			dk_new = 0;
			c = desk_read();
			if (c & DC_NOTE) {
				note = desk.n[0].title;
				note_t = now_ticks();
				/* the rows move down: keep the one in hand */
				if (pg == PG_NOTES && sel > 0) sel += dk_new;
				if (pg == PG_NOTE && (nsel += dk_new) >= desk.notes) {
					pg = PG_NOTES;	/* it was pushed out */
					sel = desk.notes - 1;
				}
			}
			if ((c & (DC_STATUS | DC_NOTE))
			    || ((c & DC_TILES) && pg == PG_HOME)) dirty = 1;
			continue;
		}
		if (k == 0) {
			/* before its time: an alert has gone (gui_wait), and
			 * the picture it put back is from before it */
			if (i < 0 || now_ticks() - wait_t
					< (long) i * CLK_TCK / 1000) dirty = 1;
			if (note != NULL && now_ticks() - note_t
					>= (long) NOTE_MS * CLK_TCK / 1000) {
				note = NULL;
				dirty = 1;
			}
			if (clock_shown && time((time_t *) NULL) / 60
						!= shown_min) dirty = 1;
			if ((pg == PG_HOME || pg == PG_RUN)
			    && dk_purge(&desk, alive)) dirty = 1;
			continue;
		}
		note = NULL;
		dirty = 1;
		idle_t = now_ticks();
		if (k != KEY_OK) run_arm = -1;
		if (pg == PG_HOME || pg == PG_RUN) (void) dk_purge(&desk, alive);
		/* Lock by hand: Back, OK, Back on the top level of APPS, within
		 * LK_MS of each other; the first Back must have done nothing
		 * (no folder to leave), so leaving a folder and starting an app
		 * at once is not held back.  The OK of the gesture starts no app. */
		if (pg == PG_APPS && cur[0] == 0) {
			long t = now_ticks();

			if (lk && t - lk_t > (long) LK_MS * CLK_TCK / 1000) lk = 0;
			if (lk == 1 && k == KEY_OK) { lk = 2; lk_t = t; continue; }
			if (lk == 2 && k == KEY_BACK) {
				lk = 0;
				lock_screen(&in);
				memset(&in, 0, sizeof in);
				idle_t = now_ticks();
				continue;
			}
			lk = k == KEY_BACK ? 1 : 0;
			lk_t = t;
		} else
			lk = 0;
		if (k == KEY_UP) sel = sel > 0 ? sel - 1 : (n > 0 ? n - 1 : 0);
		else if (k == KEY_DOWN) sel = sel < n - 1 ? sel + 1 : 0;
		else if (pg == PG_APPS) {
			if (k == KEY_OK && nview > 0) {
				note = run_shown(sel, &entered);
				if (entered) {		/* into the folder */
					was2 = sel;
					sel = top = 0;
				} else {
					note_t = now_ticks();
					memset(&in, 0, sizeof in);	/* the app had them */
					load_conf(conf_file);
					load_apps();
					bat_stale();
				}
			} else if (k == KEY_BACK && cur[0] != 0) {
				cur[0] = 0;		/* up to the top level */
				rc.ok = 0;
				count_view();
				sel = was2 < nview ? was2 : 0;
				top = 0;
			} else if (k == KEY_LEFT && pages[pg].left >= 0) {
				was = sel;
				saved = opt | rep_lvl << 8;
				pg = pages[pg].left;
				sel = top = 0;
			} else if (k == KEY_RIGHT && pages[pg].right >= 0) {
				was = sel;
				pg = pages[pg].right;
				sel = top = 0;
				(void) dk_purge(&desk, alive);
			}
		} else if (pg == PG_HOME || pg == PG_RUN) {
			if (pg == PG_RUN && k == KEY_OK && run_count() > 0) {
				int e = run_idx(sel);

				if (e >= 0 && run_arm == e) {	/* the second OK */
					sprintf(run_note, "Stopping %.10s", desk.t[e].name);
					run_stop(&desk.t[e]);
					run_arm = -1;
				} else if (e >= 0) {
					run_arm = e;
					sprintf(run_note, "Stop %.10s? OK again", desk.t[e].name);
				}
				note = run_note;
				note_t = now_ticks();
			} else if (k == KEY_LEFT) {
				pg = pages[pg].left;
				sel = pg == PG_APPS ? was : 0;
				top = 0;
			} else if (k == KEY_RIGHT && pages[pg].right >= 0) {
				pg = pages[pg].right;
				sel = top = 0;
			}
		} else if (pg == PG_NOTES) {	/* T23c */
			if (k == KEY_LEFT || k == KEY_RIGHT) {
				pg = k == KEY_LEFT ? PG_HOME : PG_RUN;
				sel = top = 0;
				if (pg == PG_HOME) (void) dk_purge(&desk, alive);
			} else if (k == KEY_OK && desk.notes > 0) {
				nsel = sel;
				desk.n[nsel].unread = 0;
				pg = PG_NOTE;
				top = 0;
			} else if (k == KEY_BACK && desk.notes > 0)
				dk_clear(&desk, sel);
		} else if (pg == PG_NOTE) {	/* OK keeps it, Back clears it */
			if (k == KEY_OK || k == KEY_BACK) {
				if (k == KEY_BACK) dk_clear(&desk, nsel);
				pg = PG_NOTES;
				sel = nsel;
				top = 0;
			}
		} else if (pg == PG_SYS) {
			if (k == KEY_OK && sel == SYS_LAUNCHER) {
				pg = PG_SET;
				sel = top = 0;
			} else if (k == KEY_OK && sel == SYS_LOCK) {
				lock_screen(&in);	/* back to the SETTINGS page */
				memset(&in, 0, sizeof in);
				idle_t = now_ticks();
			} else if (k == KEY_OK && sys_tab[sel].cmd[0] != 0) {
				struct app a;
				char cmd[sizeof sys_tab[0].cmd], user[8], name[10];

				strcpy(cmd, sys_tab[sel].cmd);
				strcpy(user, sys_tab[sel].user);
				strcpy(name, sys_tab[sel].name);
				a.label = name;
				a.user = user;
				a.cmd = cmd;
				note = run(&a);
				note_t = now_ticks();
				memset(&in, 0, sizeof in);
				bat_stale();
			} else if (k == KEY_OK) {
				note = "not there yet";
				note_t = now_ticks();
			} else if (k == KEY_BACK) {
				if ((opt | rep_lvl << 8) != saved) save_conf(conf_file);	/* only a change */
				pg = PG_APPS;
				sel = was;
				top = 0;
			}
		} else if (pg == PG_SET) {
			if (sel == SET_REP && (k == KEY_OK || k == KEY_LEFT
							|| k == KEY_RIGHT))
				rep_lvl = (rep_lvl + (k == KEY_LEFT ? REP_N - 1 : 1))
						% REP_N;	/* right: faster */
			else if (k == KEY_OK || k == KEY_LEFT || k == KEY_RIGHT)
				opt ^= set_bit[sel];
			else if (k == KEY_BACK) {
				pg = PG_SYS;
				sel = SYS_LAUNCHER;
				top = 0;
			}
		}
	}
}
