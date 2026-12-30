/* ccid.c - see ccid.h.  SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The reader's own commands are PC/SC part 3's (class FF): the card's UID
 * (FF CA), read and update binary (FF B0, FF D6: 4 byte pages of an
 * Ultralight/NTAG, 16 byte blocks of a MIFARE Classic), load key (FF 82)
 * and authenticate (FF 86).  Everything else goes to an ISO 14443-4 card as
 * it is.  No stdio, no malloc.
 */
#include <string.h>
#include "ccid.h"
#include "mf_attack.h"
#include "nfc_write.h"

#define SW_OK		0x9000
#define SW_FAIL		0x6300
#define SW_LENGTH	0x6700
#define SW_SECURITY	0x6982
#define SW_NOTALLOWED	0x6986
#define SW_FUNCTION	0x6A81
#define SW_ADDRESS	0x6A82
#define SW_INS		0x6D00
#define SW_CLASS	0x6E00

/* CCID 1.1: PC_to_RDR and RDR_to_PC message types */
#define PC_POWER_ON	0x62
#define PC_POWER_OFF	0x63
#define PC_SLOT_STATUS	0x65
#define PC_XFR_BLOCK	0x6F
#define PC_GET_PARAMS	0x6C
#define PC_RESET_PARAMS	0x6D
#define PC_SET_PARAMS	0x61
#define PC_ABORT	0x72
#define RDR_DATA	0x80
#define RDR_STATUS	0x81
#define RDR_PARAMS	0x82

#define ICC_ACTIVE	0
#define ICC_INACTIVE	1
#define ICC_ABSENT	2
#define CMD_FAILED	0x40
#define ERR_MUTE	0xFE		/* ICC_MUTE */
#define ERR_UNSUPPORTED	0x00		/* command not supported */

static size_t sw(uint8_t *r, size_t n, unsigned s)
{
	r[n] = (uint8_t) (s >> 8);
	r[n + 1] = (uint8_t) s;
	return n + 2;
}

static void field(struct ccid *c, int on)
{
	(void) nfc_field(c->x, on, NFC_TECH_A);
}

static void gone(struct ccid *c)
{
	c->kind = CCID_NONE;
	c->powered = c->authed = 0;
	field(c, 0);
}

/* A fresh field and the 3A activation: 1 with a card in it. */
static int activate(struct ccid *c)
{
	iso14443_3a_tag_t t;
	uint8_t sak;

	field(c, 0);
	nfc_delay_us(c->x, 6000);
	field(c, 1);
	nfc_delay_us(c->x, 6000);
	c->authed = 0;
	if (iso14443_3a_poll(c->x, 1, &t) != NFC_OK) return 0;
	c->tag = t;
	sak = t.sak;
	c->kind = sak & 0x20 ? CCID_ISODEP
		: mf_type_from_sak(sak) >= 0 ? CCID_CLASSIC
		: sak == 0 ? CCID_T2T : CCID_OTHER;
	return 1;
}

/* The card answered badly: it has dropped to IDLE or HALT.  Select it
 * again, so that the next command finds it. */
static void reselect(struct ccid *c)
{
	iso14443_3a_tag_t t;

	c->authed = 0;
	(void) iso14443_3a_poll(c->x, 1, &t);
}

static int authenticate(struct ccid *c, uint8_t block, uint8_t type,
			uint8_t slot)
{
	if (c->authed) {		/* an open session hears no plain AUTH */
		mf_halt(c->x, &c->crypto);
		c->authed = 0;
	}
	if (mf_authenticate(c->x, mf_uid_cl1(c->tag.uid, c->tag.uid_len),
			    block, &c->key[slot], (enum mf_key_type) type,
			    &c->crypto) != NFC_OK) {
		reselect(c);
		return -1;
	}
	c->authed = 1;
	c->auth_block = block;
	c->auth_type = type;
	c->auth_slot = slot;
	return 0;
}

