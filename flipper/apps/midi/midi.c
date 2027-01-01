/* SPDX-License-Identifier: GPL-3.0-or-later
 * midi - the Flipper as a MIDI controller, a window app (spec K.8).
 *
 *	main	what plays (gen.c: the logistic map, a cellular automaton,
 *		a Euclidean drum beat), its parameter, tempo, channel, the
 *		piezo, Start/Stop
 *	keys	a pad: the arrows and OK are five notes
 *	watch	the last messages, out and in
 *
 * While the app is open the Flipper is a USB-MIDI device and nothing else
 * (the console goes meanwhile): USBIOCSDRIVE USB_AS_MIDI on /dev/mtpline,
 * then 4 byte event packets in frames (a 2 byte length, little endian, and
 * the bytes), both ways; a frame of length 0 means the computer has gone.
 * A write never waits (<minix/usbfiles.h>).  Without a computer the piezo
 * plays the same notes.
 *
 * The line is root's (0600), so the program is set-uid root: it opens the
 * line, gives root up for good (keeping group gui for /dev/speaker), and
 * only for root and the group usb.  SIGTERM (long Back) and friends stay
 * blocked and are looked for between steps, so the USB is switched back.
 *
 *	Tools/MIDI:usbremote:@usb:=/usr/bin/midi	(/etc/apps; package usbrem)
 *
 * RAM: no stdio, no malloc, no signal handler: no MM gap (K.8).
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/times.h>
#include <minix/usbfiles.h>
#include <signal.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "gm.h"
#include "gen.h"

#define LINE		"/dev/mtpline"
#define GID_GUI		10
#define GID_USB		12
#define F_END		0x4000
#define SEEN		4		/* lines of the watch window */

static struct gen gen = { GEN_LOGISTIC, 90, 5, 0, 350, 0, 0 };
static int bpm = 120, chan = 1, piezo = 1;
static int line = -1, usb, playing;
static int held = -1, held_ch;		/* the generator's note that sounds */
static unsigned pads;			/* the pad keys that are down */
static long due;			/* ms: the next step */
static char cur;			/* m(ain) k(eys) w(atch) */
static char seen[SEEN][20];		/* "out 90 3C 64" */
static unsigned char rx[2 + 64];	/* a frame from the line */
static unsigned have;
static char evb[128];

static long now_ms(void)
{
	struct tms t;
	unsigned long n = (unsigned long) times(&t);

	/* n * 1000 alone is over 32 bits after 19.9 hours */
	return (long) (n / CLK_TCK * 1000UL + n % CLK_TCK * 1000UL / CLK_TCK);
}

static void note_seen(const char *dir, const unsigned char *m)
{
	static const char hex[] = "0123456789ABCDEF";
	char *p;
	int i;

	memmove(seen[0], seen[1], sizeof seen - sizeof seen[0]);
	p = seen[SEEN - 1];
	strcpy(p, dir);
	p += strlen(p);
	for (i = 0; i < 3; i++) {
		*p++ = ' ';
		*p++ = hex[m[i] >> 4];
		*p++ = hex[m[i] & 15];
	}
	*p = 0;
}

/* One 4 byte event packet: cable 0, the code of the message, its bytes. */
static unsigned char *event(unsigned char *p, int status, int d1, int d2)
{
	p[0] = (unsigned char) (status >> 4);
	p[1] = (unsigned char) status;
	p[2] = (unsigned char) d1;
	p[3] = (unsigned char) d2;
	note_seen("out", p + 1);
	return p + 4;
}

/* The events from f + 2 up to p, as one frame. */
static void send(unsigned char *f, unsigned char *p)
{
	unsigned n = (unsigned) (p - f - 2);

	f[0] = (unsigned char) n;
	f[1] = F_END >> 8;
	if (usb && n > 0) (void) write(line, f, n + 2);
}

/* The piezo: MIDI note n for ms milliseconds (the write returns when it
 * has played).  Opened for each note, so an alarm can ring in between. */
static void beep(int n, unsigned ms)
{
	static const unsigned short top[12] = {	/* notes 108..119, Hz */
		4186, 4435, 4699, 4978, 5274, 5588,
		5920, 6272, 6645, 7040, 7459, 7902,
	};
	unsigned char b[4];
	unsigned hz;
	int fd, oct = n / 12;

	if (!piezo || (fd = open("/dev/speaker", O_WRONLY)) < 0) return;
	if (oct > 9) oct = 9;
	hz = (unsigned) (top[n % 12] >> (9 - oct));
	b[0] = (unsigned char) hz;
	b[1] = (unsigned char) (hz >> 8);
	b[2] = (unsigned char) ms;
	b[3] = (unsigned char) (ms >> 8);
	(void) write(fd, b, 4);
	close(fd);
}

