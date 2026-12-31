/* synth.c - four voices of saw, sine, square and noise, mixed, with an
 * envelope, vibrato, a pitch drop and a second detuned oscillator per
 * instrument (synth.h).  Integer only: about 30 cycles a voice a sample.
 */
#include <string.h>
#include "synth.h"

#define WHOLE	192		/* ticks: 32nds, dots and triplets fit */

/* Phase steps of C8..B8 at SYN_RATE: Hz * 2^32 / 15625. */
static const uint32_t top[12] = {
	1150664000u, 1219086000u, 1291577000u, 1368378000u,
	1449746000u, 1535952000u, 1627285000u, 1724048000u,
	1826565000u, 1935178000u, 2050251000u, 2172165000u,
};

/* A quarter of a sine, 0..127. */
static const uint8_t quarter[65] = {
	0, 3, 6, 9, 12, 16, 19, 22, 25, 28, 31, 34, 37, 40, 43, 46, 49, 51,
	54, 57, 60, 63, 65, 68, 71, 73, 76, 78, 81, 83, 85, 88, 90, 92, 94,
	96, 98, 100, 102, 104, 106, 107, 109, 111, 112, 113, 115, 116, 117,
	118, 120, 121, 122, 122, 123, 124, 125, 125, 126, 126, 126, 127, 127,
	127, 127,
};

static int sine(uint32_t ph)
{
	unsigned i = ph >> 24, k = i & 63;
	int v = quarter[i & 64 ? 64 - k : k];

	return i & 128 ? -v : v;
}

/* MIDI-like number (C0 = 0) to a phase step. */
static uint32_t note_inc(int n)
{
	if (n < 0) n = 0;
	if (n > 107) n = 107;
	return top[n % 12] >> (8 - n / 12);
}

/*---------------------------------------------------------------------------*
 *				the text				     *
 *---------------------------------------------------------------------------*/
static int blank(int c) { return c == ' ' || c == '\t' || c == '\r' || c == '|'; }
static int ends(int c) { return c == 0 || c == '\n' || c == '#'; }

/* The next word of a line into w; 0 at the line's end.  A # starts a comment
 * only where a word would start: inside one it is a sharp (f#4). */
static int word(const char **pp, char *w, int size)
{
	const char *p = *pp;
	int n = 0;

	while (blank(*p)) p++;
	while (n ? !blank(*p) && *p != 0 && *p != '\n' : !ends(*p)) {
		if (n < size - 1) w[n++] = *p;
		p++;
	}
	w[n] = 0;
	*pp = p;
	return n > 0;
}

static const char *next_line(const char *p)
{
	while (*p != 0 && *p != '\n') p++;
	return *p ? p + 1 : p;
}

static int line_of(const char *text, const char *p)
{
	int n = 1;

	for (; text < p && *text; text++) n += *text == '\n';
	return n;
}

/* Digits at *p; -1 if none. */
static long number(const char **p)
{
	long n = -1;

	for (; **p >= '0' && **p <= '9'; (*p)++) {
		if (n < 0) n = 0;
		if (n < 100000) n = n * 10 + (**p - '0');
	}
	return n;
}

static int value(const char **pp, long lo, long hi, long *v)
{
	char w[12];
	const char *q = w;

	if (!word(pp, w, sizeof(w))) return -1;
	*v = number(&q);
	return *q || *v < lo || *v > hi ? -1 : 0;
}

/* The start of voice k's next line at or after p, past its "k:"; or NULL. */
static const char *voice_line(const char *p, int k)
{
	for (; *p; p = next_line(p)) {
		const char *q = p;

		while (blank(*q)) q++;
		if (*q == '1' + k && q[1] == ':') return q + 2;
	}
	return NULL;
}

static int find_inst(const struct syn *s, const char *name)
{
	int i;

	for (i = 0; i < s->ninst; i++)
		if (strcmp(s->inst[i].name, name) == 0) return i;
	return -1;
}

