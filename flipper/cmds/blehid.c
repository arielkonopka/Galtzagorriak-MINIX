/* blehid - the Flipper as a Bluetooth LE keyboard, mouse and media keys
 * (HID over GATT), on ST's stack on CPU2 through /dev/ble (#540, the
 * user's request 2026-11-30: a presentation remote without a cable).
 *
 *	blehid [-t] [-d] [NAME]	set up the GATT server (HID 0x1812 with the
 *				same report map as the USB HID of T28b,
 *				battery 0x180F), advertise as a keyboard
 *				under NAME ("Galtzagorriak MINIX"), accept
 *				a host, pair (Just Works, bonding), and
 *				advertise again after a disconnection
 *		-t		test: once the host has turned on the
 *				keyboard's notifications, press Num Lock
 *				every 3 s
 *		-d		run in the background, quietly (what
 *				"ble hid" starts for an app that types,
 *				and "ble boot" for the leash)
 *		-l		the phone leash (below) without the keyboard:
 *				the kernel's HID reports stay on USB
 *	blehid -S [NAME]	the bonds into SRAM2, then the stack set up as
 *				below but not advertising, and end: "ble boot"
 *				does it with Bluetooth on; a later blehid then
 *				finds the setup (/tmp/blehid.gatt) and starts
 *				without resetting the stack
 *	blehid -L		only put the bonds of the card into SRAM2 for
 *				the stack's start, then end: "ble boot" does
 *				it with the keyboard on demand, so the stack
 *				has them whoever opens /dev/ble first
 *	blehid -k		stop the running one ("ble down" does too):
 *				one byte into its FIFO /tmp/blehid
 *	blehid -f N		forget the bonded host N (0, 1, ... as listed);
 *				not running, it starts the stack with the
 *				bonds, forgets, and ends (the keyboard runs on
 *				demand: Settings > Bluetooth > Paired)
 *	blehid -f all		forget them all
 * The bonded hosts (address, type) are listed in /etc/flipper/bt.list,
 * one a line, after the start and every change (Settings > Bluetooth >
 * Paired shows it).
 *
 * A new host is asked about on the Flipper's screen (updask -b, #733; the
 * rule is hostask.h) and gets no report before the OK; Back or 25 s without
 * an answer removes its bond (never another one) and ends the link.  bt.list
 * keeps the answer: a bond that has none yet has " new" after its line.
 *
 * While a host listens, the kernel sends the HID files' reports
 * (/dev/hidkbd, hidmouse, hidcons, hidpad: Teklatua, Slides, jiggle)
 * over BLE instead of USB: blehid tells it with a private 6-byte write to
 * /dev/ble (0xF0, the HID service, the keyboard report, the reports a
 * host listens to).  Bring-up prototype: it runs in the foreground and
 * prints what the stack reports.  Root only (/dev/ble).
 * Bonds (R15.4): when SRAM2 has room, the kernel has the stack keep its
 * persistent data (bonds) in SRAM2 instead of CPU2's flash; blehid loads
 * them from /etc/flipper/bt.keys (root, 0600) before the stack starts and
 * saves them there after a pairing and when it ends, through /dev/mem.
 *
 * Phone leash (#550, the user's request 2026-12-01): with -l, or "leash=yes"
 * in /etc/ble.conf, the bonded phone is watched while it is connected: if
 * the link is lost out of reach (supervision timeout), or its RSSI stays
 * below "leash_rssi=" dBm for "leash_grace=" seconds (read every 2 s;
 * default off and 10), blehid starts /usr/lib/alert as an alarm.  The rule
 * is leash.h.  Turning Bluetooth off on the phone does not ring.  Nothing
 * else changes: a phone that is not bonded rings nothing.
 * Exit status: 0, 1 an error, 2 usage.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <stdio.h>
#include <unistd.h>
#include "cardlog.h"
#include "leash.h"
#include "hostask.h"
#include "bleio.h"

static struct bleio io;			/* /dev/ble, through bleown when it runs */
static char owned;			/* bleown keeps the bonds (loads, saves) */

/* The report map: the USB HID's (flipper/hal/flipper/usb.c), ids 1 to 4 */
static const unsigned char rmap[] = {
	0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x01,
	0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7,
	0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
	0x95, 0x01, 0x75, 0x08, 0x81, 0x01,
	0x05, 0x08, 0x19, 0x01, 0x29, 0x05,
	0x95, 0x05, 0x75, 0x01, 0x91, 0x02,
	0x95, 0x01, 0x75, 0x03, 0x91, 0x01,
	0x05, 0x07, 0x19, 0x00, 0x29, 0xFF,
	0x15, 0x00, 0x26, 0xFF, 0x00, 0x95, 0x06, 0x75, 0x08, 0x81, 0x00,
	0xC0,
	0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x85, 0x02, 0x09, 0x01, 0xA1, 0x00,
	0x05, 0x09, 0x19, 0x01, 0x29, 0x03,
	0x15, 0x00, 0x25, 0x01, 0x95, 0x03, 0x75, 0x01, 0x81, 0x02,
	0x95, 0x01, 0x75, 0x05, 0x81, 0x01,
	0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x38,
	0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x03, 0x81, 0x06,
	0xC0, 0xC0,
	0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01, 0x85, 0x03,
	0x15, 0x00, 0x26, 0xFF, 0x03, 0x19, 0x00, 0x2A, 0xFF, 0x03,
	0x75, 0x10, 0x95, 0x01, 0x81, 0x00,
	0xC0,
	0x05, 0x01, 0x09, 0x05, 0xA1, 0x01, 0x85, 0x04,	/* game pad */
	0x05, 0x09, 0x19, 0x01, 0x29, 0x08,
	0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
	0x05, 0x01, 0x09, 0x30, 0x09, 0x31,
	0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x02, 0x81, 0x02,
	0xC0,
};
#define NREP	4			/* reports: kbd, mouse, media, pad */
static const unsigned char rlen[NREP] = { 8, 4, 2, 3 };	/* report sizes */

static unsigned short svc, rep[NREP], cccd[NREP], batsvc, batch;
static unsigned short conn = 0xFFFF;		/* the host's handle */
static unsigned char notif;			/* reports' notifications on */
static int kfd = -1;				/* the FIFO "blehid -k" writes */
/* the phone leash: 0 off, 1 on (with the HID routing), 2 on without the
 * routing (-l).  Small types: .bss is counted (bss-exceptions.txt). */
