/* SPDX-License-Identifier: GPL-3.0-or-later
 * u2f - the stock U2F app on Galtzagorriak MINIX (issue #420), a window
 * app (spec K.8): the Flipper as a U2F security key.
 *
 *	main	the state: waiting for the computer, ready, the last login
 *	ask	"Register?" or "Log in?" with the action Confirm: a site asked,
 *		and nothing is signed until OK (U2F user presence)
 *	error	a file is missing or bad (src/lib/u2f/u2fstore.h): what to do
 *
 * The logic is libu2f (src/lib/u2f: messages, U2FHID framing, P-256 from
 * micro-ecc); the files are u2fstore's, in /ext/u2f (/home/flipper/u2f).
 * No certificate or key is shipped: a pair is made at the first start.
 *
 * Transport: while the app is open the Flipper is a FIDO U2F HID device
 * and nothing else (the console goes meanwhile): USBIOCSDRIVE USB_AS_U2F
 * on /dev/mtpline, then one frame (a 2 byte length, little endian, and
 * the bytes) per 64 byte report, both ways; a frame of length 0 means the
 * computer has gone.  The line is root's (0600), so the program is set-uid
 * root: it opens the line, gives root up for good, and only for root and
 * the group usb.  SIGTERM (long Back) and friends stay blocked and are
 * looked for once a second, so that the USB is switched back.
 *
 *	U2F:u2f:@usb:=/usr/bin/u2f	(/etc/apps; user u2f, group usb)
 *
 * RAM: no stdio, no malloc, no signal handler: no MM gap (K.8).  The
 * U2FHID state with its message buffer (~1 KB) and the certificate
 * (768 B) are .bss; P-256 runs on the stack.
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/times.h>
#include <minix/usbfiles.h>
#include <signal.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "gm.h"
#include "u2f.h"
#include "u2fstore.h"
#include "p256.h"

#define DIR	"/home/flipper/u2f"		/* /ext/u2f */
#define LINE	"/dev/mtpline"
#define GID_USB	12
#define PRESENT_MS	10000L		/* an OK counts this long */

static struct u2f u;
static struct u2fhid h;
static unsigned char cert[U2F_MAXCERT];
static int rfd = -1, line = -1, usb, err, asked, logins;
static char cur;				/* m(ain) a(sk) e(rror) */
static unsigned char rx[2 + U2F_PKT];		/* a frame from the line */
static unsigned have;
static long ok_at, asked_at;

static long now_ms(void)
{
	struct tms t;
	unsigned long n = (unsigned long) times(&t);

	/* n * 1000 alone is over 32 bits after 19.9 hours */
	return (long) (n / CLK_TCK * 1000UL + n % CLK_TCK * 1000UL / CLK_TCK);
}

static int fill(unsigned char *b, unsigned n)
{
	unsigned k = 0;
	int r, tries = 10;

	if (rfd < 0) return -1;
	while (k < n) {
		if ((r = (int) read(rfd, b + k, n - k)) > 0) {
			k += (unsigned) r;
			continue;
		}
		/* the radio's CPU may hold the generator for a moment */
		if (tries-- == 0) return -1;
		(void) poll((struct pollfd *) 0, 0, 20);
	}
	return 0;
}

static void h_random(void *ctx, unsigned char *b, unsigned n)
{
	(void) ctx;
	if (fill(b, n) < 0) memset(b, 0, n);	/* P-256 and u2fs_load() refuse 0 */
}

static void s_random(unsigned char *b, unsigned n)
{
	h_random(NULL, b, n);
}

static int h_save(void *ctx, unsigned long c)
{
	(void) ctx;
	return u2fs_counter_save(DIR, c);
}

static void h_event(void *ctx, int ev)
{
	(void) ctx;
	if ((ev == U2F_EV_REGISTER || ev == U2F_EV_AUTH) && cur != 'a')
		asked = ev;			/* shown after the answer */
	if (ev == U2F_EV_AUTH_OK) logins++;
}

static void h_send(void *ctx, const unsigned char p[U2F_PKT])
{
	unsigned char f[2 + U2F_PKT];

	(void) ctx;
	f[0] = U2F_PKT;
	f[1] = 0;
	memcpy(f + 2, p, U2F_PKT);
	if (usb) (void) write(line, f, sizeof f);
}

static const struct u2f_ops ops = { NULL, h_random, p256_pub, p256_sign,
				    h_save, h_event, h_send };

static void w_error(void)
{
	gm_win("error", "text", "U2F", 0, 0);
	gm_line(u2fs_error(err));
	if (err == U2FS_NOCERT || err == U2FS_NOKEY || err == U2FS_ENCRYPTED) {
		gm_line("Both or neither file in");
		gm_line("/ext/u2f/assets: with none");
		gm_line("a new pair is made");
	} else if (err == U2FS_COUNTER || err == U2FS_DEVKEY) {
		gm_line("Not reset, so no counter");
		gm_line("is used twice: see the");
		gm_line("manual, Small apps, U2F");
	}
	gm_show();
	cur = 'e';
}

static void w_main(void)
{
	char l[32], t[12], *p = t + 11;
	int v = logins;

	gm_win("main", "text", "U2F", 0, 0);
	if (!usb) {
		gm_line(line < 0 ? "Cannot use the USB"
				 : "USB busy, or old system");
		gm_line(line < 0 ? "(start it from the menu)"
				 : "(end USB drive, update)");
	} else {
		gm_line("Ready: plug in and log in");
		gm_line("on a site with U2F");
	}
	*p = 0;
	do *--p = (char) ('0' + v % 10); while ((v /= 10) > 0);
	strcpy(l, "Logins this time: ");
	strcat(l, p);
	gm_line(l);
	gm_show();
	cur = 'm';
}

