/* Flash text cache (Galtzagorriak MINIX, ARM Cortex-M).
 *
 * Position-independent programs (A_SEP, see exec.c) have text without a
 * single absolute address, so it can run in place from the internal flash
 * and be shared by every process running it.  Their text is copied into a
 * region of flash the first time they are executed; later executions find
 * it there by the CRC-32 and size of the text (a_syms, a_text) and the
 * owner of the program file, and only data, bss and stack take RAM.
 *
 * The CRC comes from the file header and proves nothing (S12): a file
 * could claim another program's CRC.  With the owner in the key, a forged
 * header can only alias text among one owner's own files, who controls
 * them all anyway; and exec.c caches only files nobody but their owner can
 * write.  So the text found for /bin/su was put there from a root file.
 *
 * Layout of the region (the board decides where, kernel call FL_INFO;
 * the directories are at its END since #510, so that an install can take
 * the start of the region without touching them):
 *   last 2 pages	directories; the valid one with the higher generation is
 *		active.  Header (8 bytes): magic, generation.  Then records
 *		of 32 bytes = four double words, written once each:
 *		  crc, size	- all ones: free slot
 *		  addr, seq	- where the text is, insertion counter
 *		  owner, flags	- uid of the program file; flags unused
 *		  dead		- all ones: live; programmed 0: removed
 *   before them	text, whole pages per program, from the region's start.
 * Flash bits only go from 1 to 0 without an erase, hence the dead word.
 * When the directory is full, the live records are copied to the other
 * directory page with the next generation, and the old one is erased.
 * A record is written only after its text: a run that dies half way
 * leaves pages that no record claims, and they are simply reused.
 *
 * When there is no room, records of programs that no process is running
 * are removed, oldest first.
 *
 * All writing is idle work (spec R0.8c): exec only looks programs up.  A
 * program that is not cached runs with its text in RAM, and fc_queue()
 * notes it; MM then copies that RAM text to the cache in small steps, one
 * per synchronous alarm (fc_step(): an erase of one page, or 256 bytes of
 * programming, or one directory record), so the scheduler is free in
 * between.  If the program exits first, the copy is dropped - its pages
 * are not claimed by any record and get reused.  Formatting a fresh
 * directory at boot is such a step too.
 */
#include "mm.h"
#include <minix/com.h>
#include <signal.h>
#include <string.h>
#include "mproc.h"

extern char mbuf[];		/* exec.c, free between execs */

#if (CHIP == ARM_CM)

#define FC_MAGIC	0x32585447UL	/* "GTX2": 32-byte records with owner;
					 * older directories are reformatted */
#define PAGE		4096UL
#define HDR		8
#define REC		32
#define NREC		((PAGE - HDR) / REC)
#define DIRPAGES	2
#define MAXPAGES	128		/* bitmap size: up to 512 KB */

struct fcrec {
  unsigned long crc, size;
  unsigned long addr, seq;
  unsigned long owner, flags;
  unsigned long dead0, dead1;
};

#define STEP_TICKS	1		/* clock ticks between steps */
#define RETRY_TICKS	(30 * HZ)	/* a refused format: again in 30 s */
#define STEP_BYTES	256		/* programmed per step (~2.7 ms) */
#define START_TICKS	(5 * HZ)	/* first step after boot */

/* The one copy in progress, if any (struct mmjob, type.h). */
PUBLIC struct mmjob mjob;
#define job	mjob
#define JOB_ADDR	(fc_base + (unsigned long) job.page * PAGE)

/* Programs run from RAM, counted: one is copied to the cache only after
 * its third run (owner rule: as few flash writes as possible at run
 * time).  Nothing is written to count. */
#define NRUNS		8
#define RUNS_TO_CACHE	3
#define RMAX		15		/* count in the low 4 bits; RMAX: never cache
				 * (its copy did not match its key) */
#define RKEY(crc, owner)	(((crc) ^ (owner) * 0x9E3779B1UL) & ~RMAX)
PRIVATE unsigned long runs[NRUNS];	/* RKEY | count; 0: free.  A rare
					 * key collision only caches early */