static unsigned char leashon;
static struct leash lsh;
static short alertpid;				/* the alert that rings, or 0 */
/* the question about a new host */
static struct hostask ha;
static unsigned char bonds[HA_MAX][7], nbonds;
static unsigned short okbonds;		/* bit i: bonds[i] is allowed */
static unsigned char lastyes[7];	/* allowed now, if bt.list cannot say it */
static char haveyes;
static short askpid;			/* updask -b, or 0 */
static unsigned char asktry, noes;	/* starts of updask; refusals in a row */
static time_t asknext, noask;		/* when to look (or start) again; no
					 * question before this: refused */
static time_t linkt;			/* the link's start */

#define FIFO	"/tmp/blehid"
#define KEYS	"/etc/flipper/bt.keys"
#define LIST	"/etc/flipper/bt.list"
#define KBD	"/etc/flipper/kbd"	/* blekbd's keyboard: its bond is not a host's */
#define GATTF	"/tmp/blehid.gatt"	/* the handles of this boot's setup */
#define NVM	0x2003A800L		/* the kernel's BLE_NVM (board.c) */
#define NVMLEN	(507 * 4)
#define MAGIC	0x4B455953L		/* the marker after it: loaded */
static unsigned char nvm[NVMLEN];	/* .bss: one copy (bsscheck: <= 4 KB) */
static int save_due;			/* when to save the bonds, 0: no */
static int ccc_due;			/* when to read the host's CCCDs */
static char jigwait;			/* 'j': end when the jiggler ends */
static time_t jigt;
/* The card's bonds may be written: the stack has them (loaded now, or at
 * boot by "blehid -L": it reports bonded hosts), or the card has none.  A
 * stack started without them must not overwrite the card's copy (it did,
 * 2026-12-06: ble up, then blehid, saved an empty list). */
static char keys_ok;
static char ready;		/* set up: a disconnection advertises again */

static void say(const char *a, const char *b)
{
	(void) write(2, "blehid: ", 8);
	(void) write(2, a, strlen(a));
	if (b != (const char *) 0) (void) write(2, b, strlen(b));
	(void) write(2, "\n", 1);
}

static void hex(const char *what, unsigned v)
{
	char b[8];
	int i;

	for (i = 0; i < 4; i++) b[i] = "0123456789abcdef"[(v >> (12 - 4 * i)) & 15];
	b[4] = 0;
	say(what, b);
}

/* "rssi -63 (smoothed -61)" on standard error, for tuning leash_rssi */
static void say_rssi(int now, int avg)
{
	char b[40], *q = b;
	int k, v;

	memcpy(q, "rssi ", 5); q += 5;
	for (k = 0; k < 2; k++) {
		v = k == 0 ? now : avg;
		if (k == 1) { memcpy(q, " (smoothed ", 11); q += 11; }
		if (v < 0) { *q++ = '-'; v = -v; }
		if (v >= 100) *q++ = (char) ('0' + v / 100);
		if (v >= 10) *q++ = (char) ('0' + v / 10 % 10);
		*q++ = (char) ('0' + v % 10);
	}
	*q++ = ')'; *q = 0;
	say(b, (const char *) 0);
}

static void nap(int ms)
{
	(void) poll((struct pollfd *) 0, 0, ms);
}

/* One event, waiting up to ms; its length or 0. */
static int event(unsigned char *pk, int max, int ms)
{
	int r, t;

	for (t = 0; t <= ms; t += 20) {
		if ((r = bleio_read(&io, pk, max)) > 2) return r;
		nap(20);
	}
	return 0;
}

/* The main loop's wait: /dev/ble cannot be poll()ed, so it is asked every
 * 250 ms when idle (a host's events wait in CPU2 meanwhile); the version
 * that asked every 20 ms woke the Flipper 20 times a second all day
 * (2026-12-01: 1170 wake-ups a minute, 3.2 mA). */
static int idle_event(unsigned char *pk, int max)
{
	int r;

	if ((r = bleio_read(&io, pk, max)) > 2) return r;
	nap(250);
	return 0;
}

static void handle_event(unsigned char *pk, int r);

/* Tell the kernel which reports a host listens to: the HID files then
 * send there (#540), and their state says "configured". */
static void tell(void)
{
	unsigned char p[6];

	p[0] = 0xF0;
	p[1] = (unsigned char) svc; p[2] = (unsigned char) (svc >> 8);
	p[3] = (unsigned char) rep[0]; p[4] = (unsigned char) (rep[0] >> 8);
	p[5] = (unsigned char) (conn == 0xFFFF || leashon == 2 || !ha.trust
				? 0 : notif);
	(void) bleio_write(&io, p, 6);
}

/* One command; its status (0 fine), -1 when it could not be sent or no
 * answer came; the parameters after the status go to rsp.  Other events
 * met while waiting are handled. */
static int cmd(unsigned op, const unsigned char *par, int n,
					unsigned char *rsp, int rmax)
{
	unsigned char pk[84];
	int r, i, t;

	if (n > 80) return -1;
	pk[0] = 0x01; pk[1] = (unsigned char) op;
	pk[2] = (unsigned char) (op >> 8); pk[3] = (unsigned char) n;
	if (n > 0) memcpy(pk + 4, par, (size_t) n);
	if (bleio_write(&io, pk, 4 + n) != 4 + n) return -1;
	for (t = 0; t < 50; t++) {
		if ((r = bleio_read(&io, pk, (int) sizeof pk)) < 3) {
			if (r < 0 && errno != EAGAIN) return -1;
			nap(20);
			continue;
		}
		if (pk[1] == 0x0E && r >= 7
		    && (unsigned) (pk[4] | pk[5] << 8) == op) {
			for (i = 0; i < rmax && 7 + i < r; i++) rsp[i] = pk[7 + i];
			return pk[6];
		}
		if (pk[1] == 0x0F && r >= 7
		    && (unsigned) (pk[5] | pk[6] << 8) == op) return pk[3];
		handle_event(pk, r);
	}
	return -1;
}

