/* tune.c - libapp: tunes for /dev/speaker (spec F.2, 7b.2): the built-in
 * tones and the user's RTTTL or Flipper Music Format (.fmf) files, turned
 * into the speaker's notes (4 bytes each: Hz, ms, 16-bit little endian;
 * 0 Hz is a rest).  No I/O: the host tests run this file as it is.
 *
 * RTTTL:	name:d=4,o=5,b=100:8e6,8p,c#.6,...
 * FMF:		Filetype: Flipper Music Format / Version: 0 / BPM: 120 /
 *		Duration: 8 / Octave: 5 / Notes: 8A#5., P, C6, ...
 * Chirp:	Chirp: sweep / A: 2100 / B: 4000 / Rate: 2 / Duty: 80 /
 *		Balance: 50 / Length: 2 (two tones in Hz, app.h)
 * A note in RTTTL or FMF: [duration]letter[#][.][octave][.]; letters a-g (h
 * is b), p is a rest.  A chord (the user's wish, 2026-12-07): pitches
 * joined by '+', "4c5+d#5+g5"; the alert plays it as an arpeggio, a=MS
 * in the RTTTL settings (FMF: Arpeggio: MS) a pitch, 5-100, default 25.  The tunes are short: the alert writes one
 * /dev/speaker block (TUNE_MAX notes) per ring, longer tunes are cut.
 */
#include <string.h>
#include "app.h"

/* The built-in tones, as RTTTL: the default of an alarm is "beep", of
 * the others "chime".  const: in flash. */