#define fc_unformatted	job.unformatted

PRIVATE unsigned long fc_base, fc_size;	/* region; 0: no cache */
#define fc_top	(fc_base + fc_size)	/* its end, which fc_take() never
					 * moves: the directories are the last
					 * DIRPAGES pages, the texts before them
					 * from fc_base (an install may move
					 * that up, #510).  No variable of its
					 * own: MM's .bss is at its budget. */
#define fc_dir	job.dir
#define fc_gen	(((unsigned long *) DIRADDR(fc_dir))[1])	/* from its header */
PRIVATE unsigned char used[MAXPAGES / 8];

#define DIRADDR(d)	(fc_top - (DIRPAGES - (d)) * PAGE)
#define RECP(d, i)	((struct fcrec *) (DIRADDR(d) + HDR + (i) * REC))
#define FREE_SLOT(r)	((r)->crc == 0xFFFFFFFFUL && (r)->size == 0xFFFFFFFFUL)
/* R2b.1a: an entry not wholly inside today's region (it moved with SFSA
 * after a CPU2 stack swap, or an install took its pages, #510) is dead.
 * fc_bury() marks it so in flash, once: a later boot may start the text
 * area lower again (installed programs removed, a DFU of the base image),
 * and the entry must not come back over pages that hold other text by
 * then (#520). */
#define IN_REG(r)	((r)->addr >= fc_base \
			 && (r)->addr < fc_top - DIRPAGES * PAGE \
			 && (r)->size <= fc_top - DIRPAGES * PAGE - (r)->addr)
#define LIVE(r)		(!FREE_SLOT(r) && (r)->dead0 == 0xFFFFFFFFUL && IN_REG(r))

FORWARD _PROTOTYPE( int fc_format, (int d, unsigned long gen)		);
FORWARD _PROTOTYPE( int fc_compact, (void)				);
FORWARD _PROTOTYPE( int fc_running, (unsigned long addr)		);
FORWARD _PROTOTYPE( void fc_map, (void)					);
FORWARD _PROTOTYPE( unsigned long fc_find_run, (unsigned long npages)	);
FORWARD _PROTOTYPE( int fc_reserve, (void)				);
FORWARD _PROTOTYPE( int fc_compact_step, (void)				);
FORWARD _PROTOTYPE( void fc_alarm, (int ticks)				);
FORWARD _PROTOTYPE( int fc_bury, (void)					);

/*===========================================================================*
 *				crc32					     *
 *===========================================================================*/
PUBLIC unsigned long crc32_more(crc, p, n)	/* zlib's CRC-32, as elf2mnx */
unsigned long crc;		/* 0xFFFFFFFF to start; ~result at the end */
const unsigned char *p;
unsigned long n;
{
  static const unsigned long t[16] = {
	0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190,
	0x6B6B51F4, 0x4DB26158, 0x5005713C, 0xEDB88320, 0xF00F9344,
	0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278,
	0xBDBDF21C
  };

  while (n-- > 0) {
	crc ^= *p++;
	crc = (crc >> 4) ^ t[crc & 15];
	crc = (crc >> 4) ^ t[crc & 15];
  }
  return(crc);
}

/*===========================================================================*
 *				fc_format				     *
 *===========================================================================*/
PRIVATE int fc_format(d, gen)
int d;
unsigned long gen;
{
/* Erase directory page d and give it a header. */
  unsigned long h[2];

  if (sys_flash(FL_ERASE, DIRADDR(d), NULL, 0, NULL, NULL) != OK) return(-1);
  h[0] = FC_MAGIC;
  h[1] = gen;
  return(sys_flash(FL_WRITE, DIRADDR(d), h, sizeof(h), NULL, NULL));
}

/*===========================================================================*
 *				fc_init					     *
 *===========================================================================*/
