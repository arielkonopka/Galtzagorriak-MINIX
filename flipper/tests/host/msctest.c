/* msctest.c - PC test of usbdrive's protocol (cmds/msc.c): Bulk-Only
 * Transport and the SCSI commands of a disk and a CD-ROM drive, first as
 * Linux and a BIOS ask them, then from a hostile host that sends anything.
 * Checked, under ASan/UBSan: no memory error; the image is never read or
 * written outside itself, never written when read-only; every command ends
 * with a status, and before it the host gets (or sends) exactly what it
 * asked for, or a short packet that ends the data.
 * Exit status: the number of failures.  Run: make -C tests/host run-msctest
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "msc.h"

#define IMG	(64 * 2048)

static int fails;
static long iter;
static uint8_t *image;
static struct msc m;

/* one command's traffic */
static uint8_t in[1 << 20];
static uint32_t want, got, taken;
static int dir_in, ended, ncsw, gone_after = -1, bad_read;
static uint8_t csw[13], outbyte;

static void fail(const char *why)
{
	if (fails++ < 20) printf("FAIL at step %ld: %s\n", iter, why);
}

static int t_send(void *ctx, const uint8_t *p, unsigned n, int end)
{
	(void) ctx;
	if (gone_after == 0) return -1;
	if (gone_after > 0) gone_after--;
	if (n == 0 || n > MSC_BUF) fail("odd send length");
	/* the status follows the data: 13 bytes, "USBS" */
	if (n == 13 && end && !memcmp(p, "USBS", 4)) {
		memcpy(csw, p, 13);
		ncsw++;
		return 0;
	}
	if (!dir_in) fail("data to a host that sends");
	if (ended) fail("data after the short packet");
	if (n > want - got) { fail("more data than asked for"); return 0; }
	if (got + n <= sizeof in) memcpy(in + got, p, n);
	got += n;
	if (end) {
		ended = 1;
		if (got == want && want % 64 == 0) fail("end after a full transfer");
	} else if (n % 64 != 0 && got != want)
		fail("a short piece in the middle is not marked");
	return 0;
}

static int t_recv(void *ctx, uint8_t *p, unsigned n)
{
	(void) ctx;
	if (gone_after == 0) return -1;
	if (gone_after > 0) gone_after--;
	if (dir_in) fail("reading from a host that does not send");
	if (n > want - taken) { fail("reading more than the host sends"); return -1; }
	memset(p, outbyte, n);
	taken += n;
	return 0;
}

static int t_read(void *ctx, uint32_t off, uint8_t *p, unsigned n)
{
	(void) ctx;
	if ((uint64_t) off + n > (uint64_t) m.blocks * MSC_BSIZE(&m))
		fail("read outside the image");
	if (bad_read) return -1;
	memcpy(p, image + off, n);
	return 0;
}

static int t_write(void *ctx, uint32_t off, const uint8_t *p, unsigned n)
{
	(void) ctx;
	if (m.ro) fail("write to a read-only image");
	if ((uint64_t) off + n > (uint64_t) m.blocks * MSC_BSIZE(&m)) {
		fail("write outside the image");
		return -1;
	}
	memcpy(image + off, p, n);
	return 0;
}

static const struct msc_io io = { t_send, t_recv, t_read, t_write };

static void put32le(uint8_t *p, uint32_t v)
{
	p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}

/* A command of the host; the status byte (-1: the host went). */
static int cmd(const uint8_t *cdb, int n, uint32_t len, int to_host)
{
	uint8_t cbw[31];
	int r;

	memset(cbw, 0, sizeof cbw);
	memcpy(cbw, "USBC", 4);
	put32le(cbw + 4, 0x11223344u + (uint32_t) iter);
	put32le(cbw + 8, len);
	cbw[12] = to_host ? 0x80 : 0;
	cbw[14] = (uint8_t) n;
	memcpy(cbw + 15, cdb, n);
	want = len;
	dir_in = to_host;
	got = taken = 0;
	ended = ncsw = 0;
	r = msc_command(&m, cbw, sizeof cbw);
	if (r < 0) return -1;
	if (ncsw != 1) { fail("not one status"); return -1; }
	if (memcmp(csw + 4, cbw + 4, 4)) fail("wrong tag");
	if (dir_in && want != 0 && got != want && !ended)
		fail("the data is neither complete nor ended");
	if (!dir_in && taken != want) fail("the host's data was not taken");
	if ((csw[8] | (uint32_t) csw[9] << 8 | (uint32_t) csw[10] << 16
	     | (uint32_t) csw[11] << 24) > want) fail("residue above the length");
	return csw[12];
}

