/* owtemp - read a 1-Wire thermometer (DS18B20, DS18S20, DS1822) on the
 * Flipper's 1-Wire line (Galtzagorriak MINIX)
 *
 * Usage:	owtemp [-v]
 *
 * Prints one line "temp=21.94" (degrees Celsius), the shape that
 * tools/nightpower.py --ambient-cmd reads, as dht(1) does.  The probe's
 * data wire goes to header pin 17 (1-Wire; the same line as the iButton
 * contacts), red to pin 9 (3.3 V), black to ground (pin 8, 11 or 18); see
 * docs/manual/devices.md.  One thermometer on the line: the commands use
 * SKIP ROM.  -v also prints the ROM and the scratchpad.
 *
 * All 1-Wire slots are the kernel's (IBIOCRUN, <minix/ibutton.h>); the
 * conversion's 750 ms are a sleep here.  Exit 0 with a reading, 1 without.
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <minix/ibutton.h>
#include "ibkey.h"

static int fd;

static int run(struct ib_run *q)
{
	if (ioctl(fd, IBIOCRUN, q) != 0) {
		perror("owtemp: 1-Wire");
		return -1;
	}
	return 0;
}

static void op(struct ib_run *q, int o)
{
	q->op[q->nop++] = (unsigned char) o;
}

static void wbyte(struct ib_run *q, int b)
{
	op(q, IB_WBYTE);
	op(q, b);
}

static void fail(char *why)
{
	fprintf(stderr, "owtemp: %s\n", why);
	exit(1);
}

int main(int argc, char **argv)
{
	struct ib_run q;
	unsigned char rom[8], sp[9];
	int i, verbose = 0, fam;
	long t16;		/* sixteenths of a degree */

	if (argc == 2 && strcmp(argv[1], "-v") == 0) verbose = 1;
	else if (argc != 1) {
		fprintf(stderr, "Usage: owtemp [-v]\n");
		return 1;
	}
	if ((fd = open("/dev/ibutton", O_RDWR)) < 0) {
		perror("owtemp: /dev/ibutton");
		return 1;
	}

	/* READ ROM: which part answers */
	q.nop = 0;
	op(&q, IB_RESET);
	wbyte(&q, 0x33);
	for (i = 0; i < 8; i++) op(&q, IB_RBYTE);
	if (run(&q) < 0) return 1;
	if (q.out[0] == 0)
		fail("no answer (wiring on pin 17? power on pin 9?)");
	memcpy(rom, q.out + 1, 8);
	if (verbose) {
		printf("rom");
		for (i = 0; i < 8; i++) printf(" %02x", rom[i]);
		printf("\n");
	}
	if (ibd_crc8(rom, 7) != rom[7])
		fail("bad ROM checksum (two parts on the line?)");
	fam = rom[0];
	if (fam != 0x28 && fam != 0x10 && fam != 0x22)
		fail("not a thermometer (family code not 28, 10 or 22)");

	/* CONVERT T, then wait the 12-bit conversion's 750 ms */
	q.nop = 0;
	op(&q, IB_RESET);
	wbyte(&q, 0xCC);
	wbyte(&q, 0x44);
	if (run(&q) < 0) return 1;
	if (q.out[0] == 0) fail("no answer");
	sleep(1);

	/* READ SCRATCHPAD */
	q.nop = 0;
	op(&q, IB_RESET);
	wbyte(&q, 0xCC);
	wbyte(&q, 0xBE);
	for (i = 0; i < 9; i++) op(&q, IB_RBYTE);
	if (run(&q) < 0) return 1;
	if (q.out[0] == 0) fail("no answer");
	memcpy(sp, q.out + 1, 9);
	if (verbose) {
		printf("scratchpad");
		for (i = 0; i < 9; i++) printf(" %02x", sp[i]);
		printf("\n");
	}
	if (ibd_crc8(sp, 8) != sp[8]) fail("bad checksum");

	t16 = (short) (sp[1] << 8 | sp[0]);
	if (fam == 0x10)	/* DS18S20: half degrees, COUNT_REMAIN finer */
		t16 = (t16 >> 1) * 16 - 4 + (16 - sp[6]);
	printf("temp=%s%ld.%02ld\n", t16 < 0 ? "-" : "",
		labs(t16) / 16, labs(t16) % 16 * 100 / 16);
	return 0;
}
