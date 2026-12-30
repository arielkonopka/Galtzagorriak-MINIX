/* usbreader - the Flipper as a card reader of a computer (USB peripherals:
 * NFC and RFID readers).
 *
 * Usage:	usbreader card [-w]	a PC/SC smart card reader (USB CCID)
 *					for NFC-A cards; -w lets the computer
 *					write to them
 *		usbreader keys [-n|-i] [-d]	a keyboard wedge: the number of
 *					every 125 kHz tag (-n: of every NFC
 *					card, -i: of every iButton key) is
 *					typed and Enter pressed, -d in decimal
 *		usbreader -p ...	from the USB reader app: go on without
 *					a computer, end with the app
 *		usbreader off | status
 *
 * "card" leaves the bus and comes back as a smart card reader and nothing
 * else (no console), until ^C, the app is left or `usbreader off`.  The
 * kernel only moves packets (/dev/mtpline); CCID and the card commands are
 * ccid.c.  "keys" types on the usual keyboard interface (/dev/hidkbd, or
 * Bluetooth when a computer listens there), so the console stays.
 *
 * Set-uid root for the line, /dev/nfc and /dev/hidkbd: for root and the
 * group gui, and root's rights are given up once they are open.  No stdio,
 * no malloc, no signal handler: the stop signals are blocked and looked at
 * between commands (as usbdrive does).
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/times.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <minix/nfc.h>
#include <minix/usbfiles.h>
#include "libhid.h"
#include "ccid.h"

#define LINE		"/dev/mtpline"
#define KBD		"/dev/hidkbd"
#define RFID		"/bin/rfid"
#define IKEY		"/bin/ikey"
#define IBUTTON		"/dev/ibutton"
#define GID_GUI		10
#define PKT		64
#define F_EVENT		0x8000
#define F_END		0x4000
#define TICK		300		/* ms */
#define IDLE_TIME	(CLOCKS_PER_SEC / 2)	/* between looks for a card */
#define BUSY_TIME	CLOCKS_PER_SEC		/* ... while it is powered */
#define PC_SLOT_STATUS	0x65

static int line = -1, nfcfd = -1, kbd = -1;
static int parent;			/* -p: the app, or 0 */
static uint8_t rb[PKT + 2];
static int rn, ri;
static struct ccid card;
static uint8_t msg[CCID_MSG], out[CCID_MSG];

static void say(const char *s)
{
	(void) write(1, s, strlen(s));
}

/* ---- the NFC front end ---- */

static int dev_xfer(void *ctx, const uint8_t *tx, size_t tx_bits,
		    uint8_t *rx, size_t rx_room, size_t *rx_bits,
		    uint32_t fwt, uint32_t flags)
{
	struct nfc_xfer_io io;

	(void) ctx;
	io.tx = (void *) tx;
	io.rx = rx;
	io.tx_bits = (unsigned) tx_bits;
	io.rx_bits = (unsigned) rx_room;
	io.fwt = fwt;
	io.flags = flags;
	if (ioctl(nfcfd, NFCIOCXFER, &io) < 0)
		return errno == EIO ? NFC_ERR_IO : NFC_ERR_TIMEOUT;
	if (rx_bits != NULL) *rx_bits = io.rx_bits;
	return NFC_OK;
}

static int dev_field(void *ctx, int on, uint32_t tech)
{
	int v = on ? (int) tech : 0;

	(void) ctx;
	return ioctl(nfcfd, NFCIOCFIELD, &v) < 0 ? NFC_ERR_IO : NFC_OK;
}

static void dev_delay(void *ctx, uint32_t us)
{
	(void) ctx;
	(void) poll((struct pollfd *) 0, 0, (int) ((us + 999) / 1000));
}

static const nfc_xfer_t xf = { dev_xfer, dev_field, NULL, dev_delay, NULL };

/* "04 A1 B2 C3" without the blanks */
static void hexstr(char *s, const uint8_t *p, int n)
{
	static const char h[] = "0123456789ABCDEF";

	while (n-- > 0) {
		*s++ = h[*p >> 4];
		*s++ = h[*p++ & 15];
	}
	*s = 0;
}

