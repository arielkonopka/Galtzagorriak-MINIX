/* dcmodel.c - see dcmodel.h.  Test code only: a compact AES-256. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <minix/diskcrypt.h>
#include "dcmodel.h"
#ifndef EKEYLOCKED
#define EKEYLOCKED 103
#endif

/*--------------------------- AES-256 ---------------------------*/
static unsigned char sbox[256], rsbox[256];

static unsigned char xt(unsigned char x) { return (unsigned char) ((x << 1) ^ ((x >> 7) * 0x1b)); }

static unsigned char gmul(unsigned char a, unsigned char b)
{
	unsigned char r = 0;

	while (b) {
		if (b & 1) r ^= a;
		a = xt(a);
		b >>= 1;
	}
	return r;
}

static void tables(void)
{
	unsigned char p = 1, q = 1, x;
	int i;

	if (sbox[0]) return;
	do {			/* the usual log-free S-box construction */
		p = p ^ (unsigned char) (p << 1) ^ ((p & 0x80) ? 0x1b : 0);
		q ^= q << 1; q ^= q << 2; q ^= q << 4;
		if (q & 0x80) q ^= 0x09;
		x = q ^ (unsigned char) ((q << 1) | (q >> 7)) ^ (unsigned char) ((q << 2) | (q >> 6))
		    ^ (unsigned char) ((q << 3) | (q >> 5)) ^ (unsigned char) ((q << 4) | (q >> 4));
		sbox[p] = x ^ 0x63;
	} while (p != 1);
	sbox[0] = 0x63;
	for (i = 0; i < 256; i++) rsbox[sbox[i]] = (unsigned char) i;
}

static void expand(const unsigned char key[32], unsigned char rk[240])
{
	int i;
	unsigned char t[4], rcon = 1;

	tables();
	memcpy(rk, key, 32);
	for (i = 32; i < 240; i += 4) {
		memcpy(t, rk + i - 4, 4);
		if (i % 32 == 0) {
			unsigned char u = t[0];

			t[0] = sbox[t[1]] ^ rcon; t[1] = sbox[t[2]];
			t[2] = sbox[t[3]]; t[3] = sbox[u];
			rcon = xt(rcon);
		} else if (i % 32 == 16) {
			t[0] = sbox[t[0]]; t[1] = sbox[t[1]];
			t[2] = sbox[t[2]]; t[3] = sbox[t[3]];
		}
		rk[i] = rk[i - 32] ^ t[0]; rk[i + 1] = rk[i - 31] ^ t[1];
		rk[i + 2] = rk[i - 30] ^ t[2]; rk[i + 3] = rk[i - 29] ^ t[3];
	}
}

static void addrk(unsigned char *s, const unsigned char *rk)
{
	int i;

	for (i = 0; i < 16; i++) s[i] ^= rk[i];
}

static void enc_block(const unsigned char rk[240], const unsigned char in[16], unsigned char out[16])
{
	unsigned char s[16], t[16];
	int r, i, c;

	memcpy(s, in, 16);
	addrk(s, rk);
	for (r = 1; r <= 14; r++) {
		for (i = 0; i < 16; i++) s[i] = sbox[s[i]];
		for (c = 0; c < 4; c++)		/* ShiftRows */
			for (i = 0; i < 4; i++) t[4 * c + i] = s[4 * ((c + i) % 4) + i];
		if (r < 14)
			for (c = 0; c < 4; c++) {
				unsigned char *a = t + 4 * c;
				unsigned char a0 = a[0], a1 = a[1], a2 = a[2], a3 = a[3];

				a[0] = xt(a0) ^ (xt(a1) ^ a1) ^ a2 ^ a3;
				a[1] = a0 ^ xt(a1) ^ (xt(a2) ^ a2) ^ a3;
				a[2] = a0 ^ a1 ^ xt(a2) ^ (xt(a3) ^ a3);
				a[3] = (xt(a0) ^ a0) ^ a1 ^ a2 ^ xt(a3);
			}
		memcpy(s, t, 16);
		addrk(s, rk + 16 * r);
	}
	memcpy(out, s, 16);
}

