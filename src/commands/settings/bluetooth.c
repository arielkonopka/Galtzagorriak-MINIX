/* Bluetooth (spec K.7; issue #502): whether the Flipper advertises from
 * boot and under what name.  The file is /etc/ble.conf, the one `ble`
 * reads ("name=...", "start=yes", "hid=yes", "leash=yes"; "interval=...",
 * "leash_rssi=" and "leash_grace=" are kept as they are), not
 * /etc/flipper/bluetooth.conf, so both rows are S_NOSAVE here and this
 * group writes the file itself, once, when the screen is left and only
 * if a row changed.  /etc/rc runs `ble boot`, which starts the stack
 * when the file says start=yes; the keyboard then starts with an app that
 * types (`ble hid`, run by the launcher), so there is no keyboard row
 * (the user, 2026-12-06: Bluetooth on is enough).  Turning it on here
 * does the same at once (`ble boot`); turning it off stops the
 * advertising (`ble down`) and the stack idles until the next restart.
 * RAM: the name (27 B) and a flag; the rest is on the stack. */
#include <sys/types.h>
#include <sys/wait.h>
#include <poll.h>
#include <stdio.h>		/* rename() */
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include "sgroup.h"
#include "gm.h"

#define CONF	"/etc/ble.conf"
#define NAME_MAX_BLE	26
#define NAME_DEF	"Galtzagorriak MINIX"

const struct srow bluetooth_rows[] = {
	{ "Bluetooth", S_ENUM, S_NOSAVE, 0, 2, 1, "", "off|on|leash" },
	{ "Name", S_INPUT, S_NOSAVE, 0, NAME_MAX_BLE, 0, "", "" },
	{ "Paired", S_ITEM, S_NOSAVE, 0, 0, 0, "", "" },
};
#define R_PAIRED	2
#define LIST	"/etc/flipper/bt.list"

static char name[NAME_MAX_BLE + 1];
static char dirty;
static char hidkeep;		/* hid=yes: the leash types too (by hand) */

static void load(void)
{
	char b[160], *l, *e;
	int fd, n = 0;

	strcpy(name, NAME_DEF);
	sg_val[0] = 0;
	hidkeep = 0;
	if ((fd = open(CONF, O_RDONLY)) >= 0) {
		n = (int) read(fd, b, sizeof b - 1);
		close(fd);
	}
	if (n <= 0) return;
	b[n] = 0;
	for (l = b; *l != 0; l = e) {
		if ((e = strchr(l, '\n')) != NULL) *e++ = 0;
		else e = l + strlen(l);
		if (strncmp(l, "name=", 5) == 0 && l[5] != 0
		    && strlen(l + 5) <= NAME_MAX_BLE) strcpy(name, l + 5);
		else if (strncmp(l, "start=", 6) == 0)
			sg_val[0] = (sg_val[0] & 2) | (strcmp(l + 6, "yes") == 0);
		else if (strncmp(l, "hid=", 4) == 0)
			hidkeep = strcmp(l + 4, "yes") == 0;
		else if (strncmp(l, "leash=", 6) == 0 && strcmp(l + 6, "yes") == 0)
			sg_val[0] |= 2;
	}
	if (sg_val[0] == 2) sg_val[0] = 0;	/* leash without start: off */
	else if (sg_val[0] == 3) sg_val[0] = 2;	/* leash */
}

