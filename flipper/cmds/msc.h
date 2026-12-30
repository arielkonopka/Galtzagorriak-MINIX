/* msc - USB Mass Storage, Bulk-Only Transport, and the SCSI commands of a
 * disk and a CD-ROM drive (spec R10.3), for usbdrive.  No system calls:
 * the caller gives the USB side and the image, so the PC test
 * (tests/host/msctest.c) runs the same code against a hostile host.
 */
#ifndef CMDS_MSC_H
#define CMDS_MSC_H

#include <stdint.h>

#define MSC_CBW		31		/* command block wrapper */
#define MSC_CSW		13		/* status */
#define MSC_BUF		1024		/* a multiple of 64 and of 512 */

struct msc_io {
	/* n bytes to the host; end: they end the data (a short packet).
	 * 0, or -1 when the host has gone. */
	int (*send)(void *ctx, const uint8_t *p, unsigned n, int end);
	/* exactly n bytes of the host's data; 0, or -1 */
	int (*recv)(void *ctx, uint8_t *p, unsigned n);
	/* n bytes of the image at byte offset off; 0, or -1 */
	int (*read)(void *ctx, uint32_t off, uint8_t *p, unsigned n);
	int (*write)(void *ctx, uint32_t off, const uint8_t *p, unsigned n);
};

struct msc {
	uint32_t blocks;		/* in the image */
	uint8_t cdrom;			/* 2048 byte blocks, a CD-ROM drive */
	uint8_t ro;
	uint8_t ejected;		/* the host took the medium out */
	uint8_t key, asc;		/* sense data of the last command */
	const struct msc_io *io;
	void *ctx;
	uint8_t buf[MSC_BUF];
};

/* The block size: 2048 for a CD-ROM, else 512. */
#define MSC_BSIZE(m)	((m)->cdrom ? 2048u : 512u)

/* One command: cbw is what the host sent as a packet of len bytes.  The
 * data phase and the status.  0, also for a packet that is no command
 * (dropped); -1 when the host has gone in the middle. */
int msc_command(struct msc *m, const uint8_t *cbw, unsigned len);

#endif /* CMDS_MSC_H */
