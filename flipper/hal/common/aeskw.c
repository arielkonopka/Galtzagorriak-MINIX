/* AES key wrap, RFC 3394 (#584), on the HAL's AES (hal_aes_crypt, the key
 * set or loaded before): AES1 on the Flipper, software on QEMU.  Default IV
 * A6A6A6A6A6A6A6A6.  A wrap only encrypts and an unwrap only decrypts, so
 * either works with a key CPU2 loaded from its storage. */
#include <stdint.h>
#include <string.h>
#include "hal.h"

int hal_aes_kw_wrap(const uint8_t *in, unsigned n, uint8_t *out)
{
	uint8_t b[16];
	unsigned j, i, k = n / 8;
	uint64_t t;

	if (n < 16 || n % 8) return -1;
	memset(out, 0xA6, 8);
	memcpy(out + 8, in, n);
	for (j = 0; j < 6; j++)
		for (i = 1; i <= k; i++) {
			memcpy(b, out, 8);
			memcpy(b + 8, out + 8 * i, 8);
			if (hal_aes_crypt(1, NULL, b, b, 16) < 0) return -1;
			t = (uint64_t) k * j + i;
			for (n = 0; n < 8; n++) b[7 - n] ^= (uint8_t) (t >> (8 * n));
			memcpy(out, b, 8);
			memcpy(out + 8 * i, b + 8, 8);
		}
	memset(b, 0, sizeof b);
	return 0;
}

/* n + 8 bytes in to n bytes out: 0, -1 on error, -2 when the integrity
 * check fails (a wrong key or damaged data: out is wiped). */
int hal_aes_kw_unwrap(const uint8_t *in, unsigned n, uint8_t *out)
{
	uint8_t a[8], b[16];
	unsigned j, i, k = n / 8, m;
	uint64_t t;

	if (n < 16 || n % 8) return -1;
	memcpy(a, in, 8);
	memcpy(out, in + 8, n);
	for (j = 6; j-- > 0; )
		for (i = k; i >= 1; i--) {
			t = (uint64_t) k * j + i;
			memcpy(b, a, 8);
			for (m = 0; m < 8; m++) b[7 - m] ^= (uint8_t) (t >> (8 * m));
			memcpy(b + 8, out + 8 * (i - 1), 8);
			if (hal_aes_crypt(0, NULL, b, b, 16) < 0) return -1;
			memcpy(a, b, 8);
			memcpy(out + 8 * (i - 1), b + 8, 8);
		}
	memset(b, 0, sizeof b);
	for (i = 0; i < 8; i++)
		if (a[i] != 0xA6) { memset(out, 0, n); return -2; }
	return 0;
}
