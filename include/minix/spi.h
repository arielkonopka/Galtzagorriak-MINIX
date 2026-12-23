/* <minix/spi.h> - ioctls of /dev/spi, an SPI master on the Flipper's GPIO
 * header (Galtzagorriak MINIX).
 *
 * The four pins are the first four of /dev/gpio, bit-banged by the kernel
 * (the radios' SPI1 is not used, so Sub-GHz and NFC are never in the way):
 *
 *	header pin 2  PA7  MOSI (to the module's data in)
 *	header pin 3  PA6  MISO (from the module's data out)
 *	header pin 4  PA4  CS   (chip select, active low)
 *	header pin 5  PB3  SCK  (clock)
 *
 * A process holds the pins from its first SPIIOCXFER until SPIIOCOFF, the
 * close of /dev/spi or its exit; another process gets EBUSY meanwhile, and
 * so does /dev/gpio for these four pins.  Logic is 3.3 V.
 */
#ifndef _MINIX_SPI_H
#define _MINIX_SPI_H

#include <sys/ioctl.h>

#define SPI_MAX		256	/* bytes in one transfer */
#define SPI_KHZ_MAX	2000	/* the fastest clock asked for is cut here */

/* SPIIOCXFER: clock out len bytes from tx and clock in len bytes to rx at
 * the same time.  tx or rx may be NULL (zeros are sent, or the answer is
 * dropped); they may be the same buffer.  The device task is busy for the
 * whole transfer, so len * 8 bits must take at most 50 ms at khz (else
 * EINVAL); a longer one is sent in pieces with SPI_CS_KEEP.
 * len == 0 sets the chip select only: low with SPI_CS_KEEP, else high. */
struct spi_xfer {
	void *tx;			/* in: bytes to send, or NULL */
	void *rx;			/* out: bytes received, or NULL */
	unsigned len;			/* 0..SPI_MAX */
	unsigned khz;			/* clock in kHz, 0: 1000 */
	unsigned char mode;		/* 0..3: CPOL * 2 + CPHA, as everywhere */
	unsigned char flags;		/* SPI_* below */
};
#define SPI_LSB		0x01	/* least significant bit first (default: MSB) */
#define SPI_CS_KEEP	0x02	/* CS stays low after the transfer */
#define SPI_NO_CS	0x04	/* do not touch CS (the caller wires its own) */

#define SPIIOCXFER	_IOW('S', 1, struct spi_xfer)
#define SPIIOCOFF	_IO('S', 2)	/* let the pins go (analog, off) */

#endif /* _MINIX_SPI_H */