/* ---- the generator ---- */

static void step(void)
{
	unsigned char f[2 + 8], *p = f + 2;
	unsigned ms = 15000u / (unsigned) bpm;	/* a sixteenth */
	int n = gen_next(&gen);

	if (held >= 0) p = event(p, 0x80 | held_ch, held, 0);
	held_ch = gen.kind == GEN_EUCLID ? 9 : chan - 1; /* 10: drums */
	held = n;
	if (n >= 0) p = event(p, 0x90 | held_ch, n, 100);
	send(f, p);
	if (n >= 0) beep(n, ms / 2);
}

static void stop(void)
{
	unsigned char f[2 + 8], *p = f + 2;

	if (held >= 0) p = event(p, 0x80 | held_ch, held, 0);
	if (playing) p = event(p, 0xB0 | held_ch, 123, 0);  /* all notes off */
	send(f, p);
	held = -1;
	playing = 0;
}

/* ---- the windows ---- */

static void w_main(void)
{
	gm_win_live("main", "list", "MIDI", 1);
	if (!usb) gm_line(line < 0 ? "Cannot use the USB"
				   : "USB busy, or old system");
	gm_action("go", playing ? "Stop" : "Start");
	gm_enum("kind", "Play", gen.kind, "Logistic|Rule|Euclid");
	if (gen.kind == GEN_LOGISTIC)
		gm_int("r", "r x100", 250, 400, 1, gen.r, "");
	else if (gen.kind == GEN_RULE)
		gm_int("rule", "Rule", 0, 255, 1, gen.rule, "");
	else
		gm_int("hits", "Kicks", 1, 16, 1, gen.hits, "");
	gm_int("bpm", "Tempo", 40, 240, 5, bpm, "bpm");
	gm_int("ch", "Channel", 1, 16, 1, chan, "");
	gm_bool("piezo", "Piezo", piezo);
	gm_action("keys", "Play keys");
	gm_action("watch", "Watch");
	gm_show();
	cur = 'm';
}

static void w_keys(void)
{
	gm_win_pad("keys", "Keys", 0);
	gm_line("Arrows, OK: notes");
	gm_line("Left C  Down D  Up E");
	gm_line("OK G  Right A");
	gm_line("Back: leave");
	gm_show();
	cur = 'k';
}

static void w_watch(void)
{
	int i;

	gm_win("watch", "text", "MIDI watch", 0, 0);
	for (i = 0; i < SEEN; i++) gm_line(seen[i][0] ? seen[i] : "-");
	gm_show();
	cur = 'w';
}

/* A key of the pad down (1) or up (0); bit k of pads. */
static void key(const char *name, int down)
{
	static const char *const names[5] = { "left", "down", "up", "ok",
					      "right" };
	static const unsigned char notes[5] = { 60, 62, 64, 67, 69 };
	unsigned char f[2 + 4];
	int k;

	for (k = 0; k < 5 && strcmp(name, names[k]) != 0; k++) ;
	if (k == 5 || down == (int) ((pads >> k) & 1)) return;
	pads ^= 1u << k;
	send(f, event(f + 2, (down ? 0x90 : 0x80) | (chan - 1), notes[k],
		      down ? 100 : 0));
	if (down) beep(notes[k], 60);
}

static void keys_up(void)
{
	static const char *const names[5] = { "left", "down", "up", "ok",
					      "right" };
	int k;

	for (k = 0; k < 5; k++) key(names[k], 0);
}

/* ---- the computer ---- */

/* One read from the line (it has bytes): a whole frame of events. */
static void from_host(void)
{
	unsigned want = have < 2 ? 2 : 2 + rx[0];
	unsigned i, len;
	int n, got = 0;

	if ((n = (int) read(line, rx + have, want - have)) <= 0) return;
	have += (unsigned) n;
	if (have < 2) return;
	if (rx[1] != 0 || rx[0] > 64) {		/* MTP's cancel mark */
		have = 0;
		return;
	}
	if (have < 2 + (unsigned) rx[0]) return;
	len = have - 2;
	have = 0;
	for (i = 2; i + 4 <= len + 2; i += 4) {
		if (rx[i] == 0) continue;	/* padding */
		note_seen("in ", rx + i + 1);
		got = 1;
		/* note on with a velocity: the piezo is a small synth */
		if ((rx[i + 1] & 0xF0) == 0x90 && rx[i + 3] != 0)
			beep(rx[i + 2] & 127, 80);
	}
	if (got && cur == 'w') w_watch();
}