const char *const tune_names[] = {
	"beep", "chime", "rise", "classic", "gentle", "pips",
	"watch", "hourly", "jingle", "catch", "eggs", "game", "duel",
	"marsel", "saints", "ode", "elise", "bolero", "korob", "moon", "spy",
	"toccata", "rising", "chirp", NULL
};
static const char *const tune_text[] = {
	"beep:d=16,o=7,b=150:b6,p,b6,p,b6",		/* ~2 kHz x3 */
	"chime:d=8,o=6,b=180:g,4c7",
	"rise:d=16,o=5,b=160:c,e,g,c6,e6,g6,4c7",
	"classic:d=16,o=7,b=200:c,p,c,p,c,p,c,8p,c,p,c,p,c,p,c",
	"gentle:d=8,o=5,b=100:e,g,a,4b,p,a,4g",
	"pips:d=16,o=6,b=120:a,4p,a,4p,a,4p,4a6",
	/* 1980s digital watch, on the piezo's square wave (issue "radyjko z
	 * lat 80"): original little tunes in that style */
	"watch:d=16,o=6,b=170:c,e,g,c7,g,e,c,8p,c,e,g,c7,4p",
	"hourly:d=16,o=6,b=190:e,e,p,e,e,4p,g,g,p,g,g,4p,8c7",
	"jingle:d=8,o=6,b=150:e,g,4c7,g,e,4c,e,g,a,4g,p,f,a,4c7,a,f,4c,16e,16g,2c7",
	/* game blips in the style of the pocket LCD games of the 1980s and
	 * their eastern clones (catch the eggs, game over, the alarm race):
	 * original, square-wave, short */
	"catch:d=16,o=6,b=200:c,e,g,e,c,e,g,c7,4p",
	"eggs:d=16,o=6,b=210:g,p,g,p,e,p,e,p,c,p,c,4p,8g",
	"game:d=8,o=6,b=140:g,e,c,4p,e,c,a5,4p,2c5",
	"duel:d=16,o=6,b=240:a,e7,a,e7,a,e7,a,e7,4p,a,e7,a,e7,a,e7,a,e7",
	/* our own square-wave arrangements of public-domain tunes (first
	 * phrases, as alarm tones); "spy" is an original riff in a surf/spy
	 * style, not a copy of any film or TV theme */
	"marsel:d=8,o=5,b=150:16a4,16a4,a4,4d,4d,4e,4e,4a,4f#,p,d,d,c#,4b4,2g,e,c#,4d,8d.,16d,4d,8d.,16e,4f#,8f#.,16f#,4f#,g,f#,f#,e,4f#,4p,e,f#,4g,8g.,16g,4g,8a.,16g,4f#,8f#.,16f#,4f#,a,a,4a,f#,d,4a,f#,d,4a4,8a4.,16a4,4a4,8a4.,16a4,2e,4g,e,c#,2d",
	"saints:d=8,o=5,b=140:4c,4e,4f,2g,4c,4e,4f,2g,4c,4e,4f,g,e,4c,4e,2d",
	"ode:d=4,o=5,b=130:e,e,f,g,g,f,e,d,c,c,d,e,4e.,8d,2d",
	"elise:d=16,o=6,b=120:e,d#,e,d#,e,b5,d,c,4a5,p,c5,e5,a5,4b5,p,e5,g#5,b5,4c,p,e5,e,d#,e,d#,e,b5,d,c,4a5",
	/* Ravel, Bolero (public domain): the theme, bars 3 to 19 of the
	 * user's sheet (cello and piano; the cello's line, 3/4, in C, an
	 * octave up), a 32nd as the unit; a repeated note ends a 32nd early
	 * so the strokes can be heard; tempo 84 (the sheet: 72).  128 notes,
	 * the whole theme fits TUNE_MAX. */
	"bolero:d=4,o=5,b=84:4c.5,16b4,16c5,16d5,16c5,16b4,16a4,16c.5,32p,16c5,16a4,4c.5,16b4,16c5,16a4,16g4,16e4,16f4,2g4,16g4,16f4,16e4,16d4,16e4,16f4,16g4,16a4,4g.4,16g.4,32p,16g4,16a4,16b4,16a4,16g4,16f4,16e4,16d4,16e4,16d4,8c.4,16p,16c4,16d4,8e4,8f4,4d4,1g4,4p,4d.5,16d5,16c5,16b4,16a4,16b4,16c5,16d5,16c5,8b.4,16c5,16b4,16a4,16c5,16b4,16a4,8f4,32f4,32p,32f4,32p,32f4,32p,8f4,8a4,16c5,16a4,16b4,16g4,16f.4,32p,32f4,32p,32f4,32p,8f4,8a4,16b4,16g4,16a4,16f4,16d.4,32p,16d4,16c4,4d4,16d.4,32p,32d4,32p,32d4,32p,8d4,8f4,16a4,16f4,16g4,16e4,16d.4,32p,16d4,16c4,4d4,16d.4,32p,16d4,16c4,8d4,16e4,16f4,4g.4,16g.4,32p,16g4,16f4,16e4,16d4,8c4,2p",
	"korob:d=4,o=6,b=140:e,8b5,8c,d,8c,8b5,a5,8a5,8c,e,d,8c,8b5,4c.,8d,e,c,a5,4a5,2p",
	/* Beethoven, Moonlight Sonata (public domain): the triplet
	 * arpeggio, then the melody entering over it, a little faster
	 * than adagio */
	"moon:d=8,o=5,b=130:12g#4,12c#5,12e5,12g#4,12c#5,12e5,12g#4,12c#5,12e5,12g#4,12c#5,12e5,4g#5,12g#4,12c#5,12e5,4a5,12g#4,12c#5,12e5,4g#5,12g#4,12c#5,12e5,4b5,12g#4,12c#5,12e5,4g#5,12f#4,12a4,12d#5,4g#5,12e4,12g#4,12c#5,2c#6",
	"spy:d=8,o=5,b=150:a,c6,a,e,4a,p,g,b,g,d,4g,p,a,c6,e6,c6,a,4e6,2a",
	/* Bach, Toccata and Fugue in D minor (public domain), the opening
	 * motif as in the user's guitar sheet, E minor: the mordent and the
	 * held note, the run down, again an octave lower, then the run down
	 * the scale to the low E */
	"toccata:d=4,o=5,b=72:32b5,32a5,4b.5,16b5,16a5,16g5,16f#5,16e5,16d#5,2e5,8e.5,4p,32b4,32a4,4b.4,16b4,16a4,16g4,16f#4,16e4,16d#4,2e4,8e.4,4p,16e5,16d5,16c5,16b4,16a4,16g4,16f#4,16d#4,1e4",
	/* House of the Rising Sun (traditional): the melody of the trumpet
	 * line of the user's sheet (6/8), at concert pitch (C minor) an
	 * octave up, where the piezo is louder */
	"rising:d=4,o=5,b=144:4c.5,16c5,16p,8c5,8d5,4d#.5,16d#5,16p,8d#5,8f5,4g.5,4f5,16d#5,16p,8d#5,2c5,16c6,16p,4c6,16c6,16p,8c.6,16p,8c6,2a#5,8a#5,8c6,1g5,8g5,8c.6,16p,16c6,16p,2c6,8c6,8c5,16d#5,16p,2d#5,8f5,16g5,16p,4g5,4f5,16d#5,16p,8d#5,4c.5,8p,16g5,16p,8g5,4f.5,4d#5,8c5,4g4,16g4,16p,8g4,8a#4,2c.5",
	/* a synthetic alarm: fast chirps up and down the piezo's loudest
	 * range (2 to 4 kHz), each a sweep c7..b7..c7 */
	"chirp:d=32,o=7,b=200:c7,d7,e7,f7,g7,a7,b7,a7,g7,f7,e7,d7,c7,8p,c7,d7,e7,f7,g7,a7,b7,a7,g7,f7,e7,d7,c7,8p,c7,d7,e7,f7,g7,a7,b7,a7,g7,f7,e7,d7,c7,8p,c7,d7,e7,f7,g7,a7,b7,a7,g7,f7,e7,d7,c7,8p",
};

