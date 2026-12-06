/* Host tests for sbgatt (make test): the GATT client against a scripted
 * controller on a socketpair (one packet a command or event, as /dev/ble). */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/socket.h>
#include "sbproto.h"
#include "sbgatt.h"

static int fails, checks;

#define CHECK(c, what) do { checks++; if (!(c)) { fails++; \
	printf("FAIL %s:%d %s\n", __FILE__, __LINE__, what); } } while (0)

static int ctl;				/* the test's end */

static void put(const unsigned char *b, int n)
{
	if (write(ctl, b, n) != n) printf("script write failed\n");
}

/* Command status (0x0F) for op */
static void status(unsigned op, int st)
{
	unsigned char e[7] = { 4, 0x0F, 4, (unsigned char) st, 1,
			       (unsigned char) op, (unsigned char) (op >> 8) };

	put(e, 7);
}

/* A vendor event: code, then the parameters */
static void vend(unsigned code, const unsigned char *p, int n)
{
	unsigned char e[100] = { 4, 0xFF, (unsigned char) (2 + n),
				 (unsigned char) code, (unsigned char) (code >> 8) };

	memcpy(e + 5, p, n);
	put(e, 5 + n);
}

/* An advertising report of one device */
static void adv(const char *name, int atype, const unsigned char *a, int rssi)
{
	unsigned char e[60] = { 4, 0x3E, 0, 2, 1, 0, 0 };
	int l = (int) strlen(name), n = 0;

	e[6] = (unsigned char) atype;
	memcpy(e + 7, a, 6);
	e[14] = (unsigned char) (l + 1);
	e[15] = 9;
	memcpy(e + 16, name, l);
	n = l + 2;
	e[13] = (unsigned char) n;
	e[14 + n] = (unsigned char) rssi;
	e[2] = (unsigned char) (12 + n);
	put(e, 15 + n);
}

/* What the client has written since: the packets, back to back. */
static int sent(unsigned char *b, int max)
{
	unsigned char t[100];
	int n = 0, r;

	while ((r = (int) read(ctl, t, sizeof t)) > 0 && n + r <= max) {
		memcpy(b + n, t, r);
		n += r;
	}
	return n;
}

static void hexu(const char *s, unsigned char *u)
{
	int i;

	for (i = 0; i < 16; i++) {
		while (*s == '-') s++;
		sscanf(s, "%2hhx", &u[i]);
		s += 2;
	}
}

static int got_n, got_h;
static unsigned char got[20];

static void onnotify(void *ctx, unsigned h, const unsigned char *d, int n)
{
	(void) ctx;
	got_h = (int) h;
	got_n = n;
	memcpy(got, d, n);
}

