/* alert - show a notification on the LCD, ring, wait for a button
 * (Galtzagorriak MINIX, spec F.2, R7b.4, 7b.1, 7b.2).  Started by timed
 * and by libapp's notify_post().
 *
 * Usage:	alert [-c CATEGORY] [-f FLAGS] [-z MINUTES ID] [-u UID]
 *		      [-t TONE] [-r MINUTES] [-R] [-S SECONDS] [-1] [-b]
 *		      [-v VOLUME] [-l APP ID] TITLE TEXT
 *	-c	alarm, reminder or info (default info)
 *	-f	what notify_flags() allowed: 1 sound, 2 vibro, 4 LED,
 *		16 screen (blink the backlight), added
 *	-z	Up or Down snoozes: timer _ID fires again in MINUTES
 *	-u	the timer belongs to UID (alert started by root)
 *	-t	the tone: a built-in name (libapp tune_names) or an RTTTL,
 *		.fmf or chirp file, a path or DIR/FILE under APP_DATA (as
 *		root: only one of UID's or a world-readable one)
 *	-r	ring for MINUTES (1-60; default alarm 10, else 1)
 *	-R	escalating (Mode: escalating; else steady)
 *	-S	escalating: SECONDS per stage (5-120, default 30)
 *	-1	single tone (Sound: single): beeps of the tone's first note
 *		instead of the melody
 *	-b	an alarm's vibro keeps the beat while the melody plays
 *		(Vibe: rhythm): the tune's own track (tune_vibe), or a pulse
 *		at each note; the insistent rhythm while it does not
 *	-v	the speaker volume, 1-100 (default 100; libapp's
 *		notify_volume(): an alarm's own, else the policy's)
 *	-l	OK appends "TIME ID" to APP_DATA/APP/log, written as UID
 *		(the reminder log of spec 7b.1); a snooze timer _ID logs ID
 *
 * Shows title, text and the time; OK = done (exit 0), Back = dismiss
 * (1), Up/Down = snooze (2).  It rings for the ring time, then gives up
 * (3: missed).  The backlight stays on while it shows (#196).
 *
 * The rhythm: a ring starts every few seconds, timed from the start of
 * the one before.  Escalating (-R): every 5, 5, 4, 4, 3, 3, 2, 2 s, then
 * every second (owner, 2026-11-17).  Steady: an alarm every second,
 * others every 5 s.  A ring is never shorter than its sound.  Escalating
 * also goes by stages of -S seconds (default 10, so the rhythm and the
 * volume reach full together, about 30 s in): stages 0 and 1 ring one
 * beep of the tone, stage 2 the full sound (the melody, or three beeps
 * when single), stage 3 adds vibro, LED and screen flash on top (without
 * sound these come from the start).  An alarm's vibro is the exception:
 * it runs from the first ring in its own rhythm, a pulse that grows from
 * 0.2 s to 0.5 s while the pause shrinks from 1 s to 0.1 s over 10 s,
 * then stays so (the user, 2026-12-07; VIB_*).  The volume (-v) holds for the whole
 * ring when steady; escalating ramps it from a fifth of -v at the start
 * to all of -v at the end of the third stage (/dev/speaker's volume note:
 * a cubic curve, so the low end is quiet indeed).
 *
 * One blocking loop, no busy waits: a note goes to /dev/speaker in pieces
 * of at most PIECE ms (the write returns when it has played), and the
 * time to the next ring is a poll() on /dev/buttons with a ms timeout
 * (DEV_SELECT, R4b.6; alarm() had whole seconds).  Between pieces it
 * looks at the buttons, so a key ends the alert within PIECE ms.  Vibro
 * pulses end by themselves (the kernel's ms timer; an alarm's next one is
 * started between pieces or by the wait's timeout), the LED pattern runs
 * in the LED chip, and the screen flash writes the backlight on and off.
 * The backlight is set back as it was (level, timeout, forced mode) when
 * the alert ends.  One line also goes to standard error (the console log
 * when timed started it).
 *
 * It takes the screen and the buttons from whatever app has them (R7b.2,
 * FGIOCPREEMPT), waits its turn while another alert shows (EBUSY, until
 * its ring time is over), and puts the picture under it back before
 * FGIOCRELEASE; the preempted app keeps running.  A button read that
 * ends with 0 bytes was a preemption, not an error.
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/times.h>
#include <minix/fg.h>
#include "gui.h"
#include "app.h"

#define GID_NOGROUP	99		/* /etc/group nogroup */
#define PIECE	100			/* ms of tune per /dev/speaker write */
/* At most this much tune a ring: an alarm plays a whole tune (the user's
 * four bars took 9.6 s, 2026-11-26), a reminder or info stays short.  A
 * key still ends it within PIECE ms. */