static void say_card(void)
{
	char s[24];

	if (card.kind == CCID_NONE) {
		say("No card\n");
		return;
	}
	say("Card ");
	hexstr(s, card.tag.uid, card.tag.uid_len);
	say(s);
	say("\n");
}

/* ---- the end ---- */

static int drive_is(void)
{
	int v = 0;

	return ioctl(line, USBIOCGDRIVE, &v) == 0 ? v : 0;
}

/* Asked to end: a signal, the app gone. */
static int stopped(void)
{
	sigset_t s;

	if (sigpending(&s) == 0 && (sigismember(&s, SIGINT) > 0
			|| sigismember(&s, SIGTERM) > 0
			|| sigismember(&s, SIGHUP) > 0))
		return 1;
	return parent != 0 && getppid() != parent;
}

/* ---- the line: mtpd's framed stream ---- */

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

/* A frame's bytes into p (PKT room): its length, 0 when the computer has
 * gone or for a frame that is none of ours, -1 when nothing has come in a
 * tick (between frames; inside one it waits). */
static int frame(uint8_t *p)
{
	int c, lo = -1, len = -1, got = 0;

	for (;;) {
		if ((c = byte()) < 0) {
			if (lo < 0) return c;
			if (stopped() || !drive_is()) return -2;
			continue;
		}
		if (lo < 0) lo = c;
		else if (len < 0) {
			len = lo | c << 8;
			if (len == 0 || len > PKT) return 0;
		} else {
			p[got++] = (uint8_t) c;
			if (got == len) return len;
		}
	}
}

/* One CCID message of as many packets as its header says: its length, or
 * what frame() said.  A longer one than a short APDU's is read through and
 * dropped. */
static int message(void)
{
	static uint8_t pkt[PKT];
	unsigned long want = 0, got = 0;
	int len;

	for (;;) {
		if ((len = frame(pkt)) < 0) {
			if (got == 0) return len;
			if (stopped() || !drive_is()) return -2;
			continue;
		}
		if (len == 0) return 0;
		if (got == 0) {
			if (len < CCID_HDR) return -1;
			want = CCID_HDR + ((unsigned long) pkt[1]
				| (unsigned long) pkt[2] << 8
				| (unsigned long) pkt[3] << 16);
		}
		if (got < sizeof msg)
			memcpy(msg + got, pkt, len < (int) (sizeof msg - got)
				? (size_t) len : sizeof msg - got);
		got += len;
		if (got >= want)
			return want <= sizeof msg ? (int) want : -1;
	}
}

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

static int send_frame(const uint8_t *p, unsigned n, unsigned flags)
{
	uint8_t h[2];

	h[0] = (uint8_t) n;
	h[1] = (uint8_t) ((n | flags) >> 8);
	return put_all(h, 2) < 0 || put_all(p, n) < 0 ? -1 : 0;
}

/* RDR_to_PC_NotifySlotChange on the interrupt endpoint. */
static void notify(void)
{
	uint8_t ev[2];

	ev[0] = 0x50;
	ev[1] = (uint8_t) (2 | (card.kind != CCID_NONE));
	(void) send_frame(ev, 2, F_EVENT);
}

/* Time in clock ticks.  The card is looked for by the clock, not by the
 * line's silence: a computer may ask for the slot's state all the time. */
static clock_t now(void)
{
	struct tms t;

	return times(&t);
}

static void serve(void)
{
	clock_t last = 0;
	int len, was, seen = 0;

	say("Waiting for the computer\n");
	while (!stopped() && drive_is() == USB_AS_CCID) {
		was = card.kind != CCID_NONE;
		len = message();
		if (len == -2) continue;	/* the loop's test ends it */
		if (len == 0) {			/* the computer is gone */
			if (seen) say("The computer is gone\n");
			seen = 0;
			ccid_reset(&card);
			was = 0;
		} else if (len > 0) {
			if (!seen) say("The computer reads it\n");
			seen = 1;
			(void) send_frame(out, (unsigned) ccid_message(&card,
				msg, (size_t) len, out), F_END);
			if (msg[0] != PC_SLOT_STATUS) last = now();
		}
		/* a presence check: soon for an empty or idle slot, rarely
		 * while the computer has the card powered */
		if (now() - last >= (card.powered ? BUSY_TIME : IDLE_TIME)) {
			if (ccid_poll(&card)) say_card();
			last = now();
		}
		if (was != (card.kind != CCID_NONE)) notify();
	}
	ccid_reset(&card);
}

