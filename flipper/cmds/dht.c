/* dht - read an AM2301 / DHT21 / DHT22 temperature and humidity sensor on
 * a header pin (Galtzagorriak MINIX, issue #358)
 *
 * Usage:	dht [-p PIN] [-v]
 *
 * Prints one line "temp=23.4 rh=45.1" (degrees Celsius, percent relative
 * humidity), the shape tools/nightpower.py --ambient-cmd dht reads.
 * PIN is the header pin of the sensor's data wire, 2 (default) or any of
 * gpio(1)'s pins (2 3 4 5 6 7 15 16, or pa7 ...).  The sensor takes 3.3 V
 * from pin 9 and ground from pin 18 (docs/manual/devices.md).
 *
 * The kernel times the answer (GPIOCDHT, <minix/gpio.h>); src/lib/dht
 * decodes it.  A bad frame (an interrupt spoiled a bit, the checksum) is
 * tried again, up to three times, 2 s apart as the sensor needs.  -v also
 * prints the segments of each try.  Exit 0 with a reading, 1 without.
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <minix/gpio.h>
#include "dht.h"

#define TRIES	3

static char *hdr[8] = { "2", "3", "4", "5", "6", "7", "15", "16" };
static char *port[8] = { "pa7", "pa6", "pa4", "pb3", "pb2", "pc3", "pc1", "pc0" };

static void usage(void)
{
	fprintf(stderr, "Usage: dht [-p PIN] [-v]\n"
		"  PIN: header pin 2 3 4 5 6 7 15 16, or pa7 pa6 pa4 pb3 pb2 "
		"pc3 pc1 pc0 (default 2)\n");
	exit(1);
}

static int lookup(char *s)
{
	int i;
	char lc[8];

	for (i = 0; s[i] != 0 && i < 7; i++)
		lc[i] = (s[i] >= 'A' && s[i] <= 'Z') ? s[i] - 'A' + 'a' : s[i];
	lc[i] = 0;
	for (i = 0; i < 8; i++)
		if (strcmp(hdr[i], lc) == 0 || strcmp(port[i], lc) == 0)
			return i;
	return -1;
}

static char *why(int e)
{
	switch (e) {
	case DHT_SHORT:		return "no answer (wiring? power on pin 9?)";
	case DHT_TIMING:	return "a pulse of the wrong length";
	case DHT_CHECKSUM:	return "bad checksum";
	}
	return "error";
}

int main(int argc, char **argv)
{
	struct gpio_dht d;
	struct dht_reading r;
	char line[24];
	int i, fd, pin = 0, verbose = 0, t, e = DHT_SHORT;

	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-p") == 0 && i + 1 < argc) {
			if ((pin = lookup(argv[++i])) < 0) usage();
		} else if (strcmp(argv[i], "-v") == 0) verbose = 1;
		else usage();
	}
	if ((fd = open("/dev/gpio", O_RDWR)) < 0) {
		perror("dht: /dev/gpio");
		return 1;
	}
	for (t = 0; t < TRIES; t++) {
		if (t > 0) sleep(2);
		d.pin = pin;
		if (ioctl(fd, GPIOCDHT, (void *) &d) < 0) {
			if (errno == EAGAIN && t + 1 < TRIES) continue;
			perror("dht");
			return 1;
		}
		if (verbose) {
			printf("try %d: %d segments, first %d:", t + 1, d.n,
				d.first);
			for (i = 0; i < d.n; i++) printf(" %u", d.us[i]);
			printf("\n");
		}
		if ((e = dht_decode(d.us, d.n, d.first, &r)) == DHT_OK) {
			dht_format(&r, line);
			printf("%s\n", line);
			return 0;
		}
		if (e == DHT_SHORT && d.n == 0) break;	/* no sensor at all */
	}
	fprintf(stderr, "dht: %s\n", why(e));
	return 1;
}
