/* nfc_write.c - see nfc_write.h.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Galtzagorriak MINIX, spec Phase 14.
 */
#include "nfc_write.h"
#include "iso14443_3a.h"
#include <string.h>

#define ACK		0x0A
#define EEPROM_FWT	(NFC_FC / 50)	/* 20 ms: a write to the card's EEPROM */

static int fail(struct nfc_wreport *r, int err)
{
	if(!r->err) r->err = err;
	return r->err;
}

/* ================= MIFARE Classic ================= */

uint32_t mf_uid_cl1(const uint8_t *uid, uint8_t uid_len)
{
	const uint8_t *p = uid_len == 7 ? uid + 3 : uid;

	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 |
	       (uint32_t)p[2] << 8 | p[3];
}

int mf_access_ok(const uint8_t t[16])
{
	unsigned c1 = t[7] >> 4, c2 = t[8] & 0x0F, c3 = t[8] >> 4;

	return (t[6] & 0x0F) == (~c1 & 0x0F) &&
	       (t[6] >> 4) == (~c2 & 0x0F) &&
	       (t[7] & 0x0F) == (~c3 & 0x0F);
}

static int all_zero(const uint8_t *p, size_t n)
{
	while(n--) if(*p++) return 0;
	return 1;
}

int mf_trailer_safe(const uint8_t t[16])
{
	return mf_access_ok(t) && !all_zero(t, 6);
}

int mf_block0_ok(const uint8_t b0[16], uint8_t uid_len)
{
	int i, z = 1;

	for(i = 0; i < uid_len && i < 7; i++)
		if(b0[i]) z = 0;
	if(z) return 0;
	if(uid_len == 4)
		return b0[4] == (b0[0] ^ b0[1] ^ b0[2] ^ b0[3]) && (b0[5] & 0x18);
	return uid_len == 7 && b0[0] != 0x88;
}

int mf_dict_add_key(const char *path, const mf_key_t *key)
{
	mf_dict_t d;
	mf_key_t k;
	FILE *fp;
	int r, i, e;

	if(mf_dict_open(&d, path) == 0) {
		while((r = mf_dict_next(&d, &k)) != 0)
			if(r > 0 && !memcmp(k.data, key->data, MF_KEY_SIZE)) {
				mf_dict_close(&d);
				return 0;
			}
		mf_dict_close(&d);
	}
	fp = fopen(path, "a");
	if(!fp) return -1;
	for(i = 0; i < MF_KEY_SIZE; i++) fprintf(fp, "%02X", key->data[i]);
	fputc('\n', fp);
	e = fflush(fp) != 0;
	if(fclose(fp)) e = 1;
	return e ? -1 : 0;
}

/* One ACK/NAK nibble after a ciphered frame. */
static int ack_ciphered(crypto1_t *c, const uint8_t *rx, size_t rxb)
{
	return mf_nibble(c, rx, rxb) == ACK ? NFC_OK : NFC_ERR_PROTO;
}

int mf_write_block(const nfc_xfer_t *x, crypto1_t *c, uint8_t block,
		   const mf_block_t *in)
{
	uint8_t pl[18], f[21], rx[2];
	size_t pos = 0, rxb;
	unsigned crc;
	int r;

	pl[0] = 0xA0;
	pl[1] = block;
	crc = mf_crc_a(pl, 2);
	pl[2] = (uint8_t)crc;
	pl[3] = (uint8_t)(crc >> 8);
	memset(f, 0, sizeof f);
	mf_seal(c, pl, 4, 0, f, &pos);
	r = nfc_transceive(x, f, pos, rx, sizeof rx * 8, &rxb, 0, NFC_XF_PARITY);
	if(r != NFC_OK) return r;
	if(ack_ciphered(c, rx, rxb) != NFC_OK) return NFC_ERR_PROTO;

	memcpy(pl, in->data, MF_BLOCK_SIZE);
	crc = mf_crc_a(pl, MF_BLOCK_SIZE);
	pl[16] = (uint8_t)crc;
	pl[17] = (uint8_t)(crc >> 8);
	memset(f, 0, sizeof f);
	pos = 0;
	mf_seal(c, pl, 18, 0, f, &pos);
	r = nfc_transceive(x, f, pos, rx, sizeof rx * 8, &rxb, EEPROM_FWT,
			   NFC_XF_PARITY);
	if(r != NFC_OK) return r;
	return ack_ciphered(c, rx, rxb);
}