static int card_reader(int writes)
{
	int v;

	nfcfd = open("/dev/nfc", O_RDWR);
	line = open(LINE, O_RDWR);
	if (setgid(getgid()) < 0 || setuid(getuid()) < 0) return 1;
	if (nfcfd < 0) {
		say("usbreader: cannot open /dev/nfc (in use?)\n");
		return 1;
	}
	if (line < 0) {
		say("usbreader: cannot open " LINE "\n");
		return 1;
	}
	if (ioctl(line, USBIOCGDRIVE, &v) < 0) {
		say("usbreader: the kernel has no USB reader\n");
		return 1;
	}
	if (v != 0) {
		say("usbreader: the USB is in use (usbreader off)\n");
		return 1;
	}
	v = USB_AS_CCID;
	if (ioctl(line, USBIOCSDRIVE, &v) < 0 || drive_is() != USB_AS_CCID) {
		/* an older kernel takes the value for a USB drive */
		v = 0;
		(void) ioctl(line, USBIOCSDRIVE, &v);
		say("usbreader: the kernel has no USB reader (base 9.9)\n");
		return 1;
	}
	say(writes ? "Smart card reader, writable\n"
		   : "Smart card reader, read-only\n");
	card.x = &xf;
	card.writes = (uint8_t) writes;
	/* a running mtpd gets its hangup first and ends */
	(void) poll((struct pollfd *) 0, 0, 500);
	serve();
	v = 0;
	(void) ioctl(line, USBIOCSDRIVE, &v);
	say("Smart card reader: off\n");
	return 0;
}

/* ---- the keyboard wedge ---- */

/* The number as text: the bytes in hex, or the last four as ten decimal
 * digits (what most 125 kHz readers of a PC type). */
static void number(char *s, const uint8_t *p, int n, int dec)
{
	unsigned long v = 0;
	int i;

	if (!dec) {
		hexstr(s, p, n);
		return;
	}
	for (i = n > 4 ? n - 4 : 0; i < n; i++) v = v << 8 | p[i];
	s[10] = 0;
	for (i = 9; i >= 0; i--) {
		s[i] = (char) ('0' + v % 10);
		v /= 10;
	}
}

static void type(const uint8_t *id, int n, int dec)
{
	char s[2 * 32 + 2];
	int k;

	number(s, id, n, dec);
	say(s);
	k = strlen(s);
	s[k] = '\n';
	s[k + 1] = 0;
	say(hid_type(kbd, hid_us, s, (int *) 0) < 0 ? " (no computer)\n"
						    : " typed\n");
}

/* One try of `rfid -q` or, ib set, of `ikey read`: the tag's or key's
 * bytes, 0 for none, -1 when it cannot read (no /dev/rfid, the NFC side
 * holds the antenna path). */
static int try_read(int ib, uint8_t *id, int room)
{
	char buf[160];
	int fd[2], pid, k, n = 0, st = 0;

	if (pipe(fd) < 0) return -1;
	if ((pid = fork()) < 0) {
		close(fd[0]);
		close(fd[1]);
		return -1;
	}
	if (pid == 0) {
		close(fd[0]);
		dup2(fd[1], 1);
		close(fd[1]);
		if (ib) execl(IKEY, "ikey", "read", "-n", "1", (char *) 0);
		else execl(RFID, "rfid", "-q", "-n", "1", (char *) 0);
		_exit(127);
	}
	close(fd[1]);
	while ((k = read(fd[0], buf + n, sizeof buf - 1 - n)) > 0) {
		n += k;
		if (n == sizeof buf - 1) break;
	}
	close(fd[0]);
	while (waitpid(pid, &st, 0) < 0 && errno == EINTR) ;
	if (!WIFEXITED(st) || WEXITSTATUS(st) == 127) return -1;
	if (WEXITSTATUS(st) != 0) return WEXITSTATUS(st) == 1 ? 0 : -1;
	buf[n] = 0;
	return ib ? ccid_key_line(buf, id, room) : ccid_tag_line(buf, id, room);
}

