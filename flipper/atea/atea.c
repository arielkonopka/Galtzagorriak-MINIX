/* atea.c - see atea.h.  Mirrors tools/ateasim.py, the Python reference. */
#include <string.h>
#include "atea.h"

#define PEND_MAGIC "GZPEND1"

struct st {
	struct atea_hw *hw;
	gz_u32 part;			/* first sector of the swap partition */
	gz_u32 psec;			/* sectors in it */
	gz_u8 sec[ATEA_SECTOR];		/* cache for the reader */
	gz_u32 cached;			/* sector in sec, ~0 = none */
};

static gz_u32 le32(const gz_u8 *p)
{
	return p[0] | p[1] << 8 | p[2] << 16 | (gz_u32)p[3] << 24;
}

static int rdsec(struct st *s, gz_u32 n, gz_u8 *buf)
{
	if (s->hw->sd_read(s->hw->ctx, s->part + n, buf) != 0)
		return -1;
	return 0;
}

/* gzu_read_fn over the staged file */
static long staged_read(void *ctx, gz_u32 off, void *buf, unsigned long n)
{
	struct st *s = ctx;
	gz_u8 *o = buf;
	unsigned long done = 0;

	while (done < n) {
		gz_u32 sn = (off + done) / ATEA_SECTOR;
		unsigned long in = (off + done) % ATEA_SECTOR, c;

		if (s->cached != sn) {
			if (rdsec(s, sn, s->sec) != 0) {
				s->cached = ~0u;
				return -1;
			}
			s->cached = sn;
		}
		c = ATEA_SECTOR - in;
		if (c > n - done)
			c = n - done;
		memcpy(o + done, s->sec + in, c);
		done += c;
	}
	return (long)done;
}

static int find_swap(struct st *s)
{
	gz_u8 mbr[ATEA_SECTOR];
	int i;

	if (s->hw->sd_read(s->hw->ctx, 0, mbr) != 0 ||
	    mbr[510] != 0x55 || mbr[511] != 0xAA)
		return -1;
	for (i = 0; i < 4; i++) {
		const gz_u8 *e = mbr + 446 + 16 * i;

		if (e[4] == 0x82) {
			s->part = le32(e + 8);
			s->psec = le32(e + 12);
			return 0;
		}
	}
	/* An "82/4" container (#584, mkpart): a type 81 partition whose
	 * sector 0 is the table of its swap subpartitions, absolute sectors.
	 * Its first subpartition is the staging area, as gzupdate chose it. */
	for (i = 0; i < 4; i++) {
		const gz_u8 *e = mbr + 446 + 16 * i;
		gz_u8 sub[ATEA_SECTOR];

		if (e[4] != 0x81 ||
		    s->hw->sd_read(s->hw->ctx, le32(e + 8), sub) != 0 ||
		    sub[510] != 0x55 || sub[511] != 0xAA || sub[446 + 4] != 0x82)
			continue;
		s->part = le32(sub + 446 + 8);
		s->psec = le32(sub + 446 + 12);
		return 0;
	}
	return -1;
}

static int vector_erased(struct atea_hw *hw, gz_u32 sys)
{
	const gz_u8 *p = hw->flash + (sys - hw->base);

	/* An erase cut short leaves the page in any state, not only 0xFF,
	 * and a cut double-word write leaves some of its bits: the vector,
	 * the meta word "GZMT" and the seal (a double word of zeros, the
	 * very last write of an install) must all be there. */
	return le32(p) == 0xFFFFFFFFu || le32(p + 4) == 0xFFFFFFFFu ||
	       le32(p + ATEA_META_OFF) != ATEA_META_MAGIC ||
	       le32(p + ATEA_SEAL_OFF) != 0 || le32(p + ATEA_SEAL_OFF + 4) != 0;
}

static int erased(const gz_u8 *p, gz_u32 n)
{
	while (n--)
		if (*p++ != 0xFF)
			return 0;
	return 1;
}

/* Writes one page of new data (page buffer, 4 KB, 0xFF padded) at addr:
 * compare first; erase if anything differs; program the non-erased words.
 * first: the vector (bytes 0..7) is left for last by the caller. */
static int put_page(struct atea_hw *hw, gz_u32 addr, const gz_u8 *want,
		    int first, int *wrote)
{
	const gz_u8 *cur = hw->flash + (addr - hw->base);
	gz_u32 i, a, b;

	if (memcmp(cur, want, ATEA_PAGE) == 0)
		return 0;
	if (!erased(cur, ATEA_PAGE)) {
		/* Only bits going 1 -> 0 can be programmed without erase,
		 * and the chip wants clean double words: erase. */
		if (hw->erase(hw->ctx, addr) != 0)
			return -1;
	}
	(*wrote)++;
	a = first ? 8 : 0;	/* first page: the vector comes last but one,
				 * the seal last */
	for (i = a; i < ATEA_PAGE; i += 8) {
		b = i;
		if (first && b == ATEA_SEAL_OFF)
			continue;
		if (erased(want + b, 8))
			continue;
		if (hw->prog(hw->ctx, addr + b, want + b, 8) != 0)
			return -1;
	}
	return 0;
}

