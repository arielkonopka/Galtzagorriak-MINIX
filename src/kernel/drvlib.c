/* IBM device driver utility functions.			Author: Kees J. Bot
 *								7 Dec 1995
 * Entry point:
 *   partition:	partition a disk to the partition table(s) on it.
 */

#include "kernel.h"
#include "driver.h"
#include "drvlib.h"
#if (CHIP == ARM_CM)
#include "hal.h"
#include "arm/dcrypt.h"
#endif


FORWARD _PROTOTYPE( void extpartition, (struct driver *dp, int extdev,
						unsigned long extbase) );
FORWARD _PROTOTYPE( int get_part_table, (struct driver *dp, int device,
			unsigned long offset, struct part_entry *table) );
FORWARD _PROTOTYPE( void sort, (struct part_entry *table) );

#define NR_EXT_LINKS	16	/* extended partition tables followed at most */


/*============================================================================*
 *				partition				      *
 *============================================================================*/
PUBLIC void partition(dp, device, style)
struct driver *dp;	/* device dependent entry points */
int device;		/* device to partition */
int style;		/* partitioning style: floppy, primary, sub. */
{
/* This routine is called on first open to initialize the partition tables
 * of a device.  It makes sure that each partition falls safely within the
 * device's limits.  Depending on the partition style we are either making
 * floppy partitions, primary partitions or subpartitions.  Only primary
 * partitions are sorted, because they are shared with other operating
 * systems that expect this.
 */
  struct part_entry table[NR_PARTITIONS], *pe;
  int disk, par;
  struct device *dv;
  unsigned long base, limit, part_limit;

  /* Get the geometry of the device to partition */
  if ((dv = (*dp->dr_prepare)(device)) == NIL_DEV || dv->dv_size == 0) return;
  base = DV_SECS(dv->dv_base);
  limit = base + DV_SECS(dv->dv_size);

  /* Read the partition table for the device. */
  if (!get_part_table(dp, device, 0L, table)) return;

  /* A primary partition table that ends beyond the card is not this
   * card's (#577): the card was taken for a smaller one (initialised wrong
   * after a reset of the CPU alone), and every address would be wrong.
   * Use no partition at all rather than a shrunk one: writes there land
   * somewhere else.  The card is fine; take it out and put it back. */
  if (style == P_PRIMARY) {
	for (par = 0; par < NR_PARTITIONS; par++) {
		pe = &table[par];
		part_limit = pe->lowsec + pe->size;
		if (pe->size != 0 && (part_limit < pe->lowsec || part_limit > limit)) {
			printf("card: partition %d ends at sector %lu, beyond the card's %lu: init went wrong, take the card out and put it back\n",
				par + 1, part_limit, limit);
			return;
		}
	}
  }

  /* Compute the device number of the first partition. */
  switch (style) {
  case P_FLOPPY:
	device += MINOR_fd0a;
	break;
  case P_PRIMARY:
#if (CHIP != ARM_CM)
	sort(table);		/* sort a primary partition table */
#endif
	/* The Flipper: no sort.  hdN is MBR slot N, as mkpart writes them
	 * and /etc/fstab names them; a partition "@end" (swap and Rescue
	 * at the end of a large card) would else swap places with /home. */
	device += 1;
	break;
  case P_SUB:
	disk = device / DEV_PER_DRIVE;
	par = device % DEV_PER_DRIVE - 1;
	device = MINOR_hd1a + (disk * NR_PARTITIONS + par) * NR_PARTITIONS;
  }

  /* Find an array of devices. */
  if ((dv = (*dp->dr_prepare)(device)) == NIL_DEV) return;

  /* Set the geometry of the partitions from the partition table. */
  for (par = 0; par < NR_PARTITIONS; par++, dv++) {
	/* Shrink the partition to fit within the device. */
	pe = &table[par];
	part_limit = pe->lowsec + pe->size;
	if (part_limit < pe->lowsec) part_limit = limit;
	if (part_limit > limit) part_limit = limit;
	if (pe->lowsec < base) pe->lowsec = base;
	if (pe->lowsec > limit) pe->lowsec = limit;	/* (and no wrap below) */
	if (part_limit < pe->lowsec) part_limit = pe->lowsec;

	dv->dv_base = SECS_DV(pe->lowsec);
	dv->dv_size = SECS_DV(part_limit - pe->lowsec);
#if (CHIP == ARM_CM)
	dc_ptype(device + par, pe->sysind, dv);	/* #584: encrypted? */
#endif

	if (style == P_PRIMARY) {
		/* Each Minix primary partition can be subpartitioned. */
		if (pe->sysind == MINIX_PART)
			partition(dp, device + par, P_SUB);

		/* An extended partition has logical partitions. */
		if (pe->sysind == EXT_PART)
			extpartition(dp, device + par, pe->lowsec);
	}
  }
}


/*============================================================================*
 *				extpartition				      *
 *============================================================================*/