/* ---- gen1a magic cards: the 0x40 / 0x43 backdoor, plain frames ---- */

static int plain_ack(const nfc_xfer_t *x, const uint8_t *tx, size_t bits,
		     uint32_t fwt, uint32_t flags)
{
	uint8_t rx[4];
	size_t rxb;
	int r = nfc_transceive(x, tx, bits, rx, sizeof rx * 8, &rxb, fwt, flags);

	if(r != NFC_OK) return r;
	return rxb == 4 && (rx[0] & 0x0F) == ACK ? NFC_OK : NFC_ERR_PROTO;
}

int mf_gen1a_open(const nfc_xfer_t *x)
{
	uint8_t tx = 0x40;
	int r = plain_ack(x, &tx, 7, 0, NFC_XF_SHORT);

	if(r != NFC_OK) return r;
	tx = 0x43;
	return plain_ack(x, &tx, 8, 0, 0);
}

int mf_gen1a_write(const nfc_xfer_t *x, uint8_t block, const mf_block_t *in)
{
	uint8_t tx[2];
	int r;

	tx[0] = 0xA0;
	tx[1] = block;
	r = plain_ack(x, tx, NFC_BITS(2), 0, NFC_XF_CRC_TX);
	if(r != NFC_OK) return r;
	return plain_ack(x, in->data, NFC_BITS(MF_BLOCK_SIZE), EEPROM_FWT,
			 NFC_XF_CRC_TX);
}

int mf_gen1a_read(const nfc_xfer_t *x, uint8_t block, mf_block_t *out)
{
	uint8_t tx[2], rx[20];
	size_t rxb = 0;
	int r;

	tx[0] = 0x30;
	tx[1] = block;
	r = nfc_transceive(x, tx, NFC_BITS(2), rx, sizeof rx * 8, &rxb, 0,
			   NFC_XF_CRC_TX | NFC_XF_CRC_RX);
	if(r != NFC_OK) return r;
	if(rxb < NFC_BITS(MF_BLOCK_SIZE)) return NFC_ERR_PROTO;
	memcpy(out->data, rx, MF_BLOCK_SIZE);
	return NFC_OK;
}

/* ---- the file's blocks ---- */

static uint16_t sector_first(uint8_t s)
{
	return s < 32 ? (uint16_t)(s * 4) : (uint16_t)(128 + (s - 32) * 16);
}

/* Is block b of the file data to write?  Blocks above 63 have no "read"
 * flag in the file model: an all-zero one is taken as "never read". */
static int known(const nfc_device_t *d, uint16_t b)
{
	if(b < 64) return (d->mfc.block_read >> b & 1) != 0;
	return !all_zero(d->mfc.block[b].data, MF_BLOCK_SIZE);
}

static int is_trailer(uint16_t b)
{
	return b == mf_sector_trailer(mf_block_to_sector(b));
}

/* Should this block go to the card?  0 no (counted as skipped), 1 yes,
 * -1 refused because it would harm the card (counted as failed). */
static int wanted(const nfc_device_t *d, uint16_t b, const struct mf_wopts *o)
{
	const uint8_t *p = d->mfc.block[b].data;

	if(!o->all && !known(d, b)) return 0;
	if(b == 0) {
		if(!o->uid_block) return 0;
		return mf_block0_ok(p, d->uid_len) ? 1 : -1;
	}
	if(is_trailer(b)) {
		if(!o->trailers) return 0;
		return mf_trailer_safe(p) ? 1 : -1;
	}
	return 1;
}

