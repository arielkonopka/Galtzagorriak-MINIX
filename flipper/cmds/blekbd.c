/* blekbd - a Bluetooth LE keyboard as the Flipper's keyboard (#642).
 *
 *	blekbd pair [-l LAYOUT] [SECS]
 *			look for a keyboard that advertises the HID service
 *			(0x1812) or the keyboard appearance for SECS seconds
 *			(20), take the strongest, connect, and pair with a
 *			passkey of 6 digits that the Flipper shows (screen
 *			note and console): type it on the keyboard, then
 *			Enter.  The keyboard and LAYOUT (en-US) are kept in
 *			/etc/flipper/kbd; then it runs as below
 *	blekbd [-r] [-w SECS]	connect to the kept keyboard (waiting SECS
 *			seconds, 60, for it to wake and advertise), encrypt
 *			the link with the bond, and pass its keys to the
 *			system (KBDIOCKEY on /dev/buttons) until the
 *			keyboard goes; then it ends, or with -r (reconnect)
 *			looks for it again, 10 s every 20 s, for as long as it
 *			runs (the keyboard slept or went out of range)
 *	blekbd forget	the kept keyboard: its bond in the stack and the
 *			file
 *
 * The rules of #642 (the user's acceptance criteria):
 *  - pairing only when the user starts it (blekbd pair), with the passkey
 *    shown on the Flipper (display only, MITM): never on a request from
 *    the other side;
 *  - keys only from a link this program opened (the central role) to the
 *    kept address, and only once it is encrypted: a device that connects
 *    to the Flipper (blehid's peripheral role) is never an input;
 *  - forget takes effect at once (the bond and the file go, a running
 *    blekbd ends with the link);
 *  - Teklatua, Slides and Bad USB over Bluetooth are not changed: the
 *    stack's security settings blehid uses (no input, no output, no MITM)
 *    are put back after pairing, and blekbd does not run while blehid runs
 *    (one reader of /dev/ble).
 *
 * Keys: the boot protocol (Protocol Mode 0x2A4E = 0, Boot Keyboard Input
 * Report 0x2A22), 8-byte reports into characters or buttons by
 * src/lib/kbd (the console page gets characters, other screens the D-pad,
 * OK and Back; F12 is Back everywhere).  The console page is seen by the
 * console's window size (31 x 10, the Console app's).
 *
 * Needs Bluetooth on (Settings > Bluetooth: the stack set up by "ble boot").
 * Root (/dev/ble, KBDIOCKEY).  RAM: the event buffer, the layout (256 B)
 * and the stack; nothing while it does not run.  Exit: 0, 1 an error, 2
 * usage.
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/times.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>		/* rename() only */
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <minix/fg.h>
#include "sbgatt.h"
#include "bootkbd.h"
#include "libhid.h"

#define CONF	"/etc/flipper/kbd"	/* "TYPE AABBCCDDEEFF LAYOUT\n" */

static struct sbg g;
static unsigned char kl[HID_KL_SIZE], prev[6];
static unsigned rep_vh;
static int btn = -1, tty = -1, secure;

static void say(const char *a, const char *b)
{
	(void) write(2, "blekbd: ", 8);
	(void) write(2, a, strlen(a));
	if (b) (void) write(2, b, strlen(b));
	(void) write(2, "\n", 1);
}

static void nap(int ms)
{
	(void) poll((struct pollfd *) 0, 0, ms);
}

static int console_page(void)
{
	struct winsize w;

	return tty >= 0 && ioctl(tty, TIOCGWINSZ, &w) == 0 && w.ws_row == 10
		&& w.ws_col == 31;
}

/* A notification: the keyboard's report, only on the secure link. */
static void keys(void *ctx, unsigned h, const unsigned char *d, int n)
{
	int o[BK_MAXOUT], k, i, t;

	(void) ctx;
	if (!secure || h != rep_vh || n < BK_REPORT) return;
	k = bk_keys(prev, d, kl, console_page(), o, BK_MAXOUT);
	for (i = 0; i < k; i++)
		for (t = 0; t < 20 && ioctl(btn, KBDIOCKEY, &o[i]) < 0
			    && errno == EAGAIN; t++)
			nap(10);
}

/* ---- the kept keyboard ---- */

static int hexv(int c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	return -1;
}

