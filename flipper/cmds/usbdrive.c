/* usbdrive - an image file on the SD card as a USB disk or CD-ROM drive
 * (spec R10.3).
 *
 * Usage:	usbdrive [-w] [-c | -d] FILE	serve FILE until the computer
 *						ejects it, ^C, or it is gone
 *		usbdrive -p ...			from the USB drive app: go on
 *						without a computer, end with
 *						the app
 *		usbdrive off | status
 *
 * The Flipper leaves the bus and comes back as a plain mass storage device
 * (nothing else: no console, no keyboard, so that a PC's BIOS boots it),
 * the computer reads the image block by block, and at the end the Flipper
 * comes back as it was.  A name ending in .iso is a CD-ROM drive, anything
 * else a disk; -c and -d say otherwise.  Read-only, -w (a disk only) lets
 * the computer write into the file.  The image's size does not change.
 *
 * The kernel only moves packets (/dev/mtpline, mtpd's framed stream: a two
 * byte length, the packet's bytes; a length of 0: the computer has gone);
 * the protocol is msc.c.  Set-uid root for the line (0600): for root and
 * the group gui, and root's rights are given up before the file is opened.
 *
 * No stdio, no malloc, no signal handler: the stop signals are blocked and
 * looked at between commands (as badusb does).
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>
#include <minix/usbfiles.h>
#include "msc.h"

#define LINE		"/dev/mtpline"
#define GID_GUI		10
#define PKT		64
#define F_END		0x4000
#define TICK		500		/* ms: how often the signals are seen */
#define GONE_TICKS	120		/* 60 s without a computer */

static struct msc msc;
static int line = -1, img = -1;
static int parent;			/* -p: the app, or 0 */
static uint8_t rb[PKT + 2];		/* read from the line, not yet used */
static int rn, ri;
static uint8_t pkt[PKT];		/* the packet being given out */
static unsigned pn, pi;

static void say(const char *s)
{
	(void) write(1, s, strlen(s));
}

static void say_num(unsigned long v)
{
	char d[11];
	int i = sizeof d;

	do d[--i] = (char) ('0' + v % 10); while ((v /= 10) != 0);
	(void) write(1, d + i, sizeof d - i);
}

static int drive_on(void)
{
	int v = 0;

	return ioctl(line, USBIOCGDRIVE, &v) == 0 && v != 0;
}

/* Asked to end: a signal, the app gone, or `usbdrive off`. */
static int stopped(void)
{
	sigset_t s;

	if (sigpending(&s) == 0 && (sigismember(&s, SIGINT) > 0
			|| sigismember(&s, SIGTERM) > 0
			|| sigismember(&s, SIGHUP) > 0))
		return 1;
	if (parent != 0 && getppid() != parent) return 1;
	return !drive_on();
}

/* The next byte from the line: it, -1 after a tick with none, -2 when the
 * line fails. */
static int byte(void)
{
	struct pollfd p;
	int n;

	if (ri == rn) {
		p.fd = line;
		p.events = POLLIN;
		p.revents = 0;
		if (poll(&p, 1, TICK) <= 0) return -1;
		n = read(line, rb, sizeof rb);
		if (n <= 0) {
			if (n < 0 && (errno == EINTR || errno == EAGAIN))
				return -1;
			(void) poll((struct pollfd *) 0, 0, TICK);
			return -2;
		}
		rn = n;
		ri = 0;
	}
	return rb[ri++];
}

/* A frame into pkt: its length, 0 when the computer has gone, -1 when
 * nothing has come in a tick (between frames; inside one it waits). */
static int frame(void)
{
	int c, lo = -1, len = -1, got = 0;

	for (;;) {
		if ((c = byte()) < 0) {
			if (lo < 0) return c;
			if (stopped()) return -2;
			continue;
		}
		if (lo < 0) lo = c;
		else if (len < 0) {
			len = lo | c << 8;
			/* 0: gone; more than a packet: a Cancel, not ours */
			if (len == 0 || len > PKT) return 0;
		} else {
			pkt[got++] = (uint8_t) c;
			if (got == len) return len;
		}
	}
}

/* ---- msc.c's two sides ---- */

static int put_all(const uint8_t *p, unsigned n)
{
	int k;

	while (n > 0) {
		if ((k = write(line, p, n)) <= 0) return -1;
		p += k;
		n -= k;
	}
	return 0;
}

static int u_send(void *ctx, const uint8_t *p, unsigned n, int end)
{
	uint8_t h[2];

	(void) ctx;
	h[0] = (uint8_t) n;
	h[1] = (uint8_t) ((n | (end ? F_END : 0)) >> 8);
	return put_all(h, 2) < 0 || put_all(p, n) < 0 ? -1 : 0;
}

static int u_recv(void *ctx, uint8_t *p, unsigned n)
{
	unsigned k;
	int len;

	(void) ctx;
	while (n > 0) {
		if (pi == pn) {
			if ((len = frame()) == -1) {
				if (stopped()) return -1;
				continue;
			}
			if (len <= 0) return -1;
			pn = len;
			pi = 0;
		}
		k = pn - pi < n ? pn - pi : n;
		memcpy(p, pkt + pi, k);
		p += k;
		pi += k;
		n -= k;
	}
	return 0;
}

