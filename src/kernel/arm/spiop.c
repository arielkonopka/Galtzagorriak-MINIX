/* spiop.c - the opcode lists of /dev/spi and /dev/spiprog (<minix/spi.h>).
 * Included by flipdev.c; no dependencies, so flipper/tests/spiop runs it on
 * the host.  A chip is told only what is on these lists, with the exact
 * number of bytes each opcode takes: a read can never change a chip, and a
 * program can neither erase all of it nor write its status registers (which
 * can lock some chips for good).
 */

/* /dev/spi: the number of bytes the opcode takes before the data (opcode,
 * address, dummy bytes), or 0 if it is not on the list.  Three-byte
 * addresses: 03 read, 0B fast read (one dummy byte), 5A SFDP; 13 and 0C are
 * the same with four-byte ones. */
PRIVATE int spiop_rd(op)
unsigned op;
{
  switch (op) {
  case 0x9F:				/* JEDEC id */
  case 0x05: case 0x35: case 0x15:	/* status registers 1, 2, 3 */
	return(1);
  case 0x03: return(4);
  case 0x0B: case 0x13: case 0x5A: return(5);
  case 0x0C: return(6);
  }
  return(0);
}

/* /dev/spiprog: one whole transaction of n bytes: 0 to send it, EPERM if
 * the opcode is not on the list, EINVAL if its length is wrong.  A page
 * program that would run over the end of its 256-byte page is EINVAL too:
 * a chip wraps to the start of the page and overwrites what is there. */
PRIVATE int spiop_wr(b, n)
const u8_t *b;
int n;
{
  unsigned a, room;

  if (n < 1 || n > 261) return(EINVAL);
  switch (b[0]) {
  case 0x06: case 0x04: return(n == 1 ? 0 : EINVAL);	/* write enable, disable */
  case 0x20: case 0xD8: return(n == 4 ? 0 : EINVAL);	/* erase 4 KB, 64 KB */
  case 0x21: case 0xDC: return(n == 5 ? 0 : EINVAL);	/* the same, 4-byte */
  case 0x02:				/* page program */
	if (n < 5 || n > 260) return(EINVAL);
	a = b[3]; room = 256 - a; n -= 4;
	return(n <= (int) room ? 0 : EINVAL);
  case 0x12:				/* page program, 4-byte address */
	if (n < 6) return(EINVAL);
	a = b[4]; room = 256 - a; n -= 5;
	return(n <= (int) room ? 0 : EINVAL);
  }
  return(EPERM);
}
