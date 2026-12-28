/* ateatest - atea.c against a flash model with a power cut at every
 * operation (ACS.3).  Usage: ateatest DIR [STEP]; DIR from updatetest.py. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "atea.h"

#define FBASE	0x08000000u
#define FSIZE	0x80000u
#define SYS	0x08004000u
#define SYSEND	0x0802F000u

static gz_u8 fl[FSIZE], card[4096 * 512], keys[1][32];
static unsigned long ops, cutat;
static gz_u32 bkp;
static int cutnow, fails, checks, asked_ans, lastsay;
static char say_last[100];
static unsigned rng = 12345;
/* Double words that ST's DFU loader programmed with ones: they read as
 * erased, but the chip refuses to program them (ECC) until the page is
 * erased (device, 2026-12-28: 0.1.6 written by DFU, its empty pages). */
static char ones[FSIZE / 8];
static unsigned long refused;

static unsigned rnd(void) { rng = rng * 1103515245 + 12345; return rng >> 8; }
static void ok(int c, const char *w, unsigned long n)
{
	checks++;
	if (!c) { fails++; printf("FAIL %s (cut %lu) %s\n", w, n, say_last); }
}

struct cut { int x; };
static int tick(void)
{
	ops++;
	if (cutat && ops >= cutat) { cutnow = 1; return 1; }
	return 0;
}
static int h_erase(void *c, gz_u32 a)
{
	gz_u32 o = a - FBASE, i;
	(void)c;
	if (a % 4096 || o >= FSIZE) { puts("bad erase"); exit(2); }
	if (tick())
		for (i = 0; i < 4096; i++)
			fl[o + i] = rnd();
	else {
		memset(fl + o, 0xFF, 4096);
		memset(ones + o / 8, 0, 4096 / 8);
	}
	return cutnow ? -1 : 0;
}
static int h_prog(void *c, gz_u32 a, const gz_u8 *s, gz_u32 n)
{
	gz_u32 o = a - FBASE, i;
	(void)c;
	if (a % 8 || n % 8 || o + n > FSIZE) { puts("bad prog"); exit(2); }
	for (i = 0; i < n; i++)
		if (fl[o + i] != 0xFF && !cutnow) { puts("prog over data"); exit(2); }
	for (i = 0; i < n; i += 8)
		if (ones[(o + i) / 8]) { refused++; return -1; }
	if (tick()) {
		for (i = 0; i < n; i++)
			fl[o + i] &= (rnd() & 1) ? s[i] : 0xFF;
		return -1;
	}
	memcpy(fl + o, s, n);
	return 0;
}
static int h_init(void *c) { (void)c; return 0; }
static int h_rd(void *c, gz_u32 s, gz_u8 *b)
{
	(void)c;
	if (s >= sizeof card / 512) return -1;
	memcpy(b, card + s * 512, 512);
	return 0;
}
static int h_wr(void *c, gz_u32 s, const gz_u8 *b)
{
	(void)c;
	if (s >= sizeof card / 512) return -1;
	memcpy(card + s * 512, b, 512);
	return 0;
}
static gz_u32 h_bg(void *c) { (void)c; return bkp; }
static void h_bs(void *c, gz_u32 v) { (void)c; bkp = v; }
static void h_say(void *c, const char *m)
{
	(void)c;
	strncpy(say_last, m, sizeof say_last - 1);
	lastsay++;
}
static int h_ask(void *c, const char *m) { (void)c; (void)m; return asked_ans; }

static struct atea_hw hw = { 0, h_init, h_rd, h_wr, fl, FBASE, h_erase,
			     h_prog, h_bg, h_bs, h_say, h_ask };

static long memrd(void *c, gz_u32 o, void *b, unsigned long n)
{
	struct { const gz_u8 *p; long n; } *m = c;
	if (o >= (gz_u32)m->n) return 0;
	if (o + n > (gz_u32)m->n) n = m->n - o;
	memcpy(b, m->p + o, n);
	return n;
}

