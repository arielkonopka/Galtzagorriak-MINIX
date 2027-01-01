/* usbfiles - "USB files": the MTP interface on demand (#572).
 *
 * Usage:	usbfiles on | off | status | boot
 *
 * The Flipper enumerates without its MTP interface, so a PC shows no "new
 * file device" at every start.  `on` reconnects to the bus with it (the
 * console drops for a moment), so the PC sees the Flipper's files (mtpd,
 * started by devd); `off` takes it away the same way.  `boot` (/etc/rc)
 * turns it on when /etc/usb.conf says files=yes.  Root only (/dev/mtpline
 * is 0600).
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <minix/usbfiles.h>

#define LINE	"/dev/mtpline"
#define CONF	"/etc/usb.conf"

static void say(const char *s)
{
	(void) write(1, s, strlen(s));
}

/* files=yes in /etc/usb.conf (one small read, no stdio) */
static int conf_on(void)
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

int main(int argc, char **argv)
{
	int fd, v = -1;

	if (argc != 2) goto usage;
	if (strcmp(argv[1], "on") == 0) v = 1;
	else if (strcmp(argv[1], "off") == 0) v = 0;
	else if (strcmp(argv[1], "boot") == 0) {
		if (!conf_on()) return 0;
		v = 1;
	} else if (strcmp(argv[1], "status") != 0) goto usage;
	/* only asked: O_RDONLY, which leaves mtpd's frame on the line alone */
	if ((fd = open(LINE, v >= 0 ? O_RDWR : O_RDONLY)) < 0) {
		say("usbfiles: cannot open " LINE " (root only)\n");
		return 1;
	}
	if (v >= 0 && ioctl(fd, USBIOCSFILES, &v) < 0) {
		say("usbfiles: the kernel has no USB files\n");
		return 1;
	}
	if (ioctl(fd, USBIOCGFILES, &v) < 0) v = 0;
	close(fd);
	say(v ? "USB files: on\n" : "USB files: off\n");
	return 0;
usage:
	say("usage: usbfiles on | off | status | boot\n");
	return 2;
}