/* Is the card that was here still here? */
static int present(struct ccid *c)
{
	static const uint8_t hlta[2] = { 0x50, 0x00 };
	iso14443_3a_tag_t t;
	uint8_t tx[1], rx[64];
	size_t bits = 0;

	if (!c->powered) {
		iso14443_3a_tag_t was = c->tag;

		return activate(c) && c->tag.uid_len == was.uid_len
			&& !memcmp(c->tag.uid, was.uid, was.uid_len);
	}
	if (c->kind == CCID_ISODEP) {		/* R(NAK): any answer */
		tx[0] = (uint8_t) (0xB2 | c->dep.bn);
		return nfc_transceive(c->x, tx, 8, rx, NFC_BITS(sizeof rx),
				      &bits, c->dep.fwt,
				      NFC_XF_CRC_TX | NFC_XF_CRC_RX) == NFC_OK;
	}
	if (c->authed) {
		uint8_t block = c->auth_block;

		return authenticate(c, block, c->auth_type, c->auth_slot) == 0;
	}
	/* HALT it and wake it: the same card answers */
	(void) nfc_transceive(c->x, hlta, 16, rx, NFC_BITS(sizeof rx), &bits,
			      0, NFC_XF_CRC_TX | NFC_XF_NO_RX);
	return iso14443_3a_poll(c->x, 1, &t) == NFC_OK
		&& t.uid_len == c->tag.uid_len
		&& !memcmp(t.uid, c->tag.uid, t.uid_len);
}

int ccid_poll(struct ccid *c)
{
	if (c->kind == CCID_NONE) {
		if (activate(c)) return 1;
		field(c, 0);
		return 0;
	}
	if (present(c)) {
		if (!c->powered) field(c, 0);
		return 0;
	}
	gone(c);
	return 1;
}

void ccid_reset(struct ccid *c)
{
	gone(c);
	memset(c->key, 0, sizeof c->key);
}

/* TCK: the XOR of everything after TS */
static size_t atr_end(uint8_t *atr, size_t n)
{
	uint8_t x = 0;
	size_t i;

	for (i = 1; i < n; i++) x ^= atr[i];
	atr[n] = x;
	return n + 1;
}

size_t ccid_atr(const struct ccid *c, uint8_t *atr)
{
	static const uint8_t storage[15] = { 0x3B, 0x8F, 0x80, 0x01, 0x80,
		0x4F, 0x0C, 0xA0, 0x00, 0x00, 0x03, 0x06, 0x03, 0x00, 0x00 };
	const uint8_t *ats = c->dep.ats;
	size_t n = 0, i, hist;

	if (c->kind == CCID_ISODEP) {
		/* historical bytes: what follows TL, T0 and TA/TB/TC */
		i = 1;
		if (c->dep.ats_len > 1)
			i = 2 + !!(ats[1] & 0x10) + !!(ats[1] & 0x20)
				+ !!(ats[1] & 0x40);
		hist = c->dep.ats_len > i ? c->dep.ats_len - i : 0;
		if (hist > 15) hist = 15;
		atr[n++] = 0x3B;
		atr[n++] = (uint8_t) (0x80 | hist);
		atr[n++] = 0x80;
		atr[n++] = 0x01;
		memcpy(atr + n, ats + i, hist);
		return atr_end(atr, n + hist);
	}
	memcpy(atr, storage, sizeof storage);
	/* card name: 1K 0001, 4K 0002, Ultralight 0003, Mini 0026 */
	if (c->kind == CCID_CLASSIC) {
		int t = mf_type_from_sak(c->tag.sak);

		atr[14] = t == MF_TYPE_1K ? 0x01 : t == MF_TYPE_4K ? 0x02 : 0x26;
	} else if (c->kind == CCID_T2T)
		atr[14] = 0x03;
	memset(atr + 15, 0, 4);
	return atr_end(atr, 19);
}

/* Fresh activation for the host's power on: 0, or -1 with no card. */
static int power_on(struct ccid *c)
{
	if (!activate(c)) {
		gone(c);
		return -1;
	}
	if (c->kind == CCID_ISODEP
	    && iso_dep_activate(&c->dep, c->x) != NFC_OK) {
		gone(c);
		return -1;
	}
	c->powered = 1;
	return 0;
}

static void power_off(struct ccid *c)
{
	if (!c->powered) return;
	if (c->kind == CCID_ISODEP) iso_dep_deselect(&c->dep);
	c->powered = c->authed = 0;
	field(c, 0);
}

static size_t read_binary(struct ccid *c, unsigned blk, unsigned le, uint8_t *r)
{
	mf_block_t b;
	unsigned i;

	if (c->kind == CCID_T2T) {
		if (le == 0) le = 16;
		if (le > 16 || le % 4 || blk + le / 4 > MFUL_MAX_PAGES)
			return sw(r, 0, SW_LENGTH);
		for (i = 0; i < le / 4; i++)
			if (mful_read_page(c->x, (uint8_t) (blk + i), r + 4 * i)
								!= NFC_OK) {
				reselect(c);
				return sw(r, 0, SW_ADDRESS);
			}
		return sw(r, le, SW_OK);
	}
	if (c->kind != CCID_CLASSIC) return sw(r, 0, SW_FUNCTION);
	if (le != 0 && le != MF_BLOCK_SIZE) return sw(r, 0, SW_LENGTH);
	if (!c->authed) return sw(r, 0, SW_SECURITY);
	if (mf_read_block(c->x, &c->crypto, (uint8_t) blk, &b) != NFC_OK) {
		reselect(c);
		return sw(r, 0, SW_SECURITY);
	}
	memcpy(r, b.data, MF_BLOCK_SIZE);
	return sw(r, MF_BLOCK_SIZE, SW_OK);
}

