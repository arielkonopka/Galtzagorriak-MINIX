/* spiop.c - the opcode list of /dev/spi (<minix/spi.h>).
 * Included by flipdev.c; no dependencies, so flipper/tests/spiop runs it on
 * the host.  A chip is told only what is on this list, with the exact
 * number of bytes each opcode takes, so reading a chip can never change it.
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