/* Trailer keys of the file are put in the user dictionary before they are
 * written (the rule of this port). */
static int dict_first(const nfc_device_t *d, uint16_t trailer, const char *dict)
{
	const uint8_t *p = d->mfc.block[trailer].data;
	mf_key_t k;

	memcpy(k.data, p, MF_KEY_SIZE);
	if(mf_dict_add_key(dict, &k) < 0) return -1;
	if(!all_zero(p + 10, MF_KEY_SIZE)) {
		memcpy(k.data, p + 10, MF_KEY_SIZE);
		if(mf_dict_add_key(dict, &k) < 0) return -1;
	}
	return 0;
}

/* A read-back of a trailer compares only what a read gives: the access
 * bits (the key A field reads as zeros, the B field maybe). */
static int same(const nfc_device_t *d, uint16_t b, const mf_block_t *got)
{
	if(is_trailer(b))
		return !memcmp(d->mfc.block[b].data + 6, got->data + 6, 4);
	return !memcmp(d->mfc.block[b].data, got->data, MF_BLOCK_SIZE);
}

/* The backdoor path: no keys, every wanted block, read back plain. */
static void write_gen1a(const nfc_xfer_t *x, const nfc_device_t *d,
			const struct mf_wopts *o, const char *dict,
			struct nfc_wreport *r)
{
	uint16_t b;

	r->magic = 1;
	for(b = 0; b < d->mfc.block_count; b++) {
		int w = wanted(d, b, o);
		mf_block_t got;

		if(w == 0) { r->skipped++; continue; }
		if(w < 0) { r->failed++; fail(r, NFC_WERR_BAD); continue; }
		if(is_trailer(b) && dict_first(d, b, dict) < 0) {
			r->failed++;
			fail(r, NFC_ERR_IO);
			continue;
		}
		if(mf_gen1a_write(x, (uint8_t)b, &d->mfc.block[b]) != NFC_OK) {
			r->failed++;
			fail(r, NFC_ERR_PROTO);
			break;		/* a NAK ends the backdoor session */
		}
		if(!o->no_verify && (mf_gen1a_read(x, (uint8_t)b, &got) != NFC_OK
				     || !same(d, b, &got))) {
			r->failed++;
			fail(r, NFC_ERR_CRC);
			continue;
		}
		r->written++;
		if(b == 0) r->uid_done = 1;
	}
}

/* One sector over Crypto-1 with the key `kt`/`key`: the blocks in order, the
 * trailer last.  Returns the number written (-1: could not authenticate,
 * nothing was sent). */
static int write_sector(const nfc_xfer_t *x, const nfc_device_t *d,
			uint32_t uid, uint8_t s, enum mf_key_type kt,
			const mf_key_t *key, const uint8_t *want,
			struct nfc_wreport *r, int *err)
{
	uint16_t first = sector_first(s), tr = mf_sector_trailer(s), b;
	crypto1_t c;
	int n = 0;

	if(mf_authenticate(x, uid, (uint8_t)tr, key, kt, &c) != NFC_OK)
		return -1;
	for(b = first; b <= tr; b++) {
		int e;

		if(!want[b - first]) continue;
		e = mf_write_block(x, &c, (uint8_t)b, &d->mfc.block[b]);
		if(e != NFC_OK) {
			*err = e;
			return n;	/* the card dropped the session */
		}
		n++;
		if(b == 0) r->uid_done = 1;
	}
	mf_halt(x, &c);
	return n;
}

static void verify_sector(const nfc_xfer_t *x, const nfc_device_t *d,
			  uint32_t uid, uint8_t s, const mf_key_t *key,
			  enum mf_key_type kt, const uint8_t *want,
			  struct nfc_wreport *r)
{
	uint16_t first = sector_first(s), tr = mf_sector_trailer(s), b;
	crypto1_t c;
	mf_block_t got;