#define TUNE_MS(cat)	((cat) == TC_ALARM ? 45000L : 3000L)
#define STAGE_S	10			/* escalating: default s per stage */

static unsigned char tune[4 * TUNE_MAX];
static int ntune, shown, btn = -1, bl = -1, bl_lit = -1;
static unsigned char bl_old[4];		/* level, timeout, forced mode */
static unsigned f0;			/* Hz of the single tone */
static int vol = 100;			/* -v */
static int beat;			/* -b: Vibe: rhythm */
static const char *season;		/* an alarm's feast-day tune, or NULL */
/* Vibe: rhythm.  The tune's vibro track (tune_vibe) as tune_parse gives
 * it, nvt notes (0: a pulse at each note of the melody instead). */
#define VT_MAX		32
static unsigned char vt[4 * VT_MAX];
static int nvt;
static int ends = KEY_OK | KEY_BACK;	/* the keys that end it (+ snooze) */

/* The rhythm, escalating: s from one ring's start to the next (owner,
 * 2026-11-17), then RHY_END.  Steady: STEADY_MS(cat). */
static const unsigned char rhythm[] = { 5, 5, 4, 4, 3, 3, 2, 2 };
#define RHY_END		1000
#define STEADY_MS(cat)	((cat) == TC_ALARM ? 1000L : 5000L)
#define WAIT_S		150	/* an alarm waits this much longer for the
				 * screen; more than updask.c's ASK_S */
#define RING_BLIND	60000L	/* ms: an alarm that never got it */
#define SCR_MS		300		/* screen flash: on per ring */
/* An alarm's vibro (the user, 2026-12-07): its own rhythm from the first
 * ring, apart from the rings: VIB_ON0 ms on, VIB_OFF0 off, the pulse
 * growing and the pause shrinking evenly over VIB_RAMP ms to VIB_ON1 on,
 * VIB_OFF1 off, then so to the end (/dev/vibro takes at most 999 ms). */
#define VIB_ON0		200
#define VIB_OFF0	1000
#define VIB_ON1		500
#define VIB_OFF1	100
#define VIB_RAMP	10000L

static void put(int fd, const char *s)
{
	(void) write(fd, s, strlen(s));
}

/* Printable ASCII only, for the console line and the LCD. */
static void clean(char *s)
{
	for (; *s != 0; s++) if (*s < 32 || *s > 126) *s = '?';
}

/* Load the tone: a built-in one, or a file.  As root (started by timed)
 * a file is read only if it is UID's or world-readable, and a plain file
 * (not a device or FIFO that could block). */
static void load_tune(const char *name, int cat, int uid)
{
	static char buf[8 * TUNE_MAX + 64];	/* a tone file: ~5 chars a note */
	const char *src = NULL;
	struct stat st;
	int fd, m = 0, r = 0, ms = 0, i;

	char path[sizeof APP_DATA + 48];

	if (season != NULL) {		/* tune_season(): instead of any */
		src = season;
		name = NULL;
	}
	if (name != NULL && name[0] != '/' && strchr(name, '/') != NULL
	    && strlen(name) < 48 && strstr(name, "..") == NULL) {
		strcpy(path, APP_DATA "/");	/* "alarm/tone.rtttl" */
		strcat(path, name);
		name = path;
	}
	if (name != NULL && name[0] == '/') {
		if (stat(name, &st) == 0 && S_ISREG(st.st_mode)
		    && (fd = open(name, O_RDONLY | O_NONBLOCK)) >= 0) {
			if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode)
			    && (getuid() != 0 || uid < 0 || st.st_uid == uid
				|| (st.st_mode & S_IROTH))) {
				while (m < (int) sizeof buf - 1 && (r = read(fd,
					buf + m, sizeof buf - 1 - m)) > 0) m += r;
				buf[m] = 0;
				if (r >= 0) src = buf;
			}
			close(fd);
		}
	} else if (name != NULL) src = tune_builtin(name);
	if (src == NULL || (ntune = tune_parse(src, tune, TUNE_MAX)) <= 0)
		ntune = tune_parse(tune_builtin(cat == TC_ALARM ? "beep"
							: "chime"), tune, TUNE_MAX);
	for (i = 0; i < ntune; i++) {		/* at most TUNE_MS a ring */
		if (tune[4*i+3] & TUNE_CHORD >> 8) continue;	/* with the next */
		ms += tune[4*i+2] | tune[4*i+3] << 8;
		if (ms > TUNE_MS(cat)) { ntune = i > 0 ? i : 1; break; }
	}
	while (ntune > 0 && tune[4*ntune-1] & TUNE_CHORD >> 8)
		ntune--;			/* no chord cut in two */
	if (ntune < 1) {			/* nothing at all: one beep */
		tune[0] = 2000 & 0xFF; tune[1] = 2000 >> 8;
		tune[2] = 200; tune[3] = 0;
		ntune = 1;
	}
	for (i = 0, f0 = 0; i < ntune && f0 == 0; i++)	/* the single tone */
		f0 = tune[4*i] | tune[4*i+1] << 8;
	if (f0 == 0) f0 = 2000;
	/* Vibe: rhythm: a built-in tune's own track (a file: none) */
	nvt = name != NULL && src != NULL && src != buf
	      && tune_vibe(name) != NULL
		? tune_parse(tune_vibe(name), vt, VT_MAX) : 0;
	if (nvt < 0) nvt = 0;
}

