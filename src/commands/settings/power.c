/* Power-off (spec K.7, R6): the delays after which an idle Flipper locks
 * its keys or turns itself off, as stock's Auto Lock and Power settings.
 * The backlight's own timeout stays in Display (R6.9).  Kept in
 * /etc/flipper/power.conf on the card, written only when the user changes
 * a row (on leaving the group); read by the launcher, which owns the idle
 * time of the keys.  Nothing of these is applied at boot.
 *
 * The charging light (the user's wish, 2026-12-07): what the LED shows
 * while the battery charges (one colour, a morph between two, the
 * ikurrina, the rainbow, or nothing) and when it is full with power still
 * in (a colour, or dark).  The kernel runs it (/dev/led: "charge MODE
 * [COLOUR [COLOUR]]", "full off|COLOUR", kept in backup registers); this
 * group keeps the two lines in /etc/flipper/charge.led, sends them when a
 * row changes, and again at boot (settings apply) when the file is there. */
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdio.h>		/* rename() only */
#include <string.h>
#include <unistd.h>
#include "sgroup.h"

#define CHFILE	"/etc/flipper/charge.led"

const struct srow power_rows[] = {
	{ "Auto off", S_ENUM, 0, 0, 5, 1, "",
	  "never|10 min|30 min|1 h|2 h|4 h" },
	{ "Auto lock", S_ENUM, 0, 0, 4, 1, "",
	  "never|1 min|5 min|10 min|30 min" },
	/* the locked screen: the time in the small font, or Ordua's desk
	 * clock (the user's wish, 2026-11-27); watch and custom are the desk
	 * clock drawn from a skin file (the 80s watch, /etc/flipper/skin) */
	{ "Lock clock", S_ENUM, 0, 0, 3, 1, "", "small|desk clock|watch|custom" },
	/* on the desk clock, two 4 px circles left of the time: alarms and
	 * reminders armed (filled) or not (outline), and two pies right of
	 * it (2026-12-17) */
	{ "Lock dots", S_ENUM, 0, 0, 1, 1, "", "on|off" },
	/* the temperature on the desk clock's title bar: an AM2301 on pin 2,
	 * else the battery's */
	{ "Lock temp", S_ENUM, 0, 0, 1, 1, "", "on|off" },
	{ "Charge LED", S_ENUM, S_NOSAVE, 0, 4, 1, "",
	  "off|colour|morph|ikurrina|rainbow" },
	{ "Colour 1", S_INPUT, S_NOSAVE, 0, 7, 0, "", "" },
	{ "Colour 2", S_INPUT, S_NOSAVE, 0, 7, 0, "", "" },
	{ "When full", S_ENUM, S_NOSAVE, 0, 1, 1, "", "off|colour" },
	{ "Full RGB", S_INPUT, S_NOSAVE, 0, 7, 0, "", "" },
};

enum { R_OFF, R_LOCK, R_CLOCK, R_DOT, R_TEMP, R_MODE, R_COL1, R_COL2, R_FULL, R_FCOL };

static const char *const modes[] = { "off", "colour", "morph", "ikurrina",
				     "rainbow" };
static char col[3][8];		/* "#rrggbb": colour 1, 2, full */
static char dirty;

/* "#rrggbb" from s ("#rrggbb" or "rrggbb", any case) into d; -1: not one
 * (d as it was). */
static int hex(char *d, const char *s)
{
	char t[8], c;
	int i;

	if (*s == '#') s++;
	for (i = 0; i < 6; i++) {
		c = s[i];
		if (c >= 'A' && c <= 'F') c = (char) (c - 'A' + 'a');
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
			return -1;
		t[i + 1] = c;
	}
	if (s[6] != 0 && s[6] != ' ' && s[6] != '\n') return -1;
	t[0] = '#';
	t[7] = 0;
	strcpy(d, t);
	return 0;
}

