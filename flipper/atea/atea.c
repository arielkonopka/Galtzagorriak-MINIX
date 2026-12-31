/* atea.c - see atea.h.  Mirrors tools/ateasim.py, the Python reference. */
#include <string.h>
#include "atea.h"

#define PEND_MAGIC "GZPEND1"
#define BACK_MAGIC "GZBACK1"

struct st {
	struct atea_hw *hw;
	gz_u32 part;			/* first sector of the swap partition */
	gz_u32 psec;			/* sectors in it */
	gz_u32 bpart, bsec;		/* the rollback area (0: none) */
	gz_u8 sec[ATEA_SECTOR];		/* cache for the reader */
	gz_u32 cached;			/* sector in sec, ~0 = none */
};

static gz_u32 le32(const gz_u8 *p)
{
	return p[0] | p[1] << 8 | p[2] << 16 | (gz_u32)p[3] << 24;
}

static void le32w(gz_u8 *p, gz_u32 v)
{
	p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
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
		/* The rollback area (#627): what is left of the container
		 * behind its last subpartition (mkpart -r leaves 1 MiB). */
		{
			gz_u32 end = le32(e + 8) + le32(e + 12), top = 0, a;
			int j;

			for (j = 0; j < 4; j++)
				if (sub[446 + 16 * j + 4] != 0 &&
				    (a = le32(sub + 446 + 16 * j + 8) +
				     le32(sub + 446 + 16 * j + 12)) > top)
					top = a;
			if (top != 0 && end > top && end - top >= 16) {
				s->bpart = top;
				s->bsec = end - top;
			}
		}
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
	/* Erased always, also a page that reads as empty: ST's DFU loader
	 * programs the ones of its file too, and the chip refuses to program
	 * such a double word again (device, 2026-12-28: the update from 0.1.6
	 * stopped at the first empty page).  write_image has just erased the
	 * first page. */
	if (!first && hw->erase(hw->ctx, addr) != 0)
		return -1;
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

/* Writes len bytes read at off of the card file (reader s) into flash at
 * load: the first page erased first, its vector last (a cut at any point
 * leaves an image that cannot start).  0, -1 card read error, -2 flash
 * write error.  Shared by the install and the rollback. */
static int write_image(struct st *s, gz_u32 off, gz_u32 len, gz_u32 load)
{
	struct atea_hw *hw = s->hw;
	static gz_u8 page[ATEA_PAGE];
	int wrote = 0;
	gz_u32 npg = (len + ATEA_PAGE - 1) / ATEA_PAGE;
	gz_u32 np;
	int same = 1;

	for (np = 0; np < npg && same; np++) {
		gz_u32 n = len - np * ATEA_PAGE;

		if (n > ATEA_PAGE)
			n = ATEA_PAGE;
		if (staged_read(s, off + np * ATEA_PAGE, page, n) != (long)n)
			return -1;
		memset(page + n, 0xFF, ATEA_PAGE - n);
		if (memcmp(hw->flash + (load - hw->base) + np * ATEA_PAGE,
			   page, ATEA_PAGE) != 0)
			same = 0;
	}
	hw->bkp_set(hw->ctx, ATEA_BKP_MAGIC | ATEA_BKP_PEND);
	if (!same && hw->erase(hw->ctx, load) != 0)
		return -2;
	for (np = 1; np < npg; np++) {
		gz_u32 n = len - np * ATEA_PAGE;

		if (n > ATEA_PAGE)
			n = ATEA_PAGE;
		if (staged_read(s, off + np * ATEA_PAGE, page, n) != (long)n)
			return -1;
		memset(page + n, 0xFF, ATEA_PAGE - n);
		if (put_page(hw, load + np * ATEA_PAGE, page, 0, &wrote))
			return -2;
	}
	/* the first page: all but the vector, then the vector */
	if (staged_read(s, off, page, len > ATEA_PAGE ? ATEA_PAGE : len)
	    != (long)(len > ATEA_PAGE ? ATEA_PAGE : len))
		return -1;
	if (len < ATEA_PAGE)
		memset(page + len, 0xFF, ATEA_PAGE - len);
	if (put_page(hw, load, page, 1, &wrote))
		return -2;
	if (memcmp(hw->flash + (load - hw->base), page, 8) != 0 &&
	    hw->prog(hw->ctx, load, page, 8) != 0)
		return -2;
	if (len > ATEA_SEAL_OFF + 8 &&
	    memcmp(hw->flash + (load - hw->base) + ATEA_SEAL_OFF,
		   page + ATEA_SEAL_OFF, 8) != 0 &&
	    hw->prog(hw->ctx, load + ATEA_SEAL_OFF,
		     page + ATEA_SEAL_OFF, 8) != 0)
		return -2;
	return 0;
}


/* ---- the rollback copy (#627) ----
 * A raw area behind the container's last subpartition: sector 0 "GZBACK1",
 * epoch, length, SHA-512 of the image; the image (the running system, as
 * it lies in flash) from sector 1.  The header is cleared first and
 * written last, so a cut leaves no half copy that looks whole. */
static gz_u32 image_len(struct atea_hw *hw, gz_u32 sys, gz_u32 sys_end)
{
	gz_u32 len = sys_end - sys;

	while (len >= ATEA_PAGE &&
	       erased(hw->flash + (sys - hw->base) + len - ATEA_PAGE, ATEA_PAGE))
		len -= ATEA_PAGE;
	return len;
}

/* 0 saved (or already there), -1 no area or no room. */
static int backup(struct st *s, gz_u32 sys, gz_u32 sys_end)
{
	struct atea_hw *hw = s->hw;
	const gz_u8 *img = hw->flash + (sys - hw->base);
	static gz_u8 hd[ATEA_SECTOR];
	gz_u8 h[64];
	gz_u32 len = image_len(hw, sys, sys_end), i;

	if (s->bsec == 0 || len < ATEA_PAGE ||
	    len / ATEA_SECTOR + 1 > s->bsec ||
	    vector_erased(hw, sys))
		return -1;
	gz_sha512(img, len, h);
	if (hw->sd_read(hw->ctx, s->bpart, hd) == 0 &&
	    memcmp(hd, BACK_MAGIC, 8) == 0 && le32(hd + 12) == len &&
	    memcmp(hd + 16, h, 64) == 0)
		return 0;		/* this very image is saved already */
	memset(hd, 0, sizeof hd);
	if (hw->sd_write(hw->ctx, s->bpart, hd) != 0)
		return -1;
	for (i = 0; i < len / ATEA_SECTOR; i++)
		if (hw->sd_write(hw->ctx, s->bpart + 1 + i,
				 img + i * ATEA_SECTOR) != 0)
			return -1;
	memcpy(hd, BACK_MAGIC, 8);
	le32w(hd + 8, ((const struct atea_meta *)(img + ATEA_META_OFF))->epoch);
	le32w(hd + 12, len);
	memcpy(hd + 16, h, 64);
	return hw->sd_write(hw->ctx, s->bpart, hd) == 0 ? 0 : -1;
}

/* The saved system back into flash.  0 done, -1 none or damaged, -2 the
 * flash could not be written. */
static int restore(struct st *s, gz_u32 sys, gz_u32 sys_end)
{
	struct atea_hw *hw = s->hw;
	static gz_u8 hd[ATEA_SECTOR];
	struct gz_sha512 sh;
	gz_u8 h[64];
	gz_u32 len, i;

	if (s->bsec == 0 || hw->sd_read(hw->ctx, s->bpart, hd) != 0 ||
	    memcmp(hd, BACK_MAGIC, 8) != 0)
		return -1;
	len = le32(hd + 12);
	if (len < ATEA_PAGE || len % ATEA_PAGE || sys + len > sys_end ||
	    len / ATEA_SECTOR + 1 > s->bsec)
		return -1;
	gz_sha512_init(&sh);
	for (i = 0; i < len / ATEA_SECTOR; i++) {
		static gz_u8 b[ATEA_SECTOR];

		if (hw->sd_read(hw->ctx, s->bpart + 1 + i, b) != 0)
			return -1;
		gz_sha512_update(&sh, b, ATEA_SECTOR);
	}
	gz_sha512_final(&sh, h);
	if (memcmp(h, hd + 16, 64) != 0)
		return -1;
	s->part = s->bpart + 1;		/* the reader now reads the copy */
	s->cached = ~0u;
	if (write_image(s, 0, len, sys) != 0)
		return -2;
	gz_sha512(hw->flash + (sys - hw->base), len, h);
	return memcmp(h, hd + 16, 64) == 0 ? 0 : -2;
}

static struct st s;

int atea_step(struct atea_hw *hw, gz_u32 sys, gz_u32 sys_end,
	      const gz_u8 (*keys)[32], int nkeys, const char *board)
{
	static struct gzu_info info;
	static gz_u8 hbuf[ATEA_SECTOR];
	const char *now;
	gz_u32 bkp = hw->bkp_get(hw->ctx), size, epoch, load, off, len, p;
	gz_u8 hash[64], h2[64];
	const struct gzu_sect *fs = 0;
	struct gzu_running run;
	const struct atea_meta *meta;
	const char *why;
	struct gz_sha512 sh;
	int i, r, haspend, dead;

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
			s.hw = hw;
			s.cached = ~0u;
			if (hw->sd_init(hw->ctx) == 0 && find_swap(&s) == 0) {
				fail(hw, "The new version did not start. Going back");
				if (restore(&s, sys, sys_end) == 0)
					return ATEA_DONE;
			}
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
		if (dead && restore(&s, sys, sys_end) == 0) {
			hw->bkp_set(hw->ctx, ATEA_BKP_MAGIC);
			fail(hw, "Going back to the saved system");
			return ATEA_DONE;
		}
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
	/* The running system is saved first, unless it is itself an install
	 * not yet committed (its copy is the last good one). */
	now = ATEA_NOW_S "Writing the new one";
	if (!dead && !(bkp & ATEA_BKP_ARMED)) {
		hw->say(hw->ctx, ATEA_NOW_S "Saving the old system");
		if (backup(&s, sys, sys_end) != 0)
			now = ATEA_NOW_S "No rollback copy on this card";
	}
	hw->say(hw->ctx, now);		/* it stays for the whole write */
	s.cached = ~0u;
	if ((r = write_image(&s, off, len, load)) != 0)
		goto err;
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
err:
	fail(hw, r == -1 ? "Card read error"
		: "Flash write error. Recovery: connect to a PC (DFU)");
	return ATEA_STOP;
}