/* A chord's pitches (tune_parse: TUNE_CHORD): tune[4*cst] on, cn of
 * them (1: a plain note), cstep ms each in turn, an arpeggio. */
static int cst, cn = 1, cstep;

/* Note *ip of a ring's sound (full: the melody, or three beeps when
 * single; else one beep of the tone): its Hz in *hz (0 a rest), its ms
 * returned, 0 after the last.  A chord is one note: *ip goes on to its
 * last pitch, and cst, cn and cstep say what to play. */
static unsigned rnote(int full, int single, int *ip, unsigned *hz)
{
	int i = *ip;

	*hz = 0;
	cn = 1;
	if (!full) {
		if (i > 0) return 0;
		*hz = f0;
		return 150;
	}
	if (single) {
		if (i > 4) return 0;
		*hz = i & 1 ? 0 : f0;
		return i & 1 ? 100 : 200;
	}
	if (i >= ntune) return 0;
	cst = i;
	while (i < ntune && tune[4*i+3] & TUNE_CHORD >> 8) i++;
	if (i >= ntune) return 0;		/* load_tune() cuts none */
	cn = i - cst + 1;
	cstep = (tune[4*cst+2] | tune[4*cst+3] << 8) & ~TUNE_CHORD;
	if (cstep < 1) cstep = 1;
	*ip = i;
	*hz = tune[4*i] | tune[4*i+1] << 8;
	return tune[4*i+2] | tune[4*i+3] << 8;
}

/* A key that ends the alert, if one went down (the press, T3), else 0.
 * Our own non-blocking descriptor: an empty queue is EAGAIN, a
 * preemption (R7b.2) 0 bytes; neither is a key.  *empty: nothing read. */
static long ms_since(clock_t t0);

/* An alarm's vibro pulse, if one is due at t (ms into the ring): starts
 * it (it ends by itself), sets *next and returns its ms (0: none).  Checked between tune pieces
 * and before waits, so a pulse is at most PIECE ms late. */
static int vib_due(int vib, long t, long *next)
{
	long on, off, r;
	char vb[4];

	if (vib < 0 || t < *next) return 0;
	r = t < VIB_RAMP ? t : VIB_RAMP;
	on = VIB_ON0 + (VIB_ON1 - VIB_ON0) * r / VIB_RAMP;
	off = VIB_OFF0 - (VIB_OFF0 - VIB_OFF1) * r / VIB_RAMP;
	vb[0] = '0' + on / 100;
	vb[1] = '0' + on / 10 % 10;
	vb[2] = '0' + on % 10;
	(void) write(vib, vb, 3);
	*next = t + on + off;
	return (int) on;
}

/* Vibe: rhythm, a pulse of a beat note of ms: longer for long notes
 * (the user's trial, 2026-12-07: 110 ms an eighth, 55 a triplet). */
static int vib_beat(int vib, unsigned ms)
{
	char vb[4];
	unsigned on = ms >= 250 ? 110 : 55;

	if (vib < 0) return 0;
	if (on + 20 > ms) on = ms > 40 ? ms - 20 : 20;
	vb[0] = '0' + on / 100;
	vb[1] = '0' + on / 10 % 10;
	vb[2] = '0' + on % 10;
	(void) write(vib, vb, 3);
	return (int) on;
}

/* The track's next pulse at or after pos ms into the melody (the track
 * repeats): its time into *at and its note's ms into *len; 0 if the
 * track has none. */
static int vt_next(long pos, long *at, unsigned *len)
{
	long t = 0, cyc = 0;
	int i, any = 0;
	unsigned d;

	for (i = 0; i < nvt; i++) cyc += vt[4*i+2] | vt[4*i+3] << 8;
	for (i = 0; i < nvt; i++)
		if (vt[4*i] | vt[4*i+1]) any = 1;
	if (cyc <= 0 || !any) return 0;
	t = pos / cyc * cyc;
	for (;;) {
		for (i = 0; i < nvt; i++) {
			d = vt[4*i+2] | vt[4*i+3] << 8;
			if (t >= pos && (vt[4*i] | vt[4*i+1])) {
				*at = t;
				*len = d;
				return 1;
			}
			t += d;
		}
	}
}