static gz_u8 *load(const char *p, long *n)
{
	FILE *f = fopen(p, "rb");
	gz_u8 *b;
	if (!f) return 0;
	fseek(f, 0, SEEK_END);
	*n = ftell(f);
	rewind(f);
	b = malloc(*n);
	if (fread(b, 1, *n, f) != (size_t)*n) exit(2);
	fclose(f);
	return b;
}
static void le(gz_u8 *p, gz_u32 v)
{
	p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}

/* the card: MBR with a 0x82 partition at sector 8; the file at its sector
 * 0, the pending sector after it (pend: 0 none) */
static int container;	/* argv[3] "container": an "82/4" card (#620) */

static void mkcard(const gz_u8 *f, long n, int pend)
{
	gz_u8 *e = card + 446;
	gz_u8 h[64];

	memset(card, 0, sizeof card);
	card[510] = 0x55; card[511] = 0xAA;
	if (container) {
		/* a type 81 container at sector 4 whose sector 0 is the table
		 * of the swap subpartition at sector 8 (as mkpart makes it) */
		gz_u8 *s = card + 4 * 512;

		e[4] = 0x81;
		le(e + 8, 4);
		le(e + 12, 3000);	/* room behind the swap for the rollback copy */
		s[510] = 0x55; s[511] = 0xAA;
		s[446 + 4] = 0x82;
		le(s + 446 + 8, 8);
		le(s + 446 + 12, 100);
	} else {
		e[4] = 0x82;
		le(e + 8, 8);
		le(e + 12, 100);
	}
	memcpy(card + 8 * 512, f, n);
	if (pend) {
		gz_u8 *p = card + 8 * 512 + n;
		memcpy(p, "GZPEND1", 8);
		le(p + 8, 7);
		le(p + 12, n);
		gz_sha512(f, n, h);
		memcpy(p + 16, h, 64);
	}
}

static void oldimage(int epoch)
{
	gz_u32 i;
	memset(fl, 0xFF, sizeof fl);
	for (i = 0; i < 20000; i++)
		fl[SYS - FBASE + i] = rnd();
	fl[SYS - FBASE + 3] = 0x20;		/* a plausible SP */
	{
		struct atea_meta m = { ATEA_META_MAGIC, 0, { 0, 0 }, { 0, 8, 2, 0 } };
		m.epoch = epoch;
		memcpy(fl + SYS - FBASE + ATEA_META_OFF, &m, sizeof m);
	}
}

