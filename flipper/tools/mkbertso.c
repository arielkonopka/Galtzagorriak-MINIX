/* SPDX-License-Identifier: GPL-3.0-or-later
 * mkbertso - a host tool, not part of the device build: prints the hash
 * lines of flipper/rootfs/usr/share/pet/bertso.hashes, the galtzagorri's
 * little made-up rhyme (docs/spec/galtzagorri-pet.md), word pairs hashed
 * with desgame.h's classic crypt(3) DES - the retired algorithm the pet's
 * Work hunts by brute force, on purpose (a modern hash would make the
 * game pointless; this is also exactly why MINIX moved real root/user
 * passwords to SHA-256-crypt).
 *
 * The rhyme and its word pairs are the only "secret": change them here
 * and re-run this tool to get a new puzzle.  Each word must be one of
 * src/lib/galtz's... no - of passport.c's bword[] list (the pet's
 * dictionary), so it can ever be found.
 *
 * Build and run (from flipper/):
 *	cc -O2 -std=c99 -I../src/lib/galtz tools/mkbertso.c \
 *	   ../src/lib/galtz/desgame.c -o /tmp/mkbertso && /tmp/mkbertso \
 *	   > rootfs/usr/share/pet/bertso.hashes
 */
#include <stdio.h>
#include "desgame.h"

int main(void)
{
	/* Line, as (word1, word2); salt (>= 2 chars of [./0-9A-Za-z]). */
	static const struct { const char *w1, *w2, *salt; } line[] = {
		{ "txori",  "hegan",  "tx" },
		{ "itsaso", "ilargi", "it" },
		{ "harri",  "hosto",  "ha" },
		{ "izar",   "gau",    "iz" },
	};
	unsigned i;

	for (i = 0; i < sizeof line / sizeof line[0]; i++) {
		char key[40];

		snprintf(key, sizeof key, "%s %s", line[i].w1, line[i].w2);
		printf("%s\n", gz_descrypt(key, line[i].salt));
	}
	return 0;
}