static int key_now(int *empty)
{
	unsigned char ev[2];
	int k = 0, n;

	*empty = 1;
	while (btn >= 0 && (n = read(btn, (char *) ev, 2)) == 2) {
		*empty = 0;
		if (ev[1]) k |= ev[0] & ends;	/* releases: no */
	}
	return k;
}

/* Wait up to ms for a key (a pure wait when the screen is not ours):
 * the key, or 0.  poll() rounds up to the clock tick.  Never spins: if
 * poll() says ready and nothing can be read (seen in timedtest before
 * R7b.2: the next poll() said ready again at once, and the loop took the
 * CPU from the shell), or it fails, the rest of the wait is a pure
 * timeout. */
static int wait_key(int ms)
{
	struct tms tb;
	clock_t t0 = times(&tb);
	struct pollfd p;
	int n, k, empty;
	long left;

	p.fd = btn;
	p.events = POLLIN;
	p.revents = 0;
	n = poll(&p, btn >= 0 ? 1 : 0, ms);
	if (n <= 0 || !shown) return 0;
	if ((k = key_now(&empty)) != 0) return k;
	if (empty && (left = ms - ms_since(t0)) > 0)
		(void) poll(&p, 0, (int) left);
	return 0;
}

/* The backlight: on (255) or off, in auto mode with the timeout kept;
 * -1: back as it was (bl_old). */
static void screen(int on)
{
	unsigned char b[4];

	if (bl < 0 || on == bl_lit) return;
	if (on < 0) memcpy(b, bl_old, 4);
	else {
		b[0] = on ? 255 : 0;
		b[1] = bl_old[1]; b[2] = bl_old[2];
		b[3] = 0;			/* forced off: not now */
	}
	(void) write(bl, b, 4);
	bl_lit = on;
}

static void bl_save(void)
{
	unsigned char b[4];
	unsigned long st;

	if ((bl = open("/dev/backlight", O_RDWR)) < 0) return;
	if (read(bl, b, 4) != 4) {
		close(bl);
		bl = -1;
		return;
	}
	st = b[0] | b[1] << 8 | (unsigned long) b[2] << 16
					| (unsigned long) b[3] << 24;
	bl_old[0] = st >> 16 & 0xFF;		/* hal.h HAL_BL_* */
	if (bl_old[0] == 0) bl_old[0] = 255;
	bl_old[1] = st & 0xFF;
	bl_old[2] = st >> 8 & 0x3F;
	bl_old[3] = st >> 14 & 3;
	if (bl_old[3] > 2) bl_old[3] = 0;
}

static long ms_since(clock_t t0)
{
	struct tms tb;

	return (long) (times(&tb) - t0) * 1000L / CLK_TCK;
}

static void led(const char *pattern);

/* #419: the user's settings of the notification outputs (setgroup sound
 * and led): "Key: value" of /etc/flipper/NAME.conf, else of the default in
 * /rom; 1 and the value in v[8], 0 none.  Read once a ring, never written
 * here. */
static int setting(const char *name, const char *key, char *v)
{
	char p[40], buf[96], *s, *e;
	int fd, n = -1, k = (int) strlen(key), r;

	for (r = 0; r < 2 && n <= 0; r++) {
		strcpy(p, r ? "/rom/etc/flipper/" : "/etc/flipper/");
		strcat(p, name);
		strcat(p, ".conf");
		if ((fd = open(p, O_RDONLY)) < 0) continue;
		n = (int) read(fd, buf, sizeof buf - 1);
		close(fd);
	}
	if (n <= 0) return 0;
	buf[n] = 0;
	for (s = buf; s != NULL && *s != 0; s = e) {
		if ((e = strchr(s, '\n')) != NULL) *e++ = 0;
		if (strncmp(s, key, (size_t) k) != 0 || s[k] != ':') continue;
		for (s += k + 1; *s == ' '; s++) ;
		strncpy(v, s, 7);
		v[7] = 0;
		return 1;
	}
	return 0;
}

static int led_pct = 100;		/* LED Brightness, this ring */

/* Ring for ring_ms (see the top): the key that ended it (OK, Back, or
 * Up/Down when snz), or 0. */