/* addr: type, then the address in on-air order (as sbg_dev) */
static int conf_read(unsigned char *addr, char *layout)
{
	char b[64];
	int fd, n, i, h, l;

	if ((fd = open(CONF, O_RDONLY)) < 0) return -1;
	n = (int) read(fd, b, sizeof b - 1);
	close(fd);
	if (n < 15) return -1;
	b[n] = 0;
	addr[0] = (unsigned char) (b[0] == '1');
	for (i = 0; i < 6; i++) {		/* written as hosts show it */
		if ((h = hexv(b[2 + 2 * i])) < 0 || (l = hexv(b[3 + 2 * i])) < 0)
			return -1;
		addr[6 - i] = (unsigned char) (h << 4 | l);
	}
	for (i = 0; b[15 + i] > ' ' && i < HID_KL_NAME - 1; i++)
		layout[i] = b[15 + i];
	layout[i] = 0;
	if (i == 0) strcpy(layout, "en-US");
	return 0;
}

static int conf_write(const unsigned char *addr, const char *layout)
{
	char b[64];
	int fd, i, n, ok;

	b[0] = addr[0] ? '1' : '0';
	b[1] = ' ';
	for (i = 0; i < 6; i++) {
		b[2 + 2 * i] = "0123456789ABCDEF"[addr[6 - i] >> 4];
		b[3 + 2 * i] = "0123456789ABCDEF"[addr[6 - i] & 15];
	}
	b[14] = ' ';
	n = (int) strlen(layout);
	if (n > HID_KL_NAME - 1) return -1;
	memcpy(b + 15, layout, n);
	b[15 + n] = '\n';
	n += 16;
	if ((fd = open(CONF ".new", O_WRONLY | O_CREAT | O_TRUNC, 0600)) < 0)
		return -1;
	ok = write(fd, b, n) == n;
	ok = close(fd) == 0 && ok;
	if (!ok || rename(CONF ".new", CONF) < 0) {
		(void) unlink(CONF ".new");
		return -1;
	}
	return 0;
}

/* ---- the radio ---- */

static int openble(void)
{
	/* through bleown: blehid or BLE Devices may run at the same time */
	if (sbg_open(&g, BLEIO_CENTRAL, -1) < 0) {
		say("no Bluetooth stack: Settings > Bluetooth on", 0);
		return -1;
	}
	g.notify = keys;
	return 0;
}

/* The stack's security: for pairing a keyboard, display only with MITM
 * and the passkey pin; else blehid's (no input, no output, no MITM). */
static int security(int kbd, unsigned long pin)
{
	unsigned char p[13];

	p[0] = kbd ? 0x00 : 0x03;
	if (sbg_cmd(&g, 0xFC85, p, 1, (unsigned char *) 0, 0) != 0) return -1;
	memset(p, 0, sizeof p);
	p[0] = 1;				/* bonding */
	p[1] = (unsigned char) kbd;		/* MITM for the keyboard */
	p[2] = 1;				/* secure connections: optional */
	p[4] = 7; p[5] = 16;			/* key sizes */
	p[6] = (unsigned char) (kbd ? 0 : 1);	/* 0: use the fixed pin */
	p[7] = (unsigned char) pin; p[8] = (unsigned char) (pin >> 8);
	p[9] = (unsigned char) (pin >> 16); p[10] = (unsigned char) (pin >> 24);
	return sbg_cmd(&g, 0xFC86, p, 12, (unsigned char *) 0, 0) == 0 ? 0 : -1;
}

/* An advertising report of a keyboard: the HID service in a list of
 * 16-bit service UUIDs, or the keyboard appearance (0x03C1). */
static int is_kbd(const unsigned char *pk, int len)
{
	int n, i, j, l, t;

	if (len < 15 || pk[1] != 0x3E || pk[3] != 0x02) return 0;
	n = pk[13];
	if (14 + n + 1 > len) return 0;
	for (i = 14; i + 1 < 14 + n && pk[i] != 0; i += pk[i] + 1) {
		l = pk[i] - 1;
		t = pk[i + 1];
		if (i + 2 + l > 14 + n) break;
		if ((t == 0x02 || t == 0x03) && l >= 2)
			for (j = 0; j + 1 < l; j += 2)
				if ((pk[i + 2 + j] | pk[i + 3 + j] << 8) == 0x1812)
					return 1;
		if (t == 0x19 && l == 2 && (pk[i + 2] | pk[i + 3] << 8) == 0x03C1)
			return 1;
	}
	return 0;
}

static long now_ms(void)
{
	struct tms t;
	long k = (long) times(&t);

	return k / CLK_TCK * 1000 + k % CLK_TCK * 1000 / CLK_TCK;
}