static int step(const char *what, unsigned op, const unsigned char *p,
				int n, unsigned char *rsp, int rmax)
{
	int st = cmd(op, p, n, rsp, rmax);

	if (st == 0) return 0;
	if (st < 0) say(what, ": no answer");
	else hex(what, (unsigned) st);
	/* started by the launcher (-d), nobody sees the above: the log does */
	cardlog3("blehid", what, st < 0 ? ": no answer" : ": refused",
		 (const char *) 0);
	return -1;
}

/* ACI_GATT_ADD_CHAR (16-bit UUID): its handle, 0 on an error */
static unsigned short add_char(unsigned short s, unsigned uuid, int len,
			unsigned props, unsigned evmask, int variable)
{
	unsigned char p[12], r[2];

	p[0] = (unsigned char) s; p[1] = (unsigned char) (s >> 8);
	p[2] = 0x01;					/* UUID_TYPE_16 */
	p[3] = (unsigned char) uuid; p[4] = (unsigned char) (uuid >> 8);
	p[5] = (unsigned char) len; p[6] = (unsigned char) (len >> 8);
	p[7] = (unsigned char) props;
	p[8] = 0x00;					/* no security */
	p[9] = (unsigned char) evmask;
	p[10] = 16;					/* key size */
	p[11] = (unsigned char) variable;
	if (step("add_char ", 0xFD04, p, 12, r, 2) < 0) return 0;
	return (unsigned short) (r[0] | r[1] << 8);
}

/* ACI_GATT_UPDATE_CHAR_VALUE, in pieces of 64 */
static int update(unsigned short s, unsigned short c, const unsigned char *v,
								int n)
{
	unsigned char p[70];
	int off, k;

	for (off = 0; off < n || (n == 0 && off == 0); off += k) {
		k = n - off > 64 ? 64 : n - off;
		p[0] = (unsigned char) s; p[1] = (unsigned char) (s >> 8);
		p[2] = (unsigned char) c; p[3] = (unsigned char) (c >> 8);
		p[4] = (unsigned char) off; p[5] = (unsigned char) k;
		if (k > 0) memcpy(p + 6, v + off, (size_t) k);
		if (cmd(0xFD06, p, 6 + k, (unsigned char *) 0, 0) != 0) return -1;
		if (n == 0) break;
	}
	return 0;
}

/* What an earlier user of the stack left in the queue (the disconnection
 * after its end, 2026-12-06: a second start in a row failed) is not ours:
 * dropped, so cmd() does not act on it. */
static void drain(void)
{
	unsigned char p[84];
	int i, q;

	for (i = q = 0; i < 100 && q < 10; i++) {	/* until 200 ms quiet */
		if (bleio_read(&io, p, (int) sizeof p) >= 0) {
			q = 0;
			continue;
		}
		if (errno != EAGAIN) break;
		q++;
		nap(20);
	}
}

#define GATTMAGIC	0x4749	/* 0x4748: three reports */

/* The handles of the setup, kept for the next start in this boot: the
 * stack keeps its GATT database, and a start without the reset finds it.
 * The reset of a stack that had run (and had a host) left CPU2 taking no
 * command after it, now and then (2026-12-06, three times: "address: no
 * answer" right after "reset"; only a restart helped).  "ble boot" and
 * "ble up" remove the file: they reset the stack. */
static void gatt_save(void)
{
	unsigned short h[4 + NREP];
	int k, i;

	h[0] = GATTMAGIC; h[1] = svc;
	for (i = 0; i < NREP; i++) h[2 + i] = rep[i];
	h[2 + NREP] = batsvc; h[3 + NREP] = batch;
	if ((k = open(GATTF, O_WRONLY | O_CREAT | O_TRUNC, 0600)) < 0) return;
	(void) write(k, (char *) h, sizeof h);
	close(k);
}

static int gatt_load(void)
{
	unsigned short h[4 + NREP];
	int k, n, i;

	if ((k = open(GATTF, O_RDONLY)) < 0) return -1;
	n = (int) read(k, (char *) h, sizeof h);
	close(k);
	if (n != (int) sizeof h || h[0] != GATTMAGIC || h[1] == 0) return -1;
	{	/* still this boot's: the stack has the HID service there (a
		 * file left from an earlier boot, /tmp is kept) */
		unsigned char p[6], r[8];

		p[0] = (unsigned char) h[1]; p[1] = (unsigned char) (h[1] >> 8);
		p[2] = 0; p[3] = 0; p[4] = 8; p[5] = 0;
		if (cmd(0xFD2A, p, 6, r, (int) sizeof r) != 0
		    || r[2] != 2 || r[4] != 0x12 || r[5] != 0x18) return -1;
	}
	svc = h[1];
	for (i = 0; i < NREP; i++) {
		rep[i] = h[2 + i];
		cccd[i] = (unsigned short) (rep[i] + 2);
	}
	batsvc = h[2 + NREP]; batch = h[3 + NREP];
	return 0;
}

