/* SPDX-License-Identifier: GPL-3.0-or-later
 * libjtag - find a JTAG or SWD port among unknown pads: try each order of
 * the signals on a set of pins and see which one answers with an ID code.
 * The pins are reached through struct jtag_io, so the scan runs on
 * /dev/gpio (flipper/cmds/jtag.c) and against a fake target on the PC
 * (flipper/tests/jtag).  No state of its own, no allocation.
 */
#ifndef JTAG_H
#define JTAG_H

#define JTAG_PINS	8

/* What a pin is set to; the values of /dev/gpio's writes. */
#define JTAG_LOW	0
#define JTAG_HIGH	1
#define JTAG_UP		3	/* input with the pull-up */
#define JTAG_OFF	5	/* high impedance */

#define JTAG_CHAIN	4	/* ID codes kept of a chain */
#define JTAG_BYPASS	8	/* longest chain the TDI search sees */

struct jtag_io {
	/* apply n {pin, op} pairs in order (n <= JTAG_PINS); 0, or -1 */
	int (*set)(void *ctx, const unsigned char *pairs, int n);
	int (*get)(void *ctx, int pin);	/* level 0/1, or -1 */
	int (*stop)(void *ctx);		/* nonzero: give up (may be NULL) */
	void *ctx;
	int err;			/* set by the library: a call failed */
};

struct jtag_port {
	int tck, tms, tdo;		/* pin numbers, 0..JTAG_PINS-1 */
	int tdi;			/* -1: not found */
	int devices;			/* in the chain, when tdi >= 0 */
	int nid;			/* ID codes read */
	unsigned long id[JTAG_CHAIN];
};

struct swd_port {
	int clk, dio;
	unsigned long id;		/* DPIDR */
};

/* A valid IEEE 1149.1 ID code: bit 0 set, a manufacturer that exists. */
int jtag_id_ok(unsigned long id);
/* Search the pins of mask (bit n: pin n).  1 found, 0 none, -1 stopped or
 * a pin call failed (io->err).  The pins of mask are left as inputs with
 * the pull-up; the caller turns them off. */
int jtag_scan(struct jtag_io *io, unsigned mask, struct jtag_port *p);
int swd_scan(struct jtag_io *io, unsigned mask, struct swd_port *p);

#endif /* JTAG_H */