PUBLIC void fc_init()
{
/* Find the cache region and its active directory; start one if none. */
  unsigned long *h0, *h1, base, size;
  struct fcrec *r;
  int i, ok0, ok1;

  if (sys_flash(FL_INFO, 0, NULL, 0, &base, &size) != OK) return;
  {	/* the layout, once (R2b.1) */
	unsigned long sfsa, ib, is, z;

	if (sys_flash(FL_INFO, FL_LAYOUT_SFSA, NULL, 0, &sfsa, &z) == OK
	    && sys_flash(FL_INFO, FL_LAYOUT_INST, NULL, 0, &ib, &is) == OK)
		printf("flash: CPU2 from 0x%lx; programs 0x%lx %lu KB, "
			"cache 0x%lx %lu KB\n", sfsa, ib, is >> 10,
			base, size >> 10);
  }
  {	/* #510: programs installed in the cache's nominal area (in_top)
	 * leave it its tail only */
	unsigned long top = base + size, t = in_top();

	if (t > base) {
		if (t >= top) return;	/* no room left for it (#520) */
		base = (t + PAGE - 1) & ~(PAGE - 1);
		size = top - base;
	}
  }
  if (size < (DIRPAGES + 1) * PAGE) return;
  if (size > MAXPAGES * PAGE) {		/* the tail of the region */
	base += size - MAXPAGES * PAGE;
	size = MAXPAGES * PAGE;
  }
  fc_base = base;
  fc_size = size;

  h0 = (unsigned long *) DIRADDR(0);
  h1 = (unsigned long *) DIRADDR(1);
  ok0 = h0[0] == FC_MAGIC && h0[1] != 0xFFFFFFFFUL;
  ok1 = h1[0] == FC_MAGIC && h1[1] != 0xFFFFFFFFUL;
  if (ok0 && ok1) fc_dir = h1[1] > h0[1];
  else if (ok0 || ok1) fc_dir = ok1;
  if (ok0 || ok1) {
	/* #520: entries below today's start (programs were installed over
	 * them: the base image's by DFU, or before an fc_take() that did
	 * not mark them yet) are marked dead now, while their pages still
	 * hold the programs: nothing finds them after this. */
	(void) fc_bury();
  } else {
	/* No directory: format one later, as idle work (R0.8c); until
	 * then nothing is found or cached. */
	fc_unformatted = TRUE;
	fc_dir = 0;
	fc_alarm(START_TICKS);
	return;
  }
}

PRIVATE unsigned long fc_nextseq()	/* for a new record: from the dir */
{
  struct fcrec *r;
  unsigned long seq = 0;
  int i;

  for (i = 0; i < NREC; i++) {
	r = RECP(fc_dir, i);
	if (!FREE_SLOT(r) && r->seq != 0xFFFFFFFFUL && r->seq >= seq)
		seq = r->seq + 1;
  }
  return(seq);
}

/*===========================================================================*
 *				fc_bury					     *
 *===========================================================================*/
PRIVATE int fc_bury()
{
/* Mark every entry that is not wholly inside today's text area dead in
 * flash (#520): a double word each, only for entries not marked yet, so
 * at most once per entry; nothing is erased. */
  struct fcrec *r;
  unsigned long zero[2];
  int i, rv = OK;

  zero[0] = zero[1] = 0;
  for (i = 0; i < NREC; i++) {
	r = RECP(fc_dir, i);
	if (FREE_SLOT(r)) break;
	if (r->dead0 == 0xFFFFFFFFUL && !IN_REG(r)
	    && sys_flash(FL_WRITE, (unsigned long) &r->dead0, zero,
					sizeof(zero), NULL, NULL) != OK)
		rv = EIO;
  }
  return(rv);
}

/*===========================================================================*
 *				fc_lookup				     *
 *===========================================================================*/
PUBLIC unsigned long fc_lookup(crc, size, owner)
unsigned long crc, size;
unsigned long owner;		/* uid of the program file */
{
/* The flash address of a cached text, or 0. */
  struct fcrec *r;
  int i;

  if (fc_size == 0 || size == 0 || fc_unformatted) return(0);
  for (i = 0; i < NREC; i++) {
	r = RECP(fc_dir, i);
	if (FREE_SLOT(r)) break;	/* slots are used in order */
	if (LIVE(r) && r->crc == crc && r->size == size && r->owner == owner)
		return(r->addr);
  }
  return(0);
}