static void dec_block(const unsigned char rk[240], const unsigned char in[16], unsigned char out[16])
{
	unsigned char s[16], t[16];
	int r, i, c;

	memcpy(s, in, 16);
	addrk(s, rk + 16 * 14);
	for (r = 13; r >= 0; r--) {
		for (c = 0; c < 4; c++)		/* InvShiftRows */
			for (i = 0; i < 4; i++) t[4 * ((c + i) % 4) + i] = s[4 * c + i];
		for (i = 0; i < 16; i++) t[i] = rsbox[t[i]];
		addrk(t, rk + 16 * r);
		if (r > 0)
			for (c = 0; c < 4; c++) {
				unsigned char *a = t + 4 * c;
				unsigned char a0 = a[0], a1 = a[1], a2 = a[2], a3 = a[3];

				a[0] = gmul(a0, 14) ^ gmul(a1, 11) ^ gmul(a2, 13) ^ gmul(a3, 9);
				a[1] = gmul(a0, 9) ^ gmul(a1, 14) ^ gmul(a2, 11) ^ gmul(a3, 13);
				a[2] = gmul(a0, 13) ^ gmul(a1, 9) ^ gmul(a2, 14) ^ gmul(a3, 11);
				a[3] = gmul(a0, 11) ^ gmul(a1, 13) ^ gmul(a2, 9) ^ gmul(a3, 14);
			}
		memcpy(s, t, 16);
	}
	memcpy(out, s, 16);
}

/*------------------------ RFC 3394 key wrap --------------------*/
#define N 4		/* 32 bytes = four 64-bit halves */

void dc_kw_wrap(const unsigned char kek[32], const unsigned char *key,
		unsigned char out[40])
{
	unsigned char rk[240], a[8], b[16], r[N][8];
	int i, j;
	unsigned long t;

	expand(kek, rk);
	memset(a, 0xA6, 8);
	for (i = 0; i < N; i++) memcpy(r[i], key + 8 * i, 8);
	for (j = 0; j < 6; j++)
		for (i = 0; i < N; i++) {
			memcpy(b, a, 8);
			memcpy(b + 8, r[i], 8);
			enc_block(rk, b, b);
			t = (unsigned long) (N * j + i + 1);
			memcpy(a, b, 8);
			a[7] ^= (unsigned char) t;
			a[6] ^= (unsigned char) (t >> 8);
			memcpy(r[i], b + 8, 8);
		}
	memcpy(out, a, 8);
	for (i = 0; i < N; i++) memcpy(out + 8 + 8 * i, r[i], 8);
}

int dc_kw_unwrap(const unsigned char kek[32], const unsigned char in[40],
		 unsigned char key[32])
{
	unsigned char rk[240], a[8], b[16], r[N][8];
	int i, j;
	unsigned long t;

	expand(kek, rk);
	memcpy(a, in, 8);
	for (i = 0; i < N; i++) memcpy(r[i], in + 8 + 8 * i, 8);
	for (j = 5; j >= 0; j--)
		for (i = N - 1; i >= 0; i--) {
			t = (unsigned long) (N * j + i + 1);
			memcpy(b, a, 8);
			b[7] ^= (unsigned char) t;
			b[6] ^= (unsigned char) (t >> 8);
			memcpy(b + 8, r[i], 8);
			dec_block(rk, b, b);
			memcpy(a, b, 8);
			memcpy(r[i], b + 8, 8);
		}
	for (i = 0; i < 8; i++)
		if (a[i] != 0xA6) return -1;
	for (i = 0; i < N; i++) memcpy(key + 8 * i, r[i], 8);
	return 0;
}

/*--------------------------- the model -------------------------*/
static const unsigned char checkval[32] = "Galtzagorriak disk check value!!";

static int devpath(int fd, char *path, unsigned size)
{
	char l[64];
	int n;

	snprintf(l, sizeof l, "/proc/self/fd/%d", fd);
	if ((n = (int) readlink(l, path, size - 8)) < 0) return -1;
	path[n] = 0;
	return 0;
}

static int sidecar(const char *dev, const char *ext, char *out, unsigned size)
{
	return snprintf(out, size, "%s.%s", dev, ext) < (int) size ? 0 : -1;
}

static int exists(const char *dev, const char *ext)
{
	char p[300];

	return sidecar(dev, ext, p, sizeof p) == 0 && access(p, F_OK) == 0;
}

static int rdfile(const char *dev, const char *ext, void *b, int n)
{
	char p[300];
	int fd, r;

	if (sidecar(dev, ext, p, sizeof p) < 0 || (fd = open(p, O_RDONLY)) < 0) return -1;
	r = (int) read(fd, b, n);
	close(fd);
	return r == n ? 0 : -1;
}

