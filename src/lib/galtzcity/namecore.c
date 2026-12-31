/* SPDX-License-Identifier: GPL-3.0-or-later
 * namecore - see namecore.h. */
#include <string.h>
#include "namecore.h"

void nm_tell(char *to, const char *from, int size, const char *who)
{
	static const char *const word[2][5] = {
		{ "he", "him", "his", "He", "His" }, { "she", "her", "her", "She", "Her" } };
	static const char *const count[NM_LONGEST - 2] = { "three", "four", "five", "six", "seven", "eight" };
	const char *w;
	int n, c, i;

	for (; (c = (unsigned char) *from) != 0 && size > 1; from++) {
		if (c > NM_GAPS) { *to++ = (char) c; size--; continue; }
		n = (int) strlen(who + 1);
		w = c == NM_NAME || c == NM_GAPS ? who + 1 : c != NM_LETTERS ? word[who[0] == 'f'][c - NM_HE] :
			count[n < 3 ? 0 : n > NM_LONGEST ? NM_LONGEST - 3 : n - 3];
		for (i = 0; w[i] && size > 1; i++, size--)
			*to++ = (char) (c != NM_GAPS ? w[i] : !(i & 1) ? '_' : w[i] >= 'a' ? w[i] - 'a' + 'A' : w[i]);
	}
	*to = 0;
}

int nm_draw(unsigned long seed, int many, int last)
{
	int n;

	if (many < 2) return 0;
	seed = (seed ^ seed >> 15) * 0x2C1B3C6DUL & 0xFFFFFFFFUL;	/* seconds: neighbours are far apart */
	n = 1 + (int) ((seed ^ seed >> 13) % (unsigned long) (many - 1));
	if (n == last) n = n + 1 < many ? n + 1 : 1;
	return n;
}