static const char *parse_inst(struct syn *s, const char *p)
{
	struct syn_inst *in;
	char w[SYN_NAME + 1];
	long x, y, z, t;

	if (s->ninst == SYN_INSTS) return "too many instruments";
	if (!word(&p, w, sizeof(w)) || strlen(w) >= SYN_NAME)
		return "inst: a name of up to 11 letters";
	if (find_inst(s, w) >= 0) return "inst: the name is taken";
	in = &s->inst[s->ninst];
	memset(in, 0, sizeof(*in));
	strcpy(in->name, w);
	in->a = 5;
	in->s = 100;
	in->r = 20;
	while (word(&p, w, sizeof(w))) {
		if (!strcmp(w, "env")) {
			if (value(&p, 0, 5000, &x) || value(&p, 0, 5000, &y) ||
			    value(&p, 0, 100, &z) || value(&p, 0, 5000, &t))
				return "env: attack decay sustain release";
			in->a = x, in->d = y, in->s = z, in->r = t;
		} else if (!strcmp(w, "vib")) {
			if (value(&p, 0, 200, &x) || value(&p, 1, 200, &y))
				return "vib: cents and rate in 0.1 Hz";
			in->vib_cents = x, in->vib_rate = y;
		} else if (!strcmp(w, "drop")) {
			if (value(&p, 1, 60, &x) || value(&p, 1, 5000, &y))
				return "drop: semitones and ms";
			in->drop = x, in->drop_ms = y;
		} else if (!strcmp(w, "detune")) {
			if (value(&p, 1, 100, &x)) return "detune: cents 1-100";
			in->detune = x;
		} else if (!strcmp(w, "buzz")) {
			if (value(&p, 1, 999, &x)) return "buzz: ms 1-999";
			in->buzz = x;
		} else {
			uint8_t *m = !strcmp(w, "saw") ? &in->saw :
				!strcmp(w, "sine") ? &in->sine :
				!strcmp(w, "square") ? &in->square :
				!strcmp(w, "noise") ? &in->noise : NULL;

			if (m == NULL) return "inst: unknown word";
			if (value(&p, 0, 100, &x)) return "a share is 0-100";
			*m = x;
		}
	}
	if (in->saw + in->sine + in->square + in->noise == 0)
		return "inst: give saw, sine, square or noise";
	s->ninst++;
	return NULL;
}

/* Note lengths after '/': "4", "8.", "8t", joined with '+'. */
static int length(const char **pp, unsigned *len, unsigned *dot)
{
	long n = number(pp);
	unsigned t;

	if (n < 1 || n > 32 || (n & (n - 1)) != 0) return -1;
	t = WHOLE / n;
	*len = n;
	*dot = 0;
	if (**pp == '.') t += t / 2, *dot = 1, (*pp)++;
	else if (**pp == 't') t = t * 2 / 3, *dot = 2, (*pp)++;
	return t;
}

/* The voice's next note or rest: 1, with the note number (-1 a rest) and
 * its ticks; 0 at the end of the voice; -1 an error (s->err, s->line). */
static int next_note(struct syn *s, int k, int *note, unsigned *ticks)
{
	static const int8_t semi[7] = { 9, 11, 0, 2, 4, 5, 7 };	/* a..g */
	struct syn_voice *v = &s->v[k];
	const char *e = "a note is like c5/8 or r/4", *q;
	char w[24];
	unsigned len, dot;
	int i, t;

	for (;;) {
		if (v->p == NULL) return 0;
		if (!word(&v->p, w, sizeof(w))) {
			v->p = voice_line(next_line(v->p), k);
			continue;
		}
		q = w;
		if (*q == '@') {
			if ((i = find_inst(s, q + 1)) < 0) {
				e = "no such instrument";
				break;
			}
			v->inst = i;
			continue;
		}
		if (*q == 'v') {
			long n;

			q++;
			n = number(&q);
			if (n < 0 || n > 100 || *q) {
				e = "v: 0-100";
				break;
			}
			v->vol = n;
			continue;
		}
		if (*q == 'r') {
			*note = -1;
			q++;
		} else if (*q >= 'a' && *q <= 'g') {
			*note = semi[*q++ - 'a'];
			if (*q == '#') (*note)++, q++;
			else if (*q == 'b') (*note)--, q++;
			if (*q >= '0' && *q <= '8') v->octave = *q++ - '0';
			*note += 12 * v->octave;
		} else
			break;
		if (*q == '/') {
			q++;
			if ((t = length(&q, &len, &dot)) < 0) break;
			v->length = len, v->dots = dot;
			*ticks = t;
			while (*q == '+') {
				q++;
				if ((t = length(&q, &len, &dot)) < 0) break;
				*ticks += t;
			}
			if (t < 0) break;
		} else {
			*ticks = WHOLE / v->length;
			if (v->dots == 1) *ticks += *ticks / 2;
			else if (v->dots == 2) *ticks = *ticks * 2 / 3;
		}
		if (*q) break;
		return 1;
	}
	s->err = e;
	s->line = line_of(s->text, v->p);
	return -1;
}

