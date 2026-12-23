/* spioptest - the opcode list of /dev/spi
 * (src/kernel/arm/spiop.c), over all 256 opcodes: only the listed ones pass,
 * each with exactly the listed length; nothing that erases, programs or
 * writes a status register is on it. */
#include <stdio.h>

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
	unsigned op, i;

	for (op = 0; op < 256; op++) {
		int want = 0;

		for (i = 0; i < sizeof rd / sizeof rd[0]; i++)
			if (rd[i].op == op) want = rd[i].len;
		check(spiop_rd(op) == want, "read list");
	}
	printf(fails ? "spiop: %d FAILED\n" : "spiop: all passed\n", fails);
	return fails != 0;
}