/* The pending sector: epoch, size, SHA-512 of the staged file. */
static int read_pend(struct st *s, gz_u32 size, gz_u32 *epoch, gz_u8 *hash)
{
	gz_u8 p[ATEA_SECTOR];

	if (size % ATEA_SECTOR || size / ATEA_SECTOR + 1 > s->psec)
		return -1;
	if (rdsec(s, size / ATEA_SECTOR, p) != 0)
		return -1;
	if (memcmp(p, PEND_MAGIC, 8) != 0 || le32(p + 12) != size)
		return -1;
	*epoch = le32(p + 8);
	memcpy(hash, p + 16, 64);
	return 0;
}

static void fail(struct atea_hw *hw, const char *m)
{
	hw->say(hw->ctx, m);
}

int atea_step(struct atea_hw *hw, gz_u32 sys, gz_u32 sys_end,
	      const gz_u8 (*keys)[32], int nkeys, const char *board)
{
	static struct st s;
	static struct gzu_info info;
	static gz_u8 hbuf[ATEA_SECTOR], page[ATEA_PAGE];
	gz_u32 bkp = hw->bkp_get(hw->ctx), size, epoch, load, off, len, p;
	gz_u8 hash[64], h2[64];
	const struct gzu_sect *fs = 0;
	struct gzu_running run;
	const struct atea_meta *meta;
	const char *why;
	struct gz_sha512 sh;
	int i, wrote = 0, haspend, dead;

	dead = vector_erased(hw, sys);
	if ((bkp & ATEA_BKP_MASK) != ATEA_BKP_MAGIC) {
		bkp = ATEA_BKP_MAGIC;	/* backup domain lost or never set */
		hw->bkp_set(hw->ctx, bkp);
	}
	if ((bkp & ATEA_BKP_ARMED) && !dead) {
		/* A new image on trial (RS.16): the system clears ARMED when
		 * it has come up (RTCIOCCATEA); a start that never gets
		 * there counts. */
		gz_u32 t = (bkp & ATEA_BKP_TRIES) >> 4;

		if (t >= ATEA_MAX_TRIES) {
			hw->bkp_set(hw->ctx, ATEA_BKP_MAGIC);
			fail(hw, "The new version does not start");
			return ATEA_STOP;
		}
		bkp = (bkp & ~ATEA_BKP_TRIES) | (t + 1) << 4;
		hw->bkp_set(hw->ctx, bkp);
	}
	haspend = (bkp & ATEA_BKP_PEND) != 0;
	if (!haspend && !dead)
		return ATEA_BOOT;	/* the fast path: no card access */

	s.hw = hw;
	s.cached = ~0u;
	if (hw->sd_init(hw->ctx) != 0 || find_swap(&s) != 0) {
		fail(hw, dead ? "Insert the SD card" : "No SD card: update skipped");
		if (dead)
			return ATEA_STOP;
		hw->bkp_set(hw->ctx, bkp & ~ATEA_BKP_PEND);
		return ATEA_BOOT;
	}
	if (rdsec(&s, 0, hbuf) != 0 || gzu_check_header(hbuf, keys, nkeys, &info)) {
		fail(hw, dead ? "Nothing staged. Recovery: connect to a PC (DFU)"
			      : "Staged file refused");
		if (dead)
			return ATEA_STOP;
		hw->bkp_set(hw->ctx, bkp & ~ATEA_BKP_PEND);
		return ATEA_BOOT;
	}
	size = info.size;
	if (read_pend(&s, size, &epoch, hash) != 0 && !dead) {
		hw->bkp_set(hw->ctx, bkp & ~ATEA_BKP_PEND);
		return ATEA_BOOT;	/* no pending sector: already installed */
	}
	/* The file the pending sector vouches for is the file on the card. */
	if (!dead || read_pend(&s, size, &epoch, hash) == 0) {
		gz_sha512_init(&sh);
		for (p = 0; p < size; p += ATEA_SECTOR) {
			if (rdsec(&s, p / ATEA_SECTOR, hbuf) != 0) {
				fail(hw, "Card read error");
				return ATEA_STOP;
			}
			gz_sha512_update(&sh, hbuf, ATEA_SECTOR);
		}
		gz_sha512_final(&sh, h2);
		if (memcmp(h2, hash, 64) != 0) {
			fail(hw, "Staged file changed");
			return dead ? ATEA_STOP : ATEA_BOOT;
		}
	}
	/* Running system, for the release rules (RS.8, RS.13). */
	memset(&run, 0, sizeof run);
	run.board = board;
	run.epoch = -1;
	meta = (const struct atea_meta *)(hw->flash + (sys - hw->base) +
					  ATEA_META_OFF);
	if (!dead && meta->magic == ATEA_META_MAGIC) {
		run.epoch = meta->epoch;
		run.have_rel = 1;
		run.rel[0] = meta->rel[0];
		run.rel[1] = meta->rel[1];
		run.rel[2] = meta->rel[2];
	}
	/* An older epoch needs the press (RS.13): ask once, 30 s. */
	why = gzu_check(staged_read, &s, size, keys, nkeys, &run, &info,
			hbuf, sizeof hbuf);
	if (why && !dead && run.epoch >= 0 && info.epoch < (gz_u32)run.epoch &&
	    hw->ask(hw->ctx, "Older version. OK = install")) {
		run.downgrade = 1;
		why = gzu_check(staged_read, &s, size, keys, nkeys, &run,
				&info, hbuf, sizeof hbuf);
	}
	if (why) {
		fail(hw, why);
		if (dead)
			return ATEA_STOP;
		hw->bkp_set(hw->ctx, bkp & ~ATEA_BKP_PEND);
		return ATEA_BOOT;
	}
	for (i = 0; i < (int)info.nsect; i++)
		if (info.sect[i].type == GZU_FLASH) {
			fs = &info.sect[i];
			break;
		}
	if (!fs) {
		/* Only root/pkg sections: gzupdate installs those at run
		 * time.  Nothing for atea. */
		hw->bkp_set(hw->ctx, bkp & ~ATEA_BKP_PEND);
		return ATEA_BOOT;
	}
	load = fs->load;
	off = fs->off;
	len = fs->len;
	if (load != sys || load % ATEA_PAGE || len == 0 || load + len > sys_end ||
	    load + len < load) {
		fail(hw, "Update does not fit the flash");
		return dead ? ATEA_STOP : ATEA_BOOT;
	}
	/* The first page is erased first (when anything changes). */
	{
		gz_u32 npg = (len + ATEA_PAGE - 1) / ATEA_PAGE;
		gz_u32 np;
		int same = 1;

		for (np = 0; np < npg && same; np++) {
			gz_u32 n = len - np * ATEA_PAGE;

			if (n > ATEA_PAGE)
				n = ATEA_PAGE;
			if (staged_read(&s, off + np * ATEA_PAGE, page, n) != (long)n)
				goto rderr;
			memset(page + n, 0xFF, ATEA_PAGE - n);
			if (memcmp(hw->flash + (load - hw->base) + np * ATEA_PAGE,
				   page, ATEA_PAGE) != 0)
				same = 0;
		}
		hw->bkp_set(hw->ctx, ATEA_BKP_MAGIC | ATEA_BKP_PEND);
		if (!same && !erased(hw->flash + (load - hw->base), ATEA_PAGE) &&
		    hw->erase(hw->ctx, load) != 0)
			goto wrerr;
		for (np = 1; np < npg; np++) {
			gz_u32 n = len - np * ATEA_PAGE;

			if (n > ATEA_PAGE)
				n = ATEA_PAGE;
			if (staged_read(&s, off + np * ATEA_PAGE, page, n) != (long)n)
				goto rderr;
			memset(page + n, 0xFF, ATEA_PAGE - n);
			if (put_page(hw, load + np * ATEA_PAGE, page, 0, &wrote))
				goto wrerr;
		}
		/* the first page: all but the vector, then the vector */
		if (staged_read(&s, off, page, len > ATEA_PAGE ? ATEA_PAGE : len)
		    != (long)(len > ATEA_PAGE ? ATEA_PAGE : len))
			goto rderr;
		if (len < ATEA_PAGE)
			memset(page + len, 0xFF, ATEA_PAGE - len);
		if (put_page(hw, load, page, 1, &wrote))
			goto wrerr;
		if (memcmp(hw->flash + (load - hw->base), page, 8) != 0 &&
		    hw->prog(hw->ctx, load, page, 8) != 0)
			goto wrerr;
		if (len > ATEA_SEAL_OFF + 8 &&
		    memcmp(hw->flash + (load - hw->base) + ATEA_SEAL_OFF,
			   page + ATEA_SEAL_OFF, 8) != 0 &&
		    hw->prog(hw->ctx, load + ATEA_SEAL_OFF,
			     page + ATEA_SEAL_OFF, 8) != 0)
			goto wrerr;
	}
	/* Read back: the flash must hash to the signed hash. */
	gz_sha512(hw->flash + (load - hw->base), len, h2);
	if (memcmp(h2, fs->hash, 64) != 0) {
		fail(hw, "Flash does not read back. Recovery: connect to a PC (DFU)");
		return ATEA_STOP;
	}
	/* The image is whole: the file is done with (clear the pending
	 * sector), the new image starts on trial. */
	memset(hbuf, 0, sizeof hbuf);
	if (hw->sd_write(hw->ctx, s.part + size / ATEA_SECTOR, hbuf) != 0)
		fail(hw, "Card write error");
	hw->bkp_set(hw->ctx, ATEA_BKP_MAGIC | ATEA_BKP_ARMED);
	return ATEA_DONE;
rderr:
	fail(hw, "Card read error");
	return ATEA_STOP;
wrerr:
	fail(hw, "Flash write error. Recovery: connect to a PC (DFU)");
	return ATEA_STOP;
}