static int wrfile(const char *dev, const char *ext, const void *b, int n)
{
	char p[300];
	int fd, r;

	if (sidecar(dev, ext, p, sizeof p) < 0
	    || (fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0600)) < 0) return -1;
	r = (int) write(fd, b, n);
	close(fd);
	return r == n ? 0 : -1;
}

/* The check sector: GZDC, version, slot, the check value encrypted (CBC,
 * IV 0) with the data key. */
static void make_sector(const unsigned char key[32], unsigned char s[512])
{
	unsigned char rk[240], iv[16];

	expand(key, rk);
	memset(s, 0, 512);
	memcpy(s, DC_MAGIC, 4);
	s[4] = DC_VERSION;
	s[5] = 1;
	memset(iv, 0, 16);
	memcpy(s + 8, checkval, 32);
	{
		int i;

		for (i = 0; i < 16; i++) s[8 + i] ^= iv[i];
		enc_block(rk, s + 8, s + 8);
		for (i = 0; i < 16; i++) s[24 + i] ^= s[8 + i];
		enc_block(rk, s + 24, s + 24);
	}
}

static int key_fits(const unsigned char key[32], const unsigned char s[512])
{
	unsigned char t[512];

	make_sector(key, t);
	return memcmp(t, s, 512) == 0;
}

static int randbytes(unsigned char *b, int n)
{
	int fd = open("/dev/urandom", O_RDONLY), r;

	if (fd < 0) return -1;
	r = (int) read(fd, b, n);
	close(fd);
	return r == n ? 0 : -1;
}

int dc_ioctl(int fd, unsigned long req, void *arg)
{
	char dev[256];
	unsigned char key[32], sec[512];
	int open_;

	if (devpath(fd, dev, sizeof dev) < 0) return -1;
	if (getenv("DCMODEL_NOLAYER")) { errno = ENOTTY; return -1; }	/* an old kernel */
	if (req == DCIOCSTATE && !exists(dev, "enc")) {
		*(int *) arg = DC_PLAIN;		/* an ordinary partition */
		return 0;
	}
	if (!exists(dev, "enc")) { errno = ENOTTY; return -1; }
	open_ = exists(dev, "slot") && getenv("DCMODEL_NOKEY") == NULL;
	if (req == DCIOCSTATE) {
		*(int *) arg = !exists(dev, "sector0") ? DC_BLANK
				: open_ ? DC_OPEN : DC_LOCKED;
		return 0;
	}
	if (req == DCIOCSLOT) {		/* the KEK's slot in the key-check sector */
		*(int *) arg = exists(dev, "sector0") ? 13 : 0;
		return 0;
	}
	if (req == DCIOCNEWKEY || req == DCIOCUNWRAP || req == DCIOCREWRAP) {
		struct dc_kw *kw = arg;

		if (req == DCIOCREWRAP) {
			if (!open_ || rdfile(dev, "slot", key, 32) < 0) { errno = EKEYLOCKED; return -1; }
			dc_kw_wrap(kw->dk_kek, key, kw->dk_wrapped);
			return 0;
		}
		if (open_) { errno = EEXIST; return -1; }
		if (kw->dk_sector == NULL) { errno = EINVAL; return -1; }
		if (kw->dk_slot != 0 && kw->dk_slot != 13) { errno = EIO; return -1; } /* does not load */
		if (getenv("DCMODEL_NOKEL") != NULL && kw->dk_slot != 0) { errno = EIO; return -1; }
		if (req == DCIOCNEWKEY) {
			if (randbytes(key, 32) < 0) { errno = EIO; return -1; }
			make_sector(key, sec);
			if (wrfile(dev, "slot", key, 32) < 0 || wrfile(dev, "sector0", sec, 512) < 0) {
				errno = EIO;
				return -1;
			}
			dc_kw_wrap(kw->dk_kek, key, kw->dk_wrapped);
			kw->dk_slot = 13;
			return 0;
		}
		if (rdfile(dev, "sector0", sec, 512) < 0) { errno = EIO; return -1; }
		if (dc_kw_unwrap(kw->dk_kek, kw->dk_wrapped, key) < 0 || !key_fits(key, sec)) {
			errno = EACCES;
			return -1;
		}
		if (wrfile(dev, "slot", key, 32) < 0) { errno = EIO; return -1; }
		kw->dk_slot = 13;
		return 0;
	}
	errno = ENOTTY;
	return -1;
}
