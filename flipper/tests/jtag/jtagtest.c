/* jtagtest - libjtag on the PC against a simulated chip: a chain of TAPs
 * (state machine of IEEE 1149.1, IDCODE or BYPASS) or a SWD port, wired to
 * some of the eight pins.  The fake changes TDO on the falling edge and
 * samples TMS, TDI and SWDIO on the rising one, as real parts do. */
#include <stdio.h>
#include <string.h>
#include "jtag.h"

static int checks, fails;

static void check(int ok, const char *what)
{
	checks++;
	if (!ok) {
		fails++;
		printf("FAIL: %s\n", what);
	}
}

enum { TLR, RTI, SDR, CDR, SHDR, E1DR, PDR, E2DR, UDR,
	SIR, CIR, SHIR, E1IR, PIR, E2IR, UIR };
static const unsigned char next[16][2] = {
	{ RTI, TLR }, { RTI, SDR }, { CDR, SIR }, { SHDR, E1DR },
	{ SHDR, E1DR }, { PDR, UDR }, { PDR, E2DR }, { SHDR, UDR },
	{ RTI, SDR }, { CIR, TLR }, { SHIR, E1IR }, { SHIR, E1IR },
	{ PIR, UIR }, { PIR, E2IR }, { SHIR, UIR }, { RTI, SDR },
};

#define IRLEN	4

static struct fake {
	int swd;			/* 0: JTAG, 1: SWD */
	int n;				/* devices; 0: nothing connected */
	int tck, tms, tdi, tdo, clk, dio;
	unsigned long id[3];
	int state, bypass[3];
	unsigned long dr[3];
	unsigned ir[3];
	int op[8];			/* what the host set */
	int tdo_level;
	/* SWD */
	int ones, mode, nbit, resp, rbit;
	unsigned long sh, seq;
	unsigned long long out;
} f;

static int host_level(int pin)
{
	return f.op[pin] == JTAG_LOW ? 0 : 1;	/* released: pulled up */
}

static void reset_taps(void)
{
	int i;

	for (i = 0; i < f.n; i++) f.bypass[i] = 0;
}

static void rise(void)
{
	int i, in, o, tms = host_level(f.tms);

	if (f.state == SHDR) {
		in = f.tdi >= 0 ? host_level(f.tdi) : 1;
		for (i = 0; i < f.n; i++) {
			o = f.dr[i] & 1;
			f.dr[i] >>= 1;
			f.dr[i] |= (unsigned long) in << (f.bypass[i] ? 0 : 31);
			in = o;
		}
	} else if (f.state == SHIR) {
		in = f.tdi >= 0 ? host_level(f.tdi) : 1;
		for (i = 0; i < f.n; i++) {
			o = f.ir[i] & 1;
			f.ir[i] >>= 1;
			f.ir[i] |= (unsigned) in << (IRLEN - 1);
			in = o;
		}
	} else if (f.state == CDR) {
		for (i = 0; i < f.n; i++)
			f.dr[i] = f.bypass[i] ? 0 : f.id[i];
	} else if (f.state == CIR) {
		for (i = 0; i < f.n; i++) f.ir[i] = 1;
	} else if (f.state == UIR) {
		for (i = 0; i < f.n; i++)
			if (f.ir[i] == (1u << IRLEN) - 1) f.bypass[i] = 1;
	}
	f.state = next[f.state][tms];
	if (f.state == TLR) reset_taps();
}

static void fall(void)
{
	f.tdo_level = 1;		/* tri-stated: the pull-up */
	if (f.n == 0) return;
	if (f.state == SHDR) f.tdo_level = f.dr[f.n - 1] & 1;
	if (f.state == SHIR) f.tdo_level = f.ir[f.n - 1] & 1;
}

/* SWD: mode 0 listening, 1 request seen (turnaround), 2 answering.  A JTAG
 * to SWD switch and a line reset are needed before anything answers. */
static void swd_rise(void)
{
	int b = host_level(f.dio), i, p;

	if (f.mode == 1) {
		f.out = 1ULL | (unsigned long long) f.id[0] << 3;
		for (p = 0, i = 0; i < 32; i++) p ^= (f.id[0] >> i) & 1;
		f.out |= (unsigned long long) p << 35;
		f.mode = 2;
		f.nbit = 0;
		return;
	}
	if (f.mode == 2) {
		if (++f.nbit >= 36) f.mode = 0;
		return;
	}
	f.seq = (f.seq >> 1) | (unsigned long) b << 15;
	f.seq &= 0xFFFF;
	if (f.seq == 0xE79E) f.resp = 1;	/* switched */
	if (b) {
		f.ones++;
	} else {
		if (f.ones >= 50 && f.resp) f.rbit = 1;	/* reset, idle */
		f.ones = 0;
	}
	f.sh = (f.sh >> 1) | (unsigned long) b << 7;
	f.sh &= 0xFF;
	if (f.rbit && f.sh == 0xA5) {
		f.mode = 1;
		f.rbit = 0;
	}
}

