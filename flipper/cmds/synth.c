/* synth - play a song on the piezo with four voices (Galtzagorriak MINIX)
 *
 * Usage:	synth [-v VOL] [-n] SONG
 *		-v	volume 0..100
 *		-n	without the vibration motor
 *
 * SONG is a file, or the name of one in /usr/share/synth (without .syn).
 * The format and the synthesizer are src/lib/synth; docs/manual/synth.md.
 * The samples go to /dev/speaker (<minix/speaker.h>).  An instrument's
 * "buzz" pulses /dev/vibro at its notes, for the bass the piezo lacks.
 */
#include <sys/types.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <minix/speaker.h>
#include "synth.h"

#define TEXT_MAX	12288		/* the longest song file */
#define CHUNK		240		/* samples a write: 8 ms, the kernel's
					 * ring; the next ones must be ready
					 * while its last half (4 ms) sounds */

static struct syn s;
static unsigned char out[4 + CHUNK];

static int fail(const char *what)
{
	perror(what);
	return 1;
}

int main(int argc, char **argv)
{
	int vol = -1, buzz = 1, fd, sp, mv = -1, len = 0, n;
	char path[64], ms[8], *text;
	const char *name;

	for (; argc > 1 && argv[1][0] == '-'; argc--, argv++) {
		if (strcmp(argv[1], "-n") == 0) buzz = 0;
		else if (strcmp(argv[1], "-v") == 0 && argc > 2) {
			vol = atoi(argv[2]);
			argc--, argv++;
		} else
			break;
	}
	if (argc != 2 || argv[1][0] == '-') {
		fprintf(stderr, "Usage: synth [-v VOL] [-n] SONG\n");
		return 1;
	}
	name = argv[1];
	if (strchr(name, '/') == NULL && access(name, R_OK) != 0 &&
	    strlen(name) < 32) {
		sprintf(path, "/usr/share/synth/%s.syn", name);
		name = path;
	}
	if ((text = malloc(TEXT_MAX + 1)) == NULL) return fail("synth");
	if ((fd = open(name, O_RDONLY)) < 0) return fail(argv[1]);
	while (len <= TEXT_MAX &&
	       (n = read(fd, text + len, TEXT_MAX + 1 - len)) > 0)
		len += n;
	close(fd);
	if (len > TEXT_MAX) {
		fprintf(stderr, "synth: %s: longer than %d bytes\n", name,
								TEXT_MAX);
		return 1;
	}
	text[len] = 0;
	if (syn_open(&s, text) != 0) {
		fprintf(stderr, "synth: %s: line %d: %s\n", name, s.line, s.err);
		return 1;
	}
	if ((sp = open("/dev/speaker", O_WRONLY)) < 0)
		return fail("synth: /dev/speaker");
	if (vol >= 0) {			/* the volume note */
		unsigned char v[4];

		v[0] = v[1] = 0xFF;
		v[2] = vol > 100 ? 100 : vol;
		v[3] = 0;
		if (write(sp, (char *) v, 4) != 4) return fail("synth");
	}
	if (buzz) mv = open("/dev/vibro", O_WRONLY);
	out[0] = SPK_PCM & 0xFF;
	out[1] = SPK_PCM >> 8;
	out[2] = SYN_RATE & 0xFF;
	out[3] = SYN_RATE >> 8;
	while ((n = syn_render(&s, out + 4, CHUNK)) > 0) {
		if (s.buzz != 0 && mv >= 0) {
			sprintf(ms, "%u", s.buzz);	/* on for that long */
			(void) write(mv, ms, strlen(ms));
		}
		if (write(sp, (char *) out, 4 + n) != 4 + n)
			return fail("synth");
	}
	return 0;
}
