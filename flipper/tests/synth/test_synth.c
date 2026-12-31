/* Host tests of src/lib/synth. */
#include <stdio.h>
#include <string.h>
#include "synth.h"

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s\n", what); fails++; } } while (0)

static struct syn s;
static unsigned char out[SYN_RATE * 8];

/* The whole song; its length in samples, -1 if refused. */
static long play(const char *text)
{
	long n = 0;
	int k;

	if (syn_open(&s, text) != 0) return -1;
	while ((k = syn_render(&s, out + n, 500)) > 0) n += k;
	return n;
}

/* Rising crossings of the middle in out[from..from+SYN_RATE/2], times 2. */
static int hertz(long from)
{
	long i;
	int n = 0;

	for (i = from + 1; i < from + SYN_RATE / 2; i++)
		n += out[i - 1] < 128 && out[i] >= 128;
	return n * 2;
}

static int peak(long from, long to)
{
	int p = 0;

	for (; from < to; from++) {
		int d = out[from] - 128;

		if (d < 0) d = -d;
		if (d > p) p = d;
	}
	return p;
}

int main(void)
{
	const char *bad[] = {
		"", "1: c4", "inst a sine 0\n", "inst a sine 100\n1: h4",
		"inst a sine 100\n1: c4/3", "inst a sine 100\n1: @b c4",
		"inst a sine 100\ntempo 5\n", "inst a sine 100\n5: c4",
		"inst a sine 101\n", "inst a sine 100 env 1 2 3\n",
		"inst a sine 100\n1: c4/4+", "inst a sine 100\n1: v101",
	};
	unsigned i;
	long n;

	for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
		CHECK(play(bad[i]) == -1, bad[i]);
	play("inst a sine 100\n\n1: c4 h\n");
	CHECK(s.line == 3, "the error's line");

	/* a whole note at 120: 2 s */
	n = play("tempo 120\ninst a square 100\n1: a4/1\n");
	CHECK(n > SYN_RATE * 2 - 4 && n < SYN_RATE * 2 + 4, "length");
	CHECK(hertz(1000) >= 438 && hertz(1000) <= 442, "a4 is 440 Hz");
	CHECK(peak(1000, 2000) >= 45 && peak(1000, 2000) <= 66, "one voice");
	CHECK(peak(n - 4, n) < 12, "released at the end");

	/* triplets and ties keep the voices together */
	n = play("inst a saw 100\n1: c4/8t d4 e4 c4/4\n2: c3/4+4\n");
	CHECK(n > SYN_RATE - 4 && n < SYN_RATE + 4, "triplets");

	/* a sharp is not a comment: the note sounds, and the line goes on */
	n = play("inst a square 100\n1: r/4 f#4/2 c4/4 # c4/1\n");
	CHECK(n > SYN_RATE * 2 - 4 && n < SYN_RATE * 2 + 4, "a sharp");
	CHECK(hertz(SYN_RATE / 2 + 500) >= 366 && hertz(SYN_RATE / 2 + 500) <= 374, "f#4 is 370 Hz");

	/* a rest is silence; a longer voice sets the end */
	n = play("inst a sine 100\n1: r/4\n2: r/2\n");
	CHECK(n > SYN_RATE - 4 && peak(0, n) == 0, "rests");

	/* four voices and every feature, over two lines of one voice */
	n = play("gain 400\n"
		"inst a saw 100 sine 100 square 100 noise 100 detune 20\n"
		"inst b sine 100 env 1 200 0 10 drop 24 80 buzz 40\n"
		"inst c sine 100 vib 200 60\n"
		"1: @a b8/2 c0\n2: @b c3/4 c3 c3 c3\n3: @c c5/1\n"
		"4: @a c4/2\n4: e4/2\n");
	CHECK(n > SYN_RATE * 2 - 4, "four voices");

	/* far too loud is bent, never wrapped: a sine's half stays on its side */
	play("gain 400\ninst a sine 100 env 0 0 100 0\n1: a3/1\n2: a3/1\n3: a3/1\n4: a3/1\n");
	CHECK(hertz(1000) >= 216 && hertz(1000) <= 224, "loud, and still a3");
	CHECK(peak(1000, 5000) >= 115, "loud");

	/* noise is noise: many crossings */
	play("inst n noise 100\n1: a6/1\n");
	CHECK(hertz(1000) > 2000, "noise");

	printf("%s\n", fails ? "synth: FAILED" : "synth: ok");
	return fails != 0;
}