/*===========================================================================*
 *				fc_running				     *
 *===========================================================================*/
PRIVATE int fc_running(addr)
unsigned long addr;
{
/* Is a process running (or shadowed, or about to run) from this text? */
  struct mproc *rmp;

  for (rmp = &mproc[0]; rmp < &mproc[NR_PROCS]; rmp++) {
	if (!(rmp->mp_flags & IN_USE)) continue;
	if (((unsigned long) rmp->mp_seg[T].mem_phys << CLICK_SHIFT) == addr)
		return(TRUE);
  }
  return(FALSE);
}

/*===========================================================================*
 *				fc_map					     *
 *===========================================================================*/
PRIVATE void fc_map()
{
/* Mark the text pages that live records occupy. */
  struct fcrec *r;
  unsigned long p, n;
  int i;

  memset(used, 0, sizeof(used));
  for (i = 0; i < NREC; i++) {
	r = RECP(fc_dir, i);
	if (FREE_SLOT(r)) break;
	if (!LIVE(r)) continue;
	p = (r->addr - fc_base) / PAGE;
	for (n = (r->size + PAGE - 1) / PAGE; n > 0; n--, p++)
		if (p < MAXPAGES) used[p / 8] |= 1 << (p % 8);
  }
}

/*===========================================================================*
 *				fc_find_run				     *
 *===========================================================================*/
PRIVATE unsigned long fc_find_run(npages)
unsigned long npages;
{
/* First fit: the address of npages free pages in a row, or 0. */
  unsigned long p, run = 0, total = fc_size / PAGE - DIRPAGES;

  for (p = 0; p < total; p++) {
	if (used[p / 8] & (1 << (p % 8))) { run = 0; continue; }
	if (++run == npages) return(fc_base + (p + 1 - npages) * PAGE);
  }
  return(0);
}

/*===========================================================================*
 *				fc_ran					     *
 *===========================================================================*/
PUBLIC int fc_ran(crc, owner)
unsigned long crc, owner;
{
/* An uncached program ran from RAM once more: is it time to cache it? */
  unsigned long key = RKEY(crc, owner);
  int i, k = 0;

  for (i = 0; i < NRUNS; i++) {
	if ((runs[i] & RMAX) != 0 && (runs[i] & ~RMAX) == key) {
		if ((runs[i] & RMAX) == RMAX) return(FALSE);	/* banned */
		if ((runs[i] & RMAX) < RMAX - 1) runs[i]++;
		return((runs[i] & RMAX) >= RUNS_TO_CACHE);
	}
	if ((runs[i] & RMAX) < (runs[k] & RMAX)) k = i;	/* the least run */
  }
  runs[k] = key | 1;
  return(RUNS_TO_CACHE <= 1);
}


/*===========================================================================*
 *				fc_queue				     *
 *===========================================================================*/
PUBLIC int fc_queue(fd, toff, size, crc, owner)
int fd;				/* the program file, open */
unsigned long toff;		/* where its text starts */
unsigned long size, crc, owner;
{
/* Note a program to copy to the cache; returns TRUE if the job keeps fd
 * (and closes it when done).  One at a time: if a copy is going on, this
 * one is cached on a later run. */
  if (J_INSTALLING(job.state)) (void) fc_lend();	/* its pkg died? */
  if (fc_size == 0 || size == 0 || job.state != J_IDLE || toff > 0xFFFF
	|| fd > 255) return(FALSE);
  if ((size + PAGE - 1) / PAGE > fc_size / PAGE - DIRPAGES) return(FALSE);
  job.fd = fd;
  job.toff = toff;
  job.size = size;
  job.crc = crc;
  job.owner = owner;
  job.state = J_RESERVE;
  if (!fc_unformatted) fc_alarm(STEP_TICKS);
  return(TRUE);
}


/*===========================================================================*
 *				fc_step					     *
 *===========================================================================*/