/* The two lines for /dev/led, into b (at least 64 bytes). */
static void lines(char *b)
{
	int m = sg_val[R_MODE];

	if (m < 0 || m > 4) m = 0;
	strcpy(b, "charge ");
	strcat(b, modes[m]);
	if (m == 1 || m == 2) {
		strcat(b, " ");
		strcat(b, col[0]);
	}
	if (m == 2) {
		strcat(b, " ");
		strcat(b, col[1]);
	}
	if (sg_val[R_FULL] == 1) {
		strcat(b, "\nfull ");
		strcat(b, col[2]);
		strcat(b, "\n");
	} else strcat(b, "\nfull off\n");
}

/* The file's lines, or the defaults: no light, red, blue, green.  0: no
 * file. */
static int load(void)
{
	char b[96], *l, *e, *w;
	int fd, n = 0, k;

	strcpy(col[0], "#ff0000");
	strcpy(col[1], "#0000ff");
	strcpy(col[2], "#00ff00");
	sg_val[R_MODE] = sg_val[R_FULL] = 0;
	sg_val[R_COL1] = sg_val[R_COL2] = sg_val[R_FCOL] = 0;
	dirty = 0;
	if ((fd = open(CHFILE, O_RDONLY)) >= 0) {
		n = (int) read(fd, b, sizeof b - 1);
		close(fd);
	}
	b[n > 0 ? n : 0] = 0;
	for (l = b; *l != 0; l = e) {
		if ((e = strchr(l, '\n')) != NULL) *e++ = 0;
		else e = l + strlen(l);
		if (strncmp(l, "full ", 5) == 0) {
			sg_val[R_FULL] = hex(col[2], l + 5) == 0;
			continue;
		}
		if (strncmp(l, "charge ", 7) != 0) continue;
		for (k = 0; k < 5; k++) {
			n = (int) strlen(modes[k]);
			if (strncmp(l + 7, modes[k], (size_t) n) == 0
			    && (l[7 + n] == 0 || l[7 + n] == ' ')) break;
		}
		if (k == 5) continue;
		sg_val[R_MODE] = (short) k;
		w = l + 7 + strlen(modes[k]);	/* " #c1 #c2" */
		if (*w == ' ' && hex(col[0], w + 1) == 0
		    && (w = strchr(w + 1, ' ')) != NULL)
			(void) hex(col[1], w + 1);
	}
	return fd >= 0;
}

/* The lines to the kernel, one write each (it takes one line a write). */
static void send(void)
{
	char b[96], *l, *e;
	int fd;

	lines(b);
	if ((fd = open("/dev/led", O_WRONLY)) < 0) return;
	for (l = b; *l != 0; l = e) {
		e = strchr(l, '\n');
		e = e != NULL ? e + 1 : l + strlen(l);
		(void) write(fd, l, (size_t) (e - l));
	}
	close(fd);
}

static void save(void)
{
	char b[96];
	int fd, n;

	lines(b);
	(void) mkdir("/etc/flipper", 0755);
	if ((fd = open(CHFILE ".new", O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0)
		return;
	n = (int) strlen(b);
	if (write(fd, b, (size_t) n) == n && close(fd) == 0)
		(void) rename(CHFILE ".new", CHFILE);
	else (void) unlink(CHFILE ".new");
}

int power_fn(int op, int row, void *buf)
{
	char *v = buf;
	int i;

	switch (op) {
	case SG_LOAD:
		for (i = 0; i < 3; i++) if (sg_val[i] < 0) sg_val[i] = 0;
		load();
		break;
	case SG_APPLY:
		if (row < 0) {		/* at boot; no file: the kernel's as
					 * they are (set by echo, kept over
					 * resets) */
			if (load()) send();
		} else if (row == R_MODE || row == R_FULL) {
			dirty = 1;
			send();
		}
		break;
	case SG_TEXT:
		if (row == R_COL1 || row == R_COL2 || row == R_FCOL)
			strcpy(v, col[row == R_FCOL ? 2 : row - R_COL1]);
		break;
	case SG_SET:
		if (row != R_COL1 && row != R_COL2 && row != R_FCOL) break;
		i = row == R_FCOL ? 2 : row - R_COL1;
		if (hex(col[i], v) < 0) break;	/* not a colour: as it was */
		dirty = 1;
		send();
		break;
	case SG_LEAVE:
		if (dirty) save();
		dirty = 0;
		break;
	}
	return 0;
}