/* The sector trailer of a block (4K: 16 block sectors from block 128). */
static int is_trailer(unsigned blk)
{
	return blk < 128 ? (blk & 3) == 3 : (blk & 15) == 15;
}

static size_t update_binary(struct ccid *c, unsigned blk, const uint8_t *d,
			    unsigned n, uint8_t *r)
{
	mf_block_t b;

	if (!c->writes) return sw(r, 0, SW_NOTALLOWED);
	if (c->kind == CCID_T2T) {
		/* pages 0-2: the UID and the lock bytes, for good */
		if (n != MFUL_PAGE_SIZE) return sw(r, 0, SW_LENGTH);
		if (blk < 3 || blk >= MFUL_MAX_PAGES)
			return sw(r, 0, SW_NOTALLOWED);
		if (mful_write_page(c->x, (uint8_t) blk, d) != NFC_OK) {
			reselect(c);
			return sw(r, 0, SW_FAIL);
		}
		return sw(r, 0, SW_OK);
	}
	if (c->kind != CCID_CLASSIC) return sw(r, 0, SW_FUNCTION);
	if (n != MF_BLOCK_SIZE) return sw(r, 0, SW_LENGTH);
	if (!c->authed) return sw(r, 0, SW_SECURITY);
	memcpy(b.data, d, MF_BLOCK_SIZE);
	/* block 0, and a trailer that would lock the sector: no */
	if (blk == 0 || (is_trailer(blk) && !mf_access_ok(b.data)))
		return sw(r, 0, SW_NOTALLOWED);
	if (mf_write_block(c->x, &c->crypto, (uint8_t) blk, &b) != NFC_OK) {
		reselect(c);
		return sw(r, 0, SW_FAIL);
	}
	return sw(r, 0, SW_OK);
}

/* The reader's own commands (class FF). */
static size_t pseudo(struct ccid *c, const uint8_t *a, size_t n, uint8_t *r)
{
	unsigned p1 = a[2], p2 = a[3], lc = n > 4 ? a[4] : 0;

	switch (a[1]) {
	case 0xCA:				/* get data */
		if (p2 != 0 || p1 > 1) return sw(r, 0, SW_FUNCTION);
		if (p1 == 0) {
			memcpy(r, c->tag.uid, c->tag.uid_len);
			return sw(r, c->tag.uid_len, SW_OK);
		}
		if (c->kind != CCID_ISODEP) return sw(r, 0, SW_FUNCTION);
		memcpy(r, c->dep.ats, c->dep.ats_len);
		return sw(r, c->dep.ats_len, SW_OK);
	case 0xB0:
		if (p1 != 0) return sw(r, 0, SW_ADDRESS);
		return read_binary(c, p2, lc, r);
	case 0xD6:
		if (p1 != 0) return sw(r, 0, SW_ADDRESS);
		if (n != 5u + lc) return sw(r, 0, SW_LENGTH);
		return update_binary(c, p2, a + 5, lc, r);
	case 0x82:				/* load key */
		if (p2 > 1 || lc != MF_KEY_SIZE || n != 5u + lc)
			return sw(r, 0, SW_LENGTH);
		memcpy(c->key[p2].data, a + 5, MF_KEY_SIZE);
		return sw(r, 0, SW_OK);
	case 0x86:				/* general authenticate */
		if (c->kind != CCID_CLASSIC) return sw(r, 0, SW_FUNCTION);
		if (lc != 5 || n != 10 || a[5] != 1 || a[6] != 0
		    || (a[8] != MF_KEY_A && a[8] != MF_KEY_B) || a[9] > 1)
			return sw(r, 0, SW_LENGTH);
		return sw(r, 0, authenticate(c, a[7], a[8], a[9]) == 0
				? SW_OK : SW_SECURITY);
	default:
		return sw(r, 0, SW_INS);
	}
}

size_t ccid_apdu(struct ccid *c, const uint8_t *a, size_t n, uint8_t *r,
		 size_t room)
{
	size_t rn = 0;
	int e;

	if (n < 4) return sw(r, 0, SW_LENGTH);
	if (a[0] == 0xFF) return pseudo(c, a, n, r);
	if (c->kind != CCID_ISODEP) return sw(r, 0, SW_CLASS);
	e = iso_dep_xchg(&c->dep, a, n, r, room, &rn);
	if (e == NFC_ERR_OVERFLOW) return sw(r, 0, SW_LENGTH);
	if (e != NFC_OK) return 0;		/* the card is mute */
	return rn;
}