	if(mf_authenticate(x, uid, (uint8_t)tr, key, kt, &c) != NFC_OK) {
		for(b = first; b <= tr; b++)
			if(want[b - first]) { r->written--; r->failed++; }
		return;
	}
	for(b = first; b <= tr; b++) {
		if(!want[b - first]) continue;
		if(mf_read_block(x, &c, (uint8_t)b, &got) != NFC_OK
		   || !same(d, b, &got)) {
			r->written--;
			r->failed++;
			/* a failed read drops the session: wake and go on */
			if(mf_authenticate(x, uid, (uint8_t)tr, key, kt, &c)
			   != NFC_OK) {
				for(b++; b <= tr; b++)
					if(want[b - first]) {
						r->written--;
						r->failed++;
					}
				return;
			}
		}
	}
	mf_halt(x, &c);
}

int mf_write_card(const nfc_xfer_t *x, const nfc_device_t *d, mf_found_t *f,
		  const struct mf_wopts *o, struct nfc_wreport *r)
{
	iso14443_3a_tag_t tag;
	const char *du = o->dict_user ? o->dict_user : MF_DICT_USER;
	const char *ds = o->dict_sys ? o->dict_sys : MF_DICT_SYS;
	uint32_t uid;
	int t, s;

	memset(r, 0, sizeof *r);
	if(d->type != NFC_DEV_MF_CLASSIC) return fail(r, NFC_WERR_TYPE);
	if(iso14443_3a_poll(x, 1, &tag) != NFC_OK)
		return fail(r, NFC_ERR_TIMEOUT);
	t = mf_type_from_sak(tag.sak);
	if(o->force && tag.sak == 0x00 && tag.uid_len == 4) t = (int)d->mfc.type;
	if(t < 0 || (mf_type_t)t != d->mfc.type) return fail(r, NFC_WERR_TYPE);

	/* A gen1a card takes everything with no key; look only if block 0 is
	 * wanted (the probe needs a fresh power-up, so cycle the field). */
	if(o->uid_block) {
		(void)nfc_field(x, 0, 0);
		nfc_delay_us(x, 5000);
		(void)nfc_field(x, 1, NFC_TECH_A);
		nfc_delay_us(x, 5000);
		if(mf_gen1a_open(x) == NFC_OK) {
			write_gen1a(x, d, o, du, r);
			return r->err;
		}
		(void)nfc_field(x, 0, 0);
		nfc_delay_us(x, 5000);
		(void)nfc_field(x, 1, NFC_TECH_A);
		nfc_delay_us(x, 5000);
		if(iso14443_3a_poll(x, 1, &tag) != NFC_OK)
			return fail(r, NFC_ERR_TIMEOUT);
	}

	uid = mf_uid_cl1(tag.uid, tag.uid_len);
	mf_found_init(f, d->mfc.type);
	(void)mf_attack_dict(x, uid, f, du);
	if(!mf_found_complete(f)) (void)mf_attack_dict(x, uid, f, ds);

	for(s = 0; s < f->sectors; s++) {
		uint16_t first = sector_first((uint8_t)s), tr = mf_sector_trailer((uint8_t)s), b;
		uint8_t want[16];
		int any = 0, w, n = -1, e = 0, att;

		memset(want, 0, sizeof want);
		for(b = first; b <= tr; b++) {
			w = wanted(d, b, o);
			if(w == 0) { r->skipped++; continue; }
			if(w < 0) { r->failed++; fail(r, NFC_WERR_BAD); continue; }
			want[b - first] = 1;
			any++;
		}
		if(!any) continue;
		if(want[tr - first] && dict_first(d, tr, du) < 0) {
			want[tr - first] = 0;	/* the key is not safe: no trailer */
			any--;
			r->failed++;
			fail(r, NFC_ERR_IO);
			if(!any) continue;
		}
		if(!f->have_a[s] && !f->have_b[s]) {
			r->failed += (uint16_t)any;
			fail(r, NFC_WERR_NOKEY);
			continue;
		}
		/* key A, then key B: whichever the access bits let write */
		for(att = 0; att < 2; att++) {
			const mf_key_t *k = att == 0 ? &f->key_a[s] : &f->key_b[s];

			if(!(att == 0 ? f->have_a[s] : f->have_b[s])) continue;
			e = 0;
			n = write_sector(x, d, uid, (uint8_t)s,
					 att == 0 ? MF_KEY_A : MF_KEY_B, k, want, r, &e);
			if(n < 0 || (n == 0 && e)) { n = -1; continue; }
			break;
		}
		if(n < 0) {
			r->failed += (uint16_t)any;
			fail(r, e ? e : NFC_ERR_PROTO);
			continue;
		}
		r->written += (uint16_t)n;
		/* A CUID card may answer the next wake-up with the UID just
		 * written, and Crypto-1 runs with the UID it answers with:
		 * select it again and go on with that one (the old UID made
		 * every later sector fail, the bench card 2026-12-05). */
		if(s == 0 && r->uid_done) {
			(void)nfc_field(x, 0, 0);
			nfc_delay_us(x, 5000);
			(void)nfc_field(x, 1, NFC_TECH_A);
			nfc_delay_us(x, 5000);
			if(iso14443_3a_poll(x, 1, &tag) == NFC_OK)
				uid = mf_uid_cl1(tag.uid, tag.uid_len);
		}
		if(e) {
			r->failed += (uint16_t)(any - n);
			fail(r, e);
			continue;
		}
		if(!o->no_verify) {
			mf_key_t nk;
			const mf_key_t *vk = att == 0 ? &f->key_a[s] : &f->key_b[s];
			enum mf_key_type vkt = att == 0 ? MF_KEY_A : MF_KEY_B;

			/* a rewritten trailer changed the keys: read back with
			 * the file's key A (never zero, mf_trailer_safe) */
			if(want[tr - first]) {
				memcpy(nk.data, d->mfc.block[tr].data, MF_KEY_SIZE);
				vk = &nk;
				vkt = MF_KEY_A;
			}
			verify_sector(x, d, uid, (uint8_t)s, vk, vkt, want, r);
		}
	}
	return r->err;
}

