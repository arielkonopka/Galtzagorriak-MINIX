/* USB (spec K.7 "USB files [on]", #572): files for a PC over USB (MTP) on
 * demand.  off: the Flipper shows the PC no file device; on: it does now,
 * until the next start; always: from every start too (files=yes in
 * /etc/usb.conf, which /etc/rc's `usbfiles boot` reads).  Applied when the
 * screen is left, like Bluetooth: the change is a short disconnect from
 * the bus (the USB console drops for a moment).  The row is S_NOSAVE: this
 * group writes /etc/usb.conf itself, and asks the kernel through
 * /dev/mtpline (setgroup runs as root).  RAM: one flag. */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <minix/usbfiles.h>
#include "sgroup.h"

#define CONF	"/etc/usb.conf"
#define LINE	"/dev/mtpline"

const struct srow usb_rows[] = {
	{ "Files", S_ENUM, S_NOSAVE, 0, 2, 1, "", "off|on|always" },
};

static char dirty;

static int conf_always(void)
{
	char b[128];
	int fd = open(CONF, O_RDONLY), n;

	if (fd < 0) return 0;
	n = (int) read(fd, b, sizeof b - 1);
	close(fd);
	if (n <= 0) return 0;
	b[n] = 0;
	return strstr(b, "files=yes") != NULL;
}

/* The kernel's state, or a new one (v >= 0).  Only asked: O_RDONLY, which
 * leaves mtpd's frame on the line alone. */
static int files(int v)
{
	int fd = open(LINE, v >= 0 ? O_RDWR : O_RDONLY), r = 0;

	if (fd < 0) return 0;
	if (v >= 0) (void) ioctl(fd, USBIOCSFILES, &v);
	if (ioctl(fd, USBIOCGFILES, &r) < 0) r = 0;
	close(fd);
	return r;
}

static void save(int always)
{
	static const char yes[] = "files=yes\n", no[] = "files=no\n";
	const char *s = always ? yes : no;
	int fd;

	if (always == conf_always()) return;
	if ((fd = open(CONF ".new", O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0)
		return;
	if (write(fd, s, strlen(s)) == (int) strlen(s) && close(fd) == 0)
		(void) rename(CONF ".new", CONF);
	else {
		close(fd);
		(void) unlink(CONF ".new");
	}
}

int usb_fn(int op, int row, void *buf)
{
	(void) buf;
	switch (op) {
	case SG_LOAD:
		sg_val[0] = conf_always() ? 2 : files(-1) ? 1 : 0;
		dirty = 0;
		break;
	case SG_APPLY:
		if (row < 0) {			/* at boot: as /etc/usb.conf says */
			if (conf_always()) (void) files(1);
		} else
			dirty = 1;
		break;
	case SG_LEAVE:
		if (!dirty) break;
		save(sg_val[0] == 2);
		(void) files(sg_val[0] != 0);
		dirty = 0;
		break;
	}
	return 0;
}