/* The strongest keyboard heard within ms: 0 and its address, or -1. */
static int find_kbd(int ms, unsigned char *addr)
{
	static const unsigned char go[6] = { 0x10, 0, 0x10, 0, 0, 0 };
	static const unsigned char two = 2;
	long end = now_ms() + ms;
	int r, best = -128, i;

	if (sbg_cmd(&g, 0xFC97, go, 6, (unsigned char *) 0, 0) != 0) return -1;
	while (now_ms() < end) {
		if ((r = sbg_event(&g, 100)) < 0) break;
		if (r == 0) continue;
		if (is_kbd(g.pk, r)) {
			int rssi = (signed char) g.pk[14 + g.pk[13]];

			if (rssi > best) {
				best = rssi;
				memcpy(addr, g.pk + 6, 7);
			}
		} else if (sbg_ecode(&g) == 0x0407)	/* the scan ended */
			(void) sbg_cmd(&g, 0xFC97, go, 6, (unsigned char *) 0, 0);
	}
	(void) sbg_cmd(&g, 0xFC9D, &two, 1, (unsigned char *) 0, 0);
	for (i = 0; i < 10; i++)
		if (sbg_event(&g, 100) > 0 && sbg_ecode(&g) == 0x0407) break;
	return best > -128 ? 0 : -1;
}

/* Pair (force: a new bond) or encrypt with the bond; wait for the end.
 * 0 when the link is encrypted. */
static int encrypt(int force, int ms)
{
	unsigned char p[3];
	long end = now_ms() + ms;
	int r;

	p[0] = (unsigned char) g.conn;
	p[1] = (unsigned char) (g.conn >> 8);
	p[2] = (unsigned char) force;
	if (sbg_cmd(&g, 0xFC95, p, 3, (unsigned char *) 0, 0) != 0) return -1;
	while (now_ms() < end && g.conn != SBG_NOCONN) {
		if ((r = sbg_event(&g, 200)) <= 0) continue;
		if (sbg_ecode(&g) == 0x0401 && r >= 8)	/* pairing complete */
			return g.pk[7] == 0 ? 0 : -1;
		if (g.pk[1] == 0x08 && r >= 7)		/* encryption change */
			return g.pk[3] == 0 && g.pk[6] != 0 ? 0 : -1;
		sbg_generic(&g);
	}
	return -1;
}

/* Boot protocol, the report's notifications on. */
static int boot_reports(void)
{
	static const unsigned char boot = 0;
	unsigned vh;

	if (sbg_find16(&g, 0x2A4E, &vh) == 0)
		(void) sbg_write(&g, vh, &boot, 1, 0);
	if (sbg_find16(&g, 0x2A22, &rep_vh) != 0) {
		say("the keyboard has no boot report", 0);
		return -1;
	}
	return sbg_subscribe(&g, rep_vh);
}

/* One link: connect, encrypt with the bond, subscribe, pass the keys on
 * until the keyboard goes.  0: it was on and is gone; 1: it did not come;
 * 2: not usable (no encryption, no boot report: pair again). */
static int session(const unsigned char *addr, int wait)
{
	if (sbg_connect(&g, addr, wait * 1000) != 0) return 1;
	if (encrypt(0, 10000) != 0) {
		say("the link is not encrypted with the bond: blekbd pair", 0);
		sbg_disconnect(&g);
		return 2;
	}
	secure = 1;
	if (boot_reports() != 0) {
		sbg_disconnect(&g);
		return 2;
	}
	say("keyboard on", 0);
	memset(prev, 0, sizeof prev);
	while (sbg_pump(&g, 1000)) ;
	secure = 0;
	say("keyboard gone", 0);
	return 0;
}

/* again: after the keyboard goes (it slept, it went out of range) look for
 * it again, for as long as blekbd runs: a short try (WAIT s) every 20 s, so
 * the radio rests in between. */
static int run(const unsigned char *addr, const char *layout, int wait,
								int again)
{
	int r;

	if (hid_kl_load(kl, layout) < 0) {
		say("no such layout: ", layout);
		return 1;
	}
	if ((btn = open("/dev/buttons", O_RDONLY)) < 0) {
		say("cannot open /dev/buttons", 0);
		return 1;
	}
	tty = open("/dev/console", O_RDONLY | O_NONBLOCK);
	/* Security review 2026-12-14 (B3): only with the bond in the stack.
	 * Without it (the stack started without the card's bonds, or they
	 * were cleared) the request below is a new pairing, under blehid's
	 * settings (no passkey), with whatever answers at the kept address:
	 * its keys would have been taken.  ACI_GAP_IS_DEVICE_BONDED. */
	for (;;) {
		if (sbg_cmd(&g, 0xFCA4, addr, 7, (unsigned char *) 0, 0) != 0) {
			say("the bond of the kept keyboard is gone: blekbd pair", 0);
			return 1;
		}
		r = session(addr, wait);
		if (r == 2) return 1;
		if (r == 1 && !again) {
			say("the keyboard did not come: press a key on it, try again", 0);
			return 1;
		}
		if (!again) return 0;
		nap(r == 1 ? 20000 : 2000);	/* it slept: a pause, then look */
	}
}

