/* SPDX-License-Identifier: GPL-3.0-or-later
 * usbremote - Teklatua ("keyboard" in Basque), the USB remote
 * (Galtzagorriak MINIX, spec R11.3.5, K.8): a window app.
 *
 * Usage:	usbremote	the app (started by the launcher: "=" in
 *				/etc/apps, its pipes on fd 3 and 4)
 *
 * The Flipper is a keyboard, a mouse, media keys and a game pad for the
 * computer at its USB port; the app writes reports to the device files of
 * R11.3.1 (/dev/hidkbd, hidmouse, hidcons, hidpad) with libhid, and never
 * touches USB itself.  One LIVE window, "main", whose first row is the
 * page (Left/Right):
 *
 *	Keyboard  the desktop's keyboard on an input row: in a LIVE
 *		  window its text comes after every key, and the app types
 *		  what changed (a key report and its key-up per character,
 *		  Backspace for one deleted); after KMAX characters the row
 *		  starts empty again.  Layout (en-US built in, others from
 *		  the .kl files), Enter, Backspace, Tab, Esc rows.
 *	Numpad	  the same keyboard; digits and + - * / . are keypad keys
 *	Media	  volume up/down, mute, play/pause, next, previous
 *	Mouse	  "Mouse pad" opens a pad window (K.8): the arrows move
 *		  (1, 2, 4, 8 px per report while held, a report per
 *		  repeat of the desktop), OK clicks left, OK held 0.5 s
 *		  right, Back held with Up/Down turns the wheel; a lone
 *		  Back leaves the pad
 *	Game pad  "Game pad" opens a pad window: the arrows are the stick
 *		  (diagonals by holding two), OK button 1, Back held with
 *		  OK button 2, with Left and Right buttons 3 and 4; a lone
 *		  Back leaves
 *	Clicker	  rate (1-50 clicks/s) and button; Start/Stop.  The app
 *		  clicks from its own poll() timeout while the page is open
 *	Jiggler	  interval and pattern (tiny, zero, numlock: Num Lock
 *		  pressed twice); Start runs the jiggle command (spec
 *		  R11.3.6) in the background, so it costs no window RAM and
 *		  goes on after Back; Stop runs jiggle -k
 *	Slides	  "Presenter pad" opens a pad window: Up/Down the next and
 *		  previous slide (the Right and Left arrows), Left/Right the
 *		  volume, OK starts the show (F5), then pauses and resumes it
 *		  (B, black screen), OK twice stops it (Esc).  "usbremote
 *		  slides" (the launcher's Slides entry) opens this pad at once
 *
 *	Password  a password generator (issue #587): hardware RNG
 *		  (/dev/random), uniform rejection sampling, fixed or
 *		  random length (4-24, default 12-24), character classes
 *		  (upper/lower/digits/specials, 88 chars total), optional
 *		  look-alike exclusion (0 O o 1 l I |).  The password is
 *		  shown in groups of 4 with its entropy, never saved;
 *		  "Type it" types it on the computer via USB/BLE HID.
 *
 *	Scripts	  DuckyScript files run by the badusb command, what the
 *		  Bad USB app did before (scripts.c)
 *
 * The second row of every page is the way, Via: USB or Bluetooth (the
 * user's request, 2026-12-06: one clear way, HIDIOCSVIA; at the start
 * Bluetooth when a host there listens, or when it is on in Settings and
 * no USB cable is in, else USB; back to the kernel's auto at the end,
 * unless the jiggler goes on).  The last line is the state of
 * that way (HIDIOCSTATE): ready, no host, busy (another USB persona,
 * R11.3.7), no access; for Bluetooth ready, waiting for the host, or off.
 *
 * No stdio, no malloc, no signal handler (libgm ignores SIGPIPE), so no
 * MM gap; the layout is a 256 B buffer on main's stack (R11.3.2).  Idle
 * it sleeps in read(): 0 wakeups; it wakes on its own only while the
 * clicker or a script runs.  Only the layout and the default delay are
 * saved, when the user changes one; the other settings are the defaults
 * again at the next start.
 *
 * The launcher starts it as the user usbremote (group usb, the only one
 * besides root that may open the HID files; /etc/apps
 * "Teklatua:usbremote:@usb:=/usr/bin/usbremote").
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/times.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <minix/hid.h>
#include "gm.h"
#include "libhid.h"
#include "scripts.h"

#define P_KBD		0		/* pages, in the page row's order */
#define P_NUM		1
#define P_MEDIA		2
#define P_MOUSE		3
#define P_PAD		4
#define P_CLICK		5
#define P_JIG		6
#define P_SLIDE		7
#define P_PASS		8
#define P_SCR		9
static const char pages[] = "Keyboard|Numpad|Media|Mouse|Game pad|Clicker|Jiggler|Slides|Password|Scripts";

#define F_KBD		0		/* the device files */
#define F_MOUSE		1
#define F_CONS		2
#define F_PAD		3
#define NDEV		4
static const char devs[NDEV][14] = { "/dev/hidkbd", "/dev/hidmouse",
				     "/dev/hidcons", "/dev/hidpad" };

/* HID keyboard usages that are no character of a layout */
#define U_ENTER		0x28
#define U_ESC		0x29
#define U_BKSP		0x2A
#define U_TAB		0x2B
#define U_F5		0x3E		/* Slides: start the show */
#define U_RIGHT		0x4F		/* next slide */
#define U_LEFT		0x50		/* previous slide */
#define U_B		0x05		/* black screen (PowerPoint, Impress) */

