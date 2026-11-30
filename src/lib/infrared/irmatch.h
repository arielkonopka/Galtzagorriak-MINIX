/* SPDX-License-Identifier: GPL-3.0-or-later
 * irmatch - recognise a learned remote in the databases (issue #484).
 * Ours.  Two sources, both read as streams with the caller's buffers:
 *
 *  1. the model index "irdb.idx", built on the PC (flipper/tools/irdbindex.py)
 *     from the Flipper-IRDB tree: one line per model file,
 *	N path<TAB>PROTO:addr=cmd,cmd,...;PROTO:addr=cmd,...
 *     (N buttons in the file; addr and cmd are hex, the message values).
 *  2. a universal database (tv.ir ...): its remotes are not named, but each
 *     one is a run of consecutive entries, so a run is found by its shape.
 */
#ifndef IRMATCH_H
#define IRMATCH_H

#include <stdio.h>
#include "irfile.h"

#define IRM_LINE	1024	/* longest index line the tool writes */
#define IRM_RUNMAX	128	/* entries of one run followed (hashes of names) */

struct irm_idx {
	unsigned long n;		/* buttons in the model file */
	char *path;			/* relative to the database folder */
	char *groups;			/* "PROTO:addr=cmd,cmd;..." */
};

/* Split one index line in place (the newline is cut).  0, or -1. */
int irm_idx_parse(char *line, struct irm_idx *x);
/* Has the model file this message (protocol, address and command)? */
int irm_idx_has(const char *groups, const InfraredMessage *m);
/* ... every one of the nl messages? */
int irm_idx_all(const char *groups, const InfraredMessage *lm, int nl);

struct irm_run {
	unsigned long first, last;	/* entries (0-based, bad ones count) */
	int score;			/* learned messages inside; 0: none */
};

/* The run of db (an open library file) with most of the nl messages; the
 * first of equals.  A run is consecutive entries of one protocol and
 * address (a raw or bad entry goes with the run it is in) with no name
 * twice.  buf/cap: a raw signal's timings; hs: IRM_RUNMAX words of work
 * space.  0, or -1 when fp is no infrared file. */
int irm_best_run(FILE *fp, const InfraredMessage *lm, int nl, uint32_t *buf,
	size_t cap, uint32_t *hs, struct irm_run *best);
/* Write the good entries first..last of src (open, at its start) to dst.
 * Count written. */
int irm_copy(FILE *src, FILE *dst, unsigned long first, unsigned long last,
	uint32_t *buf, size_t cap);

#endif /* IRMATCH_H */