static int ring(int flags, int cat, int ramp, int single, long stage,
						long ring_ms, int snz)
{
	struct tms tb;
	clock_t t0 = times(&tb);
	char vb[4];
	unsigned char p[8];
	unsigned hz, d;
	long t, start = 0, per, q, scr_off = -1, vnext = 0, pos, vat = 0, dn;
	unsigned vlen = 0, phz, sh;
	int rhy, vhave, sync, on, k;
	int spk = -1, vib = -1, key = 0, n = 0, st, other, led_on = 0;
	int v, i, full, empty;

	if (snz) ends |= KEY_UP | KEY_DOWN;	/* other keys: ring on */
	{
		char v[8];

		if (setting("sound", "Vibro", v) && strcmp(v, "off") == 0)
			flags &= ~NF_VIBRO;
		if (setting("led", "Notify LED", v) && strcmp(v, "off") == 0)
			flags &= ~NF_LED;
		led_pct = setting("led", "Brightness", v) ? atoi(v) : 100;
		if (led_pct < 10 || led_pct > 100) led_pct = 100;
	}

	if ((flags & NF_SOUND)
	    && (spk = open("/dev/speaker", O_WRONLY)) < 0) flags &= ~NF_SOUND;
	if (flags & NF_VIBRO) vib = open("/dev/vibro", O_WRONLY);
	/* an alarm's screen flash goes with its vibro pulses (the user,
	 * 2026-12-07): lit while one runs, dark between */
	sync = cat == TC_ALARM && vib >= 0 && (flags & NF_SCREEN) && bl >= 0;
#define FLASH(on) do { if (sync && (on) > 0) { bl_lit = -1; screen(1); \
		scr_off = ms_since(t0) + (on); } } while (0)
	while (key == 0 && (t = ms_since(t0)) < ring_ms) {
		/* A ring starts: its stage, its rhythm, its volume. */
		start = t;
		st = ramp ? (int) (t / stage) : 3;
		if (st > 3) st = 3;
		if (!ramp) per = STEADY_MS(cat);
		else per = n < (int) sizeof rhythm ? rhythm[n] * 1000L : RHY_END;
		n++;
		full = st >= 2;
		/* Vibe: rhythm while the melody plays (else insistent) */
		rhy = beat && cat == TC_ALARM && vib >= 0 && spk >= 0
		      && full && !single;
		v = vol;			/* a fifth of vol up to vol */
		if (ramp && t < 3 * stage) {
			v = vol / 5 + (int) ((vol - vol / 5) * t / (3 * stage));
			v = v / 5 * 5;
			if (v < 1) v = 1;
		}
		/* The other outputs: with the sound from stage 3 (steady:
		 * at once), without it from the start. */
		other = !(flags & NF_SOUND) || st >= 3;
		if (other && (flags & NF_LED) && !led_on) {
			led(cat == TC_ALARM ? "fast #ff0000\n"
					    : "pulse #0000ff\n");
			led_on = 1;
		}
		if (cat == TC_ALARM) {
			if (!rhy) { on = vib_due(vib, t, &vnext); FLASH(on); }
		} else if (other && vib >= 0) {
			q = 200;
			vb[0] = '0' + q / 100;
			vb[1] = '0' + q / 10 % 10;
			vb[2] = '0' + q % 10;
			(void) write(vib, vb, 3);	/* ends by itself */
		}
		/* The light on at every ring: a write restarts its idle
		 * timeout, so no OK goes to waking it (#196). */
		if (!sync && (shown || (other && (flags & NF_SCREEN)))) {
			if (bl >= 0) {
				bl_lit = -1;
				screen(1);
			} else gui_backlight(255);
		}
		if (!sync && other && (flags & NF_SCREEN) && bl >= 0)
			scr_off = start + SCR_MS;
		/* The sound, in pieces with a look at the buttons between. */
		pos = 0;			/* ms into the melody */
		phz = 0;
		vhave = rhy && nvt > 0 && vt_next(0, &vat, &vlen);
		for (i = 0; spk >= 0 && key == 0
		     && (d = rnote(full, single, &i, &hz)) != 0; i++) {
			dn = d;			/* the note's ms (chord: in) */
			/* no track: a pulse as a note starts (not a tie) */
			if (rhy && nvt == 0 && hz != 0 && hz != phz) {
				on = vib_beat(vib, d);
				FLASH(on);
			}
			phz = hz;
			while (d > 0 && key == 0 && spk >= 0) {
				/* the track's pulses due now; the piece ends
				 * at the next, so it starts with its note */
				while (vhave && vat <= pos) {
					on = vib_beat(vib, vlen);
					FLASH(on);
					vhave = vt_next(vat + 1, &vat, &vlen);
				}
				q = d < PIECE ? d : PIECE;
				if (vhave && vat - pos < q) q = vat - pos;
				sh = hz;	/* a chord: its pitch of now */
				if (cn > 1) {
					k = (int) ((dn - d) / cstep);
					sh = tune[4*(cst + k % cn)]
					     | tune[4*(cst + k % cn)+1] << 8;
					k = cstep - (int) ((dn - d) % cstep);
					if (k < q) q = k;
				}
				if (sync && scr_off >= 0) {	/* the flash's end */
					t = scr_off - ms_since(t0);
					if (t < 1) t = 1;
					if (t < q) q = t;
				}
				/* the volume first, every time: another
				 * program's close sets the default again */
				p[0] = p[1] = 0xFF;
				p[2] = v; p[3] = 0;
				p[4] = sh & 0xFF; p[5] = sh >> 8;
				p[6] = q & 0xFF; p[7] = q >> 8;
				if (sh == 0) {		/* a rest: wait */
					key = wait_key((int) q);
				} else if (write(spk, p, 8) == 8) {
					if (shown) key = key_now(&empty);
				} else if (errno == EIO || errno == EBUSY) {
					/* somebody else's sound (EBUSY: an
					 * infrared frame): the next piece
					 * tries again */
					key = wait_key((int) q);
				} else {
					close(spk);	/* gone: no sound */
					spk = -1;
				}
				d -= q;
				pos += q;
				if (cat == TC_ALARM && !rhy) {
					on = vib_due(vib, ms_since(t0), &vnext);
					FLASH(on);
				}
				if (scr_off >= 0 && ms_since(t0) >= scr_off) {
					screen(0);
					scr_off = -1;
				}
			}
		}
		/* Wait for a key until the next ring (from this one's start,
		 * never before the sound has ended), the screen flash off on
		 * the way. */
		t = ms_since(t0);
		if (start + per < t) per = t - start;
		while (key == 0 && (t = ms_since(t0)) < start + per
		       && t < ring_ms) {
			q = start + per;
			if (q > ring_ms) q = ring_ms;
			if (scr_off >= 0) {
				if (t >= scr_off) {
					screen(0);
					scr_off = -1;
				} else if (scr_off < q) q = scr_off;
			}
			if (cat == TC_ALARM && vib >= 0 && !rhy) {
				if ((on = vib_due(vib, t, &vnext)) > 0 && sync) {
					FLASH(on);
					if (scr_off < q) q = scr_off;
				}
				if (vnext < q) q = vnext;
			}
			if (q - t < 1) q = t + 1;
			key = wait_key((int) (q - t));
		}
	}
