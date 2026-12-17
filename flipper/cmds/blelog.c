/* blelog - the BLE survey logger (the user's request 2026-11-28): logs every
 * advertisement the Bluetooth controller hears to a file on the card, in
 * the one documented format BLS1 (src/lib/blelog/blelog.h, docs/manual/
 * blelog.md), for a PC tool, the viewer and the pet's tasks.
 *
 *	blelog [-n SECS] [FILE]
 *		listen SECS seconds (default 600; 0: until it is killed) and
 *		write FILE; without FILE the lowest free
 *		/home/flipper/ble/BNNN.bls
 *
 * It never pairs and never connects.  The scan is the one BLE Devices uses
 * (ST's general discovery on CPU2): the header says level 1 (active: scan
 * responses are logged too).  Levels 0 (passive) and 2 (GATT service
 * listing) are in the format but not here yet.
 *
 * Buffered: a 512 byte buffer written when it is nearly full and every 5 s,
 * so the card is written in a few KB at a time and a power cut loses at most
 * the last 5 s; the program does no work beyond copying a report.  No
 * stdio, no malloc.  Exit status: 0, 1 an error (no Bluetooth, no file),
 * 2 usage.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/times.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "blelog.h"
#include "sbgatt.h"

#ifndef CLK_TCK
#define CLK_TCK	sysconf(_SC_CLK_TCK)
#endif

#define DIR_	"/home/flipper/ble"
#define FIFO	"/tmp/blehid"
#define BUF	512
#define FLUSH_MS 5000
#define EV_GAPEND 0x0407

static struct sbg g;
static unsigned char buf[BUF];
static int nbuf, out = -1;

static void say(const char *a, const char *b)
{
	(void) write(2, "blelog: ", 8);
	(void) write(2, a, strlen(a));
	if (b != NULL) (void) write(2, b, strlen(b));
	(void) write(2, "\n", 1);
}

static long now_ms(void)
{
	struct tms t;
	long k = (long) times(&t);

	return k / CLK_TCK * 1000 + k % CLK_TCK * 1000 / CLK_TCK;
}

static void flush(void)
{
	if (nbuf > 0 && write(out, buf, nbuf) != nbuf) say("write failed", 0);
	nbuf = 0;
}

static int openble(void)
{
	int t, fd, w;

	if ((w = open(FIFO, O_WRONLY | O_NONBLOCK)) >= 0) {	/* one reader */
		close(w);
		say("blehid runs: end it first", 0);
		return -1;
	}
	for (t = 0; (fd = open("/dev/ble", O_RDWR | O_NONBLOCK)) < 0; t++) {
		if (errno != EAGAIN || t == 60) {
			say("no Bluetooth stack: Settings > Bluetooth on", 0);
			return -1;
		}
		(void) poll((struct pollfd *) 0, 0, 50);
	}
	sbg_init(&g, fd, -1);
	return 0;
}

/* BNNN.bls, the lowest free number, in DIR_. */
static int newfile(void)
{
	char p[40];
	int i, fd;

	(void) mkdir(DIR_, 0755);
	for (i = 1; i < 1000; i++) {
		strcpy(p, DIR_ "/B000.bls");
		p[sizeof DIR_ + 1] = (char) ('0' + i / 100);
		p[sizeof DIR_ + 2] = (char) ('0' + i / 10 % 10);
		p[sizeof DIR_ + 3] = (char) ('0' + i % 10);
		if ((fd = open(p, O_WRONLY | O_CREAT | O_EXCL, 0644)) >= 0) {
			say("writing ", p);
			return fd;
		}
		if (errno != EEXIST) break;
	}
	return -1;
}

static const unsigned char go[6] = { 0x10, 0, 0x10, 0, 0, 0 };
static const unsigned char two = 2;

int main(int argc, char **argv)
{
	unsigned char pk[100], hdr[BL_HDR];
	long start, last, secs = 600, ms;
	long reports = 0;
	char *file = NULL;
	int i, r, n;

	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-n") == 0 && i + 1 < argc) secs = atol(argv[++i]);
		else if (argv[i][0] != '-' && file == NULL) file = argv[i];
		else {
			say("usage: blelog [-n SECS] [FILE]", 0);
			return 2;
		}
	}
	if (openble() < 0) return 1;
	out = file != NULL ? open(file, O_WRONLY | O_CREAT | O_EXCL, 0644) : newfile();
	if (out < 0) {
		say("cannot create the file", 0);
		return 1;
	}
	bl_header(hdr, 1, (uint32_t) time((time_t *) 0));
	(void) write(out, hdr, BL_HDR);
	if (sbg_cmd(&g, 0xFC97, go, 6, (unsigned char *) 0, 0) != 0) {
		say("the scan did not start: Bluetooth on?", 0);
		close(out);
		return 1;
	}
	start = last = now_ms();
	nbuf = bl_note(buf, BUF, 0, "start");
	for (;;) {
		ms = now_ms() - start;
		if (secs > 0 && ms >= secs * 1000) break;
		r = (int) read(g.fd, pk, sizeof pk);
		if (r < 3) {
			if (r < 0 && errno != EAGAIN && errno != EINTR) break;
			(void) poll((struct pollfd *) 0, 0, 20);
		} else if (pk[1] == 0x3E) {
			n = bl_from_hci(buf + nbuf, BUF - nbuf, pk, r, (uint32_t) ms);
			if (n > 0) reports++;
			nbuf += n;
		} else if (pk[1] == 0xFF && r >= 5 && (pk[3] | pk[4] << 8) == EV_GAPEND)
			(void) sbg_cmd(&g, 0xFC97, go, 6, (unsigned char *) 0, 0);
		if (nbuf > BUF - 80 || now_ms() - last >= FLUSH_MS) {
			flush();
			last = now_ms();
		}
	}
	(void) sbg_cmd(&g, 0xFC9D, &two, 1, (unsigned char *) 0, 0);
	nbuf += bl_note(buf + nbuf, BUF - nbuf, (uint32_t) (now_ms() - start), "stop");
	flush();
	close(out);
	say("done", 0);
	return 0;
}
