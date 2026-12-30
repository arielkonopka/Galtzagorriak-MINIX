/* jtag - find the JTAG or SWD signals of unknown pads (Galtzagorriak MINIX)
 *
 * Usage:	jtag [PIN...]
 *
 * PIN is a header pin (2 3 4 5 6 7 15 16, or pa7 ... as in gpio) that is
 * wired to a pad; without any, all eight.  Only those pins are touched.
 * Ground is wired apart (pin 8, 11 or 18) and is not scanned.  Every order
 * of TCK, TMS and TDO is tried until a chip answers with an ID code, then
 * TDI is looked for; after that SWCLK and SWDIO.  At the end, and on
 * Ctrl-C, the pins are off (high impedance).
 *
 * The pins drive 3.3 V: see docs/manual/gpio.md before wiring.
 *
 * Lines are short: the GPIO app shows them on the screen.
 */
#include <sys/types.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "jtag.h"

static char *hdr[8] = { "2", "3", "4", "5", "6", "7", "15", "16" };
static char *port[8] = { "pa7", "pa6", "pa4", "pb3", "pb2", "pc3", "pc1", "pc0" };
static volatile int quit;

static void usage(void)
{
	fprintf(stderr, "Usage: jtag [PIN...]\n"
		"  PIN: header pin 2 3 4 5 6 7 15 16, or pa7 pa6 pa4 pb3 pb2 "
		"pc3 pc1 pc0\n");
	exit(1);
}

static void stop_it(int sig)
{
	(void) signal(sig, stop_it);
	quit = 1;
}

static int set(void *ctx, const unsigned char *p, int n)
{
	return write(*(int *) ctx, (char *) p, 2 * n) == 2 * n ? 0 : -1;
}

static int get(void *ctx, int pin)
{
	char lv[8];

	if (read(*(int *) ctx, lv, 8) != 8) return -1;
	return lv[pin] == '1';
}

static int stop(void *ctx)
{
	(void) ctx;
	return quit;
}

static void off(int fd, unsigned mask)
{
	unsigned char p[2];
	int i;

	for (i = 0; i < 8; i++)
		if (mask & (1u << i)) {
			p[0] = i;
			p[1] = JTAG_OFF;
			(void) write(fd, (char *) p, 2);
		}
}

int main(int argc, char **argv)
{
	struct jtag_io io;
	struct jtag_port j;
	struct swd_port s;
	unsigned mask = 0;
	int fd, i, k, n = 0, r, found = 0;

	for (i = 1; i < argc; i++) {
		for (k = 0; k < 8; k++)
			if (strcmp(argv[i], hdr[k]) == 0
			    || strcmp(argv[i], port[k]) == 0) break;
		if (k == 8) usage();
		mask |= 1u << k;
	}
	if (argc == 1) mask = 0xFF;
	for (k = 0; k < 8; k++)
		if (mask & (1u << k)) n++;
	if (n < 2) {
		fprintf(stderr, "jtag: two pins at least\n");
		return 1;
	}
	if ((fd = open("/dev/gpio", O_RDWR)) < 0) {
		perror("jtag: /dev/gpio");
		return 1;
	}
	(void) signal(SIGINT, stop_it);
	(void) signal(SIGTERM, stop_it);
	io.set = set;
	io.get = get;
	io.stop = stop;
	io.ctx = &fd;
	io.err = 0;

	r = 0;
	if (n >= 3) {
		printf("Scanning JTAG...\n");
		fflush(stdout);
		if ((r = jtag_scan(&io, mask, &j)) == 1) {
			found = 1;
			printf("TCK %s TMS %s TDO %s\n", hdr[j.tck],
				hdr[j.tms], hdr[j.tdo]);
			if (j.tdi >= 0)
				printf("TDI %s, chain of %d\n", hdr[j.tdi],
					j.devices);
			else
				printf("TDI not found\n");
			for (i = 0; i < j.nid && i < 2; i++)
				printf("ID %08lX mfr %03X\n", j.id[i],
					(unsigned) (j.id[i] >> 1) & 0x7FF);
		}
	}
	if (r == 0 && !found) {
		printf("Scanning SWD...\n");
		fflush(stdout);
		if ((r = swd_scan(&io, mask, &s)) == 1) {
			found = 1;
			printf("SWCLK %s SWDIO %s\n", hdr[s.clk], hdr[s.dio]);
			printf("ID %08lX\n", s.id);
		}
	}
	if (io.err) perror("jtag: /dev/gpio");
	off(fd, mask);
	close(fd);
	if (r < 0) return 1;
	if (!found) printf("Nothing answered\n");
	return found ? 0 : 1;
}
