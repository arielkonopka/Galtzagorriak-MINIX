/* SPDX-License-Identifier: GPL-3.0-or-later
 * namecore - Galtzagorriak: what the player is called.  CcState.called is a line of
 * names.txt; the names file (flipper/tools/mknames.py) has NM_SIZE bytes for each: f or
 * m, then the name.  0 is Loti, and so is every game from before 1.66.
 *
 * The texts are the same for all.  Where one means the player it has a byte below
 * instead of the word: the tools put NM_NAME for every "Loti" and the others for
 * ~he, ~him ... in the sources (flipper/tools/telling.py), and see that each row fits
 * with the longest name.  C code writes them as LOTI_HE and so on (loti.h).
 */
#ifndef NAMECORE_H
#define NAMECORE_H

#define NM_LONGEST	8
#define NM_SIZE		(NM_LONGEST + 2)

#define NM_NAME		1
#define NM_HE		2		/* she */
#define NM_HIM		3		/* her; with "self" after it, herself */
#define NM_HIS		4		/* her */
#define NM_CAP_HE	5		/* the same at the start of a sentence */
#define NM_CAP_HIS	6
#define NM_LETTERS	7		/* how many letters the name has, as a word */
#define NM_GAPS		8		/* the name in a crossword: _O_I */

/* from with the words put in, size bytes at most, always ended; who as in the file. */
void nm_tell(char *to, const char *from, int size, const char *who);
/* Which of so many names a new game gets: never 0 when there is another, nor the last. */
int nm_draw(unsigned long seed, int many, int last);

#endif
