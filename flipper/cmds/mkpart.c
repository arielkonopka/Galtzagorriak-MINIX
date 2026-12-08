/*	mkpart - add partitions after the existing ones		(Flipper port)
 *
 * Usage: mkpart [-n sectors] [-r MB] device type:size[@end] ...
 *	  mkpart -l device
 *	  mkpart -s device
 *	  mkpart [-n sectors] -g N device
 *
 * Keeps the partitions already in the MBR (in particular the root file
 * system the system is running from) and fills the following empty slots
 * with new partitions, one per argument, each starting on a 4 MiB boundary
 * after the previous one (spec R12.32: the usual SD allocation unit, so
 * the card erases and rewrites whole units; sizes stay in MB).
 * type is hex (81 MINIX, 82 swap); size is in MB, "N%" for that share of
 * the space that is left, or "*" for everything that is left.  "@end"
 * puts the partition at the end of the card instead (on a 4 MiB
 * boundary); the arguments after it fill the space before it (spec
 * R12.34: swap at the end, "82:50%@end").  The MBR slots follow the
 * argument order, whatever the place on the card.  Partitions may start
 * and end anywhere on the card up to 2 TiB (R12.39: the driver counts in
 * sectors); a swap partition (82) stays below 4 GiB - 1 MiB in size (a
 * "%" or "*" size is cut to that), a MINIX one (81) may be larger (a V3
 * /home, spec O).  The kernel reads the new table at the next boot.
 *
 * Type "82/4" (R12.34, cards >= 32 GB): a MINIX partition (81) holding up
 * to four swap subpartitions (82) of 4 GiB - 1 MiB each, hd3a ... hd3d
 * when it is the third: each on a 4 GiB boundary behind the first 4 MiB,
 * whose first sector holds their table.  Its size (MB, "N%" or "*") is
 * cut to the whole subpartitions that fit, four at most.  "82/1" is the
 * same container with one swap subpartition of the size that is left
 * (at most 4 GiB - 1 MiB), for small cards.
 *
 * -r MB (issue #584): the container ends with the Rescue partition, a
 * plain MINIX partition (81) of MB megabytes (on a 4 MiB boundary) as its
 * last subpartition, hd3d, and holds one swap subpartition fewer (three
 * of four).  The MBR has only four slots: root, /usr, this container and
 * /home.  Rescue stops 1 MB short of the container's end: that last MB is
 * atea's raw rollback copy of the running system (#627, no file system).
 *
 * -a asks whether the container has the rollback area behind Rescue, -R
 * makes one on a card that has none (see rescuearea() and /usr/lib/rescuearea).
 * -l lists the table, -s prints the device's size in MB, -g N makes
 * partition N reach up to the next partition after it (or the end of the
 * card), for setup -H (spec O.7).  -n sectors: as if the device had that
 * many sectors, and nothing is written (a dry run; prints the table).
 *
 * Unlike partition(8) this never moves an existing partition.
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <minix/partition.h>
#include <ibm/partition.h>

#define SECTOR		512
#define SWAP_PART	0x82
#define ALIGN		8192UL			/* 4 MiB in sectors */
#define MB		2048UL			/* 1 MiB in sectors */
#define SWAP_SECS	(0x800000UL - MB)	/* 4 GiB - 1 MiB */
#define SUB_STEP	0x800000UL		/* 4 GiB: one swap subpartition */

static unsigned char mbr[SECTOR], sub[SECTOR];
static unsigned long sub_at;		/* the "82/4" container, 0: none */
static char *prog;

static void die(const char *what)
{
	fprintf(stderr, "%s: %s\n", prog, what);
	exit(1);
}

static unsigned long get32(unsigned char *p)
{
	return p[0] | (p[1] << 8) | ((unsigned long) p[2] << 16)
						| ((unsigned long) p[3] << 24);
}

static void put32(unsigned char *p, unsigned long v)
{
	p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}

static void entry(unsigned char *pe, unsigned long type, unsigned long start,
	unsigned long size)
{
	memset(pe, 0, 16);
	pe[4] = (unsigned char) type;
	/* CHS fields: "use LBA" values, as modern tools write. */
	pe[1] = pe[5] = 0xFE; pe[2] = pe[6] = 0xFF; pe[3] = pe[7] = 0xFF;
	put32(pe + 8, start);
	put32(pe + 12, size);
}

