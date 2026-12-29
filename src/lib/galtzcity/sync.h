/* SPDX-License-Identifier: GPL-3.0-or-later
 * sync - a saved game that comes from another device (the phone version of
 * Galtzagorriak).  The phone puts one bundle, DIR/inbox, and the title screen
 * takes it: all files of the save at once, never a half of them.  Plain
 * POSIX: the phone app compiles this file too.
 *
 * The bundle, little endian:
 *	"GZX1", u16 game (major * 256 + minor), u16 files (CS_FILES),
 *	u32 base: the sum (CcState.sum) of the Flipper's save the phone's game
 *	    started from, 0 when there was none,
 *	then for each file, in the order of the CS_ numbers: u32 length and
 *	    that many bytes (0: there is no such file),
 *	u32 CRC-32 of everything before it.
 */
#ifndef SYNC_H
#define SYNC_H

#include <stdint.h>

#define CS_GAME		0x0127		/* this game: the first two numbers of the
				 * package in minix.mk */

/* The files of a save.  The state comes last: it is what says that all of a
 * bundle has arrived. */
enum { CS_GRAPH, CS_PINS, CS_RATS, CS_STATE, CS_FILES };

enum { CS_NONE,		/* no bundle */
	CS_READY,	/* the save here is the one the phone started from */
	CS_CONFLICT,	/* it has changed since: ask which one to keep */
	CS_DONE,	/* the bundle's state is already the one here */
	CS_NEWER,	/* made by a newer game: it stays where it is */
	CS_BAD };	/* damaged, or a disk error */

/* Look at DIR/inbox and unpack it beside the save as *.new.  here: the sum of
 * the save here, 0 for none; places: how many the world has. */
int cs_check(const char *dir, uint32_t here, unsigned places);
/* After CS_READY, or CS_CONFLICT when the phone's game is chosen: the *.new
 * files take over, the old ones stay as *.old, the bundle goes.  0: failed,
 * and it can be tried again. */
int cs_apply(const char *dir);
/* Not wanted: the bundle and the *.new files go (the bundle stays as
 * inbox.old). */
void cs_drop(const char *dir);
/* Make DIR/inbox from the save in DIR.  1: done. */
int cs_pack(const char *dir, uint32_t base, unsigned game);

#endif
