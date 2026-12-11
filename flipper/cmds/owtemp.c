/* owtemp - read a 1-Wire thermometer (DS18B20, DS18S20, DS1822) on the
 * Flipper's 1-Wire line (Galtzagorriak MINIX)
 *
 * Usage:	owtemp [-v] [-w]
 *
 * Prints one line "temp=21.94" (degrees Celsius), the shape that
 * tools/nightpower.py --ambient-cmd reads, as dht(1) does.  The probe's
 * data wire goes to header pin 17 (1-Wire; the same line as the iButton
 * contacts), red to pin 9 (3.3 V), black to ground (pin 8, 11 or 18); see
 * docs/manual/devices.md.  One thermometer on the line: the commands use
 * SKIP ROM.  -v also prints the ROM and the scratchpad.  -w watches: the
 * part's name, then "17.43 C" every 2 s until killed (the iButton
 * app shows these lines when Read finds a thermometer); a failed reading
 * is a line too, and the watch goes on.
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

static int verbose;

static int why(char *s)
{
	fprintf(stderr, "owtemp: %s\n", s);
	return -1;
}

/* One reading: "temp=21.94" (watch: "21.94 C") on stdout.  0, or -1 with
 * why on stderr; the name of the part into *name when it answered. */
static int once(int watch, const char **name)
{
	struct ib_run q;
	unsigned char rom[8], sp[9];
	int i, fam;
	long t16;		/* sixteenths of a degree */

	/* READ ROM: which part answers */
	q.nop = 0;
	op(&q, IB_RESET);
	wbyte(&q, 0x33);
	for (i = 0; i < 8; i++) op(&q, IB_RBYTE);
	if (run(&q) < 0) return -1;
	if (q.out[0] == 0)
		return why("no answer (wiring on pin 17? power on pin 9?)");
	memcpy(rom, q.out + 1, 8);
	if (verbose) {
		printf("rom");
		for (i = 0; i < 8; i++) printf(" %02x", rom[i]);
		printf("\n");
	}
	if (ibd_crc8(rom, 7) != rom[7])
		return why("bad ROM checksum (two parts on the line?)");
	fam = rom[0];
	if (ibd_thermo(fam) == NULL)
		return why("not a thermometer (family code not 28, 10 or 22)");
	if (watch && *name != ibd_thermo(fam))	/* a (new) part: say which */
		printf("%s on pin 17\n", ibd_thermo(fam));
	*name = ibd_thermo(fam);

	/* CONVERT T, then wait the 12-bit conversion's 750 ms */
	q.nop = 0;
	op(&q, IB_RESET);
	wbyte(&q, 0xCC);
	wbyte(&q, 0x44);
	if (run(&q) < 0) return -1;
	if (q.out[0] == 0) return why("no answer");
	sleep(1);

	/* READ SCRATCHPAD */
	q.nop = 0;
	op(&q, IB_RESET);
	wbyte(&q, 0xCC);
	wbyte(&q, 0xBE);
	for (i = 0; i < 9; i++) op(&q, IB_RBYTE);
	if (run(&q) < 0) return -1;
	if (q.out[0] == 0) return why("no answer");
	memcpy(sp, q.out + 1, 9);
	if (verbose) {
		printf("scratchpad");
		for (i = 0; i < 9; i++) printf(" %02x", sp[i]);
		printf("\n");
	}
	if (ibd_crc8(sp, 8) != sp[8]) return why("bad checksum");

	t16 = (short) (sp[1] << 8 | sp[0]);
	if (fam == 0x10)	/* DS18S20: half degrees, COUNT_REMAIN finer */
		t16 = (t16 >> 1) * 16 - 4 + (16 - sp[6]);
	printf(watch ? "%s%ld.%02ld C\n" : "temp=%s%ld.%02ld\n",
		t16 < 0 ? "-" : "", labs(t16) / 16, labs(t16) % 16 * 100 / 16);
	return 0;
}

int main(int argc, char **argv)
{
	const char *name = NULL;
	int i, watch = 0;

	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-v") == 0) verbose = 1;
		else if (strcmp(argv[i], "-w") == 0) watch = 1;
		else {
			fprintf(stderr, "Usage: owtemp [-v] [-w]\n");
			return 1;
		}
	}
	if ((fd = open("/dev/ibutton", O_RDWR)) < 0) {
		perror("owtemp: /dev/ibutton");
		return 1;
	}
	if (!watch) return once(0, &name) < 0 ? 1 : 0;
	for (;;) {		/* until the app (or ^C) stops it */
		(void) once(1, &name);
		fflush(stdout);
		sleep(1);	/* with the conversion's 1 s: every 2 s */
	}
}