PUBLIC void fc_step()
{
/* One piece of the cache's flash work (a synchronous alarm came in).
 * Only while nobody waits (T4): the kernel says EAGAIN to FL_BG while a
 * user process is ready or a key or button came in the last second; the
 * step is tried again a tick later.  A step erases at most one page. */
  unsigned long npages, n, rec[6], b, z;
  int r = OK, i, k;

  if (fc_size == 0 || J_INSTALLING(job.state)) return;	/* fc_return */
  if ((fc_unformatted || job.state != J_IDLE)
		&& sys_flash(FL_INFO | FL_BG, 0UL, NULL, 0, &b, &z) != OK) {
	fc_alarm(STEP_TICKS);
	return;
  }
  if (fc_unformatted) {
	if (fc_format(0, 1) == OK) {
		fc_unformatted = FALSE;
		fc_dir = 0;
	} else {
		/* Refused (today's erase budget is spent, R2b.11, or the
		 * battery is low): no cache for now, and another try
		 * later.  It used to give the cache up for the whole
		 * boot, so `pkg budget` or the next day did not bring it
		 * back, and a boot without it had no RAM for fsck. */
		fc_alarm(RETRY_TICKS);
		return;
	}
	if (job.state != J_IDLE) fc_alarm(STEP_TICKS);
	return;
  }
  if (job.state == J_IDLE) return;

  npages = (job.size + PAGE - 1) / PAGE;

  if (r == OK) switch (job.state) {
  case J_RESERVE:
	r = fc_reserve();
	break;
  case J_COMPACT:
  case J_COMPACT_COPY:
  case J_COMPACT_DROP:
	r = fc_compact_step();
	break;
  case J_ERASE:				/* a page per step */
	r = sys_flash(FL_ERASE, JOB_ADDR + job.done, NULL, 0, NULL, NULL);
	job.done += PAGE;
	if (job.done == npages * PAGE) {
		job.state = J_PROGRAM;
		job.done = 0;
		job.vcrc = 0xFFFFFFFFUL;
	}
	break;
  case J_PROGRAM:			/* STEP_BYTES per step, via mbuf */
	n = job.size - job.done < STEP_BYTES ? job.size - job.done
					     : STEP_BYTES;
	if (lseek(job.fd, (off_t) (job.toff + job.done), SEEK_SET) < 0
				|| read(job.fd, mbuf, (unsigned) n) != n) {
		r = EIO;
		break;
	}
	for (i = n; i < (int) ((n + 7) & ~7); i++) mbuf[i] = (char) 0xFF;
	/* a double word per call (85 us of stall), each FL_BG: stops as soon
	 * as somebody waits; the rest is read again next step */
	for (i = 0; i < (int) n; i += 8) {
		r = sys_flash(FL_WRITE | FL_BG, JOB_ADDR + job.done, mbuf + i,
							8, NULL, NULL);
		if (r != OK) break;
		k = n - i < 8 ? (int) (n - i) : 8;
		/* what the flash holds now, for the check before the record */
		job.vcrc = crc32_more(job.vcrc,
			(const unsigned char *) (JOB_ADDR + job.done),
			(unsigned long) k);
		job.done += k;
	}
	if (r == EAGAIN) r = OK;		/* the rest later */
	if (job.done == job.size) job.state = J_RECORD;
	break;
  case J_RECORD:			/* now it can be found */
	/* Only the text the key names: a file rewritten during the copy,
	 * or a bad write, gives another CRC and is not recorded. */
	if (~job.vcrc != job.crc) {
		/* never again for this key: a header CRC that does not match
		 * its text would otherwise erase and program the same pages
		 * on every run (flash wear, owner rule on flash writes) */
		for (i = 0; i < NRUNS; i++)
			if ((runs[i] & ~RMAX) == RKEY(job.crc,
					(unsigned long) job.owner))
				runs[i] |= RMAX;
		r = EIO;
		break;
	}
	for (i = 0; i < NREC; i++)
		if (FREE_SLOT(RECP(fc_dir, i))) break;
	if (i == NREC) { r = EAGAIN; break; }
	rec[0] = job.crc; rec[1] = job.size; rec[2] = JOB_ADDR;
	rec[3] = fc_nextseq(); rec[4] = job.owner; rec[5] = 0xFFFFFFFFUL;
	r = sys_flash(FL_WRITE, (unsigned long) RECP(fc_dir, i), rec,
						sizeof(rec), NULL, NULL);
	job.state = J_IDLE;
	close(job.fd);
	for (i = 0; i < NRUNS; i++)		/* counted no more */
		if ((runs[i] & ~RMAX) == RKEY(job.crc,
				(unsigned long) job.owner)) runs[i] = 0;
	return;
  }
  if (r != OK) {			/* give up; it is cached next time */
	job.state = J_IDLE;
	close(job.fd);
	return;
  }
  fc_alarm(STEP_TICKS);
}