static int f_read(void *ctx, uint32_t off, uint8_t *p, unsigned n)
{
	(void) ctx;
	if (lseek(img, (off_t) off, SEEK_SET) == (off_t) -1) return -1;
	return read(img, p, n) == (int) n ? 0 : -1;
}

static int f_write(void *ctx, uint32_t off, const uint8_t *p, unsigned n)
{
	(void) ctx;
	if (lseek(img, (off_t) off, SEEK_SET) == (off_t) -1) return -1;
	return write(img, p, n) == (int) n ? 0 : -1;
}

static const struct msc_io io = { u_send, u_recv, f_read, f_write };

/* ---- */

static void serve(void)
{
	int len, seen = 0, quiet = 0;

	msc.io = &io;
	say("Waiting for the computer\n");
	for (;;) {
		if (stopped()) return;
		len = frame();
		if (len < 0) {
			/* nobody: from a shell the console went with the
			 * cable, so this ends by itself */
			if (!parent && !seen && ++quiet >= GONE_TICKS) return;
			continue;
		}
		if (len == 0) {
			if (seen) say("The computer is gone\n");
			seen = quiet = 0;
			pn = pi = 0;
			continue;
		}
		if (!seen && len == MSC_CBW) {
			say("The computer reads it\n");
			seen = 1;
		}
		pn = pi = 0;
		(void) msc_command(&msc, pkt, len);
		if (msc.ejected) {
			say("Ejected by the computer\n");
			(void) poll((struct pollfd *) 0, 0, 1000);
			return;
		}
	}
}

static int usage(void)
{
	say("usage: usbdrive [-w] [-c | -d] FILE | off | status\n");
	return 2;
}

int main(int argc, char **argv)
{
	const char *name;
	struct stat st;
	sigset_t block;
	int i, cd = -1, rw = 0, v, n;

	for (i = 1; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
		if (!strcmp(argv[i], "-w")) rw = 1;
		else if (!strcmp(argv[i], "-c")) cd = 1;
		else if (!strcmp(argv[i], "-d")) cd = 0;
		else if (!strcmp(argv[i], "-p")) parent = getppid();
		else return usage();
	}
	if (i != argc - 1) return usage();
	name = argv[i];
	if (getuid() != 0 && getgid() != GID_GUI) {
		say("usbdrive: only root and the group gui\n");
		return 1;
	}
	line = open(LINE, O_RDWR);
	if (setgid(getgid()) < 0 || setuid(getuid()) < 0) return 1;
	if (line < 0) {
		say("usbdrive: cannot open " LINE "\n");
		return 1;
	}
	if (ioctl(line, USBIOCGDRIVE, &v) < 0) {
		say("usbdrive: the kernel has no USB drive (base 9.7)\n");
		return 1;
	}
	if (!strcmp(name, "status")) {
		say(v ? "USB drive: on\n" : "USB drive: off\n");
		return 0;
	}
	if (!strcmp(name, "off")) {
		v = 0;
		return ioctl(line, USBIOCSDRIVE, &v) < 0;
	}
	if (v != 0) {
		say("usbdrive: already on (usbdrive off)\n");
		return 1;
	}
	n = strlen(name);
	if (cd < 0) cd = n > 4 && name[n - 4] == '.'
		&& (name[n - 3] | 0x20) == 'i' && (name[n - 2] | 0x20) == 's'
		&& (name[n - 1] | 0x20) == 'o';
	if (cd && rw) {
		say("usbdrive: a CD-ROM is read-only\n");
		return 1;
	}
	if ((img = open(name, rw ? O_RDWR : O_RDONLY)) < 0) {
		say(errno == EACCES ? "usbdrive: not allowed to open it\n"
				    : "usbdrive: cannot open the file\n");
		return 1;
	}
	msc.cdrom = (uint8_t) cd;
	msc.ro = (uint8_t) !rw;
	if (fstat(img, &st) < 0 || !S_ISREG(st.st_mode)
	    || (msc.blocks = (uint32_t) st.st_size / MSC_BSIZE(&msc)) == 0) {
		say("usbdrive: not an image file (too small?)\n");
		return 1;
	}
	signal(SIGPIPE, SIG_IGN);
	sigemptyset(&block);
	sigaddset(&block, SIGINT);
	sigaddset(&block, SIGTERM);
	sigaddset(&block, SIGHUP);
	sigprocmask(SIG_BLOCK, &block, (sigset_t *) 0);

	say(cd ? "CD-ROM, " : "Disk, ");
	say_num((unsigned long) msc.blocks * (cd ? 2 : 1) / 2);
	say(rw ? " KB, writable\n" : " KB, read-only\n");
	v = 1;
	if (ioctl(line, USBIOCSDRIVE, &v) < 0) {
		say("usbdrive: cannot switch the USB over\n");
		return 1;
	}
	/* a running mtpd gets its hangup first and ends */
	(void) poll((struct pollfd *) 0, 0, 500);
	serve();
	if (rw) sync();			/* what the computer wrote */
	v = 0;
	(void) ioctl(line, USBIOCSDRIVE, &v);
	say("USB drive: off\n");
	return 0;
}