const char *tune_builtin(const char *name)
{
	int i;

	for (i = 0; tune_names[i] != NULL; i++)
		if (strcmp(name, tune_names[i]) == 0) return tune_text[i];
	if (strcmp(name, "troll") == 0)		/* removed 2026-12-06: its
						 * users get the Bolero */
		return tune_builtin("bolero");
	return NULL;
}

/* The vibro tracks of Vibe: rhythm (app.h): Bolero's snare, the two-bar
 * ostinato of the user's sheet (the piano's left hand): an eighth and a
 * triplet of sixteenths twice, then two eighths; again, then two
 * triplets. */
static const struct { const char *name, *track; } vibes[] = {
	{ "bolero", "bolerov:d=8,o=5,b=84:c,24c,24c,24c,c,24c,24c,24c,c,c,"
		    "c,24c,24c,24c,c,24c,24c,24c,24c,24c,24c,24c,24c,24c" },
};

const char *tune_vibe(const char *name)
{
	unsigned i;

	if (name == NULL) return NULL;
	if (strcmp(name, "troll") == 0) name = "bolero";  /* tune_builtin */
	for (i = 0; i < sizeof vibes / sizeof vibes[0]; i++)
		if (strcmp(name, vibes[i].name) == 0) return vibes[i].track;
	return NULL;
}

/* Jingle Bells (J. L. Pierpont, 1857; public domain): the 16 bars of the
 * user's sheet (trumpet in B flat and piano), the trumpet's line at
 * concert pitch (F major) an octave up, where the piezo is louder; 100 a
 * quarter; the last G held.  A repeated note ends a 32nd early. */