#define LONG_OK		500		/* ms: OK held in the pad, right click */
#define DOUBLE_OK	400		/* ms: Slides, OK twice: stop */
#define KMAX		48		/* the input row's text, then empty */

#define W_CONF		1
#define W_RUN		2

static struct {
	signed char fd[NDEV];		/* open device files, -1 */
	char page;			/* P_* */
	char via;			/* HID_VIA_USB or HID_VIA_BLE */
	char in_pad;			/* a pad window is up: 1 mouse, 2 slides,
					 * 3 game pad */
	unsigned char pbtn;		/* game pad buttons down */
	char win;			/* 0 main, W_CONF, W_RUN: scripts */
	char clicking;			/* the clicker runs */
	char btn;			/* clicker button: 0 left, 1 right, 2 middle */
	char pat;			/* jiggler pattern: 0 tiny, 1 zero, 2 numlock */
	unsigned char rate;		/* clicks per second */
	unsigned short every;		/* jiggler interval, s */
	/* the password generator */
	char pass_mode;			/* 0 fixed length, 1 random */
	char pass_len;			/* fixed length */
	char pass_min, pass_max;	/* random length range */
	char pass_upper, pass_lower;	/* character classes */
	char pass_digits, pass_special;
	char pass_no_look;		/* exclude look-alikes */
	char pass_text[25];		/* the generated password */
	char pass_len_actual;		/* its length, 0: none generated */
	int pass_fd;			/* /dev/random, -1 */
	char pass_cs[96];		/* the enabled charset (cached) */
	char pass_cs_len;		/* its length, 0: needs rebuild */
	int pass_entropy;		/* entropy of the generated password */
	unsigned char rand_buf[16];	/* buffered RNG bytes */
	char rand_len, rand_pos;	/* bytes in rand_buf, next position */
	/* the pad */
	unsigned char held;		/* direction keys down, KEY bits */
	unsigned char reps;		/* repeats of the moving key */
	char back_down, ok_down, ok_right;
	char showing;			/* Slides: the show was started */
	long ok_t;			/* ticks at OK's press */
} s;

static const char *note;		/* the last line, when not the state */
static char last[KMAX + 1];		/* the input row's text, as typed */

static long ticks(void)
{
	struct tms t;

	return (long) times(&t);
}

/*===========================================================================*
 *				Reports					     *
 *===========================================================================*/
static int dev(int i)
{
	if (s.fd[i] < 0) s.fd[i] = (signed char) open(devs[i], O_WRONLY);
	return s.fd[i];
}

/* A write of whole reports; on an error the reason on the last line. */
static int put(int i, const unsigned char *r, int n)
{
	int fd = dev(i), w;

	if (fd < 0) {
		note = errno == EBUSY ? "USB busy: another persona"
		     : errno == EACCES ? "No access (group usb)"
		     : "No HID device";
		return -1;
	}
	while ((w = write(fd, r, (unsigned) n)) < 0 && errno == EINTR) ;
	if (w == n) {
		note = NULL;
		return 0;
	}
	note = errno == EAGAIN ? "USB: no host (cable?)"
	     : errno == EBUSY ? "USB busy: another persona" : "USB write failed";
	return -1;
}

/* A key with its modifiers, then all keys up: one write. */
static void key(unsigned mod, unsigned usage)
{
	unsigned char r[2 * HID_KBD_LEN];

	hid_kbd(r, mod, usage);
	hid_kbd(r + HID_KBD_LEN, 0, 0);
	(void) put(F_KBD, r, sizeof r);
}

static void mouse(unsigned btn, int dx, int dy, int wheel)
{
	unsigned char r[HID_MOUSE_LEN];

	hid_mouse(r, btn, dx, dy, wheel);
	(void) put(F_MOUSE, r, sizeof r);
}

/* A click: the button down, then up, in one write. */
static void click(unsigned btn)
{
	unsigned char r[2 * HID_MOUSE_LEN];

	hid_mouse(r, btn, 0, 0, 0);
	hid_mouse(r + HID_MOUSE_LEN, 0, 0, 0, 0);
	(void) put(F_MOUSE, r, sizeof r);
}

static void media(unsigned usage)
{
	unsigned char r[2 * HID_CONS_LEN];

	hid_cons(r, usage);
	hid_cons(r + HID_CONS_LEN, 0);
	(void) put(F_CONS, r, sizeof r);
}

/* One character: through the layout; on the Numpad page the digits and
 * + - * / . are keypad keys. */
static void type1(const unsigned char *kl, int c)
{
	static const char kp[] = "/*-+\n1234567890.";	/* 0x54 ... 0x63 */
	const char *p;
	unsigned k;

	if (s.page == P_NUM && c != 0 && (p = strchr(kp, c)) != NULL) {
		key(0, 0x54 + (unsigned) (p - kp));
		return;
	}
	if ((k = hid_key(kl, c)) == 0) {
		note = "No such key in the layout";
		return;
	}
	key(k >> 8, k & 0xFF);
}

/* The input row's new text (a LIVE submit): Backspace for each character
 * gone since the last one, then the new ones.  1: full, show it empty. */
static int typed(const unsigned char *kl, const char *v)
{
	int p, n;

	for (p = 0; last[p] != 0 && last[p] == v[p]; p++) ;
	for (n = (int) strlen(last); n > p; n--) key(0, U_BKSP);
	for (n = p; v[n] != 0 && n < KMAX; n++) {
		type1(kl, (unsigned char) v[n]);
		last[n] = v[n];
	}
	last[n] = 0;
	return n >= KMAX;
}