static int setup(const char *name)
{
	unsigned char p[48], r[8], f[8];
	unsigned short gap, appear;
	int l = (int) strlen(name), i;

	if (step("reset", 0x0C03, p, 0, r, 0) < 0) return -1;
	/* the public address, as ble up: the chip's unique number */
	if ((i = open("/dev/mem", O_RDONLY)) < 0
	    || lseek(i, (off_t) 0x1FFF7580L, SEEK_SET) == (off_t) -1
	    || read(i, f, 8) != 8) {
		say("cannot read the chip's number", (const char *) 0);
		return -1;
	}
	close(i);
	p[0] = 0; p[1] = 6;
	p[2] = f[0]; p[3] = f[1]; p[4] = f[4]; p[5] = f[5]; p[6] = f[6]; p[7] = f[7];
	if (step("address", 0xFC0C, p, 8, r, 0) < 0) return -1;
	if (step("GATT init", 0xFD01, p, 0, r, 0) < 0) return -1;
	/* every role, as "ble up": the stack keeps the roles of its first
	 * GAP init, and a central (S&B remote, ble beep) must be able to
	 * scan and connect after the keyboard has run */
	p[0] = 0x0F; p[1] = 0; p[2] = (unsigned char) l;
	if (step("GAP init", 0xFC8A, p, 3, r, 6) < 0) return -1;
	gap = (unsigned short) (r[0] | r[1] << 8);
	appear = (unsigned short) (r[4] | r[5] << 8);
	(void) update(gap, (unsigned short) (r[2] | r[3] << 8),
		      (const unsigned char *) name, l);
	p[0] = 0xC1; p[1] = 0x03;			/* keyboard */
	(void) update(gap, appear, p, 2);

	/* security: Just Works (no input, no output), bonding */
	p[0] = 0x03;
	if (step("io capability", 0xFC85, p, 1, r, 0) < 0) return -1;
	memset(p, 0, 13);
	p[0] = 1;				/* bonding */
	p[1] = 0;				/* no MITM */
	p[2] = 1;				/* secure connections: optional */
	p[3] = 0;				/* no keypress notifications */
	p[4] = 7; p[5] = 16;			/* key sizes */
	p[6] = 1;				/* fixed pin (not used) */
	p[11] = 0;				/* public identity address */
	if (step("authentication", 0xFC86, p, 12, r, 0) < 0) return -1;

	/* HID service: 1 + 4 x 2 + 4 x 4 = 25 records */
	p[0] = 0x01; p[1] = 0x12; p[2] = 0x18; p[3] = 0x01; p[4] = 28;
	if (step("add HID service", 0xFD02, p, 5, r, 2) < 0) return -1;
	svc = (unsigned short) (r[0] | r[1] << 8);
	{
		unsigned short pm, map, info, cp;
		static const unsigned char hinfo[4] = { 0x11, 0x01, 0x00, 0x02 };

		pm = add_char(svc, 0x2A4E, 1, 0x02 | 0x04, 0x01, 0);
		map = add_char(svc, 0x2A4B, (int) sizeof rmap, 0x02, 0x00, 1);
		info = add_char(svc, 0x2A4A, 4, 0x02, 0x00, 0);
		cp = add_char(svc, 0x2A4C, 1, 0x04, 0x01, 0);
		if (pm == 0 || map == 0 || info == 0 || cp == 0) return -1;
		p[0] = 1;				/* report protocol */
		(void) update(svc, pm, p, 1);
		if (update(svc, map, rmap, (int) sizeof rmap) < 0)
			say("report map: update failed", (const char *) 0);
		(void) update(svc, info, hinfo, 4);
	}
	for (i = 0; i < NREP; i++) {
		rep[i] = add_char(svc, 0x2A4D, rlen[i], 0x02 | 0x10, 0x00, 0);
		if (rep[i] == 0) return -1;
		cccd[i] = (unsigned short) (rep[i] + 2);
		/* Report Reference: id, type 1 (input) */
		p[0] = (unsigned char) svc; p[1] = (unsigned char) (svc >> 8);
		p[2] = (unsigned char) rep[i]; p[3] = (unsigned char) (rep[i] >> 8);
		p[4] = 0x01; p[5] = 0x08; p[6] = 0x29;	/* UUID 0x2908 */
		p[7] = 2; p[8] = 2;
		p[9] = (unsigned char) (i + 1); p[10] = 1;
		p[11] = 0x00;				/* no security */
		p[12] = 0x01;				/* read */
		p[13] = 0x00; p[14] = 16; p[15] = 0;
		if (step("report reference", 0xFD05, p, 16, r, 2) < 0) return -1;
	}
	/* battery: 100 % */
	p[0] = 0x01; p[1] = 0x0F; p[2] = 0x18; p[3] = 0x01; p[4] = 4;
	if (step("add battery service", 0xFD02, p, 5, r, 2) == 0) {
		batsvc = (unsigned short) (r[0] | r[1] << 8);
		batch = add_char(batsvc, 0x2A19, 1, 0x02 | 0x10, 0x00, 0);
		p[0] = 100;
		if (batch != 0) (void) update(batsvc, batch, p, 1);
	}
	hex("HID service ", svc);
	return 0;
}

static const char *advname;
static unsigned advunits = 1600;	/* 1000 ms in 0.625 ms; interval= */

/* interval=MS of /etc/ble.conf, as ble up reads it (20..10240), and the
 * leash's leash=yes, leash_rssi=-85, leash_grace=10 */
static void conf_interval(void)
{
	char b[160];
	int f, n, i, ms = 0, thr = 0, grace = 10, neg;

	if ((f = open("/etc/ble.conf", O_RDONLY)) < 0) return;
	n = (int) read(f, b, sizeof b - 1);
	close(f);
	if (n <= 0) return;
	b[n] = 0;
	for (i = 0; i < n; i++) {
		if (i != 0 && b[i - 1] != '\n') continue;
		if (strncmp(b + i, "interval=", 9) == 0)
			for (i += 9; b[i] >= '0' && b[i] <= '9'; i++)
				ms = ms * 10 + (b[i] - '0');
		else if (strncmp(b + i, "leash=yes", 9) == 0) {
			if (leashon == 0) leashon = 1;
		}
		else if (strncmp(b + i, "leash_rssi=", 11) == 0) {
			i += 11;
			neg = b[i] == '-';
			for (i += neg; b[i] >= '0' && b[i] <= '9'; i++)
				thr = thr * 10 + (b[i] - '0');
			if (neg) thr = -thr;
		} else if (strncmp(b + i, "leash_grace=", 12) == 0)
			for (grace = 0, i += 12; b[i] >= '0' && b[i] <= '9'; i++)
				grace = grace * 10 + (b[i] - '0');
	}
	if (ms >= 20 && ms <= 10240) advunits = (unsigned) ms * 8 / 5;
	lsh_init(&lsh, thr, grace);
}

/* The alarm: /usr/lib/alert, as an alarm that always rings, for a minute.
 * One at a time; the child is reaped in the main loop.  If alert is not
 * installed, three beeps. */
static void ring(const char *text)
{
	pid_t p;

	if (alertpid > 0) return;
	if ((p = vfork()) == 0) {
		execl("/usr/lib/alert", "alert", "-c", "alarm", "-f", "23",
		      "-r", "1", "Phone leash", text, (char *) 0);
		execl("/bin/beep", "beep", "-c", (char *) 0);
		_exit(127);
	}
	alertpid = (short) p;
}

