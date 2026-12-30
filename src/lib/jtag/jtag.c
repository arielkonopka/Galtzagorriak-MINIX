/* SPDX-License-Identifier: GPL-3.0-or-later
 * libjtag - see jtag.h.  Written from the public descriptions of IEEE
 * 1149.1 and of ARM's Serial Wire Debug.
 *
 * TCK idles low.  A clock is a pulse high then low; TDO (and SWDIO) is
 * read while the clock is low, before the next pulse.
 */
#include "jtag.h"

static void set(struct jtag_io *io, const unsigned char *p, int n)
{
	if (!io->err && io->set(io->ctx, p, n) < 0) io->err = 1;
}

static int get(struct jtag_io *io, int pin)
{
	int v = 0;

	if (!io->err && (v = io->get(io->ctx, pin)) < 0) io->err = 1;
	return v == 1;
}

static int stopped(struct jtag_io *io)
{
	return io->err || (io->stop != 0 && io->stop(io->ctx));
}

/* Every pin of mask an input with the pull-up: it holds a reset line high
 * and makes a pin that nothing drives read 1. */
static void release(struct jtag_io *io, unsigned mask)
{
	unsigned char p[2 * JTAG_PINS];
	int i, n = 0;

	for (i = 0; i < JTAG_PINS; i++)
		if (mask & (1u << i)) {
			p[2 * n] = (unsigned char) i;
			p[2 * n + 1] = JTAG_UP;
			n++;
		}
	set(io, p, n);
}

/* One TCK pulse with TMS (and TDI, when known) set before it. */
static void pulse(struct jtag_io *io, const struct jtag_port *j, int tms,
	int tdi)
{
	unsigned char p[8];
	int n = 0;

	p[0] = (unsigned char) j->tms;
	p[1] = (unsigned char) (tms ? JTAG_HIGH : JTAG_LOW);
	n = 1;
	if (j->tdi >= 0) {
		p[2 * n] = (unsigned char) j->tdi;
		p[2 * n + 1] = (unsigned char) (tdi ? JTAG_HIGH : JTAG_LOW);
		n++;
	}
	p[2 * n] = (unsigned char) j->tck;
	p[2 * n + 1] = JTAG_HIGH;
	n++;
	p[2 * n] = (unsigned char) j->tck;
	p[2 * n + 1] = JTAG_LOW;
	n++;
	set(io, p, n);
}

/* TMS for n clocks, its values from the low bit of bits up. */
static void walk(struct jtag_io *io, const struct jtag_port *j, unsigned bits,
	int n)
{
	for (; n > 0; n--, bits >>= 1) pulse(io, j, (int) (bits & 1), 1);
}

/* Set up TCK and TMS, everything else released. */
static void drive(struct jtag_io *io, unsigned mask, const struct jtag_port *j)
{
	unsigned char p[4];

	release(io, mask);
	p[0] = (unsigned char) j->tck;
	p[1] = JTAG_LOW;
	p[2] = (unsigned char) j->tms;
	p[3] = JTAG_HIGH;
	set(io, p, 2);
}

int jtag_id_ok(unsigned long id)
{
	unsigned mfr = (unsigned) (id >> 1) & 0x7FF;

	return (id & 1) && id != 0xFFFFFFFFUL && (mfr & 0x7F) != 0x7F
		&& (mfr & 0x7F) != 0;
}

static unsigned long shift32(struct jtag_io *io, const struct jtag_port *j)
{
	unsigned long v = 0;
	int i;

	for (i = 0; i < 32; i++) {
		if (get(io, j->tdo)) v |= 1UL << i;
		pulse(io, j, 0, 1);
	}
	return v;
}

/* Reset the TAP (IDCODE is then selected) and stop in Shift-DR. */
static void to_id(struct jtag_io *io, const struct jtag_port *j)
{
	/* 5 x 1: Test-Logic-Reset; 0 1 0 0: Run-Test/Idle, Select-DR,
	 * Capture-DR, Shift-DR */
	walk(io, j, 0x05F, 9);
}

static int try_id(struct jtag_io *io, unsigned mask, struct jtag_port *j)
{
	unsigned long id;

	drive(io, mask, j);
	to_id(io, j);
	id = shift32(io, j);
	if (!jtag_id_ok(id)) return 0;
	j->id[0] = id;
	for (j->nid = 1; j->nid < JTAG_CHAIN; j->nid++) {
		id = shift32(io, j);
		if (!jtag_id_ok(id)) break;
		j->id[j->nid] = id;
	}
	to_id(io, j);		/* noise does not say the same twice */
	return shift32(io, j) == j->id[0];
}

/* All devices to BYPASS (an instruction of all ones), then a pattern into
 * each other pin: the one that comes out of TDO is TDI, and the delay is
 * the number of devices. */