/* kind: 0 RFID tags, 'n' NFC cards, 'i' iButton keys */
static int wedge(int kind, int dec)
{
	uint8_t id[32], last[32], serial[4];
	int n, k, last_n = 0, misses = 0;

	kbd = open(KBD, O_WRONLY);
	if (kind == 'n') nfcfd = open("/dev/nfc", O_RDWR);
	if (setgid(getgid()) < 0 || setuid(getuid()) < 0) return 1;
	if (kbd < 0) {
		say("usbreader: cannot open " KBD "\n");
		return 1;
	}
	if (kind == 'n' && nfcfd < 0) {
		say("usbreader: cannot open /dev/nfc (in use?)\n");
		return 1;
	}
	/* ikey says "no key" for a device it cannot open too */
	if (kind == 'i') {
		if ((k = open(IBUTTON, O_RDWR)) < 0) {
			say("usbreader: cannot open " IBUTTON "\n");
			return 1;
		}
		close(k);
	}
	card.x = &xf;
	say(kind == 'n' ? "Hold a card to the back\n"
	    : kind == 'i' ? "Touch a key to the contacts\n"
			  : "Hold a tag to the back\n");
	while (!stopped()) {
		if (kind == 'n') {
			if (ccid_poll(&card) && card.kind != CCID_NONE)
				type(card.tag.uid, card.tag.uid_len, dec);
		} else {
			n = try_read(kind == 'i', id, sizeof id);
			if (n < 0) {
				say(kind == 'i'
				    ? "usbreader: cannot read iButton keys\n"
				    : "usbreader: cannot read RFID tags\n");
				return 1;
			}
			/* once per tag: again after it was away */
			if (n == 0) {
				if (++misses >= 2) last_n = 0;
			} else {
				misses = 0;
				if (n != last_n || memcmp(id, last, n)) {
					memcpy(last, id, n);
					last_n = n;
					if (dec && kind == 'i' && n == 8) {
						/* a Dallas ROM: family, serial
						 * (low byte first), CRC */
						for (k = 0; k < 4; k++)
							serial[k] = id[4 - k];
						type(serial, 4, 1);
					} else
						type(id, n, dec);
				}
			}
		}
		(void) poll((struct pollfd *) 0, 0, TICK);
	}
	if (kind == 'n') ccid_reset(&card);
	return 0;
}

static int usage(void)
{
	say("usage: usbreader [-p] card [-w] | keys [-n|-i] [-d] | off | status\n");
	return 2;
}

int main(int argc, char **argv)
{
	int i = 1, writes = 0, kind = 0, dec = 0, v;
	const char *cmd;
	sigset_t block;

	if (i < argc && !strcmp(argv[i], "-p")) {
		parent = getppid();
		i++;
	}
	if (i >= argc) return usage();
	cmd = argv[i++];
	for (; i < argc; i++) {
		if (!strcmp(argv[i], "-w")) writes = 1;
		else if (!strcmp(argv[i], "-n")) kind = 'n';
		else if (!strcmp(argv[i], "-i")) kind = 'i';
		else if (!strcmp(argv[i], "-d")) dec = 1;
		else return usage();
	}
	if (getuid() != 0 && getgid() != GID_GUI) {
		say("usbreader: only root and the group gui\n");
		return 1;
	}
	signal(SIGPIPE, SIG_IGN);
	sigemptyset(&block);
	sigaddset(&block, SIGINT);
	sigaddset(&block, SIGTERM);
	sigaddset(&block, SIGHUP);
	if (!strcmp(cmd, "off") || !strcmp(cmd, "status")) {
		line = open(LINE, O_RDWR);
		if (setgid(getgid()) < 0 || setuid(getuid()) < 0) return 1;
		if (line < 0) return 1;
		v = drive_is();
		if (cmd[0] == 's') {
			say(v == USB_AS_CCID ? "USB reader: on\n"
					     : "USB reader: off\n");
			return 0;
		}
		if (v != USB_AS_CCID) return 0;	/* not ours to end */
		v = 0;
		return ioctl(line, USBIOCSDRIVE, &v) < 0;
	}
	sigprocmask(SIG_BLOCK, &block, (sigset_t *) 0);
	if (!strcmp(cmd, "card")) return card_reader(writes);
	if (!strcmp(cmd, "keys")) return wedge(kind, dec);
	return usage();
}
