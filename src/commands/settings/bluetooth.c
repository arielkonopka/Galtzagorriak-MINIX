/* Bluetooth (spec K.7; issue #502): whether the Flipper advertises from
 * boot and under what name.  The file is /etc/ble.conf, the one `ble`
 * reads ("name=...", "start=yes"; "interval=..." is kept as it is), not
 * /etc/flipper/bluetooth.conf, so both rows are S_NOSAVE here and this
 * group writes the file itself, once, when the screen is left and only
 * if a row changed.  /etc/rc runs `ble boot`, which starts the stack
 * when the file says start=yes.  Turning it on here starts it at once
 * (`ble up`); turning it off stops the advertising (`ble down`) and the
 * stack idles until the next restart.
 * RAM: the name (27 B) and a flag; the rest is on the stack. */
#include <sys/types.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include "sgroup.h"

#define CONF	"/etc/ble.conf"
#define NAME_MAX_BLE	26
#define NAME_DEF	"Galtzagorriak MINIX"

const struct srow bluetooth_rows[] = {
	{ "Bluetooth", S_ENUM, S_NOSAVE, 0, 2, 1, "", "off|on|keyboard" },
	{ "Name", S_INPUT, S_NOSAVE, 0, NAME_MAX_BLE, 0, "", "" },
};

static char name[NAME_MAX_BLE + 1];
static char dirty;

static void load(void)
{
	char b[160], *l, *e;
	int fd, n = 0;

	strcpy(name, NAME_DEF);
	sg_val[0] = 0;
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
		else if (strncmp(l, "hid=", 4) == 0 && strcmp(l + 4, "yes") == 0)
			sg_val[0] |= 2;
	}
	if (sg_val[0] == 2) sg_val[0] = 0;	/* hid without start: off */
	else if (sg_val[0] == 3) sg_val[0] = 2;	/* keyboard */
}

/* The file again: our two lines, the others as they were. */
static void save(void)
{
	char b[160], o[200], *l, *e, *p = o;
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
		    || strncmp(l, "hid=", 4) == 0
		    || *l == 0 || p + strlen(l) + 1 > o + 120) continue;
		strcpy(p, l);
		p += strlen(l);
		*p++ = '\n';
	}
	strcpy(p, "name=");
	strcat(p, name);
	strcat(p, sg_val[0] ? "\nstart=yes\n" : "\nstart=no\n");
	strcat(p, sg_val[0] == 2 ? "hid=yes\n" : "hid=no\n");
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

/* ble down (which also ends a running blehid), then ble up or ble boot
 * (the keyboard: boot starts blehid as the file now says), not waited for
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

int bluetooth_fn(int op, int row, void *buf)
{
	char *v = buf;
	int i;

	switch (op) {
	case SG_LOAD: load(); break;
	case SG_APPLY: dirty = 1; break;
	case SG_TEXT: strcpy(v, name); break;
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
		run(sg_val[0] == 2 ? "boot" : sg_val[0] ? "up" : "down");
		break;
	}
	(void) row;
	return 0;
}