static const char bells[] =
	"bells:d=8,o=5,b=100:8c5,8a5,8g5,8f5,4c5,16c.5,32p,16c.5,32p"
	",8c5,8a5,8g5,8f5,4d5,16d.5,32p,16d.5,32p,8d5,8a#5,8a5,8g5"
	",4c6,16c.6,32p,8c6,8d6,8c6,8a#5,8g5,4a.5,16c.5,32p,8c5,8a5"
	",8g5,8f5,4c5,16c.5,32p,16c.5,32p,8c5,8a5,8g5,8f5,4d5,16d.5"
	",32p,16d.5,32p,8d5,8a#5,8a5,8g5,16c.6,32p,16c.6,32p,16c.6"
	",32p,8c6,8d6,8c6,8a#5,8g5,4f5,4c6,16a.5,32p,16a.5,32p,8a.5"
	",32a5,32p,16a.5,32p,16a.5,32p,8a.5,32a5,32p,8a5,8c6,8f.5"
	",16g5,4a5,4p,16a#.5,32p,16a#.5,32p,8a#5,32a#5,32p,32a#5,32p"
	",8a#5,16a.5,32p,16a.5,32p,32a5,32p,32a5,32p,8a5,16g.5,32p"
	",8g5,8a5,4g5,4c6,16a.5,32p,16a.5,32p,8a.5,32a5,32p,16a.5,32p"
	",16a.5,32p,8a.5,32a5,32p,8a5,8c6,8f.5,16g5,4a5,4p,16a#.5,32p"
	",16a#.5,32p,8a#5,32a#5,32p,32a#5,32p,8a#5,16a.5,32p,16a.5"
	",32p,32a5,32p,16a5,16c.6,32p,8c6,8a#5,8g5,8f.5,32f5,32p,2f5";

const char *tune_season(int mon, int mday)
{
	return mon == 12 && (mday == 6 || (mday >= 24 && mday <= 26))
		? bells : NULL;
}

/* C9 .. B9 in Hz, rounded; an octave o is this shifted right by 9 - o,
 * rounded: every note is the nearest whole Hz (the old C4 table shifted
 * left carried its rounding up, 2.4 cents at worst, and floored down) */
static const unsigned short c9[12] = {
	8372, 8870, 9397, 9956, 10548, 11175, 11840, 12544, 13290, 14080, 14917, 15804
};
static const signed char semi[7] = { 9, 11, 0, 2, 4, 5, 7 };	/* a..g */

static int lower(int c)
{
	return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}

static int isdig(int c)
{
	return c >= '0' && c <= '9';
}

/* A decimal number at *p (advanced); -1 if there is none. */
static int number(const char **p)
{
	int v = 0, any = 0;

	while (isdig(**p) && v < 10000) {
		v = v * 10 + *(*p)++ - '0';
		any = 1;
	}
	return any ? v : -1;
}

/* The notes from p up to the end of the line or string.  A chord is
 * pitches joined by '+' ("4c5+d#5+g5"): every pitch but the last is put
 * with TUNE_CHORD | arp (the arpeggio's step, ms) as its length, the
 * last with the chord's length; a chord that does not fit is left out
 * whole. */
static int notes(const char *p, int defd, int defo, int bpm, int arp,
					unsigned char *out, int max)
{
	int n = 0, d, o, l, s, dot, c0;
	unsigned long hz, ms;

	if (bpm < 1 || defd < 1 || defo < 0) return -1;
	if (arp < 5) arp = 5;
	if (arp > 100) arp = 100;
	while (n < max) {
		while (*p == ' ' || *p == '\t' || *p == ',') p++;
		if (*p == 0 || *p == '\n' || *p == '\r') break;
		if ((d = number(&p)) < 1) d = defd;
		dot = 0;
		c0 = n;				/* the chord's first */
		for (;;) {
			l = lower(*p++);
			if (l == 'h') l = 'b';
			if (l != 'p' && (l < 'a' || l > 'g')) return -1;
			s = l == 'p' ? -1 : semi[l - 'a'];
			if (*p == '#') {
				p++;
				if (s >= 0) s++;
			}
			if (*p == '.') { p++; dot = 1; }
			if ((o = number(&p)) < 0) o = defo;
			if (*p == '.') { p++; dot = 1; }
			while (*p != 0 && *p != ',' && *p != '\n' && *p != '+')
				p++;
			if (s == 12) { s = 0; o++; }		/* b# */
			if (o > 8) o = 8;
			hz = s < 0 ? 0 : ((unsigned long) c9[s]
				+ (1UL << (8 - o))) >> (9 - o);
			if (*p != '+') break;
			p++;
			if (s < 0) return -1;		/* no rest in a chord */
			if (n == max) return c0;	/* the chord does not fit */
			out[4*n] = hz & 0xFF; out[4*n+1] = hz >> 8;
			out[4*n+2] = arp & 0xFF;
			out[4*n+3] = (TUNE_CHORD | arp) >> 8;
			n++;
		}
		if (s < 0 && n > c0) return -1;
		if (n == max) return c0;
		ms = 240000UL / ((unsigned long) bpm * d);
		if (dot) ms += ms / 2;
		if (ms == 0) ms = 1;
		if (ms >= TUNE_CHORD) ms = TUNE_CHORD - 1;
		out[4*n] = hz & 0xFF; out[4*n+1] = hz >> 8;
		out[4*n+2] = ms & 0xFF; out[4*n+3] = ms >> 8;
		n++;
	}
	return n;
}

