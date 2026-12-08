/* gm - window apps (spec K.8): describe a screen, the desktop draws it.
 *
 * The launcher starts a window app (a "Type: window" package, "=" before
 * the program in /etc/apps) with two pipes: events arrive on fd 3,
 * records go to the desktop on fd 4.  The app writes a window and waits
 * for an event; the desktop moves the cursor, changes values and opens
 * the keyboard by itself.  Static library: no malloc, no stdio; the
 * records are built in the caller's buffer (128 B on the stack will do).
 *
 *	char buf[128], ev[128], *f[GM_FIELDS];
 *
 *	if (gm_init(buf, sizeof buf) < 0) exit(1);
 *	gm_win("main", "list", "Demo", 0, 0);
 *	gm_bool("vib", "Vibro", 1);
 *	gm_item("about", "About", "");
 *	gm_show();
 *	for (;;) switch (gm_event(ev, sizeof ev, f, GM_FIELDS)) {
 *	case GM_OK: ... f[1] the window, f[2] the row's key
 *	case GM_SUBMIT: ... f[2..] KEY=VALUE up to a NULL, see gm_kv()
 *	case GM_CLOSE: exit(0);
 *	}
 *
 * An app that also waits for something else (a child's pipe) poll()s
 * GM_EVFD with it, but first asks gm_pending(buf), buf being gm_event's:
 * gm_event() may hold the next event there already, and then fd 3 has
 * nothing more to say.
 *
 * Records and events: docs/manual (window apps), spec K.8.
 */
#ifndef GM_H
#define GM_H

#define GM_EVFD		3		/* events from the desktop */
#define GM_RECFD	4		/* records to the desktop */
#define GM_FIELDS	20		/* fields of one event, enough */

/* gm_event() */
#define GM_NONE		0		/* unknown or malformed: ignore it */
#define GM_OK		1		/* ok WIN KEY: OK on an item/action */
#define GM_SUBMIT	2		/* submit WIN KEY=VALUE ...: changed rows */
#define GM_BACK		3		/* back WIN: Back from a child window */
#define GM_PAGE		4		/* page WIN FIRST: send that page */
#define GM_REDRAW	5		/* redraw: send the current window again */
#define GM_CLOSE	6		/* close, or the desktop is gone: exit */
#define GM_KEY		7		/* key KEY press|release|repeat: a pad */

int gm_init(char *buf, int size);
void gm_win(const char *id, const char *kind, const char *title, int rows,
	    int first);
void gm_win_live(const char *id, const char *kind, const char *title,
		 int live);
/* A pad window (K.8): no rows but lines; every key comes to the app as
 * GM_KEY, f[1] up|down|left|right|ok|back, f[2] press|release|repeat, a
 * repeat every repeat_ms (10-1000, 0: the desktop's 100) while held.  A
 * lone short Back is still Back (GM_BACK, or the app ends). */
void gm_win_pad(const char *id, const char *title, int repeat_ms);
void gm_item(const char *key, const char *label, const char *right);
void gm_int(const char *key, const char *label, int min, int max, int step,
	    int val, const char *unit);
void gm_enum(const char *key, const char *label, int index, const char *opts);
void gm_bool(const char *key, const char *label, int on);
void gm_time(const char *key, const char *label, int h, int m);
void gm_date(const char *key, const char *label, int y, int m, int d);
void gm_days(const char *key, const char *label, int mask);
void gm_input(const char *key, const char *label, const char *text, int max);
void gm_line(const char *text);
void gm_action(const char *key, const char *label);
int gm_show(void);
int gm_busy(int busy);
int gm_run(const char *label, const char *file);	/* open FILE in LABEL */
int gm_event(char *buf, int size, char **f, int nf);
int gm_pending(const char *buf);
/* Wait at most ms (< 0: no limit) for an event: 1 when gm_event() has one
 * (or the desktop is gone), 0 when the time is up.  buf as gm_event's. */
int gm_wait(const char *buf, int ms);
char *gm_kv(char *pair, char **val);

/* The folder chooser (dirrow.c, #608): a folder as rows asked for by index.
 * Row 0 is ".." (kind GM_DIR_UP, not in "/"), then the folders, then the
 * files whose name ends in ext (NULL: all).  Only what this process may
 * enter or read is listed.  n < 0: the number of rows; else the n-th row's
 * name in name (GM_DIRNAME + 1 bytes) and its kind in *kind, returning 1
 * (0: no such row).  -1: dir cannot be read.  Paths up to GM_PATHMAX. */
#define GM_DIRNAME	60
#define GM_PATHMAX	255
#define GM_DIR_UP	1
#define GM_DIR_FOLDER	2
#define GM_DIR_FILE	3
#define GM_DIR_USE	4	/* gm_pickrow's "Use this folder" row */
/* ext GM_ONLYDIRS lists no files: a folder picker (the app takes the
 * current folder with its own "Choose this folder" row). */
#define GM_ONLYDIRS	"/"
int gm_dirrow(const char *dir, const char *ext, int n, char *name, int *kind);
/* dir without its last name, in place ("/a/b" -> "/a", "/a" -> "/"). */
void gm_dirup(char *dir);
/* dir/name in dir (size bytes); -1 if it does not fit. */
int gm_dirjoin(char *dir, int size, const char *name);
/* The picker window for window apps (pick.c): modal, one window; ev is the
 * app's gm_event buffer; returns 1
 * (path is the choice), 0 (Back: draw your own window again) or -1 (the
 * desktop is gone).  dirs: GM_PICK_DIR picks a folder ("Use this folder"
 * row), GM_PICK_FILE a file of type ext (NULL: any).  path starts it and
 * gets the answer (size bytes). */
#define GM_PICK_FILE	0
#define GM_PICK_DIR	1
int gm_pick(char *ev, int evsize, char *path, int size, const char *title,
	    const char *ext, int dirs);
/* The picker's shared logic (pick.c), for gm_pick and libgui's ui_pick: the
 * start folder, the rows, what OK does.  See pick.c. */
void gm_pickdir(char *dir, int dsize, const char *path);
int gm_pickrow(const char *dir, const char *ext, int dirs, int n, char *name,
	       int *kind);
int gm_pickstep(char *dir, int dsize, const char *ext, int dirs, int n,
		char *path, int size);
/* The longest file name dir takes (14, or 60 on V3); -1: cannot read. */
int gm_namemax(const char *dir);
/* Keep a chosen folder in a one-line file; 0 or -1. */
int gm_dirsave(const char *file, const char *dir);
/* The kept folder if it is still enterable (1), else def (0), else -1. */
int gm_dirload(const char *file, char *dir, int size, const char *def);

#endif /* GM_H */
