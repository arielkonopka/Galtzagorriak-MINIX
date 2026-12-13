/* t2t_listen.c - NTAG / Ultralight card emulation, see t2t_listen.h. */
#include "t2t_listen.h"
#include <string.h>

/* Config pages of an NTAG21x / Ultralight EV1 are the last four:
 * cfg0 = [MIRROR, 0, MIRROR_PAGE, AUTH0], cfg0+1 = [ACCESS, 0, 0, 0],
 * cfg0+2 = PWD, cfg0+3 = [PACK0, PACK1, 0, 0]. */
static int cfg0(const t2t_emu_t *e)
{
	return e->ver ? (int)e->pages - 4 : 0x7fff;
}

static int is_prot_page(const t2t_emu_t *e, int p, int write)
{
	int c = cfg0(e);

	if(!e->ver || e->authed || c < 4) return 0;
	if(p < e->pg[c][3]) return 0;		/* below AUTH0 */
	return write || (e->pg[c + 1][0] & 0x80);	/* PROT: read too */
}

static uint8_t lock_ok(const t2t_emu_t *e, int p)
{
	const uint8_t *l = e->pg[2];

	if(p == 3) return !(l[2] & 0x08);
	if(p >= 4 && p <= 7) return !(l[2] & (1u << p));
	if(p >= 8 && p <= 15) return !(l[3] & (1u << (p - 8)));
	return 1;
}

/* One page for READ: PWD and PACK read as zeros. */
static void page_out(const t2t_emu_t *e, int p, uint8_t *o)
{
	int c = cfg0(e);

	if(e->ver && (p == c + 2 || p == c + 3)) memset(o, 0, 4);
	else memcpy(o, e->pg[p], 4);
}

static int do_write(t2t_emu_t *e, int p, const uint8_t *d)
{
	uint8_t *q;
	int i;

	if(p < 2 || p >= e->pages) return T2T_NAK0;
	if(is_prot_page(e, p, 1)) return T2T_NAK0;
	q = e->pg[p];
	if(p == 2) {			/* lock bytes: OR in, block bits freeze */
		uint8_t b0 = q[2], b1 = q[3], n0 = d[2], n1 = d[3];

		if(b0 & 0x01) n0 &= ~0x08;		/* BL-CC */
		if(b0 & 0x02) { n0 &= ~0xF0; n1 &= ~0x03; }	/* BL-9-4 */
		if(b0 & 0x04) n1 &= ~0xFC;		/* BL-15-10 */
		q[2] = b0 | n0;
		q[3] = b1 | n1;
	} else if(p == 3) {		/* OTP: bits only set */
		if(!lock_ok(e, 3)) return T2T_NAK5;
		for(i = 0; i < 4; i++) q[i] |= d[i];
	} else {
		if(!lock_ok(e, p)) return T2T_NAK5;
		memcpy(q, d, 4);
	}
	if(e->n_write < 255) e->n_write++;
	return T2T_ACK;
}

void t2t_emu_init(t2t_emu_t *e, uint8_t (*pg)[4], uint16_t pages,
		  const uint8_t *ver, const uint8_t *sig, uint32_t cnt2)
{
	static const uint8_t z[8];

	memset(e, 0, sizeof *e);
	e->pg = pg;
	e->pages = pages;
	e->ver = (ver && memcmp(ver, z, 8) != 0 && pages >= 20) ? ver : NULL;
	e->sig = sig;
	e->cnt2 = cnt2 & 0xFFFFFF;
}

void t2t_emu_reset(t2t_emu_t *e)
{
	e->authed = 0;
	e->cw = 0;
	e->halted = 0;
}

int t2t_emu_frame(t2t_emu_t *e, const uint8_t *in, int n,
		  uint8_t *out, int room)
{
	int c = cfg0(e), i, p, s, f;

	if(e->n_frames < 65535) e->n_frames++;
	if(n < 1) return 0;
	if(e->cw) {			/* the 16 data bytes of COMPAT_WRITE */
		p = e->cw - 1;
		e->cw = 0;
		return n == 16 ? do_write(e, p, in) : T2T_NAK0;
	}
	switch(in[0]) {
	case 0x30:			/* READ: 4 pages, wrapping */
		if(n != 2) return T2T_NAK0;
		p = in[1];
		if(p >= e->pages || room < 16) return T2T_NAK0;
		for(i = 0; i < 4; i++) {
			s = (p + i) % e->pages;
			if(is_prot_page(e, s, 0)) return T2T_NAK0;
			page_out(e, s, out + 4 * i);
		}
		return 16;
	case 0x3A:			/* FAST_READ s..e, no wrap */
		if(n != 3 || !e->ver) return n != 3 ? T2T_NAK0 : 0;
		s = in[1];
		f = in[2];
		if(f < s || f >= e->pages || (f - s + 1) * 4 > room)
			return T2T_NAK0;
		for(p = s; p <= f; p++) {
			if(is_prot_page(e, p, 0)) return T2T_NAK0;
			page_out(e, p, out + 4 * (p - s));
		}
		return (f - s + 1) * 4;
	case 0x60:			/* GET_VERSION */
		if(!e->ver || n != 1 || room < 8) return 0;
		memcpy(out, e->ver, 8);
		return 8;
	case 0x3C:			/* READ_SIG */
		if(!e->ver || n != 2 || room < 32) return 0;
		if(e->sig) memcpy(out, e->sig, 32);
		else memset(out, 0, 32);
		return 32;
	case 0x39:			/* READ_CNT */
		if(!e->ver || n != 2 || room < 3) return 0;
		if(in[1] != 2) return T2T_NAK0;
		out[0] = (uint8_t)e->cnt2;
		out[1] = (uint8_t)(e->cnt2 >> 8);
		out[2] = (uint8_t)(e->cnt2 >> 16);
		return 3;
	case 0x1B:			/* PWD_AUTH */
		if(!e->ver || n != 5 || c < 4 || room < 2) return 0;
		f = e->pg[c + 1][0] & 7;	/* AUTHLIM */
		if(f && e->fails >= f) return T2T_NAK4;
		if(memcmp(in + 1, e->pg[c + 2], 4) != 0) {
			if(e->fails < 255) e->fails++;
			if(e->n_auth_bad < 255) e->n_auth_bad++;
			return T2T_NAK0;
		}
		e->fails = 0;
		e->authed = 1;
		if(e->n_auth_ok < 255) e->n_auth_ok++;
		out[0] = e->pg[c + 3][0];
		out[1] = e->pg[c + 3][1];
		return 2;
	case 0xA2:			/* WRITE */
		if(n != 6) return T2T_NAK0;
		return do_write(e, in[1], in + 2);
	case 0xA0:			/* COMPATIBILITY_WRITE, step 1 */
		if(n != 2) return T2T_NAK0;
		if(in[1] < 2 || in[1] >= e->pages || is_prot_page(e, in[1], 1))
			return T2T_NAK0;
		e->cw = in[1] + 1;
		return T2T_ACK;
	case 0x50:			/* HLTA */
		if(n != 2) return T2T_NAK0;
		e->halted = 1;
		return 0;
	}
	return T2T_NAK0;
}
