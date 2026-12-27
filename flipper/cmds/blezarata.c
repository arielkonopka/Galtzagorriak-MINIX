/* blezarata - the Bluetooth side of Zarata: its GATT service on ST's
 * stack on CPU2 through /dev/ble, bridged to the app over two FIFOs (the
 * records of src/lib/zarata/zaratagatt.h).  The app starts it when it
 * starts and stops it when it ends (the user's idea, 2026-12-15: the
 * service is there while Zarata runs, as the keyboard is for Teklatua),
 * so nothing of it stays in memory otherwise.
 *
 *	blezarata [-d] [-p PID]	make the FIFOs /tmp/zarata.up (app to here:
 *				STREAM frames) and /tmp/zarata.dn (here to
 *				the app: the client's CONTROL and SHOW
 *				writes, and STATE), add the service to the
 *				stack, advertise it (by its UUID), accept one
 *				client, advertise again after it left
 *		-d		in the background, quietly; the FIFOs are
 *				there when the command returns
 *		-v		say every event of the stack, in hex
 *		-p PID		end when process PID has ended (the app, so
 *				an app that crashed leaves no bridge)
 *	blezarata -k		stop the running one: a byte into its FIFO
 *				/tmp/blezarata
 * The stack is not reset: its setup is the keyboard's (blehid -S, which
 * "ble boot" runs with Bluetooth on, or this program when it finds none),
 * and the Zarata service is added next to it once a boot; the handles are
 * kept in /tmp/zarata.gatt for the next start.  So the bonds, the HID
 * service and the kernel's routing stay as they were.  The service asks
 * for no pairing: the readings are radio noise levels, and SHOW only
 * draws on the screen while the app shows its phone view.
 * It runs next to blehid (the keyboard, the leash): bleown gives a
 * host's link to both, and each takes the events of its own handles, so a
 * phone that types through Teklatua can use Zarata on the same link.
 * Then this program, ending, leaves the link and the advertising to
 * blehid.  Set-uid root (/dev/ble is root's); PID is only ever asked
 * whether it lives.
 * Exit status: 0, 1 an error, 2 usage, 3 Bluetooth is off.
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
#include <unistd.h>
#include "bleio.h"
#include "zaratagatt.h"

#define KFIFO	"/tmp/blezarata"
#define LINK_UP	"/tmp/zarata.up"
#define LINK_DN	"/tmp/zarata.dn"
#define GATTF	"/tmp/zarata.gatt"
#define HIDGATT	"/tmp/blehid.gatt"
#define HIDFIFO	"/tmp/blehid"
#define SHOWMAX	(3 + ZG_CHUNK)		/* the longest SHOW value taken */
#define STACKMTU 156			/* the kernel starts the stack with it */

static struct bleio io;			/* /dev/ble, or bleown's FIFOs */
static int kfd = -1, upfd = -1, dnfd = -1;
static unsigned short svc, hstream, hcontrol, hshow;
static unsigned short shsvc, shout, shin;	/* the shell's service; 0: none */
static unsigned short conn = 0xFFFF, mtu = ZG_MTU_MIN;
static char ready, verbose;
static unsigned char uuid[7][16];	/* service, STREAM, CONTROL, SHOW; the shell's service, OUT, IN */
static unsigned char ubuf[2 + 4 + ZG_CHUNK + 2 + 4 + ZG_CHUNK];
static unsigned char ulen;