static void list(void)
{
	int i;
	unsigned char *pe;

	for (i = 0; i < NR_PARTITIONS; i++) {
		pe = mbr + PART_TABLE_OFF + 16 * i;
		if (pe[4] == NO_PART) continue;
		printf("%d  type %02x  start %10lu  size %10lu  (%lu MB)\n",
			i + 1, pe[4], get32(pe + 8), get32(pe + 12),
			get32(pe + 12) / 2048);
	}
}

/* -l: the subpartitions too (a, b, c, d) of a MINIX partition whose first
 * sector holds a table, as printed after making them. */
static void listsubs(int fd)
{
	unsigned char t[SECTOR], *pe;
	int i, j;

	for (i = 0; i < NR_PARTITIONS; i++) {
		pe = mbr + PART_TABLE_OFF + 16 * i;
		if (pe[4] != MINIX_PART) continue;
		if (bread(fd, get32(pe + 8), t, 1) != 0
		    || t[510] != 0x55 || t[511] != 0xAA)
			continue;
		for (j = 0; j < NR_PARTITIONS; j++) {
			unsigned char *q = t + PART_TABLE_OFF + 16 * j;

			if (q[4] == NO_PART) continue;
			printf("%d%c type %02x  start %10lu  size %10lu  (%lu MB)\n",
				i + 1, 'a' + j, q[4], get32(q + 8),
				get32(q + 12), get32(q + 12) / 2048);
		}
	}
}

static unsigned long sizearg(char *sz, unsigned long type, unsigned long room)
{
	unsigned long size, mb;
	char *end;

	if (sz[0] == '*' && (sz[1] == 0 || sz[1] == '@')) {
		size = room / MB * MB;
		if (type == SWAP_PART && size > SWAP_SECS) size = SWAP_SECS;
		return size;
	}
	mb = strtoul(sz, &end, 10);
	if (*end == '%') {
		if (mb == 0 || mb > 100) die("bad share");
		size = room / 100 * mb / MB * MB;
		if (type == SWAP_PART && size > SWAP_SECS) size = SWAP_SECS;
		return size;
	}
	if (end == sz || (*end != 0 && *end != '@')) die("bad size");
	if (mb > room / MB) die("partition does not fit");
	size = mb * MB;
	if (type == SWAP_PART && size > SWAP_SECS)
		die("a swap partition is below 4 GiB");
	return size;
}

/* -a: is there a rollback area (#627) behind Rescue, the last subpartition
 * of the container?  Exit 0 yes, 1 no.  -R: make one on a card that has
 * none, by cutting 1 MB off the end of Rescue's table entry (a single
 * 512 byte write of the container's table).  The file system on Rescue
 * still believes it is the old size: the caller saves its files, restarts
 * (the kernel reads the table at start) and makes it again (rescuearea). */
static int rescuearea(int fd, int shrink)
{
	unsigned char t[SECTOR], *pe, *d;
	unsigned long at, end, dend;
	int i;

	for (i = 0; i < NR_PARTITIONS; i++) {
		pe = mbr + PART_TABLE_OFF + 16 * i;
		if (pe[4] != MINIX_PART) continue;
		at = get32(pe + 8);
		end = at + get32(pe + 12);
		if (bread(fd, at, t, 1) != 0 || t[510] != 0x55 || t[511] != 0xAA
		    || t[PART_TABLE_OFF + 4] != SWAP_PART)
			continue;
		d = t + PART_TABLE_OFF + 16 * 3;
		if (d[4] != MINIX_PART) die("no Rescue in the swap container");
		dend = get32(d + 8) + get32(d + 12);
		if (dend > end) die("Rescue lies outside its container");
		if (end - dend >= 16) {
			printf("rollback area: %lu sectors behind Rescue\n",
			       end - dend);
			return 0;
		}
		if (!shrink) return 1;
		if (get32(d + 12) < 8 * MB) die("Rescue is too small to cut");
		put32(d + 12, get32(d + 12) - MB);
		if (bwrite(fd, at, t, 1) != 0)
			die("cannot write the subpartition table");
		sync();
		printf("Rescue is now %lu MB: restart, then make its file system again\n",
		       get32(d + 12) / 2048);
		return 0;
	}
	die("no swap container");
	return 1;
}