int main(void)
{
	int sv[2], cn[2];
	struct sbg g;
	struct sbg_dev d[SBG_MAXDEV];
	unsigned char b[200], u[16], rd[20];
	static const unsigned char a1[6] = { 1, 2, 3, 4, 5, 6 },
				   a2[6] = { 9, 8, 7, 6, 5, 4 };
	unsigned vh = 0;
	int n;

	socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sv);
	fcntl(sv[0], F_SETFL, O_NONBLOCK);
	fcntl(sv[1], F_SETFL, O_NONBLOCK);
	ctl = sv[1];
	sbg_init(&g, sv[0], -1);
	g.notify = onnotify;

	/* adv parsing */
	adv("S&B VY123", 1, a1, -40);
	n = (int) read(sv[0], b, sizeof b);
	CHECK(sbg_adv(b, n, &d[0]) == 1 && d[0].model == SB_VENTY
	      && d[0].rssi == -40 && d[0].addr[0] == 1
	      && memcmp(d[0].addr + 1, a1, 6) == 0, "adv venty");
	adv("Headphones", 0, a2, -50);
	n = (int) read(sv[0], b, sizeof b);
	CHECK(sbg_adv(b, n, &d[1]) == 0, "adv other ignored");
	CHECK(sbg_adv(b, 5, &d[1]) == 0, "short report");

	/* scan: two devices, the first twice, a procedure end in between */
	status(0xFC97, 0);
	adv("S&B VY123", 1, a1, -60);
	adv("CRAFTY+", 0, a2, -70);
	adv("S&B VY123", 1, a1, -45);
	vend(0x0407, (const unsigned char *) "\x04\x00", 2);
	status(0xFC97, 0);	/* (the stop's answer comes after it: not here) */
	n = sbg_scan(&g, 300, d, SBG_MAXDEV);
	CHECK(n == 2, "scan found two");
	CHECK(d[0].model == SB_VENTY && d[0].rssi == -45, "newer reading");
	CHECK(d[1].model == SB_CRAFTY && d[1].addr[0] == 0, "crafty");
	n = sent(b, sizeof b);
	CHECK(n == 10 + 10 + 5 && b[0] == 1 && b[1] == 0x97 && b[2] == 0xFC
	      && b[10] == 1 && b[11] == 0x97 && b[20] == 1 && b[21] == 0x9D
	      && b[24] == 2, "scan commands");

	/* connect */
	status(0xFC9C, 0);
	{
		unsigned char e[4 + 3] = { 4, 0x3E, 4, 1 };

		e[4] = 0; e[5] = 0x40; e[6] = 0x00;
		put(e, 7);
	}
	CHECK(sbg_connect(&g, d[0].addr, 1000) == 0 && g.conn == 0x40, "connect");
	n = sent(b, sizeof b);
	CHECK(n == 28 && b[1] == 0x9C && b[2] == 0xFC && b[3] == 24
	      && b[8] == 1 && memcmp(b + 9, a1, 6) == 0 && b[15] == 0
	      && b[16] == 0x28 && b[18] == 0x3C, "connect command");

	/* find: the venty's one characteristic (value handle 0x0025) */
	hexu("00000001-5354-4f52-5a26-4249434b454c", u);
	status(0xFD16, 0);
	{
		/* AN5270 3.4.17: connection, attribute handle, length, value
		 * (properties, value handle, UUID); then the end of the range
		 * (Attribute Not Found from 0x0026 on), then complete */
		unsigned char p[2 + 2 + 1 + 21] = { 0x40, 0, 0x24, 0, 21, 0x1C,
						    0x25, 0 };

		vend(0x0C12, p, 2 + 2 + 1 + 21);
		vend(0x0C11, (const unsigned char *) "\x40\x00\x08\x26\x00\x0A", 6);
		vend(0x0C10, (const unsigned char *) "\x40\x00\x00", 3);
	}
	CHECK(sbg_find(&g, u, &vh) == 0 && vh == 0x25, "find");
	n = sent(b, sizeof b);
	CHECK(n == 27 && b[1] == 0x16 && b[2] == 0xFD && b[3] == 23
	      && b[4] == 0x40 && b[6] == 1 && b[8] == 0xFF && b[9] == 0xFF
	      && b[10] == 2 && b[11] == 0x4c && b[26] == 0x00, "find command");
	status(0xFD16, 0);
	vend(0x0C11, (const unsigned char *) "\x40\x00\x08\x01\x00\x0A", 6);
	vend(0x0C10, (const unsigned char *) "\x40\x00\x00", 3);
	vh = 0;
	CHECK(sbg_find(&g, u, &vh) == SBG_FAIL && vh == 0,
	      "find: Attribute Not Found and nothing found");
	sent(b, sizeof b);
	status(0xFD16, 0);
	vend(0x0C11, (const unsigned char *) "\x40\x00\x08\x01\x00\x05", 6);
	CHECK(sbg_find(&g, u, &vh) == SBG_FAIL, "find: another error fails");
	sent(b, sizeof b);
	status(0xFD16, 0);
	vend(0x0C10, (const unsigned char *) "\x40\x00\x00", 3);
	vh = 0;
	CHECK(sbg_find(&g, u, &vh) == SBG_FAIL && vh == 0, "find: none");
	sent(b, sizeof b);

	/* subscribe, write without and with response, read */
	status(0xFD21, 0);
	vend(0x0C10, (const unsigned char *) "\x40\x00\x00", 3);
	CHECK(sbg_subscribe(&g, 0x25) == 0, "subscribe");
	n = sent(b, sizeof b);
	CHECK(n == 11 && b[1] == 0x21 && b[2] == 0xFD && b[4] == 0x40
	      && b[6] == 0x26 && b[7] == 0 && b[8] == 2 && b[9] == 1
	      && b[10] == 0, "subscribe command");
	status(0xFD23, 0);
	memset(u, 0xAB, 16);
	CHECK(sbg_write(&g, 0x25, u, 16, 0) == 0, "write");
	n = sent(b, sizeof b);
	CHECK(n == 4 + 5 + 16 && b[1] == 0x23 && b[2] == 0xFD && b[3] == 21
	      && b[6] == 0x25 && b[8] == 16 && b[9] == 0xAB, "write command");
	status(0xFD23, 0x64);		/* no buffer: once more */
	status(0xFD23, 0);
	CHECK(sbg_write(&g, 0x25, u, 3, 0) == 0, "write retried");
	sent(b, sizeof b);
	status(0xFD23, 0x46);		/* any other error */
	CHECK(sbg_write(&g, 0x25, u, 3, 0) == SBG_FAIL, "write error");
	sent(b, sizeof b);
	CHECK(sbg_write(&g, 0x25, u, 21, 0) == SBG_FAIL, "write too long");
	status(0xFD1C, 0);
	vend(0x0C10, (const unsigned char *) "\x40\x00\x00", 3);
	CHECK(sbg_write(&g, 0x25, u, 2, 1) == 0, "write with response");
	n = sent(b, sizeof b);
	CHECK(b[1] == 0x1C && b[2] == 0xFD, "write with response opcode");

	status(0xFD18, 0);
	{
		unsigned char p[3 + 4] = { 0x40, 0, 4, 0x3A, 0x07, 0, 0 };

		vend(0x0C07, p, 7);
		vend(0x0C10, (const unsigned char *) "\x40\x00\x00", 3);
	}
	CHECK(sbg_read(&g, 0x30, rd, 20) == 4 && rd[0] == 0x3A && rd[1] == 7,
	      "read");
	n = sent(b, sizeof b);
	CHECK(n == 8 && b[1] == 0x18 && b[2] == 0xFD && b[6] == 0x30, "read command");
	status(0xFD18, 0);
	vend(0x0C10, (const unsigned char *) "\x40\x00\x00", 3);
	CHECK(sbg_read(&g, 0x30, rd, 20) == SBG_FAIL, "read: no value");
	sent(b, sizeof b);

	/* a notification, between and after */
	{
		/* AN5270 3.4.14: connection, attribute handle, length, value */
		unsigned char p[2 + 2 + 1 + 3] = { 0x40, 0, 0x25, 0, 3, 1, 2, 3 };
		unsigned char q[2 + 2 + 1 + 2] = { 0x40, 0, 0x25, 0, 2, 9, 9 };

		vend(0x0C0F, p, 8);
		vend(0x0C0F, q, 7);
	}
	CHECK(sbg_pump(&g, 100) == 1, "pump: link up");
	CHECK(got_h == 0x25 && got_n == 2 && got[0] == 9 && got[1] == 9,
	      "notification delivered");
	/* a notification while waiting for an answer is not lost */
	got_n = 0;
	status(0xFD18, 0);
	{
		unsigned char p[2 + 2 + 1 + 1] = { 0x40, 0, 0x25, 0, 1, 7 };

		vend(0x0C0F, p, 6);
	}
	{
		unsigned char p[3 + 2] = { 0x40, 0, 1, 0x55 };

		vend(0x0C07, p, 4);
	}
	vend(0x0C10, (const unsigned char *) "\x40\x00\x00", 3);
	CHECK(sbg_read(&g, 0x30, rd, 20) == 1 && rd[0] == 0x55 && got_n == 1
	      && got[0] == 7, "notification during a read");
	sent(b, sizeof b);

	/* the link ends: the controller says so */
	{
		unsigned char e[7] = { 4, 0x05, 4, 0, 0x40, 0x00, 0x08 };

		put(e, 7);
	}
	CHECK(sbg_pump(&g, 100) == 0 && g.conn == SBG_NOCONN, "link lost");
	CHECK(sbg_write(&g, 0x25, u, 2, 0) == SBG_FAIL, "no write without a link");
	CHECK(sbg_find(&g, u, &vh) == SBG_FAIL, "no find without a link");

	/* cancel: a key arrives while connecting */
	CHECK(pipe(cn) == 0, "pipe");
	fcntl(cn[0], F_SETFL, O_NONBLOCK);
	g.cancelfd = cn[0];
	status(0xFC9C, 0);
	status(0xFC9D, 0);
	CHECK(write(cn[1], "x", 1) == 1, "pipe");
	CHECK(sbg_connect(&g, d[0].addr, 2000) == SBG_CANCEL
	      && g.conn == SBG_NOCONN && g.cancelfd == cn[0], "connect cancelled");
	n = sent(b, sizeof b);
	CHECK(n >= 28 + 5 && b[28 + 1] == 0x9D && b[28 + 4] == 0x40,
	      "the attempt was stopped");

	printf("%d checks, %d failed\n", checks, fails);
	return fails != 0;
}