static void say(const char *a, const char *b)
{
	(void) write(2, "blezarata: ", 11);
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

static void nap(int ms)
{
	(void) poll((struct pollfd *) 0, 0, ms);
}

/* "ba01039a-98e4-..." as the stack wants it: 16 bytes, the last first */
static void uuid_le(const char *s, unsigned char *u)
{
	int n = 32, v;

	for (; *s != 0 && n > 0; s++) {
		if (*s >= '0' && *s <= '9') v = *s - '0';
		else if (*s >= 'a' && *s <= 'f') v = *s - 'a' + 10;
		else continue;
		n--;
		if (n & 1) u[n / 2] = (unsigned char) (v << 4);
		else u[n / 2] |= (unsigned char) v;
	}
}

/* A record for the app, if it listens (it opens the FIFO while it
 * records).  A new listener is told the state first. */
/* A client left and the app has not been told (security review
 * 2026-12-21, Z1): the record is written without waiting, and one lost to
 * a full FIFO left the next client with what the app had allowed the one
 * before it (files, the readers).  Nothing else goes down before it. */
static char owe_gone;

static void down_raw(int ch, const unsigned char *b, int n)
{
	static const unsigned char gone[5] = { ZG_CH_STATE, 3, 0, ZG_MTU_MIN, 0 };
	unsigned char r[2 + SHOWMAX];

	if (dnfd < 0 || n > SHOWMAX) return;
	if (owe_gone) {
		if (write(dnfd, gone, sizeof gone) != (int) sizeof gone) {
			if (errno != EAGAIN) {
				close(dnfd);
				dnfd = -1;
			}
			return;
		}
		owe_gone = 0;
	}
	r[0] = (unsigned char) ch; r[1] = (unsigned char) n;
	if (n > 0) memcpy(r + 2, b, (size_t) n);
	if (write(dnfd, r, (size_t) (2 + n)) != 2 + n && errno != EAGAIN) {
		close(dnfd);			/* the app closed its end */
		dnfd = -1;
	}
}

static void state(void)
{
	unsigned char s[3];

	s[0] = (unsigned char) (conn != 0xFFFF);
	s[1] = (unsigned char) mtu; s[2] = (unsigned char) (mtu >> 8);
	down_raw(ZG_CH_STATE, s, 3);
}

/* The state for the app, now and every 2 s: it may have opened the FIFO
 * since (ENXIO until then), or again without our noticing. */
static void tell(void)
{
	if (dnfd < 0) dnfd = open(LINK_DN, O_WRONLY | O_NONBLOCK);
	state();
}

static void down(int ch, const unsigned char *b, int n)
{
	if (dnfd < 0) tell();
	down_raw(ch, b, n);
}

static int advertise(void);

/* An event in hex (the first 16 bytes), for the one who runs it by hand */
static void dump(const unsigned char *pk, int r)
{
	char b[3 * 16 + 1];
	int i;

	for (i = 0; i < r && i < 16; i++) {
		b[3 * i] = "0123456789abcdef"[pk[i] >> 4];
		b[3 * i + 1] = "0123456789abcdef"[pk[i] & 15];
		b[3 * i + 2] = ' ';
	}
	b[3 * i] = 0;
	say("event ", b);
}

static void handle_event(unsigned char *pk, int r)
{
	unsigned h, a, n;

	if (verbose) dump(pk, r);

	if (pk[1] == 0x3E && r >= 7 && (pk[3] == 0x01 || pk[3] == 0x0A)) {
		if (pk[4] == 0) {
			conn = (unsigned short) (pk[5] | pk[6] << 8);
			mtu = ZG_MTU_MIN;
			hex("connected, handle ", conn);
			tell();
		}
	} else if (pk[1] == 0x05 && r >= 7) {
		hex("disconnected, reason ", pk[6]);
		conn = 0xFFFF;
		mtu = ZG_MTU_MIN;
		owe_gone = 1;
		tell();
		if (ready) (void) advertise();
	} else if (pk[1] == 0xFF && r >= 5) {
		h = (unsigned) (pk[3] | pk[4] << 8);
		if ((h == 0x0C01 || h == 0x0C03) && r >= 7 && conn == 0xFFFF) {
			/* a link that was there before we started (the phone
			 * as Teklatua's host): bleown shares it with us */
			conn = (unsigned short) (pk[5] | pk[6] << 8);
			hex("on the link there, handle ", conn);
			tell();
		}
		if (h == 0x0C01 && r >= 13) {		/* attribute modified */
			a = (unsigned) (pk[7] | pk[8] << 8);
			n = (unsigned) (pk[11] | pk[12] << 8);
			if (n > (unsigned) (r - 13)) n = (unsigned) (r - 13);
			if (a == (unsigned) hcontrol + 1)
				down(ZG_CH_CONTROL, pk + 13, (int) n);
			else if (a == (unsigned) hshow + 1)
				down(ZG_CH_SHOW, pk + 13, (int) n);
			else if (shin != 0 && a == (unsigned) shin + 1 && n >= 1
				 && pk[13] >= ZG_CH_SHELL)	/* ch, bytes */
				down(pk[13], pk + 14, (int) n - 1);
		} else if (h == 0x0C03 && r >= 9) {	/* ATT MTU agreed */
			mtu = (unsigned short) (pk[7] | pk[8] << 8);
			if (mtu > STACKMTU) mtu = STACKMTU;
			if (mtu < ZG_MTU_MIN) mtu = ZG_MTU_MIN;
			hex("MTU ", mtu);
			tell();
		}
	}
}

/* One command; its status (0 fine), -1 when it could not be sent or no
 * answer came; the parameters after the status go to rsp.  Other events
 * met while waiting are handled.  (As blehid's.) */
static int cmd(unsigned op, const unsigned char *par, int n,
					unsigned char *rsp, int rmax)
{
	unsigned char pk[100];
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
	return -1;
}

/* What an earlier user of the stack left in the queue is not ours */
static void drain(void)
{
	unsigned char p[100];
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

/* Is the attribute at handle h a service declaration of this 128-bit UUID
 * (ACI_GATT_READ_HANDLE_VALUE)? */
static int is_service(unsigned h, const unsigned char *u)
{
	unsigned char p[6], r[4 + 16];

	p[0] = (unsigned char) h; p[1] = (unsigned char) (h >> 8);
	p[2] = 0; p[3] = 0; p[4] = 16; p[5] = 0;
	memset(r, 0, sizeof r);
	return cmd(0xFD2A, p, 6, r, (int) sizeof r) == 0 && r[2] == 16
	    && memcmp(r + 4, u, 16) == 0;
}

/* The stack has the keyboard's setup of this boot (blehid's file names
 * the HID service, and the stack has it there)? */
static int stack_set_up(void)
{
	unsigned short h[7];
	unsigned char p[6], r[8];
	int k, n;

	if ((k = open(HIDGATT, O_RDONLY)) < 0) return 0;
	n = (int) read(k, (char *) h, sizeof h);
	close(k);
	if (n != (int) sizeof h || h[0] != 0x4748 || h[1] == 0) return 0;
	p[0] = (unsigned char) h[1]; p[1] = (unsigned char) (h[1] >> 8);
	p[2] = 0; p[3] = 0; p[4] = 8; p[5] = 0;
	memset(r, 0, sizeof r);
	return cmd(0xFD2A, p, 6, r, (int) sizeof r) == 0
	    && r[2] == 2 && r[4] == 0x12 && r[5] == 0x18;
}

/* ACI_GATT_ADD_CHAR with a 128-bit UUID: its handle, 0 on an error */
static unsigned short add_char_to(unsigned short sv, const unsigned char *u,
			int len, unsigned props, unsigned evmask, unsigned sec)
{
	unsigned char p[26], r[2];

	p[0] = (unsigned char) sv; p[1] = (unsigned char) (sv >> 8);
	p[2] = 0x02;					/* UUID_TYPE_128 */
	memcpy(p + 3, u, 16);
	p[19] = (unsigned char) len; p[20] = (unsigned char) (len >> 8);
	p[21] = (unsigned char) props;
	p[22] = (unsigned char) sec;			/* 0: no security */
	p[23] = (unsigned char) evmask;
	p[24] = 16;					/* key size */
	p[25] = 1;					/* variable length */
	if (step("add_char ", 0xFD04, p, 26, r, 2) < 0) return 0;
	return (unsigned short) (r[0] | r[1] << 8);
}

static unsigned short add_char(const unsigned char *u, int len, unsigned props,
							unsigned evmask)
{
	return add_char_to(svc, u, len, props, evmask, 0);
}

static void gatt_save(void)
{
	unsigned short h[8];
	int k;

	h[0] = 0x5A47; h[1] = svc; h[2] = hstream; h[3] = hcontrol; h[4] = hshow;
	h[5] = shsvc; h[6] = shout; h[7] = shin;
	if ((k = open(GATTF, O_WRONLY | O_CREAT | O_TRUNC, 0600)) >= 0) {
		(void) write(k, (char *) h, sizeof h);
		close(k);
	}
}

/* The shell's service, if the stack has room for it: without it the rest
 * works.  IN wants an encrypted link (0x20). */
static void shell_service(void)
{
	unsigned char p[19], r[2];

	p[0] = 0x02;
	memcpy(p + 1, uuid[4], 16);
	p[17] = 0x01; p[18] = 6;	/* 1 + 3 (OUT with its CCCD) + 2 */
	if (step("add shell service", 0xFD02, p, 19, r, 2) < 0) return;
	shsvc = (unsigned short) (r[0] | r[1] << 8);
	shout = add_char_to(shsvc, uuid[5], ZG_CHUNK, 0x10, 0x00, 0);
	shin = add_char_to(shsvc, uuid[6], ZG_CHUNK, 0x08, 0x01, 0x20);
	if (shout == 0 || shin == 0) shsvc = shout = shin = 0;
	else hex("shell service ", shsvc);
}

/* The services: found from an earlier start in this boot, or added. */
static int service(void)
{
	unsigned short h[8];
	unsigned char p[19], r[2];
	int k, n;

	memset(h, 0, sizeof h);
	if ((k = open(GATTF, O_RDONLY)) >= 0) {
		n = (int) read(k, (char *) h, sizeof h);	/* 5 words: an
						 * earlier version, no shell */
		close(k);
		if (n >= 10 && h[0] == 0x5A47 && h[1] != 0
		    && is_service(h[1], uuid[0])) {
			svc = h[1]; hstream = h[2]; hcontrol = h[3]; hshow = h[4];
			say("the service is there from an earlier start",
			    (const char *) 0);
			if (n == (int) sizeof h && h[5] != 0
			    && is_service(h[5], uuid[4])) {
				shsvc = h[5]; shout = h[6]; shin = h[7];
			} else {
				shell_service();
				gatt_save();
			}
			return 0;
		}
	}
	/* 1 + 3 (STREAM with its CCCD) + 2 + 2 = 8 records */
	p[0] = 0x02;
	memcpy(p + 1, uuid[0], 16);
	p[17] = 0x01; p[18] = 8;
	if (step("add service", 0xFD02, p, 19, r, 2) < 0) return -1;
	svc = (unsigned short) (r[0] | r[1] << 8);
	hstream = add_char(uuid[1], 4 + ZG_CHUNK, 0x10, 0x00);	/* notify */
	hcontrol = add_char(uuid[2], 5, 0x08, 0x01);		/* write */
	hshow = add_char(uuid[3], SHOWMAX, 0x04 | 0x08, 0x01);	/* write, and
							 * without response */
	if (hstream == 0 || hcontrol == 0 || hshow == 0) return -1;
	hex("Zarata service ", svc);
	shell_service();
	gatt_save();
	return 0;
}

/* Connectable, every 100 ms (it runs only while the app does), with the
 * service's UUID: the phone looks for that.  No name in it: flags (3), the
 * UUID (18) and the TX power the stack adds (3) leave no room for one, and
 * the stack refuses the lot (0x92, 2026-12-15); the name is the device's,
 * read after connecting. */
static int advertise(void)
{
	unsigned char p[32];

	p[0] = 0;				/* connectable, undirected */
	p[1] = 160; p[2] = 0; p[3] = 160; p[4] = 0;
	p[5] = 0; p[6] = 0;
	p[7] = 0;				/* no local name */
	p[8] = 17; p[9] = 0x07;			/* complete list, 128-bit */
	memcpy(p + 10, uuid[0], 16);
	memset(p + 26, 0, 4);			/* no connection intervals */
	return step("advertising", 0xFC83, p, 30, (unsigned char *) 0, 0);
}

/* A STREAM frame as a notification.  One the stack cannot take now is
 * dropped: the client sees the gap in the offsets and asks again. */
static void notify(const unsigned char *b, int n)
{
	unsigned char p[6 + 4 + ZG_CHUNK];

	if (conn == 0xFFFF || n < 4 || n > 4 + ZG_CHUNK || n > mtu - 3) return;
	p[0] = (unsigned char) svc; p[1] = (unsigned char) (svc >> 8);
	p[2] = (unsigned char) hstream; p[3] = (unsigned char) (hstream >> 8);
	p[4] = 0; p[5] = (unsigned char) n;
	memcpy(p + 6, b, (size_t) n);
	(void) cmd(0xFD06, p, 6 + n, (unsigned char *) 0, 0);
}

/* A record of the phone link (a shell's output, a file) as notifications:
 * ch, bytes, in pieces the MTU takes.  This is not a measurement that may
 * have holes: one the stack cannot take now is tried again for half a
 * second. */
static void link_out(int ch, const unsigned char *b, int n)
{
	unsigned char p[7 + ZG_CHUNK];
	int t, k, room = (mtu - 3 > ZG_CHUNK ? ZG_CHUNK : mtu - 3) - 1;

	if (conn == 0xFFFF || shsvc == 0) return;
	do {
		k = n > room ? room : n;
		p[0] = (unsigned char) shsvc; p[1] = (unsigned char) (shsvc >> 8);
		p[2] = (unsigned char) shout; p[3] = (unsigned char) (shout >> 8);
		p[4] = 0; p[5] = (unsigned char) (1 + k);
		p[6] = (unsigned char) ch;
		memcpy(p + 7, b, (size_t) k);
		for (t = 0; t < 25 && cmd(0xFD06, p, 7 + k, (unsigned char *) 0, 0) != 0; t++)
			nap(20);
		b += k; n -= k;
	} while (n > 0);
}

/* The app's records; 1 if any came */
static int up_poll(void)
{
	int n, used = 0, r, ch;
	const unsigned char *d;
	unsigned dl;

	n = (int) read(upfd, ubuf + ulen, sizeof ubuf - ulen);
	if (n <= 0) return 0;
	ulen = (unsigned char) (ulen + n);
	while ((r = zg_rec_next(ubuf + used, ulen - used, sizeof ubuf, &ch, &d,
								&dl)) > 0) {
		if (ch == ZG_CH_STREAM) notify(d, (int) dl);
		else if (ch == ZG_CH_CLOCK && dl == 5 && d[0] == 'S') {
			/* the app's user allowed it on the screen; only root sets */
			time_t t = (time_t) ((unsigned long) d[1] | (unsigned long) d[2] << 8
				| (unsigned long) d[3] << 16 | (unsigned long) d[4] << 24);
			(void) stime(&t);
		} else if (ch >= ZG_CH_SHELL) link_out(ch, d, (int) dl);
		used += r;
	}
	if (r < 0) used = ulen;			/* no record of ours: dropped */
	ulen = (unsigned char) (ulen - used);
	memmove(ubuf, ubuf + used, ulen);
	return 1;
}

/* Does blehid run (its FIFO has a reader)? */
static int hid_runs(void)
{
	int t;

	if ((t = open(HIDFIFO, O_WRONLY | O_NONBLOCK)) < 0) return 0;
	close(t);
	return 1;
}

static void quit(void)
{
	unsigned char p[3], e[100];
	int t, r;

	ready = 0;
	/* the app's FIFOs first, the kill FIFO last: while that one is there a
	 * new start is refused, so nobody makes new FIFOs for us to remove */
	(void) unlink(LINK_UP);
	(void) unlink(LINK_DN);
	if (conn != 0xFFFF && !hid_runs()) {	/* else the keyboard's link */
		p[0] = (unsigned char) conn; p[1] = (unsigned char) (conn >> 8);
		p[2] = 0x13;			/* remote user terminated */
		if (cmd(0xFC93, p, 3, (unsigned char *) 0, 0) == 0)
			/* its end, so it is not left to the next user */
			for (t = 0; t < 50; t++) {
				if ((r = bleio_read(&io, e, (int) sizeof e)) >= 3
				    && e[1] == 0x05) break;
				if (r < 0) nap(20);
			}
		conn = 0xFFFF;
	}
	conn = 0xFFFF;
	state();
	if (!hid_runs())
		(void) cmd(0xFC81, p, 0, (unsigned char *) 0, 0);	/* not discoverable */
	(void) unlink(KFIFO);
}

/* The three FIFOs, for the one who started us and nobody else (a review
 * the user passed on, 2026-12-27): they were root's with modes 0622 and
 * 0644, so any local program could write a clock record for stime(), read
 * a phone's shell and files, or stop the bridge.  Made by a child that has
 * given up root (the real user and group, umask 077): theirs, mode 0600,
 * and root does no chmod or chown on a name in /tmp, which everybody can
 * replace.  Root (this program after the child) opens them all the same. */
static int fifos(void)
{
	static const char *const name[3] = { KFIFO, LINK_UP, LINK_DN };
	pid_t p;
	int i, st = -1;

	if ((p = fork()) < 0) return -1;
	if (p == 0) {
		if (setgid(getgid()) < 0 || setuid(getuid()) < 0) _exit(1);
		(void) umask(077);
		for (i = 0; i < 3; i++) {
			(void) unlink(name[i]);
			if (mkfifo(name[i], (mode_t) 0600) < 0) _exit(1);
		}
		_exit(0);
	}
	while (waitpid(p, &st, 0) < 0)
		if (errno != EINTR) return -1;
	return WIFEXITED(st) && WEXITSTATUS(st) == 0 ? 0 : -1;
}

static int bluetooth_on(void)		/* start=yes in /etc/ble.conf */
{
	char b[160];
	int f, n, i;

	if ((f = open("/etc/ble.conf", O_RDONLY)) < 0) return 0;
	n = (int) read(f, b, sizeof b - 1);
	close(f);
	if (n <= 0) return 0;
	b[n] = 0;
	for (i = 0; i < n; i++)
		if ((i == 0 || b[i - 1] == '\n')
		    && strncmp(b + i, "start=yes", 9) == 0
		    && (b[i + 9] == '\n' || b[i + 9] == 0)) return 1;
	return 0;
}

int main(int argc, char **argv)
{
	unsigned char pk[100];
	int i, r, t, bg = 0, st, tick = 0;
	pid_t watch = 0, p;
	char c;

	if (argc == 2 && strcmp(argv[1], "-k") == 0) {
		if ((t = open(KFIFO, O_WRONLY | O_NONBLOCK)) < 0) {
			say("not running", (const char *) 0);
			return 1;
		}
		(void) write(t, "k", 1);
		return 0;
	}
	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-d") == 0) bg = 1;
		else if (strcmp(argv[i], "-v") == 0) verbose = 1;
		else if (strcmp(argv[i], "-p") == 0 && i + 1 < argc) {
			const char *s = argv[++i];

			for (watch = 0; *s >= '0' && *s <= '9'; s++)
				watch = (pid_t) (watch * 10 + (*s - '0'));
			if (*s != 0 || watch <= 1) watch = -1;
		} else watch = -1;
		if (watch < 0) {
			say("usage: blezarata [-d] [-v] [-p PID] | -k", (const char *) 0);
			return 2;
		}
	}
	if (!bluetooth_on()) {
		say("Bluetooth is off", (const char *) 0);
		return 3;
	}
	if ((t = open(KFIFO, O_WRONLY | O_NONBLOCK)) >= 0) {
		close(t);
		say("already running (blezarata -k stops it)", (const char *) 0);
		return 1;
	}
	(void) signal(SIGPIPE, SIG_IGN);
	uuid_le(ZG_SVC_UUID, uuid[0]);
	uuid_le(ZG_STREAM_UUID, uuid[1]);
	uuid_le(ZG_CONTROL_UUID, uuid[2]);
	uuid_le(ZG_SHOW_UUID, uuid[3]);
	uuid_le(ZG_SHELL_SVC_UUID, uuid[4]);
	uuid_le(ZG_SHELL_OUT_UUID, uuid[5]);
	uuid_le(ZG_SHELL_IN_UUID, uuid[6]);
	/* the FIFOs before the fork: the app finds them when -d returns */
	if (fifos() < 0
	    || (kfd = open(KFIFO, O_RDONLY | O_NONBLOCK)) < 0
	    || open(KFIFO, O_WRONLY | O_NONBLOCK) < 0	/* kept open */
	    || (upfd = open(LINK_UP, O_RDONLY | O_NONBLOCK)) < 0
	    || open(LINK_UP, O_WRONLY | O_NONBLOCK) < 0) {
		say("cannot make the FIFOs in /tmp", (const char *) 0);
		return 1;
	}
	if (bg) {			/* the parent returns, the child goes on */
		if ((t = fork()) < 0) return 1;
		if (t > 0) return 0;
		(void) setsid();
		if ((t = open("/dev/null", O_RDWR)) >= 0) {
			(void) dup2(t, 0); (void) dup2(t, 1); (void) dup2(t, 2);
			if (t > 2) close(t);
		}
	}
	for (i = 0; i < 2; i++) {
		if (bleio_open(&io, BLEIO_PERIPH) < 0) {
			say("cannot open /dev/ble", (const char *) 0);
			goto fail;
		}
		drain();
		if (stack_set_up()) break;
		bleio_close(&io);
		if (i == 1 || hid_runs()) {	/* blehid runs: it set the
						 * stack up, an answer was lost;
						 * never reset under it */
			say("the stack is not set up", (const char *) 0);
			goto fail;
		}
		/* no keyboard set up in this boot: blehid does it, with the
		 * bonds, and ends ("ble boot" did not, Bluetooth was off) */
		if ((p = fork()) == 0) {
			execl("/bin/blehid", "blehid", "-S", (char *) 0);
			_exit(127);
		}
		if (p < 0 || waitpid(p, &st, 0) != p) goto fail;
	}
	if (service() < 0) goto fail;
	ready = 1;
	if (advertise() < 0) goto fail;
	say("advertising", (const char *) 0);
	for (;;) {
		t = 0;
		if ((r = bleio_read(&io, pk, (int) sizeof pk)) > 2) {
			handle_event(pk, r);
			t = 1;
		}
		if (up_poll()) t = 1;
		if (read(kfd, &c, 1) == 1 && c == 'k') break;
		if (++tick >= 8) {		/* every 2 s or less */
			tick = 0;
			if (watch > 0 && kill(watch, 0) < 0 && errno == ESRCH) break;
			tell();
		}
		/* /dev/ble cannot be poll()ed: asked often with a client,
		 * rarely without (blehid's lesson: 20 ms all day is 3 mA) */
		if (!t) nap(conn != 0xFFFF ? 40 : 250);
	}
	quit();
	return 0;
fail:
	(void) unlink(KFIFO);
	(void) unlink(LINK_UP);
	(void) unlink(LINK_DN);
	return 1;
}