/* The file again: our two lines, the others as they were. */
static void save(void)
{
	char b[160], o[210], *l, *e, *p = o;
	int fd, n = 0;

	if ((fd = open(CONF, O_RDONLY)) >= 0) {
		n = (int) read(fd, b, sizeof b - 1);
		close(fd);
	}
	if (n < 0) n = 0;
	b[n] = 0;
	for (l = b; *l != 0; l = e) {
		if ((e = strchr(l, '\n')) != NULL) *e++ = 0;
		else e = l + strlen(l);
		if (strncmp(l, "name=", 5) == 0 || strncmp(l, "start=", 6) == 0
		    || strncmp(l, "hid=", 4) == 0 || strncmp(l, "leash=", 6) == 0
		    || *l == 0 || p + strlen(l) + 1 > o + 120) continue;
		strcpy(p, l);
		p += strlen(l);
		*p++ = '\n';
	}
	strcpy(p, "name=");
	strcat(p, name);
	strcat(p, sg_val[0] ? "\nstart=yes\n" : "\nstart=no\n");
	strcat(p, hidkeep ? "hid=yes\n" : "hid=no\n");
	strcat(p, sg_val[0] == 2 ? "leash=yes\n" : "leash=no\n");
	if ((fd = open(CONF ".new", O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0)
		return;
	n = (int) strlen(o);
	if (write(fd, o, (size_t) n) == n && close(fd) == 0)
		(void) rename(CONF ".new", CONF);
	else {
		close(fd);
		(void) unlink(CONF ".new");
	}
}

/* ble down (which also ends a running blehid), then ble boot (as the
 * file now says: the stack, or the leash's blehid), not waited for
 * (it takes seconds when the stack starts); init takes the child over
 * when this program has gone. */
static void run(const char *arg)
{
	int st;
	pid_t p;

	if (fork() == 0) {
		if (arg[0] != 'd' && (p = fork()) == 0) {
			execl("/bin/ble", "ble", "down", (char *) 0);
			_exit(1);
		} else if (arg[0] != 'd' && p > 0)
			(void) waitpid(p, &st, 0);
		execl("/bin/ble", "ble", arg, (char *) 0);
		execl("/usr/bin/ble", "ble", arg, (char *) 0);
		_exit(1);
	}
}

/* The bonded hosts blehid listed (#540): "ADDRESS type" lines.  Read in
 * small pieces: setgroup's stack is small (a 450 B version overflowed
 * it).  emit: each host is a list item; returns their number (8 at most). */
static int paired(int emit)
{
	char b[24], l[18], key[2];
	int fd, n, i, j = 0, k = 0;

	if ((fd = open(LIST, O_RDONLY)) < 0) return 0;
	while (k < 8 && (n = (int) read(fd, b, sizeof b)) > 0)
		for (i = 0; i < n && k < 8; i++) {
			if (b[i] == '\n') {
				l[j < 17 ? j : 17] = 0;
				if (j > 0 && emit) {
					key[0] = (char) ('0' + k);
					key[1] = 0;
					gm_item(key, l, "Forget");
				}
				if (j > 0) k++;
				j = 0;
			} else if (j < 17)
				l[j++] = b[i];
			else
				j++;
		}
	close(fd);
	return k;
}

static void w_paired(void)
{
	int n = paired(0);

	gm_win("paired", "list", "Paired", n + 1, 0);
	(void) paired(1);
	gm_item("all", n > 0 ? "Forget all" : "(none paired)", "");
	(void) gm_show();
}

/* OK on a host: blehid -f N (or all), then the list again after it was
 * written (blehid answers within a second). */
static int p_event(int type, char **f)
{
	int st;
	pid_t p;

	if (f[1] == NULL || strcmp(f[1], "paired") != 0) return 0;
	if (type == GM_OK && f[2] != NULL) {
		if ((p = fork()) == 0) {
			execl("/bin/blehid", "blehid", "-f", f[2], (char *) 0);
			_exit(1);
		}
		if (p > 0) (void) waitpid(p, &st, 0);
		(void) poll((struct pollfd *) 0, 0, 1200);
		w_paired();
	} else if (type == GM_BACK)
		sg_show(sg_find("bluetooth"));
	return 1;
}

int bluetooth_fn(int op, int row, void *buf)
{
	char *v = buf;
	int i;

	switch (op) {
	case SG_LOAD: load(); break;
	case SG_APPLY: dirty = 1; break;
	case SG_TEXT:
		if (row == R_PAIRED) {
			i = paired(0);
			v[0] = (char) ('0' + i);
			v[1] = 0;
		} else
			strcpy(v, name);
		break;
	case SG_OPEN: w_paired(); break;
	case SG_EVENT: return p_event(row, (char **) buf);
	case SG_SET:
		i = (int) strlen(v);
		if (i < 1 || i > NAME_MAX_BLE || strchr(v, '\n') != NULL
		    || strcmp(v, name) == 0) break;
		strcpy(name, v);
		dirty = 1;
		break;
	case SG_LEAVE:
		if (!dirty) break;
		save();
		run(sg_val[0] ? "boot" : "down");
		break;
	}
	(void) row;
	return 0;
}