PRIVATE void extpartition(dp, extdev, extbase)
struct driver *dp;	/* device dependent entry points */
int extdev;		/* extended partition to scan */
unsigned long extbase;	/* sector offset of the base extended partition */
{
/* Extended partitions cannot be ignored alas, because people like to move
 * files to and from DOS partitions.  Avoid reading this code, it's no fun.
 *
 * The tables come from the card, so they are not trusted (security review
 * 2026-11-16, K2): a chain that points back to itself must not keep the
 * disk task reading forever (it never gives the CPU back: the watchdog
 * resets the board, at every boot while the card is in), and a logical
 * partition must stay inside the extended one, like the primary ones stay
 * inside the disk.
 */
  struct part_entry table[NR_PARTITIONS], *pe;
  int subdev, disk, par, links;
  struct device *dv;
  unsigned long offset, nextoffset, base, limit, lo, hi;

  disk = extdev / DEV_PER_DRIVE;
  par = extdev % DEV_PER_DRIVE - 1;
  subdev = MINOR_hd1a + (disk * NR_PARTITIONS + par) * NR_PARTITIONS;

  /* The extended partition itself, as partition() clipped it. */
  if ((dv = (*dp->dr_prepare)(extdev)) == NIL_DEV) return;
  base = DV_SECS(dv->dv_base);
  limit = base + DV_SECS(dv->dv_size);

  offset = 0;
  links = 0;
  do {
	/* Real chains are short; only NR_PARTITIONS devices are filled. */
	if (++links > NR_EXT_LINKS) return;
	if (!get_part_table(dp, extdev, offset, table)) return;
	sort(table);

	/* The table should contain one logical partition and optionally
	 * another extended partition.  (It's a linked list.)
	 */
	nextoffset = 0;
	for (par = 0; par < NR_PARTITIONS; par++) {
		pe = &table[par];
		if (pe->sysind == EXT_PART) {
			nextoffset = pe->lowsec;
		} else
		if (pe->sysind != NO_PART) {
			if ((dv = (*dp->dr_prepare)(subdev)) == NIL_DEV) return;

			/* Clip to the extended partition (no wrap-around). */
			lo = extbase + offset;
			if (lo < offset || (lo += pe->lowsec) < pe->lowsec
						|| lo < base || lo > limit)
				lo = limit;
			hi = lo + pe->size;
			if (hi < lo || hi > limit) hi = limit;
			dv->dv_base = SECS_DV(lo);
			dv->dv_size = SECS_DV(hi - lo);
#if (CHIP == ARM_CM)
			dc_ptype(subdev, pe->sysind, dv);
#endif

			/* Out of devices? */
			if (++subdev % NR_PARTITIONS == 0) return;
		}
	}
  } while ((offset = nextoffset) != 0);
}


/*============================================================================*
 *				get_part_table				      *
 *============================================================================*/
PRIVATE int get_part_table(dp, device, offset, table)
struct driver *dp;
int device;
unsigned long offset;		/* sector offset to the table */
struct part_entry *table;	/* four entries */
{
/* Read the partition table for the device, return true iff there were no
 * errors.
 */
#if (CHIP == ARM_CM)
  /* Only the 64-byte table and the signature are read, without a sector
   * buffer (R2a.3: no tmp_buf; hal_disk_read_part checks the CRC). */
  struct device *dv;
  unsigned char part[NR_PARTITIONS * sizeof(table[0]) + 2];

  if ((dv = (*dp->dr_prepare)(device)) == NIL_DEV
	|| hal_disk_read_part(DV_SECS(dv->dv_base) + offset,
				PART_TABLE_OFF, sizeof(part), part) != 0) {
	printf("%s: can't read partition table\n", (*dp->dr_name)());
	return 0;
  }
  if (part[sizeof(part) - 2] != 0x55 || part[sizeof(part) - 1] != 0xAA)
	return 0;			/* invalid partition table */
  memcpy(table, part, NR_PARTITIONS * sizeof(table[0]));
  return 1;
#else
  message mess;

  mess.DEVICE = device;
  mess.POSITION = offset << SECTOR_SHIFT;
  mess.HIGHPOS = 0;
  mess.COUNT = SECTOR_SIZE;
  mess.ADDRESS = (char *) tmp_buf;
  mess.PROC_NR = proc_number(proc_ptr);
  mess.m_type = DEV_READ;

  if (do_rdwt(dp, &mess) != SECTOR_SIZE) {
	printf("%s: can't read partition table\n", (*dp->dr_name)());
	return 0;
  }
  if (tmp_buf[510] != 0x55 || tmp_buf[511] != 0xAA) {
	/* Invalid partition table. */
	return 0;
  }
  memcpy(table, (tmp_buf + PART_TABLE_OFF), NR_PARTITIONS * sizeof(table[0]));
  return 1;
#endif
}


/*===========================================================================*
 *				sort					     *
 *===========================================================================*/
PRIVATE void sort(table)
struct part_entry *table;
{
/* Sort a partition table. */
  struct part_entry *pe, tmp;
  int n = NR_PARTITIONS;

  do {
	for (pe = table; pe < table + NR_PARTITIONS-1; pe++) {
		if (pe[0].sysind == NO_PART
			|| (pe[0].lowsec > pe[1].lowsec
					&& pe[1].sysind != NO_PART)) {
			tmp = pe[0]; pe[0] = pe[1]; pe[1] = tmp;
		}
	}
  } while (--n > 0);
}


#if (CHIP == ARM_CM)
/*===========================================================================*
 *				dv_sector				     *
 *===========================================================================*/
PUBLIC unsigned long dv_sector(dv, high, pos)
struct device *dv;		/* the partition, in sectors (DV_SECS) */
unsigned high;			/* position bits 32-47 (HIGHPOS, io_high) */
unsigned long pos;		/* position bits 0-31 */
{
/* The sector in dv of byte position high:pos (R12.39), or dv->dv_size
 * when it is at or past the end.  Position bits 32-40 are sector bits
 * 23-31; a position of 2 TiB or more (high >= 512) is past any partition:
 * shifted into 32 bits it would wrap to a sector near the start. */
  unsigned long sector;

  if (high >= (1 << SECTOR_SHIFT)) return(dv->dv_size);	/* past 2 TiB */
  sector = ((unsigned long) high << (32 - SECTOR_SHIFT)) | (pos >> SECTOR_SHIFT);
  return(sector < dv->dv_size ? sector : dv->dv_size);
}
#endif