static void w_ask(void)
{
	gm_win("ask", "confirm", asked == U2F_EV_REGISTER ? "Register"
							   : "Log in", 0, 0);
	gm_line(asked == U2F_EV_REGISTER ? "A site wants to register"
					 : "A site wants a login");
	gm_line("this Flipper. OK to allow");
	gm_action("yes", "Confirm");
	gm_show();
	cur = 'a';
}

/* The Flipper as a U2F key (1) or as before (0); 1 when it is one. */
static int usb_u2f(int on)
{
	int v = 0;

	if (line < 0) return 0;
	if (ioctl(line, USBIOCGDRIVE, &v) < 0) return 0;
	if (on && v == USB_AS_DRIVE) return 0;	/* usbdrive's */
	v = on ? USB_AS_U2F : USB_AS_NORMAL;
	if (ioctl(line, USBIOCSDRIVE, &v) < 0
	    || ioctl(line, USBIOCGDRIVE, &v) < 0) return 0;
	if (on && v == USB_AS_DRIVE) {		/* a kernel without U2F */
		v = USB_AS_NORMAL;
		(void) ioctl(line, USBIOCSDRIVE, &v);
		return 0;
	}
	return v == USB_AS_U2F;
}

/* One read from the line (it has bytes): a whole frame goes to libu2f. */
static void from_host(void)
{
	unsigned want = have < 2 ? 2 : 2 + rx[0];
	int n;

	if ((n = (int) read(line, rx + have, want - have)) <= 0) return;
	have += (unsigned) n;
	if (have < 2) return;
	if (rx[1] != 0 || rx[0] > U2F_PKT) {	/* MTP's cancel mark */
		have = 0;
		return;
	}
	if (have < 2 + (unsigned) rx[0]) return;
	have = 0;
	if (rx[0] == 0) {			/* unplugged */
		u2fhid_reset(&h);
		if (cur == 'a') {
			asked = 0;
			w_main();
		}
		return;
	}
	u2fhid_packet(&h, rx + 2, rx[0], now_ms());
	if (cur == 'a') asked_at = now_ms();	/* the site is still asking */
	if (asked && cur != 'a') {
		asked_at = now_ms();
		w_ask();
	} else if (cur == 'm')
		w_main();
}

/* Once a second: an OK nobody used is dropped, a question nobody repeats
 * is taken down.  1: a signal waits, the app should end. */
static int tick(void)
{
	sigset_t s;
	long now = now_ms();

	if (u.present && now - ok_at > PRESENT_MS) u.present = 0;
	if (cur == 'a' && now - asked_at > PRESENT_MS) {
		asked = 0;
		w_main();
	}
	return sigpending(&s) == 0 && (sigismember(&s, SIGTERM) > 0
		|| sigismember(&s, SIGINT) > 0 || sigismember(&s, SIGHUP) > 0);
}

static void redraw(void)
{
	if (cur == 'e') w_error();
	else if (cur == 'a') w_ask();
	else w_main();
}

int main(int argc, char **argv)
{
	char buf[128], ev[128], *f[GM_FIELDS];
	static const char use[] = "u2f: start U2F from the launcher\n";
	struct pollfd p[2];
	sigset_t block;
	long last = now_ms();

	/* set-uid root for the line alone, and nothing before this */
	if (getuid() == 0 || getgid() == GID_USB) line = open(LINE, O_RDWR);
	if (setgid(getgid()) < 0 || setuid(getuid()) < 0) return 1;

	(void) argv;
	if (argc != 1 || gm_init(buf, sizeof buf) < 0) {
		(void) write(2, use, sizeof use - 1);
		return 1;
	}
	sigemptyset(&block);
	sigaddset(&block, SIGINT);
	sigaddset(&block, SIGTERM);
	sigaddset(&block, SIGHUP);
	sigprocmask(SIG_BLOCK, &block, (sigset_t *) 0);
	rfd = open("/dev/random", O_RDONLY);
	p256_rng(fill);
	u.ops = &ops;
	err = u2fs_load(DIR, &u, cert, s_random);
	if (err != U2FS_OK) w_error();
	else {
		u2fhid_init(&h, &u);
		usb = usb_u2f(1);
		w_main();
	}
	for (;;) {
		if (now_ms() - last >= 1000) {
			last = now_ms();
			if (tick()) break;
		}
		if (!gm_pending(ev)) {
			p[0].fd = GM_EVFD;
			p[0].events = POLLIN;
			p[0].revents = 0;
			p[1].fd = line;
			p[1].events = POLLIN;
			p[1].revents = 0;
			if (poll(p, usb ? 2 : 1, 1000) <= 0) continue;
			if (usb && p[1].revents != 0) from_host();
			if (p[0].revents == 0) continue;
		}
		switch (gm_event(ev, sizeof ev, f, GM_FIELDS)) {
		case GM_OK:
			if (cur == 'a' && f[2] != NULL
			    && strcmp(f[2], "yes") == 0) {
				u2f_present(&u);	/* the host asks again */
				ok_at = now_ms();
				asked = 0;
				w_main();
			} else
				gm_busy(0);
			break;
		case GM_BACK:
			if (cur == 'a') {		/* not allowed */
				asked = 0;
				w_main();
			} else
				goto end;
			break;
		case GM_REDRAW:
			redraw();
			break;
		case GM_CLOSE:
			goto end;
		}
	}
end:
	if (usb) (void) usb_u2f(0);
	return 0;
}