#undef FLASH
	if (led_on) led("off\n");
	if (spk >= 0) close(spk);
	if (vib >= 0) {
		(void) write(vib, "0", 1);
		close(vib);
	}
	return key;
}

/* A pattern with one "#rrggbb" colour scaled to led_pct, or "off". */
static void led(const char *pattern)
{
	static const char hex[] = "0123456789abcdef";
	char b[24], *c;
	int fd, i, v;

	strncpy(b, pattern, sizeof b - 1);
	b[sizeof b - 1] = 0;
	if ((c = strchr(b, '#')) != NULL && strlen(c) >= 7)
		for (i = 1; i < 7; i += 2) {
			v = (int) (strchr(hex, c[i]) - hex) * 16
				+ (int) (strchr(hex, c[i + 1]) - hex);
			v = (v * led_pct + 50) / 100;
			c[i] = hex[v >> 4];
			c[i + 1] = hex[v & 15];
		}
	if ((fd = open("/dev/led", O_WRONLY)) >= 0) {
		put(fd, b);
		close(fd);
	}
}

/* The text in lines of GUI_COLS, broken at spaces where it can be, each
 * line centred as the title is. */
static void wrap(const char *s, int y, int rows)
{
	char line[GUI_COLS + 1];
	int n, cut;

	while (*s != 0 && rows-- > 0) {
		n = strlen(s);
		if (n > GUI_COLS) {
			for (cut = GUI_COLS; cut > 0 && s[cut] != ' '; cut--) ;
			n = cut > 0 ? cut : GUI_COLS;
		}
		memcpy(line, s, n);
		line[n] = 0;
		gui_center(y, line, 0);
		y += 7;
		s += n;
		while (*s == ' ') s++;
	}
}

/* What a snooze timer keeps besides the text (set by main()). */
static char *o_tone, *o_log;
static int o_ring, o_ramp, o_step, o_single, o_vol;