static int fake_set(void *ctx, const unsigned char *p, int n)
{
	int i, pin, op, was, now;

	(void) ctx;
	for (i = 0; i < n; i++) {
		pin = p[2 * i];
		op = p[2 * i + 1];
		was = host_level(pin);
		f.op[pin] = op;
		now = host_level(pin);
		if (f.n == 0 || was == now) continue;
		if (!f.swd && pin == f.tck) {
			if (now) rise(); else fall();
		}
		if (f.swd && pin == f.clk && now) swd_rise();
	}
	return 0;
}

static int fake_get(void *ctx, int pin)
{
	(void) ctx;
	if (f.op[pin] <= JTAG_HIGH) return f.op[pin];
	if (f.n != 0 && !f.swd && pin == f.tdo) return f.tdo_level;
	if (f.n != 0 && f.swd && pin == f.dio && f.mode == 2)
		return (int) (f.out >> f.nbit) & 1;
	return 1;
}

static struct jtag_io io = { fake_set, fake_get, 0, 0, 0 };

static void power_on(void)
{
	int i;

	f.state = TLR;
	f.tdo_level = 1;
	for (i = 0; i < 8; i++) f.op[i] = JTAG_OFF;
	f.ones = f.mode = f.nbit = f.resp = f.rbit = 0;
	f.sh = f.seq = 0;
	reset_taps();
}

static void jtag_case(int c, int m, int i, int o, int n, unsigned mask)
{
	struct jtag_port j;
	int r, k;

	memset(&f, 0, sizeof f);
	f.n = n;
	f.tck = c; f.tms = m; f.tdi = i; f.tdo = o;
	f.id[0] = 0x4BA00477UL;
	f.id[1] = 0x06431041UL;
	f.id[2] = 0x0692602FUL;
	power_on();
	r = jtag_scan(&io, mask, &j);
	check(r == 1, "jtag found");
	if (r != 1) return;
	check(j.tck == c && j.tms == m && j.tdo == o, "tck tms tdo");
	check(j.nid == n, "id count");
	for (k = 0; k < n; k++)		/* the one next to TDO comes first */
		check(j.id[k] == f.id[n - 1 - k], "id code");
	check(j.tdi == i, "tdi");
	if (i >= 0) check(j.devices == n, "chain length");
}

int main(void)
{
	struct jtag_port j;
	struct swd_port s;
	int c, m, i, o, k;

	check(jtag_id_ok(0x4BA00477UL), "ARM id");
	check(!jtag_id_ok(0xFFFFFFFFUL), "all ones");
	check(!jtag_id_ok(0), "zero");
	check(!jtag_id_ok(0x00000001UL), "no manufacturer");

	for (c = 0; c < 5; c++)
	for (m = 0; m < 5; m++)
	for (i = 0; i < 5; i++)
	for (o = 0; o < 5; o++) {
		if (c == m || c == i || c == o || m == i || m == o || i == o)
			continue;
		jtag_case(c, m, i, o, 1, 0x1F);
	}
	jtag_case(7, 6, 5, 4, 1, 0xFF);
	jtag_case(1, 3, 0, 2, 2, 0xFF);
	jtag_case(5, 0, 7, 2, 3, 0xFF);
	jtag_case(0, 1, -1, 2, 1, 0x07);	/* TDI not wired */

	/* nothing behind the pins: neither scan finds anything */
	memset(&f, 0, sizeof f);
	power_on();
	check(jtag_scan(&io, 0xFF, &j) == 0, "nothing: jtag");
	check(swd_scan(&io, 0xFF, &s) == 0, "nothing: swd");

	for (c = 0; c < 8; c++)
	for (m = 0; m < 8; m++) {
		if (c == m) continue;
		memset(&f, 0, sizeof f);
		f.swd = 1; f.n = 1; f.clk = c; f.dio = m;
		f.id[0] = 0x2BA01477UL;
		power_on();
		k = swd_scan(&io, 0xFF, &s);
		check(k == 1 && s.clk == c && s.dio == m
			&& s.id == 0x2BA01477UL, "swd found");
	}

	/* only the pins asked for are touched */
	memset(&f, 0, sizeof f);
	power_on();
	(void) jtag_scan(&io, 0x0E, &j);
	(void) swd_scan(&io, 0x0E, &s);
	for (i = 0; i < 8; i++)
		if (!(0x0E & (1 << i)))
			check(f.op[i] == JTAG_OFF, "other pins left alone");

	printf("jtagtest: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
