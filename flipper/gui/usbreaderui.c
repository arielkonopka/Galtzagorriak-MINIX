/* SPDX-License-Identifier: GPL-3.0-or-later
 * usbreaderui - "USB reader", a window app (spec K.8): the Flipper as a
 * card reader of a computer.  A front of the usbreader command, whose lines
 * it shows while it runs (gui/runwin.c); Back ends it.
 *
 *	Tools/USB reader:nobody:@nfc:=/bin/usbreaderui	(/etc/apps)
 *
 * RAM: no stdio, no malloc; the run window's lines.
 */
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "gm.h"
#include "runwin.h"

#define READER	"/bin/usbreader"

static unsigned char writes, dec;
static char top = 'm';			/* m(ain) r(un) */
static const char *what;
static struct run run;
static char ev[128];

static void w_main(void)
{
	gm_win("main", "list", "USB reader", 0, 0);
	gm_item("card", "Smart card reader", "NFC");
	gm_bool("wr", "PC may write cards", writes);
	gm_item("rf", "Type RFID tags", "125k");
	gm_item("nf", "Type NFC card IDs", "NFC");
	gm_item("ib", "Type iButton keys", "1W");
	gm_enum("dec", "Typed as", dec, "Hex|Decimal");
	gm_show();
	top = 'm';
}

static void w_run(void)
{
	gm_win_live("run", "list", "USB reader", 1);
	gm_line(what);
	run_lines(&run);
	gm_line(run.pid > 0 ? "Back: stop" : "Back");
	gm_show();
	top = 'r';
}

static void start(int kind)
{
	char *argv[7];
	int n = 0;

	argv[n++] = "usbreader";
	argv[n++] = "-p";
	if (kind == 'c') {
		what = "PC/SC smart card reader";
		argv[n++] = "card";
		if (writes) argv[n++] = "-w";
	} else {
		what = kind == 'r' ? "RFID keyboard wedge"
		     : kind == 'n' ? "NFC keyboard wedge"
				   : "iButton keyboard wedge";
		argv[n++] = "keys";
		if (kind == 'n') argv[n++] = "-n";
		if (kind == 'i') argv[n++] = "-i";
		if (dec) argv[n++] = "-d";
	}
	argv[n] = NULL;
	(void) run_start(&run, READER, argv);
	w_run();
}

static void values(char **f)
{
	char *k, *v;
	int i;

	for (i = 2; i < GM_FIELDS && f[i] != NULL; i++) {
		k = gm_kv(f[i], &v);
		if (!strcmp(k, "wr")) writes = atoi(v) != 0;
		else if (!strcmp(k, "dec")) dec = atoi(v) != 0;
	}
}

int main(void)
{
	char buf[128], *f[GM_FIELDS];

	if (gm_init(buf, sizeof buf) < 0) {
		(void) write(2, "usbreaderui: start it from the launcher\n", 40);
		return 1;
	}
	run.fd = -1;
	w_main();
	for (;;) {
		switch (run_event(&run, ev, sizeof ev, f, GM_FIELDS, w_run)) {
		case GM_OK:
			if (f[2] && !strcmp(f[2], "card")) start('c');
			else if (f[2] && !strcmp(f[2], "rf")) start('r');
			else if (f[2] && !strcmp(f[2], "nf")) start('n');
			else if (f[2] && !strcmp(f[2], "ib")) start('i');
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