/* The Flipper as a MIDI device (1) or as before (0); 1 when it is one. */
static int usb_midi(int on)
{
	int v = 0;

	if (line < 0 || ioctl(line, USBIOCGDRIVE, &v) < 0) return 0;
	if (on && v != USB_AS_NORMAL) return 0;	/* another program's */
	v = on ? USB_AS_MIDI : USB_AS_NORMAL;
	if (ioctl(line, USBIOCSDRIVE, &v) < 0
	    || ioctl(line, USBIOCGDRIVE, &v) < 0) return 0;
	if (on && v != USB_AS_MIDI) {		/* a kernel without MIDI */
		v = USB_AS_NORMAL;
		(void) ioctl(line, USBIOCSDRIVE, &v);
		return 0;
	}
	return v == USB_AS_MIDI;
}

static int signalled(void)
{
	sigset_t s;

	return sigpending(&s) == 0 && (sigismember(&s, SIGTERM) > 0
		|| sigismember(&s, SIGINT) > 0 || sigismember(&s, SIGHUP) > 0);
}

static void values(char **f)
{
	char *k, *v;
	int i, n, kind = gen.kind;

	for (i = 2; i < GM_FIELDS && f[i] != NULL; i++) {
		k = gm_kv(f[i], &v);
		n = atoi(v);
		if (strcmp(k, "kind") == 0 && n >= 0 && n < GEN_KINDS) {
			stop();
			gen.kind = (unsigned char) n;
			gen_reset(&gen);
		} else if (strcmp(k, "r") == 0 && n >= 250 && n <= 400)
			gen.r = (unsigned short) n;
		else if (strcmp(k, "rule") == 0 && n >= 0 && n <= 255)
			gen.rule = (unsigned char) n;
		else if (strcmp(k, "hits") == 0 && n >= 1 && n <= 16)
			gen.hits = (unsigned char) n;
		else if (strcmp(k, "bpm") == 0 && n >= 40 && n <= 240)
			bpm = n;
		else if (strcmp(k, "ch") == 0 && n >= 1 && n <= 16)
			chan = n;
		else if (strcmp(k, "piezo") == 0)
			piezo = n != 0;
	}
	if (gen.kind != kind) w_main();		/* another parameter */
}

static void ok(const char *what)
{
	if (strcmp(what, "go") == 0) {
		if (playing)
			stop();
		else {
			playing = 1;
			due = now_ms();
		}
		w_main();
	} else if (strcmp(what, "keys") == 0) {
		stop();
		w_keys();
	} else if (strcmp(what, "watch") == 0)
		w_watch();
	else
		gm_busy(0);
}

int main(int argc, char **argv)
{
	static const char use[] = "midi: start MIDI from the launcher\n";
	char buf[128], *f[GM_FIELDS];
	struct pollfd p[2];
	sigset_t block;
	long wait;

	/* set-uid root for the line alone, and nothing before this */
	if (getuid() == 0 || getgid() == GID_USB) line = open(LINE, O_RDWR);
	(void) setgid(GID_GUI);		/* the piezo; fails only if not root */
	if (setuid(getuid()) < 0) return 1;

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
	gen_reset(&gen);
	usb = usb_midi(1);
	w_main();
	while (!signalled()) {
		wait = 1000;
		if (playing) {
			wait = due - now_ms();
			if (wait <= 0) {
				step();
				due += 15000 / bpm;
				if (due - now_ms() < 0) due = now_ms();
				if (cur == 'w' && gen.step % 4 == 0) w_watch();
				wait = due - now_ms();
				if (wait < 0) wait = 0;
			}
		}
		if (!gm_pending(evb)) {
			p[0].fd = GM_EVFD;
			p[0].events = POLLIN;
			p[0].revents = 0;
			p[1].fd = line;
			p[1].events = POLLIN;
			p[1].revents = 0;
			if (poll(p, usb ? 2 : 1, (int) wait) <= 0) continue;
			if (usb && p[1].revents != 0) from_host();
			if (p[0].revents == 0) continue;
		}
		switch (gm_event(evb, sizeof evb, f, GM_FIELDS)) {
		case GM_OK:
			if (f[1] != NULL && f[2] != NULL) ok(f[2]);
			break;
		case GM_SUBMIT:
			if (f[1] != NULL && strcmp(f[1], "main") == 0)
				values(f);
			break;
		case GM_KEY:
			if (cur == 'k' && f[1] != NULL && f[2] != NULL
			    && strcmp(f[2], "repeat") != 0)
				key(f[1], strcmp(f[2], "press") == 0);
			break;
		case GM_BACK:
			if (cur == 'm') goto end;
			keys_up();
			w_main();
			break;
		case GM_REDRAW:
			if (cur == 'k') w_keys();
			else if (cur == 'w') w_watch();
			else w_main();
			break;
		case GM_CLOSE:
			goto end;
		}
	}
end:
	keys_up();
	stop();
	if (usb) (void) usb_midi(0);
	return 0;
}