static int advertise(void)
{
	unsigned char p[56];
	int l = (int) strlen(advname);

	p[0] = 0;				/* connectable, undirected */
	p[1] = (unsigned char) advunits; p[2] = (unsigned char) (advunits >> 8);
	p[3] = p[1]; p[4] = p[2];		/* as ble up: interval= */
	p[5] = 0; p[6] = 0;
	p[7] = (unsigned char) (l + 1);
	p[8] = 0x09;				/* the complete local name */
	memcpy(p + 9, advname, (size_t) l);
	memset(p + 9 + l, 0, 5);	/* no UUIDs here, no intervals */
	if (step("advertising", 0xFC83, p, 14 + l, (unsigned char *) 0, 0) < 0)
		return -1;
	/* the HID UUID and the keyboard appearance: added to the data */
	p[0] = 8;
	p[1] = 3; p[2] = 0x03; p[3] = 0x12; p[4] = 0x18;
	p[5] = 3; p[6] = 0x19; p[7] = 0xC1; p[8] = 0x03;
	if (cmd(0xFC8E, p, 9, (unsigned char *) 0, 0) != 0)
		say("adv data: not added", (const char *) 0);
	say("advertising as ", advname);
	return 0;
}

static void handle_event(unsigned char *pk, int r)
{
	unsigned h;
	int i;

	if (pk[1] == 0x3E && r >= 7 && (pk[3] == 0x01 || pk[3] == 0x0A)) {
		if (pk[4] == 0) {
			conn = (unsigned short) (pk[5] | pk[6] << 8);
			lsh_connect(&lsh);
			{
				static const unsigned char none[7];

				ha_connect(&ha, r >= 15 ? pk + 8 : none,
					   bonds, nbonds);
			}
			linkt = time((time_t *) 0);
			asknext = 0;
			hex("connected, handle ", conn);
			cardlog("blehid", "a host connected");
		}
	} else if (pk[1] == 0x05 && r >= 7) {
		hex("disconnected, reason ", pk[6]);
		{
			char rs[4];

			rs[0] = "0123456789abcdef"[pk[6] >> 4];
			rs[1] = "0123456789abcdef"[pk[6] & 15];
			rs[2] = 0;
			cardlog3("blehid", "the host disconnected, reason 0x", rs,
				 (const char *) 0);
		}
		if (leashon && lsh_down(&lsh, pk[6]) == LSH_WARN)
			ring("Phone out of range");
		conn = 0xFFFF;
		notif = 0;
		ha_down(&ha);
		if (askpid > 0 && ha.why != HA_BOND)	/* no answer needed */
			(void) kill((pid_t) askpid, SIGTERM);
		if (ready) {	/* not while setting up: an earlier user's
				 * link ending, before GAP is ready */
			tell();
			(void) advertise();
		}
	} else if (pk[1] == 0x08 && r >= 7) {
		hex("encryption ", pk[6]);
		if (pk[3] == 0 && pk[6] != 0) {
			lsh_encrypted(&lsh);
			ha.enc = 1;
			ccc_due = 1;	/* a bonded host's CCCDs: read soon */
		}
	} else if (pk[1] == 0xFF && r >= 5) {
		h = (unsigned) (pk[3] | pk[4] << 8);
		if (h == 0x0C01 && r >= 11) {		/* attribute modified */
			unsigned a = (unsigned) (pk[7] | pk[8] << 8);

			for (i = 0; i < NREP; i++)
				if (a == cccd[i] && r >= 14) {
					if (pk[13] & 1) notif |= (unsigned char) (1 << i);
					else notif &= (unsigned char) ~(1 << i);
					hex("notifications ", notif);
					tell();
				}
		} else if (h == 0x0401 && r >= 9) {	/* pairing complete */
			hex("paired, status ", pk[7]);
			cardlog("blehid", pk[7] == 0 ? "paired" : "pairing failed");
			save_due = 1;
		} else if (h == 0x0405) {		/* bond lost: rebond */
			say("a paired host wants to pair again", (const char *) 0);
			if (ha_again(&ha)) asktry = 0;	/* 0xFC95 after the OK */
			tell();
		}
	}
}

/* Which reports the host listens to, as the stack keeps it: a bonded
 * host does not write its CCCDs again when it reconnects (the stack has
 * them from the bond), so no "attribute modified" came and the kernel
 * thought nobody listened (2026-12-06: the phone connected, the mouse
 * stayed silent).  ACI_GATT_GET_ATTRIBUTE_VALUE, per connection. */
static void read_cccd(void)
{
	unsigned char p[8], r[8];
	unsigned char n = 0;
	int i, st;

	if (conn == 0xFFFF) return;
	for (i = 0; i < NREP; i++) {
		p[0] = (unsigned char) conn; p[1] = (unsigned char) (conn >> 8);
		p[2] = (unsigned char) cccd[i]; p[3] = (unsigned char) (cccd[i] >> 8);
		p[4] = 0; p[5] = 0; p[6] = 2; p[7] = 0;
		r[2] = r[4] = 0;
		st = cmd(0xFD2B, p, 8, r, (int) sizeof r);
		if (st != 0) {		/* BLE stack 1.20: unknown (0x01) */
			p[0] = p[2]; p[1] = p[3];
			p[2] = 0; p[3] = 0; p[4] = 2; p[5] = 0;
			r[2] = r[4] = 0;
			st = cmd(0xFD2A, p, 6, r, (int) sizeof r);
		}
		hex("CCCD read ", (unsigned) ((st & 0xFF) << 8 | r[4]));
		if (st != 0) {
			/* nothing to read it with: a bonded HID host keeps
			 * its CCCDs (HOGP 1.0, 6.2: the device remembers
			 * them), so all are taken as on */
			n = 7;
			break;
		}
		if (r[2] >= 1 && (r[4] & 1)) n |= (unsigned char) (1 << i);
	}
	if (n != notif) {
		notif = n;
		hex("notifications (kept) ", notif);
		tell();
	}
}

/* An input report as a notification: kind 0 keyboard, 1 mouse, 2 media */
static int send(int kind, const unsigned char *r)
{
	if (conn == 0xFFFF || !ha.trust || !(notif & (1 << kind))) return -1;
	return update(svc, rep[kind], r, rlen[kind]);
}