/*===========================================================================*
 *			Password generator				     *
 *===========================================================================*/
/* Character sets: 26 + 26 + 10 + 26 = 88 (issue #587).  The specials are
 * the ones that type cleanly on a US layout, without ' and ". */
static const char cs_upper[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
static const char cs_lower[] = "abcdefghijklmnopqrstuvwxyz";
static const char cs_digits[] = "0123456789";
static const char cs_special[] = "!@#$%^&*()_+-=[]{}|;:,.<>?";
static const char lookalikes[] = "0Oo1lI|";	/* excluded on request */

/* /dev/random: the STM32 hardware generator (R11.3.2).  Bytes are read
 * in a buffer of 16, so a password costs one or two reads, not one per
 * byte. */
static int rand_byte(void)
{
	if (s.rand_pos >= s.rand_len) {
		int n;

		if (s.pass_fd < 0) s.pass_fd = open("/dev/random", O_RDONLY);
		if (s.pass_fd < 0) return -1;
		do n = (int) read(s.pass_fd, s.rand_buf, sizeof s.rand_buf);
		while (n < 0 && errno == EINTR);
		if (n <= 0) return -1;
		s.rand_len = (char) n;
		s.rand_pos = 0;
	}
	return s.rand_buf[(unsigned char) s.rand_pos++];
}

/* A uniform byte below n: rejection sampling, so every value has the
 * same chance (256 % n values are refused). */
static int rand_below(int n)
{
	int limit = 256 - (256 % n), b;

	do {
		b = rand_byte();
		if (b < 0) return -1;
	} while (b >= limit);
	return b % n;
}

/* The enabled character classes into s.pass_cs (cached; rebuilt when
 * the settings change).  Returns the length. */
static int build_charset(void)
{
	static const char *const sets[4] = { cs_upper, cs_lower,
					     cs_digits, cs_special };
	static const char enabled[4] = { 1, 2, 4, 8 };
	int n = 0, i, j, mask = (s.pass_upper ? 1 : 0) | (s.pass_lower ? 2 : 0)
		| (s.pass_digits ? 4 : 0) | (s.pass_special ? 8 : 0);

	if (s.pass_cs_len > 0) return s.pass_cs_len;	/* already cached */
	for (i = 0; i < 4; i++) {
		if (!(mask & enabled[i])) continue;
		for (j = 0; sets[i][j] != 0; j++) {
			if (s.pass_no_look && strchr(lookalikes, sets[i][j]))
				continue;
			s.pass_cs[n++] = sets[i][j];
		}
	}
	s.pass_cs[n] = 0;
	s.pass_cs_len = (char) n;
	return n;
}

/* Forget the generated password: the text, its length and entropy. */
static void forget_password(void)
{
	int i;

	for (i = 0; i < 25; i++) s.pass_text[i] = 0;
	s.pass_len_actual = 0;
	s.pass_entropy = 0;
}

/* Forget the cached charset (after a settings change). */
static void charset_changed(void)
{
	s.pass_cs_len = 0;
	forget_password();
}

/* Generate the password into s.pass_text.  0: done, -1: note set.
 * Generates into a local buffer first, so an RNG error halfway
 * through does not leave a mix of the old and the new password. */
static int generate_password(void)
{
	char tmp[25];
	int n = build_charset(), len, i, r, bits = 0, v = n;

	if (n == 0) {
		note = "No character class selected";
		return -1;
	}
	if (s.pass_mode == 0)
		len = s.pass_len;
	else {
		r = rand_below(s.pass_max - s.pass_min + 1);
		if (r < 0) {
			note = "No random source";
			return -1;
		}
		len = s.pass_min + r;
	}
	if (len < 4 || len > 24) {
		note = "Length out of range";
		return -1;
	}
	for (i = 0; i < len; i++) {
		r = rand_below(n);
		if (r < 0) {
			note = "No random source";
			return -1;
		}
		tmp[i] = s.pass_cs[r];
	}
	tmp[len] = 0;
	memcpy(s.pass_text, tmp, (size_t) len + 1);
	s.pass_len_actual = (char) len;
	while (v > 1) {
		v >>= 1;
		bits++;
	}
	s.pass_entropy = len * bits;
	note = NULL;
	return 0;
}

/* The password on one line, in groups of 4 (issue #587). */
static void format_password(char *out, int size)
{
	int i, j = 0;

	for (i = 0; s.pass_text[i] != 0 && j < size - 2; i++) {
		if (i > 0 && i % 4 == 0) out[j++] = ' ';
		out[j++] = s.pass_text[i];
	}
	out[j] = 0;
}

/* Entropy of the generated password, as computed at generation time. */
static int entropy_bits(void)
{
	return s.pass_entropy;
}

/*===========================================================================*
 *				Windows					     *
 *===========================================================================*/
static char *num(char *t, unsigned v)
{
	char *p = t + 7;

	*p = 0;
	do *--p = (char) ('0' + v % 10); while ((v /= 10) > 0 && p > t);
	return p;
}

/* Bluetooth on in Settings: "start=yes" in /etc/ble.conf. */
static int bt_on(void)
{
	char b[160];
	int fd, n;

	if ((fd = open("/etc/ble.conf", O_RDONLY)) < 0) return 0;
	n = (int) read(fd, b, sizeof b - 1);
	close(fd);
	if (n <= 0) return 0;
	b[n] = 0;
	return strstr(b, "start=yes") != NULL;
}

/* The way for every report from now (the kernel's, HIDIOCSVIA). */
static void set_via(int v)
{
	if (dev(F_KBD) >= 0) (void) ioctl(s.fd[F_KBD], HIDIOCSVIA, &v);
}

/* At the start: Bluetooth when a host there listens already (the
 * jiggler's, 2026-12-06: the app came back with USB for the cable and the
 * jiggler went to the computer), or when it is on and no cable is in;
 * else USB. */
static void pick_via(void)
{
	int st = 0;

	s.via = HID_VIA_USB;
	set_via(HID_VIA_AUTO);
	if (s.fd[F_KBD] >= 0 && ioctl(s.fd[F_KBD], HIDIOCSTATE, &st) == 0
	    && ((st & HID_BLE) || (!(st & HID_ATTACHED) && bt_on())))
		s.via = HID_VIA_BLE;
	set_via(s.via);
}

/* The way back to the kernel's auto, unless the jiggler goes on: then
 * the launcher leaves it too. */
static void bye(void)
{
	int k;

	if ((k = open("/tmp/jiggle", O_WRONLY | O_NONBLOCK)) >= 0) {
		close(k);
		return;
	}
	set_via(HID_VIA_AUTO);
}

/* The state of the way for the last line. */
static const char *state(void)
{
	int i, st;

	if (note != NULL) return note;
	for (i = 0; i < NDEV && s.fd[i] < 0; i++) ;
	if (i == NDEV) {			/* none open yet: the keyboard's */
		if (dev(F_KBD) < 0)
			return errno == EBUSY ? "USB busy: another persona"
			     : errno == EACCES ? "No access (group usb)"
			     : "No HID device";
		i = F_KBD;
	}
	if (ioctl(s.fd[i], HIDIOCSTATE, &st) < 0) return "USB: ?";
	if (s.via == HID_VIA_BLE) {
		if (st & HID_CONFIGURED) return "Bluetooth: ready";
		return bt_on() ? "Bluetooth: waiting for the host"
			       : "Bluetooth: off (Settings)";
	}
	if (HID_PERSONA(st) != HIDP_NONE) return "USB busy: another persona";
	if (!(st & HID_ATTACHED)) return "USB: no cable";
	if (st & HID_SUSPENDED) return "USB: host asleep";
	if (!(st & HID_CONFIGURED)) return "USB: waiting for the host";
	return "USB: ready";
}

/* The keyboard layout, of every page: the picker, and the way back to
 * the built-in one. */
static void layout_rows(void)
{
	gm_item("lay", "Layout", sc_layout_name());
	if (strcmp(sc_layout(), HID_KL_US) != 0)
		gm_action("us", "Layout en-US");
}

static void w_main(void)
{
	char a[8];

	gm_win_live("main", "list", "Teklatua", 1);
	gm_enum("page", "Page", s.page, pages);
	gm_enum("via", "Via", s.via == HID_VIA_BLE, "USB|Bluetooth");
	switch (s.page) {
	case P_KBD:
		layout_rows();
		/* FALLTHROUGH */
	case P_NUM:
		gm_input("kbd", "Type", "", KMAX);
		last[0] = 0;
		gm_action("enter", "Enter");
		gm_action("bksp", "Backspace");
		if (s.page == P_KBD) {
			gm_action("tab", "Tab");
			gm_action("esc", "Esc");
		}
		break;
	case P_MEDIA:
		gm_action("volup", "Volume +");
		gm_action("voldn", "Volume -");
		gm_action("mute", "Mute");
		gm_action("play", "Play/Pause");
		gm_action("next", "Next track");
		gm_action("prev", "Previous track");
		break;
	case P_MOUSE:
		gm_action("pad", "Mouse pad");
		gm_line("Arrows move, OK click,");
		gm_line("hold OK: right click,");
		gm_line("Back+Up/Down: wheel");
		break;
	case P_PAD:
		gm_action("gpad", "Game pad");
		gm_line("Arrows: stick, OK: 1,");
		gm_line("Back+OK: 2,");
		gm_line("Back+Left/Right: 3, 4");
		break;
	case P_CLICK:
		gm_int("rate", "Rate", 1, 50, 1, s.rate, "/s");
		gm_enum("btn", "Button", s.btn, "Left|Right|Middle");
		gm_action("run", s.clicking ? "Stop" : "Start");
		if (s.clicking) {
			char l[24];

			strcpy(l, "Clicking ");
			strcat(l, num(a, s.rate));
			strcat(l, "/s");
			gm_line(l);
		}
		break;
	case P_JIG:
		gm_int("every", "Interval", 5, 3600, 5, s.every, "s");
		gm_enum("pat", "Pattern", s.pat, "tiny|zero|numlock");
		gm_action("jstart", "Start jiggle");
		gm_action("jstop", "Stop jiggle");
		gm_line("Runs without this window");
		break;
	case P_SLIDE:
		gm_action("slides", "Presenter pad");
		gm_line("Up/Down: next/previous,");
		gm_line("Left/Right: volume, OK: start/");
		gm_line("pause, OK twice: stop");
		break;
	case P_PASS: {
		char disp[40], ent[24];

		gm_enum("pmode", "Length", s.pass_mode, "Fixed|Random");
		if (s.pass_mode == 0)
			gm_int("plen", "Length", 4, 24, 1, s.pass_len, "");
		else {
			gm_int("pmin", "Min", 4, 24, 1, s.pass_min, "");
			gm_int("pmax", "Max", 4, 24, 1, s.pass_max, "");
		}
		gm_bool("pupper", "Uppercase", s.pass_upper);
		gm_bool("plower", "Lowercase", s.pass_lower);
		gm_bool("pdigits", "Digits", s.pass_digits);
		gm_bool("pspecial", "Specials", s.pass_special);
		gm_bool("pnolook", "No look-alikes", s.pass_no_look);
		if (s.pass_len_actual > 0) {
			format_password(disp, sizeof disp);
			gm_line(disp);
			strcpy(ent, "Entropy: ~");
			strcat(ent, num(a, entropy_bits()));
			strcat(ent, " bits");
			gm_line(ent);
		}
		/* above the actions: the window scrolls no further than the
		 * last one, so a line under it would not be seen */
		gm_line(state());
		gm_action("gen", "Generate");
		gm_action("type", "Type it");
		break;
	}
	case P_SCR:
		gm_action("scr", "Run a script");
		layout_rows();
		gm_int("dd", "Default delay", 0, SC_MAXDELAY, 10, sc_delay(),
		       "ms");
		break;
	}
	if (s.page != P_PASS) gm_line(state());
	if (gm_show() < 0) {
		bye();
		_exit(0);
	}	/* the desktop is gone */
}

static void w_pad(void)
{
	gm_win_pad("mouse", "Mouse", 10);
	gm_line("Arrows: move");
	gm_line("OK: click  Hold OK: right");
	gm_line("Back + Up/Down: wheel");
	gm_line("Back alone: leave");
	gm_line(state());
	if (gm_show() < 0) {
		bye();
		_exit(0);
	}
}

static void w_slides(void)
{
	gm_win_pad("slides", "Slides", 10);
	gm_line("Up/Down: next/previous");
	gm_line("Left/Right: volume -/+");
	gm_line("OK: start, pause/resume");
	gm_line("OK twice: stop");
	gm_line(state());
	if (gm_show() < 0) {
		bye();
		_exit(0);
	}
}

static void w_gpad(void)
{
	gm_win_pad("gpad", "Game pad", 0);
	gm_line("Arrows: stick  OK: 1");
	gm_line("Back + OK: 2");
	gm_line("Back + Left/Right: 3, 4");
	gm_line("Back alone: leave");
	gm_line(state());
	if (gm_show() < 0) {
		bye();
		_exit(0);
	}
}

static void redraw(void)
{
	if (s.win == W_CONF) sc_confirm(s.via == HID_VIA_BLE);
	else if (s.win == W_RUN) sc_run_window();
	else if (s.in_pad == 3) w_gpad();
	else if (s.in_pad == 2) w_slides();
	else if (s.in_pad) w_pad();
	else w_main();
}

/*===========================================================================*
 *				The jiggler				     *
 *===========================================================================*/
/* jiggle (R11.3.6, its own package) in the background: the app may end,
 * jiggle goes on (a grandchild, so INIT reaps it), without the pipes. */
static int run_jiggle(char **argv)
{
	static const char p1[] = "/usr/bin/jiggle", p2[] = "/bin/jiggle";
	const char *path = access(p1, X_OK) == 0 ? p1
			 : access(p2, X_OK) == 0 ? p2 : NULL;
	pid_t pid;
	int st, fd;

	if (path == NULL) {
		note = "jiggle is not installed";
		return -1;
	}
	if ((pid = fork()) < 0) {
		note = "Cannot start jiggle";
		return -1;
	}
	if (pid == 0) {
		if (fork() != 0) _exit(0);
		for (fd = 3; fd < 20; fd++) close(fd);
		execv(path, argv);
		_exit(127);
	}
	while (waitpid(pid, &st, 0) < 0 && errno == EINTR) ;
	note = NULL;
	return 0;
}

static void jiggle(int start)
{
	char a[8], *argv[6];

	argv[0] = "jiggle";
	if (start) {
		int k, t;

		/* one runs (with other settings): it stops first, as -k does,
		 * and the new one starts when it has gone (2026-12-06: Start
		 * with tiny after numlock said "runs" and kept numlock) */
		if ((k = open("/tmp/jiggle", O_WRONLY | O_NONBLOCK)) >= 0) {
			(void) write(k, "k", 1);
			close(k);
			for (t = 0; t < 4; t++) {	/* its desktop record
							 * goes too */
				sleep(1);
				if ((k = open("/tmp/jiggle", O_WRONLY
					      | O_NONBLOCK)) < 0) break;
				close(k);
			}
		}
		argv[1] = "-i";
		argv[2] = num(a, s.every);
		argv[3] = "-p";
		argv[4] = s.pat == 2 ? "numlock" : s.pat ? "zero" : "tiny";
		argv[5] = NULL;
	} else {
		argv[1] = "-k";
		argv[2] = NULL;
	}
	if (run_jiggle(argv) == 0)
		note = start ? "Jiggle runs (J on the desktop)" : "Jiggle stopped";
}

/*===========================================================================*
 *				Events					     *
 *===========================================================================*/
static void stop_clicker(void)
{
	s.clicking = 0;
}

static int load(unsigned char *kl)
{
	if (hid_kl_load(kl, sc_layout()) == 0) return 0;
	(void) hid_kl_load(kl, HID_KL_US);	/* the setting stays */
	note = "Layout not found: en-US";
	return -1;
}

/* The desktop went away while a picker was open. */
static void gone(void)
{
	bye();
	_exit(0);
}

/* A script from the picker, then the question "Run?". */
static void script(void)
{
	int r;

	s.win = 0;
	if (!sc_ready()) {
		note = "badusb is not installed";
		return;
	}
	note = NULL;
	if ((r = sc_pick()) < 0) gone();
	if (r > 0) s.win = W_CONF;
}

static void ok(const char *win, const char *k, unsigned char *kl)
{
	static const char mk[] = "volup\0voldn\0mute\0\0play\0\0next\0\0prev\0";
	static const unsigned short mu[6] = { HID_CC_VOL_UP, HID_CC_VOL_DOWN,
		HID_CC_MUTE, HID_CC_PLAY_PAUSE, HID_CC_NEXT, HID_CC_PREV };
	int i;

	if (strcmp(win, "conf") == 0) {
		if (s.win != W_CONF) return;
		s.win = W_RUN;
		sc_run_start();
		sc_run_window();
		return;
	}
	if (strcmp(win, "run") == 0) {
		if (strcmp(k, "go") == 0) sc_go();
		return;
	}
	if (strcmp(win, "main") != 0) return;
	for (i = 0; i < 6; i++)
		if (strcmp(k, mk + 6 * i) == 0) {
			media(mu[i]);
			break;
		}
	if (i < 6) ;
	else if (strcmp(k, "enter") == 0)
		key(0, s.page == P_NUM ? 0x58 : U_ENTER);
	else if (strcmp(k, "bksp") == 0) key(0, U_BKSP);
	else if (strcmp(k, "tab") == 0) key(0, U_TAB);
	else if (strcmp(k, "esc") == 0) key(0, U_ESC);
	else if (strcmp(k, "run") == 0) s.clicking = (char) !s.clicking;
	else if (strcmp(k, "scr") == 0) script();
	else if (strcmp(k, "lay") == 0) {
		note = NULL;
		if (sc_layout_pick() < 0) gone();
		(void) load(kl);
	} else if (strcmp(k, "us") == 0) {
		note = NULL;
		sc_layout_us();
		(void) load(kl);
	}
	else if (strcmp(k, "jstart") == 0) jiggle(1);
	else if (strcmp(k, "jstop") == 0) jiggle(0);
	else if (strcmp(k, "gen") == 0) (void) generate_password();
	else if (strcmp(k, "type") == 0) {
		if (s.pass_len_actual == 0)
			note = "Generate a password first";
		else {
			int i, bad = 0;

			/* Check every character against the layout first: if any
			 * is missing, type nothing. */
			for (i = 0; s.pass_text[i] != 0; i++)
				if (hid_key(kl, s.pass_text[i]) == 0) bad++;
			if (bad) {
				note = "Nothing typed: no such key";
			} else {
				note = NULL;
				for (i = 0; s.pass_text[i] != 0; i++) {
					type1(kl, s.pass_text[i]);
					if (note != NULL) break;	/* a write error */
				}
				if (note == NULL) note = "Password typed";
			}
		}
	}
	else if (strcmp(k, "pad") == 0 || strcmp(k, "slides") == 0
		 || strcmp(k, "gpad") == 0) {
		s.in_pad = (char) (k[0] == 's' ? 2 : k[0] == 'g' ? 3 : 1);
		s.held = s.pbtn = 0;
		s.back_down = s.ok_down = 0;
	}
	redraw();
}

/* submit main KEY=VALUE ...: the LIVE rows, at once. */
static void values(char **f, unsigned char *kl)
{
	char *k, *v;
	int i, page = s.page, show = 0, had = s.pass_len_actual;

	for (i = 2; f[i] != NULL; i++) {
		k = gm_kv(f[i], &v);
		if (strcmp(k, "kbd") == 0) {	/* not shown again (that
						 * closes the keyboard)
						 * unless full */
			if (typed(kl, v)) show = 1;
		} else if (strcmp(k, "via") == 0) {
			s.via = *v == '1' ? HID_VIA_BLE : HID_VIA_USB;
			set_via(s.via);
			note = NULL;
			show = 1;		/* the state line */
		} else if (strcmp(k, "page") == 0) {
			s.page = (char) (*v - '0');
			if (s.page < 0 || s.page > P_SCR) s.page = 0;
		} else if (strcmp(k, "dd") == 0) {
			int r = 0;

			while (*v >= '0' && *v <= '9') r = r * 10 + *v++ - '0';
			sc_set_delay(r);
		} else if (strcmp(k, "rate") == 0) {
			int r = 0;

			while (*v >= '0' && *v <= '9') r = r * 10 + *v++ - '0';
			s.rate = (unsigned char) (r < 1 ? 1 : r > 50 ? 50 : r);
			if (s.clicking) show = 1;
		} else if (strcmp(k, "btn") == 0) {
			s.btn = (char) (*v - '0');
			if (s.btn < 0 || s.btn > 2) s.btn = 0;
		} else if (strcmp(k, "every") == 0) {
			unsigned r = 0;

			while (*v >= '0' && *v <= '9') r = r * 10 + (unsigned) (*v++ - '0');
			s.every = (unsigned short) (r < 5 ? 5 : r > 3600 ? 3600 : r);
		} else if (strcmp(k, "pat") == 0) {
			s.pat = (char) (*v - '0');
			if (s.pat < 0 || s.pat > 2) s.pat = 0;
		} else if (strcmp(k, "pmode") == 0) {
			s.pass_mode = (char) (*v == '1');
			forget_password();
			show = 1;
		} else if (strcmp(k, "plen") == 0) {
			int r = 0;

			while (*v >= '0' && *v <= '9') r = r * 10 + *v++ - '0';
			s.pass_len = (char) (r < 4 ? 4 : r > 24 ? 24 : r);
			forget_password();
		} else if (strcmp(k, "pmin") == 0) {
			int r = 0;

			while (*v >= '0' && *v <= '9') r = r * 10 + *v++ - '0';
			s.pass_min = (char) (r < 4 ? 4 : r > 24 ? 24 : r);
			if (s.pass_max < s.pass_min) {
				s.pass_max = s.pass_min;
				show = 1;	/* its row */
			}
			forget_password();
		} else if (strcmp(k, "pmax") == 0) {
			int r = 0;

			while (*v >= '0' && *v <= '9') r = r * 10 + *v++ - '0';
			s.pass_max = (char) (r < 4 ? 4 : r > 24 ? 24 : r);
			if (s.pass_min > s.pass_max) {
				s.pass_min = s.pass_max;
				show = 1;	/* its row */
			}
			forget_password();
		} else if (strcmp(k, "pupper") == 0) {
			s.pass_upper = (char) (*v == '1');
			charset_changed();
		} else if (strcmp(k, "plower") == 0) {
			s.pass_lower = (char) (*v == '1');
			charset_changed();
		} else if (strcmp(k, "pdigits") == 0) {
			s.pass_digits = (char) (*v == '1');
			charset_changed();
		} else if (strcmp(k, "pspecial") == 0) {
			s.pass_special = (char) (*v == '1');
			charset_changed();
		} else if (strcmp(k, "pnolook") == 0) {
			s.pass_no_look = (char) (*v == '1');
			charset_changed();
		}
	}
	if (had && s.pass_len_actual == 0) {	/* forgotten: off the screen */
		note = NULL;
		show = 1;
	}
	if (s.page != page) {			/* another page */
		if (page == P_PASS) forget_password();	/* leaving: forget */
		if (s.page != P_CLICK) stop_clicker();
		note = NULL;
		show = 1;
	}
	if (show) w_main();
}

/* Mouse step of a held direction: 1 px, then 2, 4, 8 while held. */
static int step(void)
{
	return s.reps < 8 ? 1 : s.reps < 16 ? 2 : s.reps < 24 ? 4 : 8;
}

static void move(void)
{
	int d = step(), dx = 0, dy = 0;

	if (s.held & 0x01) dy -= d;
	if (s.held & 0x02) dy += d;
	if (s.held & 0x04) dx -= d;
	if (s.held & 0x08) dx += d;
	if (dx != 0 || dy != 0) mouse(0, dx, dy, 0);
}

/* key KEY press|release|repeat in the Slides pad (the user's layout,
 * 2026-11-30): Up next slide, Down previous (both repeat while held),
 * Left/Right volume down/up, OK start the show (F5) and then pause/resume
 * (B: black screen), OK twice within DOUBLE_OK ms stop (Esc).  A single
 * OK waits DOUBLE_OK for a second one (main's poll timeout). */
static void slides(const char *k, const char *what)
{
	int press = strcmp(what, "press") == 0, rep = strcmp(what, "repeat") == 0;

	if (!press && !rep) return;
	if (strcmp(k, "ok") == 0) {
		if (!press) return;
		if (s.ok_down) {		/* the second OK: stop */
			s.ok_down = 0;
			s.showing = 0;
			key(0, U_ESC);
		} else {
			s.ok_down = 1;
			s.ok_t = ticks();
		}
		return;
	}
	if (strcmp(k, "up") == 0) key(0, U_RIGHT);
	else if (strcmp(k, "down") == 0) key(0, U_LEFT);
	else if (strcmp(k, "left") == 0) media(HID_CC_VOL_DOWN);
	else if (strcmp(k, "right") == 0) media(HID_CC_VOL_UP);
}

/* The single OK, once DOUBLE_OK passed without a second: start, then
 * pause and resume. */
static void slides_ok(void)
{
	s.ok_down = 0;
	if (!s.showing) {
		key(0, U_F5);
		s.showing = 1;
	} else
		key(0, U_B);
}

/* key KEY press|release|repeat in the pad. */
static void pad(const char *k, const char *what)
{
	static const char names[] = "up\0\0\0\0down\0\0left\0\0right\0";
	int press = strcmp(what, "press") == 0, rep = strcmp(what, "repeat") == 0;
	int i;

	if (strcmp(k, "back") == 0) {
		s.back_down = (char) (press || rep);
		return;
	}
	if (strcmp(k, "ok") == 0) {
		if (press) {
			s.ok_down = 1;
			s.ok_right = 0;
			s.ok_t = ticks();
		} else if (rep && s.ok_down && !s.ok_right
			   && ticks() - s.ok_t >= (LONG_OK * CLK_TCK + 999) / 1000) {
			s.ok_right = 1;
			click(HID_BTN_RIGHT);
		} else if (!press && !rep && s.ok_down) {
			if (!s.ok_right) click(HID_BTN_LEFT);
			s.ok_down = 0;
		}
		return;
	}
	for (i = 0; i < 4 && strcmp(k, names + 6 * i) != 0; i++) ;
	if (i == 4) return;
	if (s.back_down && i < 2) {		/* the wheel */
		if (press || rep) mouse(0, 0, 0, i == 0 ? 1 : -1);
		return;
	}
	if (press) {
		s.held |= (unsigned char) (1 << i);
		s.reps = 0;
		move();
	} else if (rep) {
		if (s.reps < 255) s.reps++;
		move();
	} else
		s.held &= (unsigned char) ~(1 << i);
}

/* The game pad's report: the stick from the arrows held, the buttons. */
static void pad_report(void)
{
	unsigned char r[HID_PAD_LEN];

	hid_pad(r, s.pbtn,
		(s.held & 0x08 ? 127 : 0) - (s.held & 0x04 ? 127 : 0),
		(s.held & 0x02 ? 127 : 0) - (s.held & 0x01 ? 127 : 0));
	(void) put(F_PAD, r, sizeof r);
}

/* key KEY press|release|repeat in the game pad window: a report on each
 * change, none for a repeat.  OK is button 1, with Back held button 2;
 * Left and Right with Back held are buttons 3 and 4. */
static void gpad(const char *k, const char *what)
{
	static const char names[] = "up\0\0\0\0down\0\0left\0\0right\0";
	int press = strcmp(what, "press") == 0, rep = strcmp(what, "repeat") == 0;
	int i;

	if (strcmp(k, "back") == 0) {
		s.back_down = (char) (press || rep);
		return;
	}
	if (rep) return;
	if (strcmp(k, "ok") == 0) {
		if (press) s.pbtn |= s.back_down ? 0x02 : 0x01;
		else s.pbtn &= (unsigned char) ~0x03;
	} else {
		for (i = 0; i < 4 && strcmp(k, names + 6 * i) != 0; i++) ;
		if (i == 4) return;
		if (press && s.back_down && i >= 2)
			s.pbtn |= (unsigned char) (1 << i);	/* 3, 4 */
		else if (press)
			s.held |= (unsigned char) (1 << i);
		else {
			s.held &= (unsigned char) ~(1 << i);
			if (i >= 2) s.pbtn &= (unsigned char) ~(1 << i);
		}
	}
	pad_report();
}

int main(int argc, char **argv)
{
	char buf[128], ev[128], *f[GM_FIELDS];
	unsigned char kl[HID_KL_SIZE];	/* the layout (R11.3.2) */

	s.fd[0] = s.fd[1] = s.fd[2] = s.fd[3] = -1;
	s.rate = 10;
	s.every = 30;
	s.pass_mode = 1;
	s.pass_len = 16;
	s.pass_min = 12;
	s.pass_max = 24;
	s.pass_upper = s.pass_lower = s.pass_digits = s.pass_special = 1;
	s.pass_no_look = 0;
	s.pass_len_actual = 0;
	s.pass_fd = -1;
	s.pass_cs_len = 0;
	s.pass_entropy = 0;
	s.rand_len = 0;
	s.rand_pos = 0;
	if (argc > 2 || (argc == 2 && strcmp(argv[1], "slides") != 0)
	    || gm_init(buf, sizeof buf) < 0) {
		(void) write(2, "usbremote: start Teklatua from the launcher\n", 44);
		return 1;
	}
	sc_init(ev);
	(void) load(kl);
	pick_via();
	if (argc == 2) {			/* the Slides entry: the pad */
		s.page = P_SLIDE;
		s.in_pad = 2;
		w_slides();
	} else
		w_main();
	for (;;) {
		/* Slides: a lone OK is acted on when no second came in time */
		if (s.in_pad == 2 && s.ok_down) {
			long left = (long) DOUBLE_OK * CLK_TCK / 1000
				    - (ticks() - s.ok_t);

			if (left <= 0 || gm_wait(ev, (int) (left * 1000 / CLK_TCK)) == 0) {
				slides_ok();
				continue;
			}
		}
		/* the clicker: a click when poll() waited 1/rate s for an
		 * event in vain; else read() waits: 0 wakeups */
		if (s.clicking && !s.in_pad && gm_wait(ev, 1000 / s.rate) == 0) {
			click(s.btn == 0 ? HID_BTN_LEFT : s.btn == 1
			      ? HID_BTN_RIGHT : HID_BTN_MIDDLE);
			if (note != NULL) {	/* no host: it stops */
				stop_clicker();
				w_main();
			}
			continue;
		}
		if (sc_active() && !sc_wait(ev)) continue;
		switch (gm_event(ev, sizeof ev, f, GM_FIELDS)) {
		case GM_OK:
			if (f[1] != NULL && f[2] != NULL) ok(f[1], f[2], kl);
			break;
		case GM_SUBMIT:
			if (f[1] != NULL && strcmp(f[1], "main") == 0)
				values(f, kl);
			break;
		case GM_KEY:
			if (s.in_pad == 3 && f[1] != NULL && f[2] != NULL)
				gpad(f[1], f[2]);
			else if (s.in_pad == 2 && f[1] != NULL && f[2] != NULL)
				slides(f[1], f[2]);
			else if (s.in_pad && f[1] != NULL && f[2] != NULL)
				pad(f[1], f[2]);
			break;
		case GM_BACK:		/* out of the pad: all buttons up */
			if (s.win != 0) {	/* a script: stopped, or not
						 * run; the picker again */
				sc_run_stop();
				script();
				redraw();
				break;
			}
			if (s.in_pad == 2 && argc == 2) {
				bye();
				return 0;
			}
			if (s.in_pad) {
				if (s.in_pad == 3 && (s.held || s.pbtn)) {
					s.held = s.pbtn = 0;
					pad_report();
				}
				s.in_pad = 0;
				s.held = 0;
				if (s.ok_down) mouse(0, 0, 0, 0);
				s.ok_down = 0;
			}
			break;
		case GM_PAGE:
		case GM_REDRAW:
			redraw();
			break;
		case GM_CLOSE:
			forget_password();
			sc_run_stop();
			if (s.in_pad == 3 && (s.held || s.pbtn)) {
				s.held = s.pbtn = 0;
				pad_report();
			}
			bye();
			return 0;
		}
	}
}
