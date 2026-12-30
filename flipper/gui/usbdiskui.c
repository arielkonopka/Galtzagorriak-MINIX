/* SPDX-License-Identifier: GPL-3.0-or-later
 * usbdiskui - "USB drive" (spec R10.3), a window app (spec K.8): an image
 * file from the card, shown to the computer as a disk or a CD-ROM drive.
 * A front of the usbdrive command, whose lines it shows while it runs
 * (gui/runwin.c); Back ends it.
 *
 *	Tools/USB drive:nobody:@usb:=/bin/usbdiskui	(/etc/apps)
 *
 * RAM: no stdio, no malloc; the path (128 B) and the run window's lines.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "gm.h"
#include "runwin.h"

#define DRIVE	"/bin/usbdrive"
#define IMAGES	"/home/flipper/images"
#define LASTDIR	IMAGES "/.lastdir"

static char path[128];
static unsigned char as, ro = 1;	/* as: by the name, disk, CD-ROM */
static char top = 'm';			/* m(ain) n(ote) r(un) */
static struct run run;
static char ev[128];

static const char *base(void)
{
	const char *p = strrchr(path, '/');

	return path[0] == 0 ? "none" : p ? p + 1 : path;
}

static void w_main(void)
{
	gm_win("main", "list", "USB drive", 0, 0);
	gm_item("img", "Image", base());
	gm_enum("as", "Show as", as, "By name|Disk|CD-ROM");
	gm_bool("ro", "Read-only", ro);
	gm_item("go", "Start", "");
	gm_show();
	top = 'm';
}

static void w_note(const char *l1, const char *l2)
{
	gm_win("note", "text", "USB drive", 0, 0);
	gm_line(l1);
	if (l2) gm_line(l2);
	gm_show();
	top = 'n';
}

static void w_run(void)
{
	gm_win_live("run", "list", "USB drive", 1);
	gm_line(base());
	run_lines(&run);
	gm_line(run.pid > 0 ? "Back: stop" : "Back");
	gm_show();
	top = 'r';
}

static void pick(void)
{
	char p[sizeof path];
	int r;

	if (path[0]) {			/* the folder of the chosen one */
		strcpy(p, path);
		gm_dirup(p);
	} else if (gm_dirload(LASTDIR, p, sizeof p, IMAGES) < 0) strcpy(p, "/");
	r = gm_pick(ev, sizeof ev, p, sizeof p, "Image", NULL, GM_PICK_FILE);
	if (r < 0) exit(0);
	if (r > 0) {
		strcpy(path, p);
		gm_dirup(p);
		(void) gm_dirsave(LASTDIR, p);
	}
	w_main();
}

static void start(void)
{
	char *argv[6];
	int n = 0;

	if (path[0] == 0) {
		w_note("Choose an image first.", "Files: " IMAGES);
		return;
	}
	argv[n++] = "usbdrive";
	argv[n++] = "-p";
	if (as == 1) argv[n++] = "-d";
	if (as == 2) argv[n++] = "-c";
	if (!ro) argv[n++] = "-w";
	argv[n++] = path;
	argv[n] = NULL;
	(void) run_start(&run, DRIVE, argv);
	w_run();
}

static void values(char **f)
{
	char *k, *v;
	int i;

	for (i = 2; i < GM_FIELDS && f[i] != NULL; i++) {
		k = gm_kv(f[i], &v);
		if (!strcmp(k, "as")) as = (unsigned char) atoi(v);
		else if (!strcmp(k, "ro")) ro = atoi(v) != 0;
	}
}

int main(void)
{
	char buf[128], *f[GM_FIELDS];

	if (gm_init(buf, sizeof buf) < 0) {
		(void) write(2, "usbdiskui: start it from the launcher\n", 38);
		return 1;
	}
	run.fd = -1;
	w_main();
	for (;;) {
		switch (run_event(&run, ev, sizeof ev, f, GM_FIELDS, w_run)) {
		case GM_OK:
			if (f[2] && !strcmp(f[2], "img")) pick();
			else if (f[2] && !strcmp(f[2], "go")) start();
			else gm_busy(0);
			break;
		case GM_SUBMIT: values(f); break;
		case GM_BACK:
			run_stop(&run);
			top = 'm';
			break;
		case GM_PAGE:
		case GM_REDRAW:
			if (top == 'r') w_run();
			else w_main();
			break;
		case GM_CLOSE: run_stop(&run); return 0;
		}
	}
}