/* The value of "Key:" at the start of a line of an FMF text, or NULL. */
static const char *fmf_key(const char *src, const char *key)
{
	int l = strlen(key);
	const char *p = src;

	while (p != NULL && *p != 0) {
		if (strncmp(p, key, l) == 0 && p[l] == ':') {
			p += l + 1;
			while (*p == ' ' || *p == '\t') p++;
			return p;
		}
		if ((p = strchr(p, '\n')) != NULL) p++;
	}
	return NULL;
}

/* ---- own chirps (user's idea, #480): two tones in Hz, not notes ---- */

static int clamp(int v, int lo, int hi)
{
	return v < lo ? lo : v > hi ? hi : v;
}

static int put(unsigned char *out, int n, long hz, long ms)
{
	if (ms < 1) return n;
	if (ms > 65535) ms = 65535;
	out[4*n] = hz & 0xFF; out[4*n+1] = hz >> 8;
	out[4*n+2] = ms & 0xFF; out[4*n+3] = ms >> 8;
	return n + 1;
}

static void chirp_fix(struct tune_chirp *c)
{
	c->a = (unsigned short) clamp(c->a, TC_HZMIN, TC_HZMAX);
	c->b = (unsigned short) clamp(c->b, TC_HZMIN, TC_HZMAX);
	c->shape = c->shape != 0;
	c->rate = (unsigned char) clamp(c->rate, 1, 20);
	c->duty = (unsigned char) clamp(c->duty, 10, 100);
	c->bal = (unsigned char) clamp(c->bal, 10, 90);
	c->len = (unsigned char) clamp(c->len, 1, 5);
}

/* One cycle: the sound (duty of it), A for bal of the sound and B for
 * the rest (jump), or a sweep A to B in bal of it and back to A (sweep),
 * then the silence.  As many cycles as rate * len and max allow. */
int tune_chirp(const struct tune_chirp *cp, unsigned char *out, int max)
{
	struct tune_chirp c = *cp;
	long per, snd, gap, up, dn, a, b;
	int cyc, k, steps = 2, su, sd, n = 0, i, j;

	chirp_fix(&c);
	per = 1000L / c.rate;
	snd = per * c.duty / 100;
	gap = per - snd;
	up = snd * c.bal / 100;
	dn = snd - up;
	a = c.a;
	b = c.b;
	cyc = c.rate * c.len;
	k = gap > 0;				/* the rest note */
	if (c.shape == 0) {			/* a sweep: steps of >= 10 ms */
		steps = max / cyc - k;
		if (steps > 24) steps = 24;
		if (steps > snd / 10) steps = (int) (snd / 10);
		if (steps < 2) steps = 2;
	}
	if (cyc * (steps + k) > max) cyc = max / (steps + k);
	su = steps * c.bal / 100;
	if (su < 1) su = 1;
	if (su > steps - 1) su = steps - 1;
	sd = steps - su;
	for (i = 0; i < cyc; i++) {
		if (c.shape != 0) {
			n = put(out, n, a, up);
			n = put(out, n, b, dn);
		} else {
			for (j = 0; j < su; j++)
				n = put(out, n, a + (b - a) * j / su,
					up * (j + 1) / su - up * j / su);
			for (j = 0; j < sd; j++)
				n = put(out, n, b + (a - b) * j / sd,
					dn * (j + 1) / sd - dn * j / sd);
		}
		n = put(out, n, 0, gap);
	}
	return n;
}