static void rewind_voices(struct syn *s)
{
	int k;

	for (k = 0; k < SYN_VOICES; k++) {
		struct syn_voice *v = &s->v[k];

		memset(v, 0, sizeof(*v));
		v->p = voice_line(s->text, k);
		v->vol = 100;
		v->octave = 4;
		v->length = 4;
		v->noise = 0x1234567u * (k + 1);
	}
}

int syn_open(struct syn *s, const char *text)
{
	const char *p, *q;
	char w[12];
	long x;
	int k, note, r;
	unsigned t;

	memset(s, 0, sizeof(*s));
	s->text = text;
	s->tempo = 120;
	s->gain = 100;
	for (p = text; *p; p = next_line(p)) {
		s->line = line_of(text, p);
		q = p;
		if (!word(&q, w, sizeof(w))) continue;
		if (!strcmp(w, "tempo")) {
			if (value(&q, 20, 400, &x)) {
				s->err = "tempo: 20-400";
				return -1;
			}
			s->tempo = x;
		} else if (!strcmp(w, "gain")) {
			if (value(&q, 1, 400, &x)) {
				s->err = "gain: 1-400";
				return -1;
			}
			s->gain = x;
		} else if (!strcmp(w, "inst")) {
			if ((s->err = parse_inst(s, q)) != NULL) return -1;
		} else if (!(w[0] >= '1' && w[0] <= '4' && w[1] == ':')) {
			s->err = "unknown line";
			return -1;
		}
	}
	s->line = 0;
	if (s->ninst == 0) {
		s->err = "no instrument (inst NAME ...)";
		return -1;
	}
	/* samples a tick = SYN_RATE * 240 / (192 * tempo), 24.8 */
	s->spt = 5000000u / s->tempo;
	rewind_voices(s);
	for (k = 0; k < SYN_VOICES; k++)
		while ((r = next_note(s, k, &note, &t)) != 0)
			if (r < 0) return -1;
	rewind_voices(s);
	return 0;
}

/*---------------------------------------------------------------------------*
 *				the sound				     *
 *---------------------------------------------------------------------------*/
/* Samples from the song's start to a score position. */
static uint32_t samples(const struct syn *s, uint32_t ticks)
{
	return ticks * (s->spt >> 8) + (ticks * (s->spt & 255) >> 8);
}

static uint32_t ms(unsigned m) { return (uint32_t) m * SYN_RATE / 1000; }

/* The voice's next note; 0 when the voice is over. */
static int start(struct syn *s, int k)
{
	struct syn_voice *v = &s->v[k];
	const struct syn_inst *in;
	uint32_t from;
	int note;
	unsigned t;

	if (next_note(s, k, &note, &t) <= 0) return 0;
	in = &s->inst[v->inst];
	/* ends counted from the song's start, so the voices stay together */
	from = samples(s, v->ticks);
	v->ticks += t;
	v->len = samples(s, v->ticks) - from;
	v->pos = 0;
	v->rest = note < 0;
	if (!v->rest) {
		v->inc = note_inc(note);
		v->inc_end = note_inc(note - in->drop);
		v->ph = v->ph2 = 0;
		if (in->buzz > s->buzz) s->buzz = in->buzz;
	}
	return 1;
}