/* The bonds from the SD card into SRAM2, before the stack starts (the
 * kernel refuses the write after that, or when SRAM2 has no room). */
static void load_keys(int quiet)
{
	int k, m;
	long mark = MAGIC;

	if ((k = open(KEYS, O_RDONLY)) < 0) {
		keys_ok = 1;			/* none on the card */
		return;
	}
	if (read(k, nvm, NVMLEN) != NVMLEN) { close(k); return; }
	close(k);
	if ((m = open("/dev/mem", O_WRONLY)) < 0) return;
	if (lseek(m, (off_t) NVM, SEEK_SET) != (off_t) -1
	    && write(m, nvm, NVMLEN) == NVMLEN
	    && write(m, (char *) &mark, 4) == 4) {
		if (!quiet) say("bonds loaded from ", KEYS);
		keys_ok = 1;
	} else
		say("bonds not loaded (the stack runs already: restart)",
		    (const char *) 0);
	close(m);
}

/* SRAM2's bonds to the SD card if they changed: read twice, equal (the
 * stack may be writing them; no HSEM 8 from user space), then a new file
 * renamed over the old. */
static int same(int fd, const unsigned char *v)	/* fd's next NVMLEN bytes */
{
	unsigned char c[64];
	int off, k;

	for (off = 0; off < NVMLEN; off += k) {
		k = NVMLEN - off > 64 ? 64 : NVMLEN - off;
		if (read(fd, c, (size_t) k) != k || memcmp(c, v + off, (size_t) k) != 0)
			return 0;
	}
	return 1;
}

static void save_keys(void)
{
	int m, k, n;

	if (owned || !keys_ok) return;	/* bleown's job, or the card's copy is the one */
	if ((m = open("/dev/mem", O_RDONLY)) < 0) return;
	if (lseek(m, (off_t) NVM, SEEK_SET) == (off_t) -1
	    || read(m, nvm, NVMLEN) != NVMLEN) { close(m); return; }
	nap(100);
	n = lseek(m, (off_t) NVM, SEEK_SET) != (off_t) -1 && same(m, nvm);
	close(m);
	if (!n) { save_due = 1; return; }	/* changing: try again */
	if ((k = open(KEYS, O_RDONLY)) >= 0) {
		n = same(k, nvm);
		close(k);
		if (n) return;
	}
	if ((k = open(KEYS ".new", O_WRONLY | O_CREAT | O_TRUNC, 0600)) < 0)
		return;
	if (write(k, nvm, NVMLEN) == NVMLEN && close(k) == 0
	    && rename(KEYS ".new", KEYS) == 0)
		say("bonds saved to ", KEYS);
	else
		(void) unlink(KEYS ".new");
}

/* The stack's bonds (ACI_GAP_GET_BONDED_DEVICES) into bonds[]; their
 * number, -1: no answer. */
static int get_bonds(void)
{
	unsigned char r[1 + HA_MAX * 7];

	memset(r, 0, sizeof r);
	if (cmd(0xFCA3, (unsigned char *) 0, 0, r, (int) sizeof r) != 0) return -1;
	nbonds = r[0] > HA_MAX ? HA_MAX : r[0];
	memcpy(bonds, r + 1, sizeof bonds);
	return nbonds;
}

/* Bond i as a line of LIST: "AA:BB:CC:DD:EE:FF public|random" */
static void bond_line(int i, char *q)
{
	int j;

	for (j = 6; j >= 1; j--) {	/* the address, as hosts show it */
		*q++ = "0123456789ABCDEF"[bonds[i][j] >> 4];
		*q++ = "0123456789ABCDEF"[bonds[i][j] & 15];
		*q++ = j > 1 ? ':' : ' ';
	}
	strcpy(q, bonds[i][0] ? "random" : "public");
}

/* Which bonds are allowed: their line is in LIST and does not say " new";
 * blekbd's keyboard ("T AABBCCDDEEFF ..."), paired with a passkey. */
static void allowed(void)
{
	char t[HA_MAX * 30 + 1], kb[15], line[28], *q;
	int f, i, j, n = 0;

	if ((f = open(LIST, O_RDONLY)) >= 0) {
		n = (int) read(f, t, sizeof t - 1);
		close(f);
	}
	t[n > 0 ? n : 0] = 0;
	kb[0] = 0;
	if ((f = open(KBD, O_RDONLY)) >= 0) {
		if (read(f, kb, 14) != 14) kb[0] = 0;
		close(f);
	}
	okbonds = 0;
	for (i = 0; i < nbonds; i++) {
		bond_line(i, line);
		q = strstr(t, line);
		if ((q != (char *) 0 && q[strlen(line)] == '\n')
		    || (haveyes && ha_same(bonds[i], lastyes))) {
			okbonds |= (unsigned short) (1 << i);
			continue;
		}
		if (kb[0] != (bonds[i][0] ? '1' : '0')) continue;
		for (j = 0; j < 12; j++)
			if ((kb[2 + j] | 0x20) != (line[j / 2 * 3 + j % 2] | 0x20))
				break;
		if (j == 12) okbonds |= (unsigned short) (1 << i);
	}
}