static int snooze(const char *id, int min, int cat, int flags, int uid,
				const char *title, const char *text)
{
	struct app_timer t;
	char path[40];

	memset(&t, 0, sizeof t);
	if (o_tone != NULL && strlen(o_tone) < sizeof t.tone)
		strcpy(t.tone, o_tone);
	if (o_log != NULL) strcpy(t.log, o_log);
	t.ring = o_ring;
	t.ramp = o_ramp;
	t.step = o_step;
	t.vibe = beat;
	t.single = o_single;
	t.volume = o_vol;
	t.id[0] = '_';
	strncpy(t.id + (id[0] != '_'), id, APP_ID_MAX - 1);
	t.id[APP_ID_MAX] = 0;
	t.kind = TK_ONCE;
	t.at = time((time_t *) 0) + 60L * min;
	t.cat = cat;
	t.missed = 1;
	t.flags = flags & NF_OUT;
	t.snooze = min;
	t.days = 0x7F;
	strncpy(t.title, title, sizeof t.title - 1);
	strncpy(t.text, text, sizeof t.text - 1);
	if (timer_add(&t) < 0) return -1;
	if (uid >= 0 && getuid() == 0) {
		strcpy(path, APP_TIMERS "/");
		strcat(path, t.id);
		(void) chown(path, uid, 0);
	}
	return 0;
}

/* OK: one line "TIME ID" in the app's log, written as the timer's
 * owner (as root a link planted in the owner's directory must not make
 * us write elsewhere).  Called last: it drops root for good.  The group:
 * the app directory's when the owner made it, else nogroup (no
 * getpwuid(): its buffers would cost 0.8 KB of RAM). */
static void done(const char *app, const char *id, int uid, time_t now)
{
	char dir[48];
	struct stat st;
	gid_t gid = GID_NOGROUP;

	if (app == NULL) return;
	if (getuid() == 0 && uid > 0) {
		strcpy(dir, APP_DATA "/");
		strcat(dir, app);	/* app_id_ok(): at most 14 characters */
		if (stat(dir, &st) == 0 && st.st_uid == (uid_t) uid)
			gid = st.st_gid;
		if (setgid(gid) < 0 || setuid(uid) < 0
		    || getuid() != (uid_t) uid) return;
	}
	if (id[0] == '_') id++;			/* a snooze counts for it */
	if (app_log(app, id, now) < 0) put(2, "alert: cannot write the log\n");
}