/* ================= NTAG / MIFARE Ultralight ================= */

int mful_cfg_page(uint16_t total_pages)
{
	return total_pages > 16 ? (int)total_pages - 4 : -1;
}

int mful_user_end(uint16_t total_pages)
{
	return total_pages > 16 ? (int)total_pages - 6 : 15;
}

int mful_write_page(const nfc_xfer_t *x, uint8_t page,
		    const uint8_t data[MFUL_PAGE_SIZE])
{
	uint8_t tx[6];

	tx[0] = MFUL_CMD_WRITE;
	tx[1] = page;
	memcpy(tx + 2, data, MFUL_PAGE_SIZE);
	return plain_ack(x, tx, NFC_BITS(sizeof tx), EEPROM_FWT, NFC_XF_CRC_TX);
}

int mful_pwd_auth(const nfc_xfer_t *x, const uint8_t pwd[4], uint8_t pack[2])
{
	uint8_t tx[5], rx[4];
	size_t rxb = 0;
	int r;

	tx[0] = MFUL_CMD_PWD_AUTH;
	memcpy(tx + 1, pwd, 4);
	r = nfc_transceive(x, tx, NFC_BITS(sizeof tx), rx, sizeof rx * 8, &rxb, 0,
			   NFC_XF_CRC_TX | NFC_XF_CRC_RX);
	if(r != NFC_OK) return r;
	if(rxb < NFC_BITS(2)) return NFC_ERR_PROTO;
	pack[0] = rx[0];
	pack[1] = rx[1];
	return NFC_OK;
}

/* Open a protected card with the dictionary: refused when the card counts
 * failed tries (AUTHLIM), where a wrong guess uses up the card. */
