/* beep - play notes on the Flipper's speaker (Galtzagorriak MINIX)
 *
 * Usage:	beep			a short beep (1 kHz, 100 ms)
 *		beep HZ MS [HZ MS]...	notes; HZ 0 is a rest
 *		beep -c			call for attention: three rising beeps
 *		beep -v VOL ...		the same at volume VOL, 0..100
 *		beep [-v VOL] -w FILE	a WAV file: PCM, 8 or 16 bit
 *
 * Uses /dev/speaker (kernel/arm/flipdev.c): 16-bit frequency and duration
 * per note, little endian; the write returns when the notes have played.
 * A note of 0xFFFF Hz sets the volume to its duration field.  Samples go
 * as <minix/speaker.h> says.
 */
#include <sys/types.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <minix/speaker.h>
#include "app.h"

#define RBUF	1024		/* of the file, at once */
#define WBUF	2048		/* one write: 0.13 s at SPK_PCM_RATE */

#define MAXN	64

static unsigned char buf[4 * MAXN];
static int n;

static void note(unsigned hz, unsigned ms)
{
	if (n == MAXN) return;
	buf[4*n] = hz & 0xFF;
	buf[4*n+1] = hz >> 8;
	buf[4*n+2] = ms & 0xFF;
	buf[4*n+3] = ms >> 8;
	n++;
}

/* The WAV file at path, converted to SPK_PCM_RATE as it is read. */
static int play_wav(int sp, const char *path)
{
	static unsigned char in[RBUF], out[4 + WBUF];
	static struct wav_cvt c;
	unsigned long left;
	int fd, have, n, made, used, total;

	if ((fd = open(path, O_RDONLY)) < 0) {
		perror(path);
		return 1;
	}
	have = read(fd, (char *) in, sizeof(in));
	if (have < 0 || wav_parse(in, have, &c.w) != 0 ||
	    c.w.data_off > (unsigned long) have) {
		fprintf(stderr, "beep: %s: not a PCM WAV file\n", path);
		return 1;
	}
	left = c.w.data_len;
	have -= (int) c.w.data_off;
	memmove(in, in + c.w.data_off, have);
	if ((unsigned long) have > left) have = (int) left;
	left -= have;
	out[0] = SPK_PCM & 0xFF;
	out[1] = SPK_PCM >> 8;
	out[2] = SPK_PCM_RATE & 0xFF;
	out[3] = SPK_PCM_RATE >> 8;
	do {
		/* one write's samples, then all of them at once */
		for (total = 0; total < WBUF; total += made) {
			n = sizeof(in) - have;
			if ((unsigned long) n > left) n = (int) left;
			if (n > 0 && (n = read(fd, (char *) in + have, n)) > 0) {
				have += n;
				left -= n;
			}
			made = wav_convert(&c, in, have, out + 4 + total,
					WBUF - total, SPK_PCM_RATE, &used);
			if (made < 0) {
				fprintf(stderr, "beep: %s: bad sample rate\n",
									path);
				return 1;
			}
			have -= used;
			memmove(in, in + used, have);
			if (made == 0 && used == 0) break;
		}
		if (total > 0 &&
		    write(sp, (char *) out, 4 + total) != 4 + total) {
			perror("beep");
			return 1;
		}
	} while (total == WBUF);
	close(fd);
	return 0;
}

int main(int argc, char **argv)
{
	int fd, i;

	if (argc >= 3 && strcmp(argv[1], "-v") == 0) {
		note(0xFFFF, (unsigned) atoi(argv[2]));	/* the volume */
		argv += 2;
		argc -= 2;
	}
	if (argc == 3 && strcmp(argv[1], "-w") == 0) {
		if ((fd = open("/dev/speaker", O_WRONLY)) < 0) {
			perror("beep: /dev/speaker");
			return 1;
		}
		if (n > 0 && write(fd, (char *) buf, 4 * n) != 4 * n) {
			perror("beep");
			return 1;
		}
		return play_wav(fd, argv[2]);
	}
	if (argc == 1) {
		note(1000, 100);
	} else if (argc == 2 && strcmp(argv[1], "-c") == 0) {
		for (i = 0; i < 3; i++) {
			note(1500, 120); note(2000, 120); note(2500, 200);
			note(0, 400);
		}
	} else if (argc % 2 == 1) {
		for (i = 1; i + 1 < argc; i += 2)
			note((unsigned) atoi(argv[i]), (unsigned) atoi(argv[i+1]));
	} else {
		fprintf(stderr, "Usage: beep [-v VOL] [-c | -w FILE | HZ MS [HZ MS]...]\n");
		return 1;
	}
	if ((fd = open("/dev/speaker", O_WRONLY)) < 0) {
		perror("beep: /dev/speaker");
		return 1;
	}
	if (write(fd, (char *) buf, 4 * n) != 4 * n) {
		perror("beep");
		return 1;
	}
	return 0;
}