int main(int argc, char **argv)
{
	char path[300];
	gz_u8 *f;
	long n;
	int step = argc > 2 ? atoi(argv[2]) : 1, state, r, tries, bk;
	unsigned long k, nops = 0;
	gz_u32 len = 0, off = 0, load_ = 0, i;
	FILE *kf;
	char line[200];
	unsigned v;

	if (argc < 2) return 2;
	container = argc > 3 && strcmp(argv[3], "container") == 0;
	snprintf(path, sizeof path, "%s/trusted.pub", argv[1]);
	if (!(kf = fopen(path, "r")) || !fgets(line, sizeof line, kf)) return 2;
	for (i = 0; i < 32; i++) { sscanf(line + 2 * i, "%2x", &v); keys[0][i] = v; }
	fclose(kf);
	snprintf(path, sizeof path, "%s/good.update", argv[1]);
	f = load(path, &n);
	if (!f) { puts("no good.update"); return 2; }
	{
		struct gzu_info in;
		static gz_u8 buf[512];
		struct { const gz_u8 *p; long n; } m = { f, n };
		const char *why = gzu_check(memrd, &m, n,
				(const gz_u8 (*)[32])keys, 1, 0, &in, buf, 512);
		if (why) { printf("check: %s\n", why); return 2; }
		for (i = 0; i < in.nsect; i++)
			if (in.sect[i].type == GZU_FLASH) {
				len = in.sect[i].len; off = in.sect[i].off;
				load_ = in.sect[i].load;
			}
		if (load_ != SYS) { puts("load address"); return 2; }
	}
	(void)off;
	memset(fl, 0xFF, sizeof fl);
	mkcard(f, n, 1);
	bkp = 0; cutat = 0; cutnow = 0; ops = 0;
	r = atea_step(&hw, SYS, SYSEND, (const gz_u8 (*)[32])keys, 1, "flipper-f7");
	ok(r == ATEA_DONE, "clean install on a dead image", 0);
	if (r != ATEA_DONE) { printf("  %s\n", say_last); return 1; }
	nops = ops;
	/* The expected flash content: take it from this clean run. */
	{
		static gz_u8 want[FSIZE];
		memcpy(want, fl, sizeof fl);
		ok(*(gz_u32 *)(fl + SYS - FBASE + 4) != 0xFFFFFFFFu, "vector", 0);
		ok(memcmp(card + 8 * 512 + n, "\0\0\0\0\0\0\0\0", 8) == 0,
		   "pending cleared", 0);
		ok((bkp & ATEA_BKP_ARMED) != 0, "armed", 0);
		/* fast path: no card access, nothing done */
		ops = 0;
		r = atea_step(&hw, SYS, SYSEND, (const gz_u8 (*)[32])keys, 1, "flipper-f7");
		ok(r == ATEA_BOOT && ops == 0, "nothing pending: boot", 0);

		for (state = 0; state < 3; state++) {
			/* 0: erased flash, 1: older image (epoch 3), 2: the
			 * new image already there but pending (no change) */
			for (k = 1; k <= nops + 2; k += step) {
				for (bk = state == 1; bk < 2; bk++) {
					if (state == 0) memset(fl, 0xFF, sizeof fl);
					else if (state == 1) oldimage(3);
					else memcpy(fl, want, sizeof fl);
					mkcard(f, n, 1);
					bkp = bk ? ATEA_BKP_MAGIC | ATEA_BKP_PEND : 0;
					if (state == 2 && !bk) bkp = 0;
					cutat = k; cutnow = 0; ops = 0;
					tries = 0;
					for (;;) {
						r = atea_step(&hw, SYS, SYSEND,
							(const gz_u8 (*)[32])keys, 1,
							"flipper-f7");
						if (!cutnow) break;
						/* power came back */
						cutnow = 0; cutat = 0; ops = 0;
						if (++tries > 3) break;
						/* maybe the backup domain survived, maybe not */
						if (rnd() & 1) bkp = 0;
					}
					if (state == 2) {
						/* nothing to do for the flash, but pending */
						ok(r == ATEA_DONE || r == ATEA_BOOT, "state2 result", k);
					} else
						{ if (r != ATEA_DONE) printf("state %d bk %d tries %d r %d\n", state, bk, tries, r); ok(r == ATEA_DONE, "installed after cuts", k); }
					if (r == ATEA_DONE)
						ok(!memcmp(fl + SYS - FBASE, want + SYS - FBASE,
							   (size_t)len), "image equals", k);
					if (tries > 1)
						ok(0, "needed more than one restart", k);
				}
			}
		}
	}

	/* A system written by DFU: every double word of ones in it refuses to
	 * be programmed.  An update must still go in, at once and after a cut. */
	ok(len > 8192 && memcmp(f + off + 4096, "\377\377\377\377", 4) != 0,
	   "the new image has a second page", 0);
	for (k = 0; k <= nops + 2; k += k ? step * 7 : 1) {
		gz_u32 o;

		oldimage(3);
		/* its second page is empty, where the new image has code */
		memset(fl + SYS - FBASE + 4096, 0xFF, 4096);
		for (o = SYS - FBASE; o < SYSEND - FBASE; o += 8)
			ones[o / 8] = !memcmp(fl + o, "\377\377\377\377\377\377\377\377", 8);
		mkcard(f, n, 1);
		bkp = ATEA_BKP_MAGIC | ATEA_BKP_PEND;
		cutat = k; cutnow = 0; ops = 0; refused = 0;
		for (tries = 0; tries < 3; tries++) {
			r = atea_step(&hw, SYS, SYSEND,
				      (const gz_u8 (*)[32])keys, 1, "flipper-f7");
			if (!cutnow) break;
			cutnow = 0; cutat = 0; ops = 0;
		}
		ok(r == ATEA_DONE && refused == 0, "update over a DFU-written system", k);
	}
	/* the same with the first page empty too */
	memset(fl, 0xFF, sizeof fl);
	memset(ones, 1, sizeof ones);
	mkcard(f, n, 1);
	bkp = 0; cutat = 0; cutnow = 0; ops = 0; refused = 0;
	r = atea_step(&hw, SYS, SYSEND, (const gz_u8 (*)[32])keys, 1, "flipper-f7");
	ok(r == ATEA_DONE && refused == 0, "install over DFU's ones", 0);
	memset(ones, 0, sizeof ones);

	if (container) {
		/* the rollback copy (#627): the running image is saved before
		 * an install, a start that never commits goes back to it, and
		 * a dead image comes back from it without a staged file */
		static gz_u8 old[FSIZE];
		gz_u32 il = SYSEND - SYS;

		while (il >= 4096 && fl[SYS - FBASE + il - 1] == 0xFF) il -= 4096;
		oldimage(3);
		memcpy(old, fl, sizeof fl);
		mkcard(f, n, 1);
		bkp = ATEA_BKP_MAGIC | ATEA_BKP_PEND; cutat = 0; cutnow = 0; ops = 0;
		r = atea_step(&hw, SYS, SYSEND, (const gz_u8 (*)[32])keys, 1, "flipper-f7");
		ok(r == ATEA_DONE, "install over a good image", 0);
		ok(memcmp(card + 108 * 512, "GZBACK1", 8) == 0, "rollback header", 0);
		ok(memcmp(card + 109 * 512, old + SYS - FBASE, 20000) == 0,
		   "rollback copy is the old image", 0);
		ok(memcmp(fl + SYS - FBASE, old + SYS - FBASE, 20000) != 0,
		   "new image installed", 0);
		/* the new system never commits: three failed starts, then back */
		for (k = 0; k < 4; k++) {
			r = atea_step(&hw, SYS, SYSEND, (const gz_u8 (*)[32])keys, 1,
				      "flipper-f7");
			if (r != ATEA_BOOT) break;
		}
		ok(k == 3 && r == ATEA_DONE, "back after three failed starts", k);
		ok(memcmp(fl + SYS - FBASE, old + SYS - FBASE, 20000) == 0,
		   "old image is back", 0);
		ok(!(bkp & ATEA_BKP_ARMED), "trial over", 0);
		/* a dead image and nothing staged: from the copy, with cuts */
		for (k = 1; k < 400; k += 7) {
			memset(fl, 0xFF, sizeof fl);
			memset(card + 8 * 512, 0, 512);	/* no staged file */
			cutat = k; cutnow = 0; ops = 0; tries = 0; bkp = 0;
			for (;;) {
				r = atea_step(&hw, SYS, SYSEND,
					      (const gz_u8 (*)[32])keys, 1, "flipper-f7");
				if (!cutnow) break;
				cutnow = 0; cutat = 0; ops = 0;
				if (++tries > 3) break;
			}
			ok(r == ATEA_DONE, "dead image restored", k);
			ok(memcmp(fl + SYS - FBASE, old + SYS - FBASE, il) == 0,
			   "restored image equals", k);
		}
		/* a damaged copy is not used */
		memset(fl, 0xFF, sizeof fl);
		card[110 * 512] ^= 1;
		cutat = 0; bkp = 0;
		r = atea_step(&hw, SYS, SYSEND, (const gz_u8 (*)[32])keys, 1, "flipper-f7");
		ok(r == ATEA_STOP, "damaged copy refused", 0);
	}
	printf("ateatest: %d checks, %d failures, %lu operations in a clean install\n",
	       checks, fails, nops);
	free(f);
	return fails != 0;
}