int main(int argc, char **argv)
{
	struct part_range geom;
	unsigned long disk_secs, next, limit, size, type, start, fake = 0;
	unsigned long nsub, resc = 0, swap1 = 0, rescmb = 0;
	unsigned char *pe;
	char *dev, *arg, *colon, *at;
	int fd, i, a, lflag = 0, sflag = 0, grow = 0, slot, aflag = 0, rflag = 0;

	prog = argv[0];
	for (;;) {
		if (argc > 2 && strcmp(argv[1], "-n") == 0) {
			fake = strtoul(argv[2], NULL, 10);
			argv += 2; argc -= 2;
		} else if (argc > 2 && strcmp(argv[1], "-g") == 0) {
			grow = atoi(argv[2]);
			if (grow < 1 || grow > NR_PARTITIONS) die("bad -g");
			argv += 2; argc -= 2;
		} else if (argc > 2 && strcmp(argv[1], "-r") == 0) {
			rescmb = strtoul(argv[2], NULL, 10);
			if (rescmb < 16 || rescmb > 64) die("-r: 16 to 64 MB");
			argv += 2; argc -= 2;
		} else if (argc > 1 && strcmp(argv[1], "-l") == 0) {
			lflag = 1; argv++; argc--;
		} else if (argc > 1 && strcmp(argv[1], "-a") == 0) {
			aflag = 1; argv++; argc--;
		} else if (argc > 1 && strcmp(argv[1], "-R") == 0) {
			rflag = 1; argv++; argc--;
		} else if (argc > 1 && strcmp(argv[1], "-s") == 0) {
			sflag = 1; argv++; argc--;
		} else break;
	}
	if (argc < 2 || (!lflag && !sflag && !aflag && !rflag && !grow && argc < 3)) {
		fprintf(stderr, "Usage: %s [-n sectors] device type[/4]:MB|N%%|*[@end] ...\n"
				"       %s -l device\n"
				"       %s -s device\n"
				"       %s -a device | -R device\n"
				"       %s [-n sectors] -g N device\n",
				prog, prog, prog, prog, prog);
		return 1;
	}
	dev = argv[1];
	if ((fd = open(dev, (lflag || sflag || aflag || fake) ? O_RDONLY : O_RDWR)) < 0)
		die("cannot open device");
	if (read(fd, (char *) mbr, SECTOR) != SECTOR) die("cannot read MBR");
	if (mbr[510] != 0x55 || mbr[511] != 0xAA) die("no partition table");
	if (lflag) { list(); listsubs(fd); return 0; }
	if (aflag || rflag) return rescuearea(fd, rflag);

	if (!fake && ioctl(fd, DIOCGETPS, &geom) < 0)
		die("cannot get device size");
	disk_secs = fake ? fake : geom.count;	/* sectors (R12.39) */
	if (sflag) { printf("%lu\n", disk_secs / MB); return 0; }

	if (grow) {
		/* Partition N up to the next one that starts after it. */
		pe = mbr + PART_TABLE_OFF + 16 * (grow - 1);
		if (pe[4] == NO_PART) die("no such partition");
		start = get32(pe + 8);
		limit = disk_secs;
		for (i = 0; i < NR_PARTITIONS; i++) {
			unsigned char *q = mbr + PART_TABLE_OFF + 16 * i;
			if (i == grow - 1 || q[4] == NO_PART) continue;
			if (get32(q + 8) >= start && get32(q + 8) < limit)
				limit = get32(q + 8);
		}
		size = (limit - start) / MB * MB;
		if (pe[4] == SWAP_PART && size > SWAP_SECS) size = SWAP_SECS;
		if (size < get32(pe + 12)) size = get32(pe + 12);
		put32(pe + 12, size);
	} else {
		/* Start after the end of the last partition in use. */
		next = ALIGN;
		limit = disk_secs;
		slot = 0;
		for (i = 0; i < NR_PARTITIONS; i++) {
			pe = mbr + PART_TABLE_OFF + 16 * i;
			if (pe[4] == NO_PART) continue;
			if (get32(pe + 8) + get32(pe + 12) > next)
				next = get32(pe + 8) + get32(pe + 12);
			slot = i + 1;
		}

		for (a = 2; a < argc; a++, slot++) {
			if (slot >= NR_PARTITIONS) die("no free partition slot");
			arg = argv[a];
			if ((colon = strchr(arg, ':')) == NULL) die("bad argument");
			next = (next + ALIGN - 1) / ALIGN * ALIGN;
			if (next >= limit) die("no space left on the device");
			type = strtoul(arg, &at, 16);
			nsub = 0;
			if (at[0] == '/' && (at[1] == '4' || at[1] == '1')
			    && at[2] == ':') {			/* R12.34 */
				if (type != SWAP_PART || sub_at != 0)
					die("bad argument");
				type = MINIX_PART;
				nsub = at[1] - '0';
			}
			at = strchr(colon + 1, '@');
			if (at != NULL && strcmp(at, "@end") != 0) die("bad place");
			size = sizearg(colon + 1, type, limit - next);
			if (nsub != 0) {
				resc = (rescmb * MB + ALIGN - 1) / ALIGN * ALIGN;
				if (nsub == 1) {	/* one smaller swap */
					if (size < ALIGN + resc + MB)
						die("no room for a swap subpartition");
					swap1 = (size - ALIGN - resc) / ALIGN * ALIGN;
					if (swap1 > SWAP_SECS) swap1 = SWAP_SECS / ALIGN * ALIGN;
					size = ALIGN + swap1 + resc;
				} else {
					if (size < ALIGN + resc + SWAP_SECS)
						die("no room for a swap subpartition");
					nsub = (size - ALIGN - resc + MB) / SUB_STEP;
					if (nsub > (resc ? 3UL : 4UL))
						nsub = resc ? 3 : 4;
					size = ALIGN + nsub * SUB_STEP + resc;
				}
			}
			if (size == 0) die("partition would be empty");
			if (at != NULL) {
				start = (limit - size) / ALIGN * ALIGN;
				if (start < next) die("partition does not fit");
				limit = start;
			} else {
				start = next;
				next += size;
			}
			entry(mbr + PART_TABLE_OFF + 16 * slot, type, start, size);
			if (swap1 != 0 && nsub != 0)
				entry(sub + PART_TABLE_OFF, SWAP_PART,
					start + ALIGN, swap1);
			else
				for (i = 0; i < (int) nsub; i++)
					entry(sub + PART_TABLE_OFF + 16 * i,
						SWAP_PART,
						start + ALIGN + i * SUB_STEP,
						SWAP_SECS);
			if (nsub != 0 && resc != 0)	/* hd3d: Rescue */
				/* the last MB of the container is atea's raw
				 * rollback area (#627), not Rescue's */
				entry(sub + PART_TABLE_OFF + 16 * 3, MINIX_PART,
					start + size - resc, resc - MB);
			swap1 = resc = 0;
			if (nsub != 0) sub_at = start;
		}
	}

	/* The subpartition table first: a crash before the MBR leaves it
	 * in free space.  DIOCPRW: it may lie past 4 GiB (R12.39). */
	if (sub_at != 0) {
		sub[510] = 0x55;
		sub[511] = 0xAA;
		if (!fake && bwrite(fd, sub_at, sub, 1) != 0)
			die("cannot write the subpartition table");
	}
	if (!fake && (lseek(fd, 0L, SEEK_SET) != 0
	    || write(fd, (char *) mbr, SECTOR) != SECTOR)) die("cannot write MBR");
	close(fd);
	if (!fake) sync();
	list();
	for (i = 0; sub_at != 0 && i < NR_PARTITIONS; i++) {
		pe = sub + PART_TABLE_OFF + 16 * i;
		if (pe[4] != NO_PART)
			printf("%c  type %02x  start %10lu  size %10lu  (%lu MB)\n",
				'a' + i, pe[4], get32(pe + 8), get32(pe + 12),
				get32(pe + 12) / 2048);
	}
	return 0;
}