/*===========================================================================*
 *				fc_sync					     *
 *===========================================================================*/
PUBLIC unsigned long fc_sync(fd, size, crc, owner, buf, bufsize)
int fd;				/* program file, at the start of the text */
unsigned long size, crc, owner;	/* the text and its key */
char *buf;			/* MM buffer to read through */
int bufsize;			/* its size, a multiple of 8 */
{
/* Cache a text right now, from the file (exec is short of RAM for it).
 * A background copy in progress is dropped: this one is wanted more.
 * Returns the flash address, or 0.
 */
  unsigned long npages = (size + PAGE - 1) / PAGE, addr = 0, done, rec[6];
  int n, k, i;

  if (fc_size == 0 || size == 0
		|| npages > fc_size / PAGE - DIRPAGES) return(0);
  if (J_INSTALLING(job.state)) return(0);	/* an install has the job */
  if (fc_unformatted) {
	/* The idle format has not come yet (the first seconds after boot,
	 * when /etc/rc runs fsck; a blanked cache, #520): exec waits for
	 * it here instead of failing with "no memory" (one erase). */
	if (fc_format(0, 1) != OK) return(0);
	fc_unformatted = FALSE;
	fc_dir = 0;
  }
  if (job.state != J_IDLE) close(job.fd);	/* drop that copy */
  job.state = J_IDLE;

  /* Room: in the directory, then pages (each pass changes one thing). */
  for (;;) {
	if (!FREE_SLOT(RECP(fc_dir, NREC - 1))) {
		job.state = J_COMPACT;
		while (job.state != J_RESERVE)
			if (fc_compact_step() != OK) {
				job.state = J_IDLE;
				return(0);
			}
		job.state = J_IDLE;
		continue;
	}
	job.size = size;
	if (fc_reserve() != OK) return(0);	/* nothing left to evict */
	if (job.state == J_ERASE) {
		addr = JOB_ADDR;
		job.state = J_IDLE;
		break;
	}
  }

  for (done = 0; done < npages * PAGE; done += PAGE)
	if (sys_flash(FL_ERASE, addr + done, NULL, 0, NULL, NULL) != OK)
		return(0);
  for (done = 0; done < size; done += n) {
	n = size - done < (unsigned long) bufsize ? (int) (size - done)
							: bufsize;
	if (read(fd, buf, n) != n) return(0);
	k = (n + 7) & ~7;
	for (i = n; i < k; i++) buf[i] = (char) 0xFF;
	/* STEP_BYTES per kernel call (~2.7 ms, R0.8b), not the whole buffer
	 * (4 KB held the system task for 44 ms) */
	for (i = 0; i < k; i += STEP_BYTES)
		if (sys_flash(FL_WRITE, addr + done + i, buf + i,
			(unsigned) (k - i < STEP_BYTES ? k - i : STEP_BYTES),
							NULL, NULL) != OK)
			return(0);
  }
  if (~crc32_more(0xFFFFFFFFUL, (const unsigned char *) addr, size) != crc)
	return(0);			/* changed while read, or bad write */
  for (i = 0; i < NREC; i++)
	if (FREE_SLOT(RECP(fc_dir, i))) break;
  if (i == NREC) return(0);
  rec[0] = crc; rec[1] = size; rec[2] = addr; rec[3] = fc_nextseq();
  rec[4] = owner; rec[5] = 0xFFFFFFFFUL;
  if (sys_flash(FL_WRITE, (unsigned long) RECP(fc_dir, i), rec,
					sizeof(rec), NULL, NULL) != OK)
	return(0);
  return(addr);
}