static int unlock_dict(const nfc_xfer_t *x, const char *dict, uint16_t cfg,
		       iso14443_3a_tag_t *tag, uint8_t found[4])
{
	uint8_t c1[4], pw[4], pk[2];
	unsigned long i;

	if(mful_read_page(x, (uint8_t)(cfg + 1), c1) != NFC_OK) return NFC_WERR_LOCK;
	if(c1[0] & 0x07) return NFC_WERR_LOCK;
	for(i = 0; i < 64 && t2t_pwd_nth(dict, i, pw) == 0; i++) {
		if(mful_pwd_auth(x, pw, pk) == NFC_OK) {
			memcpy(found, pw, 4);
			return NFC_OK;
		}
		if(iso14443_3a_poll(x, 1, tag) != NFC_OK) return NFC_ERR_TIMEOUT;
	}
	return NFC_WERR_LOCK;
}

static int is_zero4(const uint8_t *p) { return all_zero(p, 4); }

int mful_remove_pwd(const nfc_xfer_t *x, const char *dict,
		    struct nfc_wreport *r)
{
	iso14443_3a_tag_t tag;
	const mful_type_t *t;
	uint8_t cur[4], own[4];
	static const uint8_t ffff[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
	static const uint8_t zero[4] = { 0, 0, 0, 0 };
	int cfg, rc;

	memset(r, 0, sizeof *r);
	if(iso14443_3a_poll(x, 1, &tag) != NFC_OK)
		return fail(r, NFC_ERR_TIMEOUT);
	if(tag.sak != 0x00) return fail(r, NFC_WERR_TYPE);
	t = mful_get_version(x);
	if(!t) return fail(r, NFC_ERR_TIMEOUT);
	cfg = mful_cfg_page(t->total_pages);
	if(cfg < 0) return fail(r, NFC_WERR_TYPE);
	if(mful_read_page(x, (uint8_t)cfg, cur) != NFC_OK)
		return fail(r, NFC_ERR_PROTO);
	if(cur[3] >= t->total_pages) return 0;		/* nothing protected */
	rc = unlock_dict(x, dict ? dict : T2T_DICT_USER, (uint16_t)cfg, &tag, own);
	if(rc != NFC_OK) return fail(r, rc);
	/* AUTH0 first: cut short after it, the card is open, never locked
	 * with a password nobody wrote down */
	cur[3] = 0xFF;
	if(mful_write_page(x, (uint8_t)cfg, cur) != NFC_OK)
		return fail(r, NFC_ERR_PROTO);
	r->written++;
	if(mful_write_page(x, (uint8_t)(cfg + 2), ffff) != NFC_OK
	   || (r->written++, mful_write_page(x, (uint8_t)(cfg + 3), zero)) != NFC_OK)
		return fail(r, NFC_ERR_PROTO);
	r->written++;
	if(mful_read_page(x, (uint8_t)cfg, cur) != NFC_OK || cur[3] != 0xFF)
		return fail(r, NFC_ERR_CRC);
	return 0;
}

int mful_write_card(const nfc_xfer_t *x, const nfc_device_t *d,
		    const struct mful_wopts *o, struct nfc_wreport *r)
{
	iso14443_3a_tag_t tag;
	const mful_type_t *t;
	uint16_t tp, p, last = 3;
	int ue, cfg, w3 = 0, rc, opened = 0;
	uint8_t cur[4], pg[4], own[4];

	memset(r, 0, sizeof *r);
	if(d->type != NFC_DEV_MF_ULTRALIGHT) return fail(r, NFC_WERR_TYPE);
	if(iso14443_3a_poll(x, 1, &tag) != NFC_OK)
		return fail(r, NFC_ERR_TIMEOUT);
	if(tag.sak != 0x00) return fail(r, NFC_WERR_TYPE);
	t = mful_get_version(x);
	if(!t) return fail(r, NFC_ERR_TIMEOUT);
	tp = t->total_pages;
	if(tp != d->ul_pages) return fail(r, NFC_WERR_TYPE);
	ue = mful_user_end(tp);
	cfg = mful_cfg_page(tp);

	if(o->auth_pwd) {
		uint8_t pk[2];

		if(mful_pwd_auth(x, o->auth_pwd, pk) != NFC_OK)
			return fail(r, NFC_WERR_PWD);
		memcpy(own, o->auth_pwd, 4);
		opened = 1;
	} else if(cfg >= 0) {
		/* a card that is protected from a page we write: it needs its
		 * password first (no guess unless the card is not counting) */
		if(mful_read_page(x, (uint8_t)cfg, cur) != NFC_OK)
			return fail(r, NFC_WERR_LOCK);
		if(cur[3] <= ue) {
			rc = unlock_dict(x, o->dict ? o->dict : T2T_DICT_USER,
					 (uint16_t)cfg, &tag, own);
			if(rc != NFC_OK) return fail(r, rc);
			opened = 1;
		}
	}

	/* CC page: only a blank one (the OTP bits cannot be taken back) */
	if(mful_read_page(x, 3, cur) == NFC_OK && is_zero4(cur)
	   && !is_zero4(d->ul_page[3])) {
		if(mful_write_page(x, 3, d->ul_page[3]) != NFC_OK) {
			r->failed++;
			return fail(r, NFC_ERR_PROTO);
		}
		r->written++;
		w3 = 1;
	}
	for(p = 4; (int)p <= ue; p++) {
		if(mful_write_page(x, (uint8_t)p, d->ul_page[p]) != NFC_OK) {
			r->failed++;
			fail(r, NFC_ERR_PROTO);
			break;		/* the card is idle again */
		}
		r->written++;
		last = p;
	}
	if(!o->no_verify && !r->failed) {
		for(p = w3 ? 3 : 4; p <= last; p++) {
			if(mful_read_page(x, (uint8_t)p, pg) != NFC_OK
			   || memcmp(pg, d->ul_page[p], 4)) {
				r->written--;
				r->failed++;
				fail(r, NFC_ERR_CRC);
			}
		}
	}
	r->skipped = (uint16_t)(tp - r->written - r->failed);

	/* The password: chosen and stored in the dictionary first, written, the
	 * protection (AUTH0) last, then proven with a PWD_AUTH. */
	if(o->pwd && o->pwd->mode != T2T_LEGACY && cfg >= 0 && !r->failed) {
		unsigned char uid7[7], pw[4], pk[2];
		uint8_t pk2[2], page[4];
		uint8_t a0;
		struct t2t_cfg c = *o->pwd;

		/* Random: a card that opened with a password keeps it */
		if(opened && c.mode == T2T_RANDOM) c.keep = own;
		memset(uid7, 0, sizeof uid7);
		memcpy(uid7, tag.uid, tag.uid_len > 7 ? 7 : tag.uid_len);
		rc = t2t_pwd_choose(&c, uid7, pw, pk);
		if(rc != T2T_OK) return fail(r, NFC_WERR_PWD);
		a0 = d->ul_page[cfg][3];
		if(a0 < 4 || a0 > ue) a0 = 4;
		page[0] = pk[0]; page[1] = pk[1]; page[2] = 0; page[3] = 0;
		if(mful_write_page(x, (uint8_t)(cfg + 2), pw) != NFC_OK
		   || mful_write_page(x, (uint8_t)(cfg + 3), page) != NFC_OK
		   || mful_read_page(x, (uint8_t)cfg, cur) != NFC_OK) {
			r->failed++;
			return fail(r, NFC_WERR_PWD);
		}
		cur[3] = a0;
		if(mful_write_page(x, (uint8_t)cfg, cur) != NFC_OK
		   || mful_pwd_auth(x, pw, pk2) != NFC_OK
		   || memcmp(pk, pk2, 2)) {
			r->failed++;
			return fail(r, NFC_WERR_PWD);
		}
		r->pwd_set = 1;
		memcpy(r->pwd, pw, 4);
	}
	return r->err;
}