static int keynum(const char *src, const char *key, int def)
{
	const char *p = fmf_key(src, key);
	int v;

	return p != NULL && (v = number(&p)) >= 0 ? v : def;
}

void tune_chirp_read(struct tune_chirp *c, const char *src)
{
	const char *p = src != NULL ? fmf_key(src, "Chirp") : NULL;

	c->shape = p != NULL && lower(*p) == 'j';
	if (src == NULL) src = "";
	c->a = (unsigned short) keynum(src, "A", 2100);
	c->b = (unsigned short) keynum(src, "B", 4000);
	c->rate = (unsigned char) keynum(src, "Rate", 2);
	c->duty = (unsigned char) keynum(src, "Duty", 80);
	c->bal = (unsigned char) keynum(src, "Balance", 50);
	c->len = (unsigned char) keynum(src, "Length", 2);
	chirp_fix(c);
}

static char *dec(char *s, unsigned v)
{
	char t[6];
	int i = 0;

	do t[i++] = '0' + v % 10; while ((v /= 10) != 0 && i < 5);
	while (i > 0) *s++ = t[--i];
	return s;
}

int tune_chirp_text(char *buf, int size, const struct tune_chirp *cp)
{
	static const char *const k[6] = {
		"\nA: ", "\nB: ", "\nRate: ", "\nDuty: ", "\nBalance: ",
		"\nLength: "
	};
	struct tune_chirp c = *cp;
	unsigned v[6];
	char *s = buf;
	int i;

	if (size < 96) return -1;
	chirp_fix(&c);
	v[0] = c.a; v[1] = c.b; v[2] = c.rate; v[3] = c.duty; v[4] = c.bal;
	v[5] = c.len;
	strcpy(s, c.shape ? "Chirp: jump" : "Chirp: sweep");
	s += strlen(s);
	for (i = 0; i < 6; i++) {
		strcpy(s, k[i]);
		s = dec(s + strlen(s), v[i]);
	}
	*s++ = '\n';
	*s = 0;
	return (int) (s - buf);
}

int tune_parse(const char *src, unsigned char *out, int max)
{
	const char *p, *q;
	int d = 4, o = 6, b = 63, a = 25, v;

	if (fmf_key(src, "Chirp") != NULL) {
		struct tune_chirp c;

		tune_chirp_read(&c, src);
		return tune_chirp(&c, out, max);
	}
	if (fmf_key(src, "Notes") != NULL) {
		if ((p = fmf_key(src, "BPM")) != NULL) b = number(&p);
		if ((p = fmf_key(src, "Duration")) != NULL) d = number(&p);
		if ((p = fmf_key(src, "Octave")) != NULL) o = number(&p);
		if ((p = fmf_key(src, "Arpeggio")) != NULL) a = number(&p);
		return notes(fmf_key(src, "Notes"), d, o, b, a, out, max);
	}
	/* RTTTL: name, then d=,o=,b= settings, then the notes. */
	if ((p = strchr(src, ':')) == NULL || (q = strchr(p + 1, ':')) == NULL)
		return -1;
	for (p++; p < q; ) {
		int k = lower(*p);

		if (k == ' ' || k == ',') { p++; continue; }
		if (p[1] != '=') return -1;
		p += 2;
		v = number(&p);
		if (k == 'd') d = v;
		else if (k == 'o') o = v;
		else if (k == 'b') b = v;
		else if (k == 'a') a = v;	/* ours: the arpeggio's step */
		else return -1;
	}
	return notes(q + 1, d, o, b, a, out, max);
}
