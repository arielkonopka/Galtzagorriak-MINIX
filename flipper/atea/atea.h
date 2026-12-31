/* atea.h - the boot stage that writes a signed update into flash (spec
 * section S, RS.11, T33b).  The core is portable C: everything that touches
 * the chip or the card goes through struct atea_hw, so the host test
 * (tests/atea) runs the same code against a flash model that loses power
 * at any operation.  atea_hw.c is the STM32WB55 side.
 *
 * Flash rules (spec standing rules): compare before erase; the first page
 * of the system image is erased first and its reset vector (first 8 bytes)
 * programmed last, so a cut at any point leaves an image that cannot start
 * and atea continues at the next reset.
 */
#ifndef ATEA_H
#define ATEA_H

#include "gzsig.h"

#define ATEA_PAGE	4096
#define ATEA_SECTOR	512

/* backup register state word (BKP9R) */
#define ATEA_BKP_MAGIC	0xE0000000u	/* top 4 bits */
#define ATEA_BKP_MASK	0xF0000000u
#define ATEA_BKP_PEND	0x00000001u	/* gzupdate staged a file */
#define ATEA_BKP_ARMED	0x00000002u	/* new image on trial: count starts */
#define ATEA_BKP_TRIES	0x000000F0u	/* failed starts since the install */
#define ATEA_MAX_TRIES	3

struct atea_hw {
	void *ctx;
	/* the card; sector numbers are absolute; 0 = ok */
	int (*sd_init)(void *ctx);
	int (*sd_read)(void *ctx, gz_u32 sector, gz_u8 *buf);
	int (*sd_write)(void *ctx, gz_u32 sector, const gz_u8 *buf);
	/* flash: reads go through the memory map (flash + addr - base) */
	const gz_u8 *flash;
	gz_u32 base;			/* address of flash[0] */
	int (*erase)(void *ctx, gz_u32 addr);		/* one page */
	int (*prog)(void *ctx, gz_u32 addr, const gz_u8 *src, gz_u32 n);
					/* n a multiple of 8, aligned */
	/* backup state and the little UI */
	gz_u32 (*bkp_get)(void *ctx);
	void (*bkp_set)(void *ctx, gz_u32 v);
	void (*say)(void *ctx, const char *msg);
	int (*ask)(void *ctx, const char *msg);	/* OK pressed in time: 1 */
};

/* Results of atea_step. */
#define ATEA_BOOT	0	/* nothing to do: start the system */
#define ATEA_DONE	1	/* installed: reset into the new system */
#define ATEA_STOP	2	/* refused or failed, message shown: wait for DFU */
/* say(): a message that starts with this is progress, not a fault */
#define ATEA_NOW	'\t'
#define ATEA_NOW_S	"\t"

/* The system lives at SYS_BASE; its first word is the initial stack
 * pointer, its second the reset vector.  Epoch and release of the running
 * system: struct atea_meta at SYS_BASE + ATEA_META_OFF ("GZMT"). */
#define ATEA_META_OFF	0x140
#define ATEA_SEAL_OFF	0x148	/* a double word of zeros, written last */
struct atea_meta {
	gz_u32 magic;			/* 0x544D5A47 "GZMT" */
	gz_u32 epoch;
	gz_u32 seal[2];			/* 0, 0: the last double word of the
					 * install; an interrupted write of a
					 * double word cannot read as zeros */
	gz_u8 rel[4];			/* X.Y.Z, 0 */
};
#define ATEA_META_MAGIC	0x544D5A47u

/* Decides and, if a staged update is pending, installs it.
 * sys = address of the system image; keys = the trusted public keys. */
int atea_step(struct atea_hw *hw, gz_u32 sys, gz_u32 sys_end,
	      const gz_u8 (*keys)[32], int nkeys, const char *board);

#endif
