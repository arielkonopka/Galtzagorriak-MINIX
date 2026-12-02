/* SPDX-License-Identifier: GPL-3.0-or-later
 * dcutil - see dcutil.h. */
#include <string.h>
#include "dcutil.h"
#include "../u2f/sha256.h"

/* PBKDF2, RFC 8018: U1 = HMAC(pass, salt || 00000001), Ui = HMAC(pass, U(i-1)),
 * the output the XOR of all of them.  The key block of the HMAC is hashed
 * once, then copied for each round: two compressions per iteration. */
void dc_kdf(const char *pass, unsigned passlen,
	    const unsigned char salt[DC_SALTLEN], unsigned long iter,
	    unsigned char kek[DC_KEYLEN])
{
	struct hmac256 base, c;
	unsigned char u[32];
	unsigned long i;
	unsigned j;
	static const unsigned char one[4] = { 0, 0, 0, 1 };

	hmac256_init(&base, (const unsigned char *) pass, passlen);
	c = base;
	hmac256_update(&c, salt, DC_SALTLEN);
	hmac256_update(&c, one, 4);
	hmac256_final(&c, u);
	memcpy(kek, u, 32);
	for (i = 1; i < iter; i++) {
		c = base;
		hmac256_update(&c, u, 32);
		hmac256_final(&c, u);
		for (j = 0; j < 32; j++) kek[j] ^= u[j];
	}
	memset(u, 0, sizeof(u));
	memset(&c, 0, sizeof(c));
	memset(&base, 0, sizeof(base));
}

static void put32(unsigned char *p, unsigned long v)
{
	p[0] = (unsigned char) v;
	p[1] = (unsigned char) (v >> 8);
	p[2] = (unsigned char) (v >> 16);
	p[3] = (unsigned char) (v >> 24);
}

static unsigned long get32(const unsigned char *p)
{
	return p[0] | (unsigned long) p[1] << 8 | (unsigned long) p[2] << 16
		| (unsigned long) p[3] << 24;
}

void dc_blob_put(unsigned char out[DC_BLOB_LEN], unsigned long iter,
		 const unsigned char salt[DC_SALTLEN],
		 const unsigned char wrapped[DC_WRAPPED])
{
	memset(out, 0, DC_BLOB_LEN);
	memcpy(out, DC_BLOB_MAGIC, 4);
	out[4] = DC_BLOB_VERSION;
	out[5] = DC_KDF_PBKDF2;
	put32(out + 8, iter);
	memcpy(out + 12, salt, DC_SALTLEN);
	memcpy(out + DC_BLOB_HDR, wrapped, DC_WRAPPED);
}

int dc_blob_get(const unsigned char *in, unsigned len, unsigned long *iter,
		unsigned char salt[DC_SALTLEN], unsigned char wrapped[DC_WRAPPED])
{
	unsigned long n;

	if (len != DC_BLOB_LEN || memcmp(in, DC_BLOB_MAGIC, 4) != 0
	    || in[4] != DC_BLOB_VERSION || in[5] != DC_KDF_PBKDF2
	    || in[6] != 0 || in[7] != 0)
		return -1;
	n = get32(in + 8);
	if (n < 1 || n > DC_ITER_MAX) return -1;
	*iter = n;
	memcpy(salt, in + 12, DC_SALTLEN);
	memcpy(wrapped, in + DC_BLOB_HDR, DC_WRAPPED);
	return 0;
}

/* The 26 specials of the on-screen keyboard (gui/winsrv.c kb_rows) minus
 * ' and ", with the 62 letters and digits. */
const char dc_charset[DC_CHARSET_N + 1] =
	"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
	".,-_/:;!?@#&*()+=<>[]%$~^|";

/* A uniform number 0..n-1 (n <= 256): bytes above the largest multiple
 * of n are thrown away (no modulo bias). */
static int draw(unsigned n, int (*rnd)(void *, unsigned char *, unsigned),
		void *arg)
{
	unsigned char b;
	unsigned lim = 256 / n * n;

	for (;;) {
		if (rnd(arg, &b, 1) < 0) return -1;
		if (b < lim) return b % n;
	}
}

int dc_gen(char *out, int len, int (*rnd)(void *arg, unsigned char *b, unsigned n),
	   void *arg)
{
	int i, c;

	if (len == 0) {
		if ((c = draw(DC_GEN_MAX - DC_GEN_MIN + 1, rnd, arg)) < 0)
			return -1;
		len = DC_GEN_MIN + c;
	}
	if (len < 1 || len > DC_GEN_MAX) return -1;
	for (i = 0; i < len; i++) {
		if ((c = draw(DC_CHARSET_N, rnd, arg)) < 0) {
			memset(out, 0, DC_GEN_MAX + 1);
			return -1;
		}
		out[i] = dc_charset[c];
	}
	out[len] = 0;
	return len;
}

/* log2(88) = 6.4594 */
unsigned dc_bits10(unsigned n)
{
	return n * 6459 / 100;
}

unsigned long dc_calibrate(unsigned long n, unsigned long ticks,
			   unsigned long hz, unsigned long ms)
{
	unsigned long r;

	if (ticks == 0) ticks = 1;		/* the timer is coarse: be careful */
	/* iterations per second = n * hz / ticks; times ms / 1000 */
	r = n * hz / ticks * ms / 1000;
	if (r < 20000UL) r = 20000UL;
	if (r > DC_ITER_MAX) r = DC_ITER_MAX;
	return r;
}