/* The envelope (0..256) at the voice's position. */
static unsigned envelope(const struct syn_inst *in, const struct syn_voice *v)
{
	uint32_t a = ms(in->a), d = ms(in->d), r = ms(in->r), t = v->pos, gate;
	unsigned sus = in->s * 256u / 100, level;

	gate = v->len > r ? v->len - r : v->len / 2;
	if (t > gate) t = gate;
	if (t < a) level = 256u * t / a;
	else if (t - a < d) level = 256 - (256 - sus) * (t - a) / d;
	else level = sus;
	if (v->pos > gate)
		level = level * (v->len - v->pos) / (v->len - gate);
	return level;
}

/* n samples (at most SYN_BLOCK, within the note) of one voice into mix. */
static void block(const struct syn_inst *in, struct syn_voice *v, int *mix,
								int n)
{
	int sum = in->saw + in->sine + in->square + in->noise;
	uint32_t inc = v->inc, inc2;
	int amp, i;

	/* 0..256 envelope, 0..100 volume, over the shares: 24.8 */
	amp = (int) (envelope(in, v) * v->vol / 100);
	if (in->drop_ms != 0) {
		uint32_t T = ms(in->drop_ms);

		inc = v->pos >= T ? v->inc_end :
				v->inc - (v->inc - v->inc_end) / T * v->pos;
	}
	if (in->vib_cents != 0) {
		/* one cent is inc * 38 / 65536 */
		/* 2^32 / (SYN_RATE * 10) a sample and 0.1 Hz */
		int w = sine(v->pos * in->vib_rate * 27488u);

		inc += (int32_t) ((inc >> 16) * in->vib_cents * 38) / 127 * w;
	}
	inc2 = inc + (inc >> 16) * in->detune * 38;
	for (i = 0; i < n; i++) {
		uint32_t old = v->ph;
		int x, y = 0;

		v->ph += inc;
		/* noise at 16 steps a cycle of the note: its pitch colours it */
		if ((old ^ v->ph) >> 28) {
			v->noise ^= v->noise << 13;
			v->noise ^= v->noise >> 17;
			v->noise ^= v->noise << 5;
			v->held = (int8_t) (v->noise >> 24);
		}
		x = in->saw * ((int) (v->ph >> 24) - 128)
		  + in->sine * sine(v->ph)
		  + in->square * (v->ph >> 31 ? -100 : 100)
		  + in->noise * v->held;
		if (in->detune != 0) {
			v->ph2 += inc2;
			y = in->saw * ((int) (v->ph2 >> 24) - 128)
			  + in->sine * sine(v->ph2)
			  + in->square * (v->ph2 >> 31 ? -100 : 100)
			  + in->noise * v->held;
			x = (x + y) / 2;
		}
		mix[i] += x / sum * amp / 256;
	}
	v->pos += n;
}

int syn_render(struct syn *s, unsigned char *out, int n)
{
	int mix[SYN_BLOCK];
	int done = 0, k, i;

	s->buzz = 0;
	while (done < n) {
		int m = n - done < SYN_BLOCK ? n - done : SYN_BLOCK, most = 0;

		memset(mix, 0, sizeof(mix));
		for (k = 0; k < SYN_VOICES; k++) {
			struct syn_voice *v = &s->v[k];
			int at = 0;

			while (at < m) {
				int c;

				if (v->pos >= v->len && !start(s, k)) break;
				c = m - at;
				if ((uint32_t) c > v->len - v->pos)
					c = (int) (v->len - v->pos);
				if (v->rest) v->pos += c;
				else block(&s->inst[v->inst], v, mix + at, c);
				at += c;
			}
			if (at > most) most = at;
		}
		/* two voices at full level fill the range; more are clipped */
		for (i = 0; i < most; i++) {
			int x = 128 + mix[i] * s->gain / 200;

			out[done + i] = x < 0 ? 0 : x > 255 ? 255 : x;
		}
		done += most;
		if (most < m) break;
	}
	return done;
}
