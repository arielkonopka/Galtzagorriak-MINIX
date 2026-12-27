/* spioptest - the opcode lists of /dev/spi and /dev/spiprog
 * (src/kernel/arm/spiop.c), over all 256 opcodes: only the listed ones pass,
 * with exactly the listed lengths; chip erase and status register writes
 * (C7 60 01 31 11) never do; a page program may not run over its page. */
#include <errno.h>
#include <stdio.h>
#include <string.h>

typedef unsigned char u8_t;
#define PRIVATE static
#include "../../../src/kernel/arm/spiop.c"

static int fails;
static void check(int ok, const char *what)
{
	if (!ok) { fails++; printf("FAIL: %s\n", what); }
}

int main(void)
{
	static const struct { unsigned op; int len; } rd[] = {
		{ 0x9F, 1 }, { 0x5A, 5 }, { 0x05, 1 }, { 0x35, 1 }, { 0x15, 1 },
		{ 0x03, 4 }, { 0x0B, 5 }, { 0x13, 5 }, { 0x0C, 6 },
	};
	u8_t b[270];
	unsigned op, i;
	int n, ok;

	for (op = 0; op < 256; op++) {
		int want = 0;

		for (i = 0; i < sizeof rd / sizeof rd[0]; i++)
			if (rd[i].op == op) want = rd[i].len;
		check(spiop_rd(op) == want, "read list");
	}
	for (op = 0; op < 256; op++) {		/* nothing but the list is let through */
		int any = 0;

		memset(b, 0, sizeof b);
		b[0] = (u8_t) op;
		for (n = 1; n <= 261; n++)
			if (spiop_wr(b, n) == 0) any = 1;
		switch (op) {
		case 0x06: case 0x04: case 0x02: case 0x12: case 0x20: case 0x21:
		case 0xD8: case 0xDC:
			check(any, "listed program opcode passes");
			break;
		default:
			check(!any, "an unlisted opcode never passes");
			b[0] = (u8_t) op;
			check(spiop_wr(b, 4) == EPERM, "EPERM, not EINVAL");
		}
	}
	for (op = 0; op < 256; op++) {		/* a read opcode is no program */
		b[0] = (u8_t) op;
		if (spiop_rd(op) != 0 && op != 0x02 && op != 0x12)
			check(spiop_wr(b, spiop_rd(op)) == EPERM, "read op refused for programming");
	}
	memset(b, 0, sizeof b);
	b[0] = 0x06; check(spiop_wr(b, 1) == 0 && spiop_wr(b, 2) == EINVAL, "06");
	b[0] = 0x04; check(spiop_wr(b, 1) == 0 && spiop_wr(b, 0) == EINVAL, "04");
	b[0] = 0x20; check(spiop_wr(b, 4) == 0 && spiop_wr(b, 5) == EINVAL
			&& spiop_wr(b, 3) == EINVAL, "20 takes 4 bytes");
	b[0] = 0x21; check(spiop_wr(b, 5) == 0 && spiop_wr(b, 4) == EINVAL, "21");
	b[0] = 0xD8; check(spiop_wr(b, 4) == 0 && spiop_wr(b, 5) == EINVAL, "D8");
	b[0] = 0xDC; check(spiop_wr(b, 5) == 0 && spiop_wr(b, 4) == EINVAL, "DC");
	b[0] = 0x02;
	check(spiop_wr(b, 4) == EINVAL, "02 needs data");
	check(spiop_wr(b, 5) == 0, "02, one byte");
	check(spiop_wr(b, 260) == 0, "02, a whole page");
	check(spiop_wr(b, 261) == EINVAL, "02 with 257 data bytes");
	b[3] = 0x01; check(spiop_wr(b, 260) == EINVAL, "02 from 0x..01: over the page");
	ok = spiop_wr(b, 4 + 255) == 0;
	check(ok, "02 from 0x..01: 255 bytes end at the page's end");
	b[3] = 0xFF; check(spiop_wr(b, 5) == 0 && spiop_wr(b, 6) == EINVAL,
		"02 from 0x..FF: one byte only");
	b[0] = 0x12; b[3] = 0; b[4] = 0;
	check(spiop_wr(b, 5) == EINVAL, "12 needs data");
	check(spiop_wr(b, 6) == 0 && spiop_wr(b, 261) == 0, "12, 1 to 256 bytes");
	b[4] = 0x80; check(spiop_wr(b, 6 + 127) == 0 && spiop_wr(b, 6 + 128) == EINVAL,
		"12 from 0x..80: 128 bytes, not more");
	check(spiop_wr(b, 0) == EINVAL && spiop_wr(b, 262) == EINVAL, "length 0 and 262");
	b[0] = 0xC7; check(spiop_wr(b, 1) == EPERM, "chip erase C7 refused");
	b[0] = 0x60; check(spiop_wr(b, 1) == EPERM, "chip erase 60 refused");
	b[0] = 0x01; check(spiop_wr(b, 2) == EPERM, "write status 01 refused");
	b[0] = 0x31; check(spiop_wr(b, 2) == EPERM, "write status 31 refused");
	b[0] = 0x11; check(spiop_wr(b, 2) == EPERM, "write status 11 refused");
	printf(fails ? "spiop: %d FAILED\n" : "spiop: all passed\n", fails);
	return fails != 0;
}