static uint32_t residue(void)
{
	return csw[8] | (uint32_t) csw[9] << 8 | (uint32_t) csw[10] << 16
		| (uint32_t) csw[11] << 24;
}

static int rw10(int op, uint32_t lba, int count, uint32_t len)
{
	uint8_t c[10] = { 0 };

	c[0] = op;
	c[2] = lba >> 24; c[3] = lba >> 16; c[4] = lba >> 8; c[5] = lba;
	c[7] = count >> 8; c[8] = count;
	return cmd(c, 10, len, op == 0x28);
}

static void sense(int key, int asc, const char *what)
{
	static const uint8_t c[6] = { 0x03, 0, 0, 0, 18, 0 };

	if (cmd(c, 6, 18, 1) != 0 || got != 18 || in[2] != key || in[12] != asc)
		fail(what);
}

static void drive(int cd, int ro)
{
	m.cdrom = cd;
	m.ro = ro;
	m.blocks = IMG / MSC_BSIZE(&m);
	m.ejected = m.key = m.asc = 0;
}

static void asked(void)
{
	static const uint8_t inquiry[6] = { 0x12, 0, 0, 0, 36, 0 };
	static const uint8_t tur[6] = { 0 };
	static const uint8_t cap[10] = { 0x25 };
	static const uint8_t mode[6] = { 0x1A, 0, 0x3F, 0, 192, 0 };
	static const uint8_t eject[6] = { 0x1B, 0, 0, 0, 2, 0 };
	static const uint8_t toc[10] = { 0x43, 0, 0, 0, 0, 0, 1, 0, 20, 0 };
	static const uint8_t toc_msf[10] = { 0x43, 2, 0, 0, 0, 0, 0xAA, 0, 12, 0 };
	static const uint8_t conf[10] = { 0x46, 2, 0, 0, 0, 0, 0, 0, 8, 0 };
	static const uint8_t nosuch[6] = { 0xC0 };

	drive(0, 1);
	if (cmd(inquiry, 6, 36, 1) || got != 36 || in[0] != 0 || in[1] != 0x80)
		fail("inquiry");
	if (cmd(tur, 6, 0, 0)) fail("test unit ready");
	if (cmd(cap, 10, 8, 1) || got != 8 || in[3] != 255 || in[6] != 2)
		fail("capacity of the disk");
	if (cmd(mode, 6, 192, 1) || got != 4 || in[2] != 0x80 || residue() != 188)
		fail("mode sense: write protected");
	if (rw10(0x28, 2, 4, 2048) || got != 2048 || ended || residue()
	    || memcmp(in, image + 1024, 2048)) fail("read");
	if (rw10(0x28, 255, 1, 512) || got != 512) fail("read the last block");
	if (rw10(0x28, 255, 2, 1024) != 1) fail("read past the end");
	if (got != 1024 || residue() != 1024) fail("fill after a failed read");
	sense(5, 0x21, "sense: block out of range");
	sense(0, 0, "sense is cleared");
	if (rw10(0x28, 0xFFFFFFFFu, 2, 1024) != 1) fail("block number wraps");
	outbyte = 0xA5;
	if (rw10(0x2A, 1, 1, 512) != 1 || taken != 512 || residue() != 512)
		fail("write to a read-only disk");
	sense(7, 0x27, "sense: write protected");
	if (rw10(0x28, 0, 4, 512) != 2 || got != 512) fail("phase: host takes less");
	if (rw10(0x28, 0, 1, 4096) || got != 512 || !ended || residue() != 3584)
		fail("short read ends the data");
	if (cmd(toc, 10, 20, 1) != 1) fail("a disk has no TOC");
	sense(5, 0x20, "sense: no such command");
	if (cmd(nosuch, 6, 0, 0) != 1) fail("an unknown command");
	bad_read = 1;
	if (rw10(0x28, 0, 8, 4096) != 1 || got != 4096) fail("card error");
	bad_read = 0;
	sense(3, 0x11, "sense: read error");

	drive(0, 0);
	if (cmd(mode, 6, 192, 1) || in[2] != 0) fail("mode sense: writable");
	if (rw10(0x2A, 3, 5, 2560) || residue() || image[3 * 512] != 0xA5
	    || image[8 * 512 - 1] != 0xA5 || image[8 * 512] == 0xA5)
		fail("write");
	if (cmd(eject, 6, 0, 0) || !m.ejected) fail("eject");
	if (cmd(tur, 6, 0, 0) != 1) fail("no medium after the eject");
	sense(2, 0x3A, "sense: no medium");

	drive(1, 1);
	if (cmd(inquiry, 6, 36, 1) || in[0] != 5) fail("a CD-ROM drive");
	if (cmd(cap, 10, 8, 1) || in[3] != 63 || in[6] != 8) fail("CD capacity");
	if (rw10(0x28, 16, 1, 2048) || got != 2048
	    || memcmp(in, image + 16 * 2048, 2048)) fail("CD read");
	if (cmd(toc, 10, 20, 1) || got != 20 || in[1] != 18 || in[6] != 1
	    || in[14] != 0xAA || in[19] != 64) fail("TOC");
	if (cmd(toc_msf, 10, 12, 1) || got != 12 || in[9] != 0 || in[10] != 2
	    || in[11] != 64) fail("lead-out in MSF");
	if (cmd(conf, 10, 8, 1) || got != 8 || in[7] != 8) fail("configuration");

	/* the host goes in the middle */
	drive(0, 1);
	gone_after = 2;
	if (rw10(0x28, 0, 64, 32768) != -1) fail("a gone host is noticed");
	gone_after = -1;
}