static void find_tdi(struct jtag_io *io, unsigned mask, struct jtag_port *j)
{
	static const unsigned long pat = 0xB38FUL;
	unsigned long out;
	int d, i, n;

	for (d = 0; d < JTAG_PINS; d++) {
		if (!(mask & (1u << d)) || d == j->tck || d == j->tms
		    || d == j->tdo || stopped(io)) continue;
		j->tdi = d;
		drive(io, mask, j);
		walk(io, j, 0x0DF, 10);		/* reset, on to Shift-IR */
		for (i = 0; i < 63; i++) pulse(io, j, 0, 1);
		pulse(io, j, 1, 1);		/* Exit1-IR */
		walk(io, j, 0x3, 4);		/* Update, ... Shift-DR */
		out = 0;
		for (i = 0; i < 16 + JTAG_BYPASS; i++) {
			if (get(io, j->tdo)) out |= 1UL << i;
			pulse(io, j, 0, (int) (pat >> (i < 16 ? i : 0)) & 1);
		}
		for (n = 1; n <= JTAG_BYPASS; n++)
			if (((out >> n) & 0xFFFF) == pat) {
				j->devices = n;
				walk(io, j, 0x1F, 5);
				return;
			}
	}
	j->tdi = -1;
}

int jtag_scan(struct jtag_io *io, unsigned mask, struct jtag_port *j)
{
	int c, m, o;

	for (c = 0; c < JTAG_PINS; c++)
	for (m = 0; m < JTAG_PINS; m++)
	for (o = 0; o < JTAG_PINS; o++) {
		if (c == m || c == o || m == o || !(mask & (1u << c))
		    || !(mask & (1u << m)) || !(mask & (1u << o))) continue;
		if (stopped(io)) return -1;
		j->tck = c;
		j->tms = m;
		j->tdo = o;
		j->tdi = -1;
		j->devices = 0;
		j->nid = 0;
		if (!try_id(io, mask, j)) continue;
		walk(io, j, 0x1F, 5);
		find_tdi(io, mask, j);
		release(io, mask);
		return io->err ? -1 : 1;
	}
	release(io, mask);
	return io->err ? -1 : 0;
}

/* ------------------------------------------------------------------ SWD */

/* n bits of v on SWDIO, low bit first, each with a clock pulse. */
static void put(struct jtag_io *io, const struct swd_port *s, unsigned long v,
	int n)
{
	unsigned char p[6];

	for (; n > 0; n--, v >>= 1) {
		p[0] = (unsigned char) s->dio;
		p[1] = (unsigned char) ((v & 1) ? JTAG_HIGH : JTAG_LOW);
		p[2] = p[4] = (unsigned char) s->clk;
		p[3] = JTAG_HIGH;
		p[5] = JTAG_LOW;
		set(io, p, 3);
	}
}

static void tick(struct jtag_io *io, const struct swd_port *s)
{
	unsigned char p[4];

	p[0] = p[2] = (unsigned char) s->clk;
	p[1] = JTAG_HIGH;
	p[3] = JTAG_LOW;
	set(io, p, 2);
}

static unsigned long take(struct jtag_io *io, const struct swd_port *s, int n)
{
	unsigned long v = 0;
	int i;

	for (i = 0; i < n; i++) {
		if (get(io, s->dio)) v |= 1UL << i;
		tick(io, s);
	}
	return v;
}

static void line_reset(struct jtag_io *io, const struct swd_port *s)
{
	put(io, s, 0xFFFFFFFFUL, 32);
	put(io, s, 0xFFFFFFFFUL, 24);
}

static int try_swd(struct jtag_io *io, unsigned mask, struct swd_port *s)
{
	unsigned char p[2];
	unsigned long id, x;
	int parity;

	release(io, mask);
	p[0] = (unsigned char) s->clk;
	p[1] = JTAG_LOW;
	set(io, p, 1);
	line_reset(io, s);
	put(io, s, 0xE79EUL, 16);	/* a SWJ port: JTAG to SWD */
	line_reset(io, s);
	put(io, s, 0, 8);
	put(io, s, 0xA5UL, 8);		/* read DPIDR */
	p[0] = (unsigned char) s->dio;
	p[1] = JTAG_UP;
	set(io, p, 1);			/* let go of SWDIO */
	tick(io, s);			/* turnaround */
	if (take(io, s, 3) != 1) return 0;	/* ACK OK */
	id = take(io, s, 32);
	parity = (int) take(io, s, 1);
	for (x = id; x != 0; x >>= 1) parity ^= (int) (x & 1);
	if (parity != 0 || !(id & 1) || id == 0xFFFFFFFFUL) return 0;
	s->id = id;
	tick(io, s);			/* turnaround back */
	put(io, s, 0, 8);
	return 1;
}

int swd_scan(struct jtag_io *io, unsigned mask, struct swd_port *s)
{
	int c, d;

	for (c = 0; c < JTAG_PINS; c++)
	for (d = 0; d < JTAG_PINS; d++) {
		if (c == d || !(mask & (1u << c)) || !(mask & (1u << d)))
			continue;
		if (stopped(io)) return -1;
		s->clk = c;
		s->dio = d;
		if (!try_swd(io, mask, s)) continue;
		release(io, mask);
		return io->err ? -1 : 1;
	}
	release(io, mask);
	return io->err ? -1 : 0;
}
