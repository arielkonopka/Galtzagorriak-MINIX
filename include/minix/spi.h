/* <minix/spi.h> - /dev/spi and /dev/spiprog, an SPI master on the Flipper's
 * GPIO header for 25xx flash chips (Galtzagorriak MINIX).
 *
 * Header pins, as stock firmware's SPI flash app: 2 MOSI (PA7), 3 MISO
 * (PA6), 4 CS (PA4), 5 SCK (PB3), 9 3.3 V, 8 GND; the chip's WP and HOLD go
 * to 3.3 V.  3.3 V chips only: a 1.8 V chip needs an adapter.  The kernel
 * clocks the pins itself (no SPI1, so the CC1101 and the ST25R3916 are never
 * in the way); the opcodes below are all a chip is ever told.
 *
 * Both devices share one owner: open() takes the pins (EBUSY for another
 * process, or while /dev/gpio watches one of them), close of the last of the
 * two or exit puts them back to analog and releases chip select.  While a
 * process holds them, /dev/gpio is refused pins 0-3 (EBUSY) and the Flipper
 * stays out of Stop2.
 *
 * /dev/spi (root:gui 660): read only.  write(fd, op, n) keeps 1..SPI_OPMAX
 * bytes, an opcode on the list below with exactly its bytes (EPERM for any
 * other opcode, EINVAL for a wrong length); nothing is sent.  read(fd, buf,
 * n) is one whole transaction: CS low, the kept bytes, n bytes into buf, CS
 * high.  A read is cut to SPI_RDMAX bytes, and to what takes 10 ms at the
 * clock (the device task serves every device, so no transaction may hold it
 * longer): the count returned says how many came; the next read starts a new
 * transaction, so a dump reads in pieces, each with its own address.
 *	9F id; 5A SFDP (3-byte address and a dummy byte); 05 35 15 status
 *	03 read, 0B fast read (3-byte address, one dummy byte); 13 read, 0C
 *	fast read (4-byte address)
 *
 * /dev/spiprog (root:spiprog 660): write(fd, buf, n), 1..SPI_PROGMAX bytes,
 * is one whole transaction sent at once (CS low, all bytes, CS high):
 *	06 04 write enable, disable; 02 12 page program (12: 4-byte address),
 *	at most to the end of its 256-byte page (EINVAL: a chip wraps to the
 *	page's start and overwrites it); 20 21 erase 4 KB, D8 DC erase 64 KB
 *	(21 and DC: 4-byte address)
 * No chip erase (C7 60), no status register writes (01 31 11): EPERM.  The
 * program polls the status through /dev/spi until the chip is not busy.
 * A transaction that would take more than 10 ms at the clock is EINVAL
 * (a page program needs about 250 kHz).
 */
#ifndef _MINIX_SPI_H
#define _MINIX_SPI_H

#include <sys/ioctl.h>

#define SPI_OPMAX	8	/* bytes kept by a write to /dev/spi */
#define SPI_RDMAX	1024	/* bytes of one read */
#define SPI_PROGMAX	261	/* 4 or 5 header bytes and a 256-byte page */
#define SPI_KHZ_MAX	2000	/* the kernel's loop; more is cut to this */

/* SPIIOCCONF, on either device: the clock and the mode (0 or 3: EINVAL for
 * any other).  hz 0 is 1 MHz, the default; the clock is cut to 1 kHz ..
 * SPI_KHZ_MAX.  Stays until the pins are released. */
struct spi_conf {
	unsigned long hz;
	unsigned char mode;
};
#define SPIIOCCONF	_IOW('P', 1, struct spi_conf)

#endif /* _MINIX_SPI_H */
