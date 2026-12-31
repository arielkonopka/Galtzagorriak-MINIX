/* tempui - the temperature on the desk clock's title bar.
 *
 * temp_now() gives, from the first source that answers:
 *	"23.4C 45%"	an AM2301 (DHT21, DHT22), data wire on header pin 2
 *	"23.4C"		a 1-Wire thermometer (DS18B20; DS18S20, DS1920, DS1822)
 *			on the 1-Wire line (header pin 17, the iButton contacts)
 *	"BAT 27.5C"	the battery, from the fuel gauge
 * else "".  Read once a minute, with the clock's redraw.  A 1-Wire
 * conversion takes 750 ms and nothing here sleeps: it is started at one
 * drawing and read at the next, which temp_wait() asks for 2 s later.
 * Both reads are asked for politely (GPIO_DHT_FREE, IB_ALONE): the kernel
 * refuses them (EBUSY) while pin 2 is not off, or while another program has
 * the iButton contacts or the 125 kHz part.  Then it is the battery's turn,
 * and nobody else's work is disturbed.  A spoiled frame from
 * an AM2301 that did answer keeps the last reading for up to MISSES minutes,
 * so the bar does not jump between the room and the battery.
 * "Lock temp: off" of power.conf: nothing is read, "". */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <minix/gpio.h>
#include <minix/ibutton.h>
#include "dht.h"
#include "winsrv.h"

#define SENSOR_PIN	0	/* header pin 2 (PA7), gpio(1)'s order */
#define ANSWER_SEGS	10	/* fewer: no sensor, only the line rising */
#define MISSES		3
#define CONVERT_S	2	/* a conversion is read this much later */
#define STALE_S		10	/* one not read by then: started again */

static time_t due;		/* when to read the conversion, 0: none */
static time_t minute = -1;	/* the last one looked at */

/* v (tenths) as "-12.5" at p; the end. */
static char *tenths(char *p, int v)
{
	int w;

	if (v < 0) { *p++ = '-'; v = -v; }
	v %= 10000;
	for (w = 1000; w > 10 && v < w; w /= 10) ;
	for (; w >= 10; w /= 10) *p++ = (char) ('0' + v / w % 10);
	*p++ = '.';
	*p++ = (char) ('0' + v % 10);
	return p;
}

/* 1: s is the sensor's reading; 0: no sensor (or the pin is in use); -1: a
 * sensor, but a bad frame.  Not inlined: d is 192 B of stack. */
static __attribute__((noinline)) int sensor(char *s)
{
	struct gpio_dht d;
	struct dht_reading r;
	int fd, e, h;

	if ((fd = open("/dev/gpio", O_RDWR)) < 0) return 0;
	d.pin = SENSOR_PIN | GPIO_DHT_FREE;
	e = ioctl(fd, GPIOCDHT, (void *) &d);
	close(fd);
	if (e < 0) return 0;
	if (dht_decode(d.us, d.n, d.first, &r) != DHT_OK)
		return d.n < ANSWER_SEGS ? 0 : -1;
	s = tenths(s, r.temp_x10);
	*s++ = 'C';
	*s++ = ' ';
	h = (r.rh_x10 + 5) / 10;
	if (h >= 100) *s++ = '1';
	if (h >= 10) *s++ = (char) ('0' + h / 10 % 10);
	*s++ = (char) ('0' + h % 10);
	*s++ = '%';
	*s = 0;
	return 1;
}

/* The Dallas CRC-8 of n bytes. */
static int crc8(const unsigned char *b, int n)
{
	int c = 0, i, k;

	for (i = 0; i < n; i++)
		for (c ^= b[i], k = 0; k < 8; k++)
			c = c & 1 ? c >> 1 ^ 0x8C : c >> 1;
	return c;
}

/* One run on the 1-Wire line: reset, the bytes of cmd[0..ncmd-1], then nread
 * bytes into out.  1: a part answered. */
static int ow(int fd, const unsigned char *cmd, int ncmd, unsigned char *out,
	      int nread)
{
	struct ib_run q;
	int i;

	q.nop = 0;
	q.op[q.nop++] = IB_ALONE;
	q.op[q.nop++] = IB_RESET;
	for (i = 0; i < ncmd; i++) {
		q.op[q.nop++] = IB_WBYTE;
		q.op[q.nop++] = cmd[i];
	}
	for (i = 0; i < nread; i++) q.op[q.nop++] = IB_RBYTE;
	if (ioctl(fd, IBIOCRUN, &q) != 0 || q.out[0] == 0) return 0;
	memcpy(out, q.out + 1, (size_t) nread);
	return 1;
}