/*===========================================================================*
 *				fc_reserve				     *
 *===========================================================================*/
PRIVATE int fc_reserve()
{
/* Find erased-to-be pages for the job, or make room: each call writes at
 * most one thing (a "dead" mark, or starts a compaction). */
  unsigned long npages = (job.size + PAGE - 1) / PAGE, zero[2], addr;
  struct fcrec *r, *old;
  int i;

  if (!FREE_SLOT(RECP(fc_dir, NREC - 1))) {	/* directory full */
	job.state = J_COMPACT;
	return(OK);
  }
  fc_map();
  if ((addr = fc_find_run(npages)) != 0) {
	job.page = (addr - fc_base) / PAGE;
	job.state = J_ERASE;
	job.done = 0;
	return(OK);
  }
  /* Remove the oldest record that no process uses. */
  old = NULL;
  for (i = 0; i < NREC; i++) {
	r = RECP(fc_dir, i);
	if (FREE_SLOT(r)) break;
	if (!LIVE(r) || fc_running(r->addr)) continue;
	if (old == NULL || r->seq < old->seq) old = r;
  }
  if (old == NULL) return(ENOSPC);
  zero[0] = zero[1] = 0;
  return(sys_flash(FL_WRITE, (unsigned long) &old->dead0, zero,
						sizeof(zero), NULL, NULL));
}


/*===========================================================================*
 *				fc_compact_step				     *
 *===========================================================================*/
PRIVATE int fc_compact_step()
{
/* Copy the live records to the other directory page, which becomes the
 * active one: erase it (a step), copy 8 records per step, erase the old. */
  int d = !fc_dir, k;
  struct fcrec *r;
  unsigned long rec[6];

  switch (job.state) {
  case J_COMPACT:
	if (fc_format(d, fc_gen + 1) != OK) return(EIO);
	job.page = 0;
	job.done = 0;			/* records written so far */
	job.state = J_COMPACT_COPY;
	return(OK);
  case J_COMPACT_COPY:
	for (k = 0; k < 8 && job.page < NREC; job.page++) {
		r = RECP(fc_dir, job.page);
		if (FREE_SLOT(r)) { job.page = NREC; break; }
		if (!LIVE(r)) continue;
		rec[0] = r->crc; rec[1] = r->size; rec[2] = r->addr;
		rec[3] = r->seq; rec[4] = r->owner; rec[5] = r->flags;
		if (sys_flash(FL_WRITE, (unsigned long) RECP(d, job.done),
				rec, sizeof(rec), NULL, NULL) != OK)
			return(EIO);
		job.done++;
		k++;
	}
	if (job.page >= NREC) job.state = J_COMPACT_DROP;
	return(OK);
  case J_COMPACT_DROP:
	(void) sys_flash(FL_ERASE, DIRADDR(fc_dir), NULL, 0, NULL, NULL);
	fc_dir = d;			/* its header has the next generation */
	job.state = J_RESERVE;
	return(OK);
  }
  return(EIO);
}


/*===========================================================================*
 *				fc_busy					     *
 *===========================================================================*/
PUBLIC int fc_busy()
{
/* Is the cache stepping (its alarm a tick apart)?  The swap reserve shares
 * MM's one synchronous alarm (swap.c). */
  return(fc_size != 0 && !J_INSTALLING(job.state)
			&& (fc_unformatted || job.state != J_IDLE));
}


/*===========================================================================*
 *				fc_alarm				     *
 *===========================================================================*/
PRIVATE void fc_alarm(ticks)
int ticks;
{
/* Have SYN_ALRM_TASK send MM a CLOCK_INT in that many ticks (fc_step). */
  message m;

  m.m_type = SET_SYNC_AL;
  m.CLOCK_PROC_NR = MM_PROC_NR;
  m.DELTA_TICKS = (long) ticks;
  (void) sendrec(CLOCK, &m);
}