/* The status byte: what is in the slot. */
static uint8_t icc(const struct ccid *c)
{
	return c->kind == CCID_NONE ? ICC_ABSENT
		: c->powered ? ICC_ACTIVE : ICC_INACTIVE;
}

size_t ccid_message(struct ccid *c, const uint8_t *in, size_t n, uint8_t *out)
{
	uint8_t type = in[0];
	uint32_t len = (uint32_t) in[1] | (uint32_t) in[2] << 8
		| (uint32_t) in[3] << 16 | (uint32_t) in[4] << 24;
	size_t rn = 0;
	uint8_t fail = 0, err = 0, extra = 0;

	out[0] = RDR_STATUS;
	out[5] = in[5];				/* slot */
	out[6] = in[6];				/* sequence number */
	if (len > n - CCID_HDR) len = (uint32_t) (n - CCID_HDR);
	if (in[5] != 0) {			/* no such slot */
		fail = CMD_FAILED;
		err = 5;
		goto done;
	}
	switch (type) {
	case PC_POWER_ON:
		out[0] = RDR_DATA;
		if (power_on(c) < 0) {
			fail = CMD_FAILED;
			err = ERR_MUTE;
		} else
			rn = ccid_atr(c, out + CCID_HDR);
		break;
	case PC_POWER_OFF:
		power_off(c);
		break;
	case PC_SLOT_STATUS:
	case PC_ABORT:
		break;
	case PC_XFR_BLOCK:
		out[0] = RDR_DATA;
		if (c->powered)
			rn = ccid_apdu(c, in + CCID_HDR, len, out + CCID_HDR,
				       CCID_DATA - 2);
		if (rn == 0) {
			fail = CMD_FAILED;
			err = ERR_MUTE;
		}
		break;
	case PC_GET_PARAMS:
	case PC_RESET_PARAMS:
	case PC_SET_PARAMS: {
		/* T=1: Fi/Di, checksum, guard time, BWI/CWI, clock stop,
		 * IFSC, node address */
		static const uint8_t t1[7] = { 0x11, 0x10, 0, 0x4D, 0, 0xFE, 0 };

		out[0] = RDR_PARAMS;
		memcpy(out + CCID_HDR, t1, sizeof t1);
		rn = sizeof t1;
		extra = 1;			/* bProtocolNum: T=1 */
		break;
	}
	default:
		fail = CMD_FAILED;
		err = ERR_UNSUPPORTED;
		break;
	}
done:
	out[1] = (uint8_t) rn;
	out[2] = (uint8_t) (rn >> 8);
	out[3] = out[4] = 0;
	out[7] = (uint8_t) (fail | icc(c));
	out[8] = err;
	out[9] = extra;
	return CCID_HDR + rn;
}

static int digit(int c)
{
	if (c >= '0' && c <= '9') return c - '0';
	c |= 0x20;
	return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

int ccid_tag_line(const char *out, uint8_t *id, int room)
{
	const char *p, *end = strchr(out, '\n');
	int got = 0, k;

	if (end == NULL) end = out + strlen(out);
	/* from the end: the name may hold blanks and digits */
	p = end;
	while (got < room && p - out >= 3 && p[-3] == ' ' && digit(p[-2]) >= 0
						&& digit(p[-1]) >= 0) {
		p -= 3;
		got++;
	}
	for (k = 0; k < got; k++)
		id[k] = (uint8_t) (digit(p[3 * k + 1]) << 4
				   | digit(p[3 * k + 2]));
	return got;
}

int ccid_key_line(const char *out, uint8_t *id, int room)
{
	static const char *const names[] = { "Dallas ", "Cyfral ", "Metakom " };
	const char *p, *q;
	int i, got;

	/* a 1-Wire thermometer is not a key */
	if (strstr(out, "thermometer") != NULL) return 0;
	for (p = out; p != NULL && *p; p = (q = strchr(p, '\n')) ? q + 1 : NULL)
		for (i = 0; i < 3; i++) {
			if (strncmp(p, names[i], strlen(names[i]))) continue;
			q = p + strlen(names[i]);
			for (got = 0; got < room && digit(q[0]) >= 0
					&& digit(q[1]) >= 0; got++, q += 2)
				id[got] = (uint8_t) (digit(q[0]) << 4
						     | digit(q[1]));
			return got;
		}
	return 0;
}