/* The 1-Wire thermometer.  s == NULL: start a conversion, 1 if a thermometer
 * took it.  Else read it into s, 1 on a good reading.  One part on the line
 * (SKIP ROM); the family code of READ ROM says whether it is a thermometer,
 * so a key on the contacts is left alone. */
static __attribute__((noinline)) int onewire(char *s)
{
	static const unsigned char rrom[1] = { 0x33 }, conv[2] = { 0xCC, 0x44 },
		rsp[2] = { 0xCC, 0xBE };
	unsigned char b[9];
	int fd, ok = 0, t;

	if ((fd = open("/dev/ibutton", O_RDWR)) < 0) return 0;
	if (ow(fd, rrom, 1, b, 8) && crc8(b, 7) == b[7]
	    && (b[0] == 0x28 || b[0] == 0x10 || b[0] == 0x22)) {
		t = b[0];
		if (s == NULL)
			ok = ow(fd, conv, 2, b, 0);
		else if (ow(fd, rsp, 2, b, 9) && crc8(b, 8) == b[8]) {
			int v = (short) (b[1] << 8 | b[0]);	/* 1/16 C */

			if (t == 0x10)	/* half degrees, COUNT_REMAIN finer */
				v = (v >> 1) * 16 - 4 + (16 - b[6]);
			if (v != 85 * 16) {	/* 85: nothing converted */
				s = tenths(s, v * 10 / 16);
				*s++ = 'C';
				*s = 0;
				ok = 1;
			}
		}
	}
	close(fd);
	return ok;
}

/* The fuel gauge's temperature (/dev/power, "temp=" in tenths), or "". */
static void battery(char *s)
{
	char line[96], *p;
	int fd, n;

	*s = 0;
	if ((fd = open("/dev/power", O_RDONLY)) < 0) return;
	n = (int) read(fd, line, sizeof line - 1);
	close(fd);
	if (n <= 0) return;
	line[n] = 0;
	if ((p = strstr(line, "temp=")) == NULL) return;
	strcpy(s, "BAT ");
	p = tenths(s + 4, atoi(p + 5));
	*p++ = 'C';
	*p = 0;
}

static int wanted(void)
{
	char b[160];
	int fd, n = 0;

	if ((fd = open("/etc/flipper/power.conf", O_RDONLY)) >= 0) {
		n = (int) read(fd, b, sizeof b - 1);
		close(fd);
	}
	b[n > 0 ? n : 0] = 0;
	return strstr(b, "Lock temp: off") == NULL;
}

void temp_fresh(void)
{
	due = 0;
	minute = -1;
}

const char *temp_now(time_t now)
{
	static char s[16];
	static unsigned char missed = MISSES;	/* MISSES: no AM2301 reading */
	char t[16];
	int got;

	if (due > now + CONVERT_S) temp_fresh();	/* the clock was set back */
	if (due != 0 && now >= due) {		/* the 1-Wire conversion */
		got = now < due + STALE_S;
		due = 0;
		if (!got)
			minute = -1;		/* old: all over again */
		else {
			if (onewire(t)) strcpy(s, t);
			else battery(s);
			return s;
		}
	}
	if (due != 0 || now / 60 == minute) return s;
	minute = now / 60;
	if (!wanted()) {
		s[0] = 0;
		missed = MISSES;
		return s;
	}
	got = sensor(t);
	if (got > 0) {
		strcpy(s, t);
		missed = 0;
		return s;
	}
	if (got < 0 && missed < MISSES) {
		missed++;			/* the last reading stays */
		return s;
	}
	missed = MISSES;
	if (onewire(NULL)) {			/* what is there stays */
		due = now + CONVERT_S;
		if (s[0] == 0) battery(s);
	} else
		battery(s);
	return s;
}

int temp_wait(time_t now)
{
	if (due == 0) return -1;
	return due > now && due <= now + CONVERT_S ? (int) (due - now) * 1000 : 0;
}