static void hostile(long steps)
{
	static const uint8_t ops[] = { 0x00, 0x03, 0x12, 0x1A, 0x1B, 0x1E, 0x23,
		0x25, 0x28, 0xA8, 0x2A, 0xAA, 0x2F, 0x35, 0x43, 0x46, 0x4A, 0x5A };
	uint8_t c[16], cbw[31];
	long end = iter + steps;
	int i;

	for (; iter < end; iter++) {
		uint32_t len;

		if (rand() % 200 == 0) drive(rand() & 1, rand() & 1);
		for (i = 0; i < 16; i++) c[i] = rand() % 3 ? 0 : rand();
		c[0] = rand() % 8 ? ops[rand() % sizeof ops] : rand();
		if (rand() % 2) c[8] = rand() % 16;	/* small counts */
		if (rand() % 2) c[5] = rand() % 140;
		len = rand() % 3 == 0 ? 0 : rand() % 2 ? (rand() % 40) * 512
						       : rand() % 5000;
		outbyte = rand();
		bad_read = rand() % 50 == 0;
		cmd(c, 1 + rand() % 16, len, rand() & 1);

		/* and packets that are no command at all */
		for (i = 0; i < 31; i++) cbw[i] = rand();
		if (rand() & 1) memcpy(cbw, "USBC", 4);
		cbw[14] = rand() % 2 ? 0 : 17 + rand() % 200;
		ncsw = 0;
		if (msc_command(&m, cbw, rand() % 2 ? 31 : rand() % 32) != 0 || ncsw)
			fail("a bad packet was answered");
	}
}

int main(int argc, char **argv)
{
	long steps = argc > 1 ? atol(argv[1]) : 200000;
	int i;

	image = malloc(IMG);		/* its end is ASan's */
	for (i = 0; i < IMG; i++) image[i] = (uint8_t) (i * 7 + i / 512);
	m.io = &io;
	asked();
	srand(1);
	hostile(steps);
	printf("msctest: %ld commands, %d failures\n", iter, fails);
	free(image);
	return fails != 0;
}