/* The bonds to LIST, one a line; bonds[] keeps them for -f. */
static void list_bonds(void)
{
	char line[34];
	int k, i, n;

	if ((n = get_bonds()) < 0) return;
	if (n > 0) keys_ok = 1;		/* the stack has bonds: from the card */
	allowed();
	if (!keys_ok) {
		say("the stack started without the card's bonds: they are kept"
		    " (restart to use them)", (const char *) 0);
		return;
	}
	if ((k = open(LIST ".new", O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0)
		return;
	for (i = 0; i < n; i++) {
		bond_line(i, line);
		strcat(line, okbonds >> i & 1 ? "\n" : " new\n");
		(void) write(k, line, strlen(line));
	}
	if (close(k) == 0) (void) rename(LIST ".new", LIST);
}

/* Forget host n (0..), or all (n < 0): the stack's database, then the
 * card's copy and the list. */
static void forget(int n)
{
	haveyes = 0;			/* paired again, it is asked about again */
	if (n < 0)
		(void) cmd(0xFC94, (unsigned char *) 0, 0, (unsigned char *) 0, 0);
	else if (n < nbonds)
		(void) cmd(0xFCAA, bonds[n], 7, (unsigned char *) 0, 0);
	nap(200);
	save_keys();
	list_bonds();
}

/* ---- the question about a new host (#733) ---- */

/* The answer (or none: no).  After a no, further ones are refused without
 * a question for a minute, then two, four... up to an hour: a device that
 * keeps trying must not keep the screen. */
static void answered(int yes)
{
	unsigned char p[3];
	int a = ha_answer(&ha, yes);

	cardlog("blehid", yes ? "host: OK on the screen" : "host: refused");
	if (yes) {
		noes = 0;
		noask = 0;
	} else if (a != 0) {
		noask = time((time_t *) 0) + (60L << (noes > 5 ? 5 : noes));
		if (noes < 6) noes++;
	}
	p[0] = (unsigned char) conn; p[1] = (unsigned char) (conn >> 8);
	p[2] = 0x13;				/* remote user terminated */
	if (a & HA_ALLOW) {
		ha_copy(lastyes, ha.addr);
		haveyes = 1;
		list_bonds();
	}
	if (a & HA_REBOND) (void) cmd(0xFC95, p, 2, (unsigned char *) 0, 0);
	if (a & HA_END) (void) cmd(0xFC93, p, 3, (unsigned char *) 0, 0);
	if (a & HA_FORGET) {
		if (haveyes && ha_same(lastyes, ha.addr)) haveyes = 0;
		(void) cmd(0xFCAA, ha.addr, 7, (unsigned char *) 0, 0);
		save_due = 1;
	}
	tell();
}

/* updask -b ADDRESS WHY: exits 10 for OK, 1 for Back or no answer; anything
 * else: it could not show (an alert has the screen, no memory). */
static void show_ask(void)
{
	char a[18], w[2], *q = a;
	int j;
	pid_t p;

	for (j = 6; j >= 1; j--) {
		*q++ = "0123456789ABCDEF"[ha.addr[j] >> 4];
		*q++ = "0123456789ABCDEF"[ha.addr[j] & 15];
		*q++ = j > 1 ? ':' : 0;
	}
	w[0] = (char) ('0' + ha.why); w[1] = 0;
	if ((p = vfork()) == 0) {
		execl("/bin/updask", "updask", "-b", a, w, (char *) 0);
		_exit(127);
	}
	askpid = (short) (p > 0 ? p : 0);
	asktry++;
	asknext = time((time_t *) 0) + 3;
}

/* From the main loop: judge the link, start the question, take its answer. */
static void ask_step(void)
{
	time_t now = time((time_t *) 0);
	unsigned char id[7];		/* the host's identity: type, address */
	int st, n, r, known;

	if (askpid > 0) {
		if (waitpid((pid_t) askpid, &st, WNOHANG) == 0) return;
		askpid = 0;
		if (WIFEXITED(st) && WEXITSTATUS(st) == 10) answered(1);
		else if (asktry >= 5 || !WIFEXITED(st) || WEXITSTATUS(st) == 1)
			answered(0);
		return;
	}
	if (now < asknext) return;
	if (ha.why != 0) {
		if (now < noask) answered(0);
		else show_ask();
		return;
	}
	if (conn == 0xFFFF || ha.trust || !(ha.enc || notif) || ccc_due) return;
	asknext = now + 2;
	n = get_bonds();
	allowed();
	/* The identity behind a private address: BLE stack 1.23 says it with
	 * "bonded" (FCA4), 1.20 has ACI_GAP_RESOLVE_PRIVATE_ADDR for it. */
	id[0] = 0xFF;
	known = cmd(0xFCA4, ha.peer, 7, id, 7) == 0;
	if (known && id[0] == 0xFF && ha_private(&ha)
	    && cmd(0xFCA0, ha.peer + 1, 6, id + 1, 6) == 0) id[0] = 1;
	r = ha_judge(&ha, bonds, n, okbonds, known,
		     known && id[0] != 0xFF ? id + 1 : (unsigned char *) 0,
		     notif != 0, (long) (now - linkt));
	if (r == HA_TRUST) {
		say("the host is allowed", (const char *) 0);
		tell();
	} else if (r == HA_ASK) {
		asktry = 0;
		asknext = 0;
	}
}

/* Our FIFO: a stale one (nobody reads it: ENXIO) is made again; a live
 * one means another blehid runs. */
static int own_fifo(void)
{
	int w;

	if ((w = open(FIFO, O_WRONLY | O_NONBLOCK)) >= 0) {
		close(w);
		say("already running (blehid -k stops it)", (const char *) 0);
		return -1;
	}
	(void) unlink(FIFO);
	if (mkfifo(FIFO, 0600) < 0
	    || (kfd = open(FIFO, O_RDONLY | O_NONBLOCK)) < 0
	    || open(FIFO, O_WRONLY | O_NONBLOCK) < 0) {	/* kept open */
		say("cannot make ", FIFO);
		return -1;
	}
	return 0;
}

/* -k came: the host off, advertising off, the kernel told, the FIFO gone */
static void quit(void)
{
	unsigned char p[3];

	if (askpid > 0) (void) kill((pid_t) askpid, SIGTERM);
	if (ha.why == HA_BOND && ha.mine)	/* not answered: not kept */
		(void) cmd(0xFCAA, ha.addr, 7, (unsigned char *) 0, 0);
	if (conn != 0xFFFF) {
		p[0] = (unsigned char) conn; p[1] = (unsigned char) (conn >> 8);
		p[2] = 0x13;			/* remote user terminated */
		if (cmd(0xFC93, p, 3, (unsigned char *) 0, 0) == 0) {
			unsigned char e[84];
			int t, r;

			/* its end, so it is not left to the next user */
			for (t = 0; t < 50; t++) {
				if ((r = bleio_read(&io, e, (int) sizeof e)) >= 3
				    && e[1] == 0x05) break;
				if (r < 0) nap(20);
			}
		}
		conn = 0xFFFF;
	}
	notif = 0;
	tell();
	(void) cmd(0xFC81, p, 0, (unsigned char *) 0, 0);
	save_keys();
	bleio_close(&io);
	(void) unlink(FIFO);
	(void) unlink("/tmp/blehid.jig");	/* kept for the jiggler: no more */
}

int main(int argc, char **argv)
{
	unsigned char pk[84];
	static const unsigned char nl[8] = { 0, 0, 0x53, 0, 0, 0, 0, 0 };
	static const unsigned char up[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	int test = 0, bg = 0, i = 1, r, t, st, forget_now = -1, setonly = 0;
	time_t last = 0, lastrssi = 0;
	char c;

	if ((argc == 2 && strcmp(argv[1], "-k") == 0)
	    || (argc == 3 && strcmp(argv[1], "-f") == 0)) {
		c = argc == 2 ? 'k' : strcmp(argv[2], "all") == 0 ? 'a'
		  : argv[2][0];
		if (c != 'k' && c != 'a' && (c < '0' || c > '7' || argv[2][1])) {
			say("usage: blehid -f N|all", (const char *) 0);
			return 2;
		}
		if ((t = open(FIFO, O_WRONLY | O_NONBLOCK)) < 0) {
			if (c == 'a') {		/* not running: the files */
				(void) unlink(KEYS);
				(void) unlink(LIST);
				return 0;
			}
			if (c == 'k') {
				say("not running", (const char *) 0);
				return 1;
			}
			forget_now = c - '0';	/* below: start, forget, end */
			argc = 1;
		} else {
			(void) write(t, &c, 1);
			return 0;
		}
	}
	if (argc == 2 && strcmp(argv[1], "-L") == 0) {
		load_keys(0);
		return 0;
	}
	for (; i < argc && argv[i][0] == '-'; i++) {
		if (strcmp(argv[i], "-t") == 0) test = 1;
		else if (strcmp(argv[i], "-d") == 0) bg = 1;
		else if (strcmp(argv[i], "-l") == 0) leashon = 2;
		else if (strcmp(argv[i], "-S") == 0) setonly = 1;
		else break;
	}
	if (argc > i + 1) {
		say("usage: blehid [-t] [-d] [-l] [NAME] | -S [NAME] | -L | -k | -f N|all", (const char *) 0);
		return 2;
	}
	advname = i < argc ? argv[i] : "Galtzagorriak MINIX";
	if (strlen(advname) > 26) {
		say("the name: 1 to 26 characters", (const char *) 0);
		return 2;
	}
	if (bg) {			/* the parent returns, the child goes on */
		if ((t = fork()) < 0) return 1;
		if (t > 0) return 0;
		(void) setsid();	/* no hangup from the starter's end */
		if ((t = open("/dev/null", O_RDWR)) >= 0) {
			(void) dup2(t, 0); (void) dup2(t, 1); (void) dup2(t, 2);
			if (t > 2) close(t);
		}
	}
	if (!setonly && own_fifo() < 0) return 1;
	conf_interval();
	load_keys(setonly);	/* "ble boot" runs at every start (#702) */
	if (bleio_open(&io, BLEIO_PERIPH) < 0) {
		say("cannot open /dev/ble", (const char *) 0);
		cardlog("blehid", "cannot open /dev/ble");
		(void) unlink(FIFO);
		return 1;
	}
	if (io.via) {			/* bleown loaded the bonds, and saves them */
		owned = 1;
		keys_ok = 1;
	}
	drain();
	if (setonly) (void) unlink(GATTF);
	if (!setonly && gatt_load() == 0)
		say("set up at boot: no reset", (const char *) 0);
	else if (setup(advname) < 0) {
		if (!setonly) (void) unlink(FIFO);	/* not left to look
							 * as if it ran */
		return 1;
	} else
		gatt_save();
	if (setonly) {			/* "ble boot": the stack ready, quiet */
		tell();
		return 0;
	}
	if (rep[1] != rep[0] + 4 || rep[2] != rep[0] + 8)
		say("report handles not 4 apart: the kernel's routing breaks",
		    (const char *) 0);
	tell();
	list_bonds();
	if (forget_now >= 0) {		/* -f N with no blehid running */
		forget(forget_now);
		quit();
		return 0;
	}
	ready = 1;
	if (advertise() < 0) {
		(void) unlink(FIFO);
		return 1;
	}
	for (;;) {
		if ((r = idle_event(pk, sizeof pk)) > 0) handle_event(pk, r);
		if (jigwait && time((time_t *) 0) - jigt >= 2) {
			int k;

			jigt = time((time_t *) 0);
			if ((k = open("/tmp/jiggle", O_WRONLY | O_NONBLOCK)) >= 0)
				close(k);	/* it still runs */
			else {
				quit();
				return 0;
			}
		}
		if (ccc_due && ++ccc_due > 4) {		/* ~1 s after encryption */
			ccc_due = 0;
			read_cccd();
		}
		ask_step();
		if (save_due && ++save_due > 12) {	/* ~3 s after pairing */
			save_due = 0;
			list_bonds();		/* first: it may set keys_ok */
			save_keys();
		}
		if (read(kfd, &c, 1) == 1) {		/* -k, -f */
			if (c == 'k') {
				quit();
				return 0;
			}
			if (c == 'j') jigwait = 1;	/* the launcher */
			if (c == 'u') jigwait = 0;	/* an app again */
			if (c == 'a') forget(-1);
			else if (c >= '0' && c <= '7') forget(c - '0');
		}
		if (alertpid > 0 && waitpid((pid_t) alertpid, &st, WNOHANG) != 0)
			alertpid = 0;
		if (leashon && conn != 0xFFFF && lsh.armed
		    && time((time_t *) 0) - lastrssi >= 2) {
			unsigned char q[2], rr[3];

			lastrssi = time((time_t *) 0);
			q[0] = (unsigned char) conn; q[1] = (unsigned char) (conn >> 8);
			if (cmd(0x1405, q, 2, rr, 3) == 0) {	/* handle, RSSI */
				t = lsh_rssi(&lsh, (signed char) rr[2], 2);
				say_rssi((signed char) rr[2], lsh.avg);
				if (t == LSH_WARN) ring("Phone is far away");
				else if (t == LSH_NEAR) say("phone is near again", (const char *) 0);
			}
		}
		if (test && (notif & 1) && time((time_t *) 0) - last >= 3) {
			last = time((time_t *) 0);
			if (send(0, nl) == 0 && send(0, up) == 0)
				say("Num Lock sent", (const char *) 0);
		}
	}
}