/*===========================================================================*
 *				fc_lend					     *
 *===========================================================================*/
PUBLIC int fc_lend()
{
/* An install wants the job (finst.c): a cache copy in progress is dropped
 * (the program is cached on a later run), and so is an install whose
 * caller is gone.  EBUSY: another process is installing. */
  struct mproc *rmp = &mproc[job.owner];

  if (J_INSTALLING(job.state) && (rmp->mp_flags & IN_USE)
			&& (unsigned long) rmp->mp_pid == job.vcrc)
	return(EBUSY);
  if (job.state != J_IDLE) close(job.fd);
  job.state = J_IDLE;
  return(OK);
}


/*===========================================================================*
 *				fc_take					     *
 *===========================================================================*/
PUBLIC int fc_take(end)
unsigned long end;		/* an install wants flash up to here */
{
/* #510: the installed region reaches into the cache's area, and the cache
 * gives way: the start of its text area moves up to the page after end.
 * The directories are at the region's end, so nothing is erased or
 * formatted: the records below the new start are marked dead (a double
 * word each, fc_bury: else a later boot with a lower start would find
 * them again over the install's text, #520), the ones above stay and
 * keep their texts, running or not.  EIO: a mark failed (the start stays
 * where it was, the install does not happen).
 * EBUSY: a program runs from a cached text below end (its pages are about
 * to be written over); ENOSPC: the cache would be left with no text page.
 * Called with the job lent to the install (fc_lend). */
  struct fcrec *r;
  unsigned long ob = fc_base, os = fc_size;
  int i;

  if (fc_size == 0 || end <= fc_base) return(OK);
  end = (end + PAGE - 1) & ~(PAGE - 1);
  if (end + (DIRPAGES + 1) * PAGE > fc_top) return(ENOSPC);
  if (!fc_unformatted) {
	for (i = 0; i < NREC; i++) {
		r = RECP(fc_dir, i);
		if (FREE_SLOT(r)) break;
		if (r->addr != 0xFFFFFFFFUL && r->addr < end
					&& fc_running(r->addr)) return(EBUSY);
	}
  }
  fc_size = fc_top - end;		/* (fc_top is fc_base + fc_size) */
  fc_base = end;
  if (!fc_unformatted && fc_bury() != OK) {
	fc_base = ob;
	fc_size = os;
	return(EIO);
  }
  return(OK);
}

/*===========================================================================*
 *				fc_return				     *
 *===========================================================================*/
PUBLIC void fc_return()
{
/* The install is over (its fd closed by finst.c): the cache's work, if
 * any was waiting, goes on. */
  job.state = J_IDLE;
  if (fc_size != 0 && fc_unformatted) fc_alarm(STEP_TICKS);
}


/*===========================================================================*
 *				fc_info					     *
 *===========================================================================*/
PUBLIC void fc_info(fi)
struct fcinfo *fi;
{
/* Summary for MEMINFO (free -v). */
  struct fcrec *r;
  int i;

  unsigned long b, n;

  memset(fi, 0, sizeof(*fi));
  if (sys_flash(FL_INFO, FL_LAYOUT_INST, NULL, 0, &b, &n) == OK) {
	fi->inst_base = b;
	fi->inst_size = n;
  }
  if (sys_flash(FL_INFO, FL_LAYOUT_SFSA, NULL, 0, &b, &n) == OK)
	fi->sfsa = b;
  fi->cache_base = fc_base;
  if (fc_size == 0 || fc_unformatted) return;
  fi->size = fc_size - DIRPAGES * PAGE;
  for (i = 0; i < NREC; i++) {
	r = RECP(fc_dir, i);
	if (FREE_SLOT(r)) break;
	if (!LIVE(r)) continue;
	fi->entries++;
	fi->used += (r->size + PAGE - 1) / PAGE * PAGE;
	if (fc_running(r->addr)) fi->running++;
  }
}

#endif /* CHIP == ARM_CM */
