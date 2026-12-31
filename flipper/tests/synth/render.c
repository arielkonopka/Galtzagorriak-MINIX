/* render - a song of the synthesizer into a WAV file (8 bit, mono). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "synth.h"

static void le(FILE *f, unsigned long v, int n)
{
	while (n-- > 0) fputc(v & 255, f), v >>= 8;
}

int main(int argc, char **argv)
{
	static char text[65536];
	static unsigned char buf[512];
	static struct syn s;
	unsigned long total = 0;
	FILE *f, *o;
	size_t len;
	int n;

	if (argc != 3 || (f = fopen(argv[1], "r")) == NULL) {
		fprintf(stderr, "usage: render SONG OUT.wav\n");
		return 1;
	}
	len = fread(text, 1, sizeof(text) - 1, f);
	text[len] = 0;
	fclose(f);
	if (syn_open(&s, text) != 0) {
		fprintf(stderr, "%s:%d: %s\n", argv[1], s.line, s.err);
		return 1;
	}
	if ((o = fopen(argv[2], "wb")) == NULL) return 1;
	fwrite("RIFF\0\0\0\0WAVEfmt ", 1, 16, o);
	le(o, 16, 4), le(o, 1, 2), le(o, 1, 2), le(o, SYN_RATE, 4);
	le(o, SYN_RATE, 4), le(o, 1, 2), le(o, 8, 2);
	fwrite("data\0\0\0\0", 1, 8, o);
	while ((n = syn_render(&s, buf, sizeof(buf))) > 0) {
		fwrite(buf, 1, n, o);
		total += n;
	}
	if (fseek(o, 4, SEEK_SET) == 0) {
		le(o, 36 + total, 4);
		fseek(o, 40, SEEK_SET);
		le(o, total, 4);
	}
	fclose(o);
	printf("%s: %lu.%lu s\n", argv[1], total / SYN_RATE,
			total % SYN_RATE * 10 / SYN_RATE);
	return 0;
}