int main(int argc, char **argv)
{
	char now_s[6], *id = NULL, *title, *text, *tone = NULL;
	char *logapp = NULL, *logid = NULL;
	struct tm *tm;
	time_t now = time((time_t *) 0);
	int i, cat = TC_INFO, flags = NF_ALL, min = 0, uid = -1, ringmin = 0;
	int fg = -1, k, r = 3, ramp = 0, step = 0, single = 0, saved = 0;
	long ring_ms;
	static unsigned char under[GUI_W * GUI_H / 8];	/* the old picture */

	for (i = 1; i < argc && argv[i][0] == '-'; i++) {
		if (strcmp(argv[i], "-c") == 0 && i + 1 < argc) {
			if ((cat = app_cat(argv[++i])) < 0) cat = TC_INFO;
		} else if (strcmp(argv[i], "-f") == 0 && i + 1 < argc) {
			flags = atoi(argv[++i]);
		} else if (strcmp(argv[i], "-z") == 0 && i + 2 < argc) {
			min = atoi(argv[++i]);
			id = argv[++i];
			if (min < 1 || min > 60 || !app_id_ok(id)) id = NULL;
		} else if (strcmp(argv[i], "-u") == 0 && i + 1 < argc) {
			uid = atoi(argv[++i]);
		} else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc) {
			tone = argv[++i];
		} else if (strcmp(argv[i], "-r") == 0 && i + 1 < argc) {
			ringmin = atoi(argv[++i]);
			if (ringmin < 1 || ringmin > 60) ringmin = 0;
		} else if (strcmp(argv[i], "-R") == 0) {
			ramp = 1;
		} else if (strcmp(argv[i], "-S") == 0 && i + 1 < argc) {
			step = atoi(argv[++i]);
			if (step < 5 || step > 120) step = 0;
		} else if (strcmp(argv[i], "-1") == 0) {
			single = 1;
		} else if (strcmp(argv[i], "-b") == 0) {
			beat = 1;
		} else if (strcmp(argv[i], "-v") == 0 && i + 1 < argc) {
			vol = atoi(argv[++i]);
			if (vol < 1 || vol > 100) vol = 100;
			o_vol = vol;
		} else if (strcmp(argv[i], "-l") == 0 && i + 2 < argc) {
			logapp = argv[++i];
			logid = argv[++i];
			if (!app_id_ok(logapp) || !app_id_ok(logid))
				logapp = NULL;
		} else break;
	}
	if (argc - i != 2) {
		put(2, "usage: alert [-c CATEGORY] [-f FLAGS] [-z MINUTES ID] "
		       "[-u UID] [-t TONE] [-r MINUTES] [-R] [-S SECONDS] "
		       "[-1] [-b] [-v VOLUME] [-l APP ID] TITLE TEXT\n");
		return 2;
	}
	title = argv[i];
	text = argv[i + 1];
	clean(title);
	clean(text);
	o_tone = tone;
	o_log = logapp;
	o_ring = ringmin;
	o_ramp = ramp;
	o_step = step;
	o_single = single;
	flags &= NF_OUT;
	tm = localtime(&now);
	if (cat == TC_ALARM) season = tune_season(tm->tm_mon + 1, tm->tm_mday);
	load_tune(tone, cat, uid);
	now_s[0] = '0' + tm->tm_hour / 10; now_s[1] = '0' + tm->tm_hour % 10;
	now_s[2] = ':';
	now_s[3] = '0' + tm->tm_min / 10; now_s[4] = '0' + tm->tm_min % 10;
	now_s[5] = 0;

	put(2, "alert: ");
	put(2, now_s);
	put(2, " ");
	put(2, app_cats[cat]);
	put(2, ": ");
	put(2, title);
	put(2, ": ");
	put(2, text);
	put(2, "\n");

	if (ringmin == 0) ringmin = cat == TC_ALARM ? 10 : 1;
	ring_ms = 60000L * ringmin;

	/* R7b.2: take the screen and the buttons from whoever has them; while
	 * another alert shows (EBUSY), wait for our turn, a second at a time,
	 * within our ring time.  The picture under us is read now and put
	 * back at the end, so the preempted app need not redraw.  No screen
	 * (no /dev/lcd): ring only.
	 * An alarm is never lost in that wait: it waits WAIT_S longer (a
	 * reminder of a minute, updask's question), then rings its full time;
	 * with the screen still taken it rings RING_BLIND without one, and
	 * not longer, because then no button stops it. */
	if ((fg = open("/dev/lcd", O_RDWR)) >= 0) {
		long most = ring_ms / 1000 - 1, was;

		if (cat == TC_ALARM) most += WAIT_S;
		while ((k = ioctl(fg, FGIOCPREEMPT, (void *) 0)) < 0
		       && errno == EBUSY && time((time_t *) 0) - now < most)
			sleep(1);
		was = (long) (time((time_t *) 0) - now);	/* timecheck: ok */
		shown = k == 0;
		if (shown && read(fg, (char *) under, sizeof under)
							== sizeof under)
			saved = 1;
		if (cat != TC_ALARM) ring_ms -= was * 1000L;
		else if (!shown && was > 1 && ring_ms > RING_BLIND)
			ring_ms = RING_BLIND;
	}
	if (shown && gui_open() == 0) {
		gui_title(title);
		/* the time in segment digits (16x24, the user's wish), as
		 * the desk clock; the text below it, three rows of it */
		gui_text_seg((GUI_W - 5 * 16) / 2, 9, now_s);
		wrap(text, 35, 3);
		gui_text(0, GUI_H - 6, id != NULL ? "Back:off OK:done ^/v:snooze"
						  : "Back:off  OK:done", 1);
		gui_flush();
	} else if (shown) {
		/* preempted but no screen to draw on: give the screen and the
		 * buttons back now, or the app under us (the launcher) stays
		 * frozen for the whole ring with its own picture showing (the
		 * user saw that, 2026-12-07); ring without showing */
		(void) ioctl(fg, FGIOCRELEASE, (void *) 0);
		shown = 0;
	}
	if (shown) btn = open("/dev/buttons", O_RDONLY | O_NONBLOCK);
	bl_save();				/* to set it back at the end */

	k = ring_ms < 1000 ? 0 : ring(flags, cat, ramp, single,
			(step ? step : STAGE_S) * 1000L, ring_ms, id != NULL);
	if (k & KEY_OK) r = 0;
	else if (k & KEY_BACK) r = 1;
	else if (k & (KEY_UP | KEY_DOWN))
		r = snooze(id, min, cat, flags, uid, title, text) == 0 ? 2 : 1;
	if (bl >= 0) {
		screen(-1);			/* as it was */
		close(bl);
	}
	if (btn >= 0) close(btn);
	if (shown) {
		if (!saved) {
			gui_clear();
			gui_flush();
		}
		gui_close();
		if (saved) {			/* the picture under the alert */
			lseek(fg, 0L, SEEK_SET);
			(void) write(fg, (char *) under, sizeof under);
		}
		(void) ioctl(fg, FGIOCRELEASE, (void *) 0);
	}
	if (fg >= 0) close(fg);
	if (r == 0) done(logapp, logid, uid, now);
	return r;
}
