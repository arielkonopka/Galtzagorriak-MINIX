/* kdfcli - the KEK of a passphrase, salt and iteration count, in hex; and
 * a few other numbers of dcutil, for dctest.py. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <minix/diskcrypt.h>
#include "dcutil.h"
#include "dcmodel.h"

static int hex(const char *s, unsigned char *b, int n)
{
	int i;

	for (i = 0; i < n; i++) {
		unsigned v;

		if (sscanf(s + 2 * i, "%2x", &v) != 1) return -1;
		b[i] = (unsigned char) v;
	}
	return 0;
}

int main(int argc, char **argv)
{
	unsigned char salt[DC_SALTLEN], k[DC_KEYLEN], w[DC_WRAPLEN], u[32];
	int i;

	if (argc == 5 && strcmp(argv[1], "kdf") == 0) {
		if (hex(argv[3], salt, DC_SALTLEN) < 0) return 2;
		dc_kdf(argv[2], strlen(argv[2]), salt, strtoul(argv[4], NULL, 10), k);
		for (i = 0; i < 32; i++) printf("%02x", k[i]);
		puts("");
		return 0;
	}
	if (argc == 4 && strcmp(argv[1], "wrap") == 0) {	/* kek, key */
		unsigned char kek[32], key[32];

		if (hex(argv[2], kek, 32) < 0 || hex(argv[3], key, 32) < 0) return 2;
		dc_kw_wrap(kek, key, w);
		for (i = 0; i < 40; i++) printf("%02x", w[i]);
		puts("");
		if (dc_kw_unwrap(kek, w, u) < 0 || memcmp(u, key, 32)) return 1;
		w[3] ^= 1;			/* a flipped bit must be caught */
		return dc_kw_unwrap(kek, w, u) == 0;
	}
	if (argc == 3 && strcmp(argv[1], "cal") == 0) {	/* ticks */
		printf("%lu\n", dc_calibrate(2000, strtoul(argv[2], NULL, 10), 60, 1500));
		return 0;
	}
	return 2;
}