static unsigned long passkey(void)
{
	unsigned char b[4];
	unsigned long v;
	int fd;
	struct tms t;

	v = (unsigned long) times(&t) * 2654435761UL ^ (unsigned long) getpid();
	if ((fd = open("/dev/random", O_RDONLY)) >= 0) {
		if (read(fd, b, 4) == 4)
			v = b[0] | b[1] << 8 | (unsigned long) b[2] << 16
				| (unsigned long) b[3] << 24;
		close(fd);
	}
	return v % 1000000UL;
}

static void show_pin(unsigned long pin)
{
	char t[40], d[7];
	int i;
	pid_t p;

	for (i = 5; i >= 0; i--, pin /= 10) d[i] = (char) ('0' + pin % 10);
	d[6] = 0;
	strcpy(t, "Type ");
	strcat(t, d);
	strcat(t, " on the keyboard, Enter");
	say(t, 0);
	if ((p = fork()) == 0) {		/* the screen too */
		execl("/bin/guimod", "guimod", "notify", "Keyboard", t,
		      (char *) 0);
		_exit(1);
	}
}

static int pair(const char *layout, int secs)
{
	unsigned char addr[7];
	unsigned long pin = passkey();
	int r;

	if (hid_kl_load(kl, layout) < 0) {
		say("no such layout: ", layout);
		return 1;
	}
	say("looking for a keyboard: put it in pairing mode", 0);
	if (find_kbd(secs * 1000, addr) != 0) {
		say("no keyboard heard (Bluetooth Classic only? it must say "
		    "Bluetooth LE or BLE)", 0);
		return 1;
	}
	if (sbg_connect(&g, addr, 10000) != 0) {
		say("cannot connect to the keyboard", 0);
		return 1;
	}
	if (security(1, pin) != 0) {
		say("the stack refused the security settings", 0);
		sbg_disconnect(&g);
		return 1;
	}
	show_pin(pin);
	r = encrypt(1, 60000);
	(void) security(0, 0);			/* blehid's again */
	if (r != 0) {
		say("pairing failed", 0);
		sbg_disconnect(&g);
		return 1;
	}
	if (conf_write(addr, layout) != 0) say("cannot write ", CONF);
	say("paired", 0);
	sbg_disconnect(&g);
	return run(addr, layout, 10, 0);
}

static int forget(void)
{
	unsigned char addr[7];
	char layout[HID_KL_NAME];

	if (conf_read(addr, layout) == 0)
		(void) sbg_cmd(&g, 0xFCAA, addr, 7, (unsigned char *) 0, 0);
	(void) unlink(CONF);
	say("forgotten", 0);
	return 0;
}

static int usage(void)
{
	say("usage: blekbd pair [-l LAYOUT] [SECS] | blekbd [-w SECS] | "
	    "blekbd forget", 0);
	return 2;
}

int main(int argc, char **argv)
{
	unsigned char addr[7];
	char layout[HID_KL_NAME];
	int i = 1, w = 60, secs = 20, again = 0;
	const char *l = "en-US";

	if (argc > 1 && strcmp(argv[1], "pair") == 0) {
		for (i = 2; i < argc; i++) {
			if (strcmp(argv[i], "-l") == 0 && i + 1 < argc) l = argv[++i];
			else if (argv[i][0] >= '1' && argv[i][0] <= '9')
				secs = atoi(argv[i]);
			else return usage();
		}
		if (strlen(l) >= HID_KL_NAME) return usage();
		if (openble() < 0) return 1;
		return pair(l, secs);
	}
	if (argc > 1 && strcmp(argv[1], "forget") == 0) {
		if (openble() < 0) return 1;
		return forget();
	}
	for (; i < argc; i++) {
		if (strcmp(argv[i], "-w") == 0 && i + 1 < argc) w = atoi(argv[++i]);
		else if (strcmp(argv[i], "-r") == 0) again = 1;
		else return usage();
	}
	if (conf_read(addr, layout) != 0) {
		say("no keyboard paired: blekbd pair", 0);
		return 1;
	}
	if (openble() < 0) return 1;
	return run(addr, layout, w > 0 ? w : again ? 10 : 60, again);
}
