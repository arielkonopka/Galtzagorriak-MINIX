/* SPDX-License-Identifier: GPL-3.0-or-later
 * dcutil - the user-space half of the encrypted /home (issue #584): the
 * key derivation from the passphrase, the backup file's layout and the
 * passphrase generator.  Plain C, no system calls: the same sources run
 * in dckey on the Flipper and in the PC test (tests/diskcrypt).
 *
 * The data key itself never gets here: the kernel makes it and wraps it
 * with the KEK this derives (<minix/diskcrypt.h>). */
#ifndef DCUTIL_H
#define DCUTIL_H

#include <minix/diskcrypt.h>

/* The longest passphrase dckey takes (the on-screen keyboard's field). */
#define DC_PASS_MAX	32
#define DC_GEN_MIN	12
#define DC_GEN_MAX	24

/* PBKDF2-HMAC-SHA-256 (RFC 8018), one output block: the 32 byte KEK. */
void dc_kdf(const char *pass, unsigned passlen,
	    const unsigned char salt[DC_SALTLEN], unsigned long iter,
	    unsigned char kek[DC_KEYLEN]);

/* The backup file: DC_BLOB_LEN bytes.  dc_blob_get: 0, or -1 for a file
 * that is not one of ours (magic, version, KDF id, length, iterations
 * outside 1..DC_ITER_MAX). */
#define DC_ITER_MAX	20000000UL
void dc_blob_put(unsigned char out[DC_BLOB_LEN], unsigned long iter,
		 const unsigned char salt[DC_SALTLEN],
		 const unsigned char wrapped[DC_WRAPLEN]);
int dc_blob_get(const unsigned char *in, unsigned len, unsigned long *iter,
		unsigned char salt[DC_SALTLEN], unsigned char wrapped[DC_WRAPLEN]);

/* The passphrase generator (#584, shared with the password app #587): the
 * characters the on-screen keyboard can type except the two quotes (88),
 * each drawn uniformly by rejection sampling; the length 12..24 drawn
 * the same way.  rnd(arg, buf, n) fills n random bytes, 0 or -1.  The
 * string (NUL terminated, at most DC_GEN_MAX + 1 bytes) goes into out;
 * returns its length, or -1 if rnd failed.  len: 0 = random, else fixed
 * (DC_GEN_MIN..DC_GEN_MAX, or any 1..DC_GEN_MAX for the app). */
#define DC_CHARSET_N	88
extern const char dc_charset[DC_CHARSET_N + 1];
int dc_gen(char *out, int len, int (*rnd)(void *arg, unsigned char *b, unsigned n),
	   void *arg);

/* The bits of entropy of a string of n characters of the charset (the
 * length itself not counted): n * 6.46, in tenths of a bit. */
unsigned dc_bits10(unsigned n);

/* Calibration: iterations that take about ms milliseconds, from a timed
 * run of n iterations that took ticks of hz per second; clamped to
 * 20000..DC_ITER_MAX.  (Pure arithmetic: dckey does the timing.) */
unsigned long dc_calibrate(unsigned long n, unsigned long ticks,
			   unsigned long hz, unsigned long ms);

#endif /* DCUTIL_H */
