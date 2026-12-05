/* writetest.c - host tests for libnfc's card writer (nfc_write.c): a
 * MIFARE Classic 1K (cm_mfc.h), a gen1a magic card and an NTAG215
 * (cm_mful.h) take a file written onto them; the tests check what is on the
 * card afterwards and, as important, what was NOT written (UID pages, lock
 * and config pages, a bad trailer, a block 0 with a wrong BCC, a card of
 * another type), and that a password is in the dictionary before it is on
 * the card.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Galtzagorriak MINIX, spec Phase 14.  Run by `make test`, ASan/UBSan.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "nfc_write.h"
#include "iso14443_3a.h"
#include "cm_mfc.h"
#include "cm_mful.h"

static int fails;
#define CHECK(c, msg) do { if(!(c)) { printf("FAIL: %s\n", msg); fails++; } \
	else printf("ok   %s\n", msg); } while(0)

static char dictu[64], dicts[64], pdict[64], plast[64];

static void put_dict(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if(f) { fputs(text, f); fclose(f); }
}

static int dict_has(const char *path, const char *hex)
{
	char l[64];
	FILE *f = fopen(path, "r");
	int r = 0;

	if(!f) return 0;
	while(fgets(l, sizeof l, f))
		if(!strncmp(l, hex, strlen(hex))) r = 1;
	fclose(f);
	return r;
}

static long lines(const char *path)
{
	FILE *f = fopen(path, "r");
	long n = 0;
	int c;

	if(!f) return 0;
	while((c = fgetc(f)) != EOF) if(c == '\n') n++;
	fclose(f);
	return n;
}

/* ---- the Classic card as the reader sees it ---- */

static nfc_xfer_t xf_mfc(cm_mfc_t *k)
{
	nfc_xfer_t x;

	memset(&x, 0, sizeof x);
	x.transceive = cm_mfc_xfer;
	x.field = cm_mfc_field;
	x.ctx = k;
	return x;
}

/* A CUID (gen2) card as the bench one behaved (2026-12-05): after block 0
 * is written it answers the next wake-up (WUPA/REQA) with the new UID, and
 * Crypto-1 then runs with that UID. */
static int cuid_xfer(void *ctx, const uint8_t *tx, size_t bits, uint8_t *rx,
		     size_t room, size_t *rxb, uint32_t fwt, uint32_t flags)
{
	cm_mfc_t *k = ctx;

	if(bits == 7 && (tx[0] == 0x52 || tx[0] == 0x26)
	   && memcmp(k->a.uid, k->block[0], 4)) {
		memcpy(k->a.uid, k->block[0], 4);
		k->uid = (uint32_t)k->block[0][0] << 24 | (uint32_t)k->block[0][1] << 16
			 | (uint32_t)k->block[0][2] << 8 | k->block[0][3];
	}
	return cm_mfc_xfer(ctx, tx, bits, rx, room, rxb, fwt, flags);
}

static void card_fresh(cm_mfc_t *k, unsigned sectors)
{
	static const uint8_t uid[4] = { 0x11, 0x22, 0x33, 0x44 };
	unsigned s;

	cm_mfc_init(k, uid, sectors);
	for(s = 0; s < sectors; s++) {
		uint8_t *t = k->block[cmc_trailer(s)];

		memset(t, 0xFF, 6);
		t[6] = 0xFF; t[7] = 0x07; t[8] = 0x80; t[9] = 0x69;
		memset(t + 10, 0xFF, 6);
	}
}

/* The file: pattern data, trailers with keys of its own. */
static void file_1k(nfc_device_t *d)
{
	int b;

	memset(d, 0, sizeof *d);
	d->type = NFC_DEV_MF_CLASSIC;
	d->mfc.type = MF_TYPE_1K;
	d->mfc.block_count = 64;
	d->uid_len = d->mfc.uid_len = 4;
	memcpy(d->uid, "\xA2\x45\x07\x11", 4);
	d->sak = 0x08;
	d->mfc.block_read = ~(uint64_t)0;
	for(b = 0; b < 64; b++) {
		uint8_t *p = d->mfc.block[b].data;
		int i;

		for(i = 0; i < 16; i++) p[i] = (uint8_t)(b * 16 + i);
		if(b % 4 == 3) {
			memcpy(p, "\xAA\xBB\xCC\xDD\xEE\xFF", 6);
			p[6] = 0xFF; p[7] = 0x07; p[8] = 0x80; p[9] = 0x69;
			memcpy(p + 10, "\x11\x22\x33\x44\x55\x66", 6);
		}
	}
	memcpy(d->mfc.block[0].data, "\xA2\x45\x07\x11", 4);
	d->mfc.block[0].data[4] = 0xA2 ^ 0x45 ^ 0x07 ^ 0x11;
	memcpy(d->mfc.block[0].data + 5, "\x08\x04\x00", 3);	/* SAK, ATQA */
}

static int data_equal(const cm_mfc_t *k, const nfc_device_t *d)
{
	int b;

	for(b = 1; b < 64; b++)
		if(b % 4 != 3 && memcmp(k->block[b], d->mfc.block[b].data, 16))
			return 0;
	return 1;
}

/* ---- a gen1a magic card: the backdoor, then plain writes ---- */

typedef struct { cm_mfc_t m; int back, pend; uint8_t blk; unsigned writes; } magic_t;

static int magic_xfer(void *ctx, const uint8_t *tx, size_t bits, uint8_t *rx,
		      size_t room, size_t *rxb, uint32_t fwt, uint32_t flags)
{
	magic_t *g = ctx;

	if(bits == 7 && tx[0] == 0x40 && !g->m.a.active) {
		g->back = 1;
		rx[0] = 0x0A; *rxb = 4;
		return 0;
	}
	if(g->back) {
		if(bits == 8 && tx[0] == 0x43) { rx[0] = 0x0A; *rxb = 4; return 0; }
		if(bits == 16 && tx[0] == 0xA0) {
			g->pend = 1; g->blk = tx[1];
			rx[0] = 0x0A; *rxb = 4;
			return 0;
		}
		if(bits == 128 && g->pend) {
			memcpy(g->m.block[g->blk], tx, 16);
			g->pend = 0;
			g->writes++;
			rx[0] = 0x0A; *rxb = 4;
			return 0;
		}
		if(bits == 16 && tx[0] == 0x30) {
			memcpy(rx, g->m.block[tx[1]], 16);
			*rxb = 128;
			return 0;
		}
	}
	return cm_mfc_xfer(&g->m, tx, bits, rx, room, rxb, fwt, flags);
}

static int magic_field(void *ctx, int on, uint32_t tech)
{
	magic_t *g = ctx;

	if(!on) g->back = g->pend = 0;
	return cm_mfc_field(&g->m, on, tech);
}

/* ---- NTAG ---- */

static int rng(unsigned char *b, int n)
{
	static uint32_t s = 0x1357u;
	int i;

	for(i = 0; i < n; i++) { s = s * 1103515245u + 12345u; b[i] = (uint8_t)(s >> 16); }
	return 0;
}

static void file_ntag(nfc_device_t *d, unsigned pages)
{
	unsigned p;

	memset(d, 0, sizeof *d);
	d->type = NFC_DEV_MF_ULTRALIGHT;
	d->ul_pages = (uint16_t)pages;
	strcpy(d->ul_subtype, pages == 135 ? "NTAG215" : "NTAG213");
	for(p = 0; p < pages; p++)
		for(int i = 0; i < 4; i++) d->ul_page[p][i] = (uint8_t)(0x40 + p * 3 + i);
	memcpy(d->ul_page[3], "\xE1\x10\x3E\x00", 4);
	d->ul_page[pages - 4][3] = 0xFF;	/* AUTH0: none */
}

static nfc_xfer_t xf_ul(cm_mful_t *k)
{
	nfc_xfer_t x;

	memset(&x, 0, sizeof x);
	x.transceive = cm_mful_xfer;
	x.ctx = k;
	return x;
}

int main(void)
{
	static cm_mfc_t k;
	static magic_t g;
	static cm_mful_t u;
	static nfc_device_t d;
	static mf_found_t f;
	struct mf_wopts o;
	struct mful_wopts uo;
	struct t2t_cfg cfg;
	struct nfc_wreport r;
	nfc_xfer_t x;
	int b, rc;

	snprintf(dictu, sizeof dictu, "/tmp/wt_user_%d.dic", (int)getpid());
	snprintf(dicts, sizeof dicts, "/tmp/wt_sys_%d.dic", (int)getpid());
	snprintf(pdict, sizeof pdict, "/tmp/wt_pwd_%d.nfc", (int)getpid());
	snprintf(plast, sizeof plast, "/tmp/wt_last_%d.nfc", (int)getpid());
	put_dict(dictu, "A0A1A2A3A4A5\n");
	put_dict(dicts, "FFFFFFFFFFFF\n");
	remove(pdict); remove(plast);

	/* ---- helpers ---- */
	{
		uint8_t t[16] = { 0xAA,0xBB,0xCC,0xDD,0xEE,0xFF, 0xFF,0x07,0x80,0x69 };
		uint8_t b0[16] = { 1, 2, 3, 4, 1 ^ 2 ^ 3 ^ 4, 0x08, 0x04, 0x00 };

		CHECK(mf_access_ok(t) && mf_trailer_safe(t), "FF 07 80 are consistent access bits");
		t[6] = 0x00;
		CHECK(!mf_access_ok(t) && !mf_trailer_safe(t), "broken access bits refused");
		t[6] = 0xFF;
		memset(t, 0, 6);
		CHECK(mf_access_ok(t) && !mf_trailer_safe(t), "a zero key A is never written");
		CHECK(mf_block0_ok(b0, 4), "block 0 with the right BCC");
		b0[4] ^= 1;
		CHECK(!mf_block0_ok(b0, 4), "block 0 with a wrong BCC refused");
		b0[4] ^= 1;
		b0[5] = 0x00;
		CHECK(!mf_block0_ok(b0, 4), "block 0 with SAK 00 refused (readers take it for an Ultralight)");
		memset(b0, 0, sizeof b0);
		CHECK(!mf_block0_ok(b0, 4), "an all-zero block 0 refused (its BCC is right)");
		CHECK(mf_uid_cl1((const uint8_t *)"\x04\x01\x02\x03\x0A\x0B\x0C", 7) == (0x03u << 24 | 0x0Au << 16 | 0x0Bu << 8 | 0x0Cu),
		      "a 7-byte UID: its last four bytes");
	}

	/* ---- Classic, data only ---- */
	card_fresh(&k, 16);
	x = xf_mfc(&k);
	file_1k(&d);
	memset(&o, 0, sizeof o);
	o.dict_user = dictu; o.dict_sys = dicts;
	rc = mf_write_card(&x, &d, &f, &o, &r);
	CHECK(rc == 0 && r.written == 47 && r.failed == 0, "Classic: 47 data blocks written and read back");
	CHECK(data_equal(&k, &d), "Classic: the card holds the file's data");
	CHECK(r.skipped == 17 && !r.uid_done, "Classic: block 0 and the 16 trailers left alone");
	CHECK(!memcmp(k.block[3], "\xFF\xFF\xFF\xFF\xFF\xFF", 6) && k.block[0][0] == 0x11,
	      "Classic: the card's keys and UID are as before");

	/* ---- Classic with trailers: the new keys are in the dictionary first ---- */
	card_fresh(&k, 16);
	o.trailers = 1;
	rc = mf_write_card(&x, &d, &f, &o, &r);
	CHECK(rc == 0 && r.written == 63 && r.failed == 0, "Classic + trailers: 63 blocks written");
	CHECK(!memcmp(k.block[7], d.mfc.block[7].data, 16) && !memcmp(k.block[63], d.mfc.block[63].data, 16),
	      "Classic + trailers: the card has the file's keys and access bits");
	CHECK(dict_has(dictu, "AABBCCDDEEFF") && dict_has(dictu, "112233445566"),
	      "Classic + trailers: both keys are in the user dictionary");

	/* a bad trailer and a zero key A in the file: refused, the rest goes on */
	card_fresh(&k, 16);
	d.mfc.block[15].data[6] = 0x00;			/* sector 3: broken access bits */
	memset(d.mfc.block[23].data, 0, 6);		/* sector 5: key A never known */
	rc = mf_write_card(&x, &d, &f, &o, &r);
	CHECK(rc == NFC_WERR_BAD && r.failed == 2 && r.written == 61, "Classic: two unsafe trailers refused, 61 blocks written");
	CHECK(!memcmp(k.block[15], "\xFF\xFF\xFF\xFF\xFF\xFF\xFF\x07\x80\x69", 10)
	      && !memcmp(k.block[23], "\xFF\xFF\xFF\xFF\xFF\xFF\xFF\x07\x80\x69", 10),
	      "Classic: those two trailers are untouched on the card");
	file_1k(&d);

	/* the rule: no dictionary to write to, no trailer */
	card_fresh(&k, 16);
	o.dict_user = "/nonexistent-dir/keys.dic";
	rc = mf_write_card(&x, &d, &f, &o, &r);
	CHECK(rc != 0 && !memcmp(k.block[7], "\xFF\xFF\xFF\xFF\xFF\xFF", 6),
	      "Classic: keys that cannot be saved in the dictionary are not written");
	o.dict_user = dictu;
	o.trailers = 0;

	/* ---- block 0: a CUID card takes it, a wrong BCC is refused ---- */
	card_fresh(&k, 16);
	o.uid_block = 1;
	rc = mf_write_card(&x, &d, &f, &o, &r);
	CHECK(rc == 0 && r.uid_done && !r.magic && !memcmp(k.block[0], d.mfc.block[0].data, 16),
	      "Classic: block 0 (UID) written on a gen2 card");
	/* the card takes the new UID at once: the sectors after block 0
	 * must authenticate with it (the bench "Write failed", 2026-12-05) */
	card_fresh(&k, 16);
	x.transceive = cuid_xfer;
	d.mfc.block[0].data[0] = 0x15;			/* another UID, its BCC */
	d.mfc.block[0].data[4] = 0x15 ^ d.mfc.block[0].data[1] ^ d.mfc.block[0].data[2]
				 ^ d.mfc.block[0].data[3];
	rc = mf_write_card(&x, &d, &f, &o, &r);
	CHECK(rc == 0 && r.uid_done && r.failed == 0 && r.written == 48
	      && k.a.uid[0] == 0x15 && data_equal(&k, &d),
	      "Classic: a CUID card that answers with its new UID at once is written in one go");
	x.transceive = cm_mfc_xfer;
	file_1k(&d);
	card_fresh(&k, 16);
	d.mfc.block[0].data[4] ^= 0x55;
	rc = mf_write_card(&x, &d, &f, &o, &r);
	CHECK(rc == NFC_WERR_BAD && !r.uid_done && k.block[0][0] == 0x11, "Classic: a block 0 with a wrong BCC is refused");
	file_1k(&d);

	/* ---- another type, no key, no card ---- */
	{
		cm_mfc_t k4;

		card_fresh(&k4, 40);
		x = xf_mfc(&k4);
		rc = mf_write_card(&x, &d, &f, &o, &r);
		CHECK(rc == NFC_WERR_TYPE && k4.writes == 0, "Classic: a 4K card is not written with a 1K file");
	}
	card_fresh(&k, 16);
	memcpy(k.block[7], "\x01\x02\x03\x04\x05\x06", 6);	/* sector 1: keys nobody has */
	memcpy(k.block[7] + 10, "\x0A\x0B\x0C\x0D\x0E\x0F", 6);
	x = xf_mfc(&k);
	o.uid_block = 0;
	rc = mf_write_card(&x, &d, &f, &o, &r);
	CHECK(rc == NFC_WERR_NOKEY && r.failed == 3 && r.written == 44 && memcmp(k.block[4], d.mfc.block[4].data, 16) != 0,
	      "Classic: a sector with no known key fails alone, the others are written");

	/* ---- gen1a: no keys, block 0 and trailers, backdoor ---- */
	memset(&g, 0, sizeof g);
	card_fresh(&g.m, 16);
	for(b = 3; b < 64; b += 4) memcpy(g.m.block[b], "\xDE\xAD\xBE\xEF\x00\x00\xFF\x07\x80\x69\xDE\xAD\xBE\xEF\x00\x00", 16);
	memset(&x, 0, sizeof x);
	x.transceive = magic_xfer; x.field = magic_field; x.ctx = &g;
	o.uid_block = 1; o.trailers = 1;
	rc = mf_write_card(&x, &d, &f, &o, &r);
	CHECK(rc == 0 && r.magic && r.uid_done && r.written == 64, "gen1a: all 64 blocks written through the backdoor");
	CHECK(!memcmp(g.m.block[0], d.mfc.block[0].data, 16)
	      && !memcmp(g.m.block[63], d.mfc.block[63].data, 16) && !memcmp(g.m.block[33], d.mfc.block[33].data, 16),
	      "gen1a: UID, data and trailers are the file's, with no key known");

	/* a genuine card never answers 0x40: the probe costs nothing */
	card_fresh(&k, 16);
	x = xf_mfc(&k);
	rc = mf_gen1a_open(&x);
	CHECK(rc != NFC_OK, "a card that is not magic ignores the backdoor");

	/* ---- NTAG215 ---- */
	memset(&uo, 0, sizeof uo);
	uo.pwd = NULL;
	cm_mful_ntag215(&u);
	x = xf_ul(&u);
	file_ntag(&d, 135);
	rc = mful_write_card(&x, &d, &uo, &r);
	CHECK(rc == 0 && r.written == 126 && !r.pwd_set, "NTAG215: the 126 user pages written (legacy: no password)");
	for(b = 4; b < 130; b++) if(memcmp(u.mem[b], d.ul_page[b], 4)) break;
	CHECK(b == 130, "NTAG215: the card holds the file's user pages");
	CHECK(!u.wlog[0] && !u.wlog[1] && !u.wlog[2] && !u.wlog[3] && !u.wlog[130] && !u.wlog[131]
	      && !u.wlog[132] && !u.wlog[133] && !u.wlog[134],
	      "NTAG215: UID, lock, CC, dynamic lock and config pages never written");
	CHECK(u.mem[131][3] == 0xFF, "NTAG215: legacy leaves the card unprotected");

	/* a blank CC (OTP) is written, a non-blank one never */
	cm_mful_ntag215(&u);
	memset(u.mem[3], 0, 4);
	rc = mful_write_card(&x, &d, &uo, &r);
	CHECK(rc == 0 && u.wlog[3] == 1 && !memcmp(u.mem[3], "\xE1\x10\x3E\x00", 4), "NTAG215: a blank CC page is written");

	/* a random password: in the dictionary, on the card, AUTH0 last */
	cm_mful_ntag215(&u);
	memset(&cfg, 0, sizeof cfg);
	cfg.mode = T2T_RANDOM; cfg.dict = pdict; cfg.last = plast; cfg.rng = rng; cfg.note = "Tokia";
	uo.pwd = &cfg; uo.dict = pdict;
	rc = mful_write_card(&x, &d, &uo, &r);
	CHECK(rc == 0 && r.pwd_set && !memcmp(u.pwd, r.pwd, 4), "NTAG215: a random password is on the card");
	CHECK(t2t_pwd_known(pdict, r.pwd) == 1, "NTAG215: ... and in the dictionary");
	CHECK(u.mem[131][3] == 4 && u.wlog[131] == 1 && u.wlog[133] == 1 && u.wlog[134] == 1,
	      "NTAG215: PWD, PACK and then AUTH0 = 4, one write each");
	{
		iso14443_3a_tag_t tg;

		(void)iso14443_3a_poll(&x, 1, &tg);	/* a new session */
	}
	CHECK(mful_write_page(&x, 10, (const uint8_t *)"\1\2\3\4") != NFC_OK,
	      "NTAG215: a write without the password is refused now");

	/* the protected card, again: the dictionary opens it (once) */
	{
		unsigned tries;

		cm_mful_ntag215(&u);
		u.mem[131][3] = 4; memcpy(u.pwd, r.pwd, 4);
		cfg.mode = T2T_LEGACY;
		tries = u.pwd_tries;
		rc = mful_write_card(&x, &d, &uo, &r);
		CHECK(rc == 0 && r.written == 126 && u.pwd_tries == tries + 1,
		      "NTAG215: a protected copy is opened with the dictionary and written");
		u.mem[132][0] |= 3;			/* AUTHLIM 3: wrong guesses count */
		memcpy(u.pwd, "\x01\x02\x03\x04", 4);
		tries = u.pwd_tries;
		rc = mful_write_card(&x, &d, &uo, &r);
		CHECK(rc == NFC_WERR_LOCK && u.pwd_tries == tries,
		      "NTAG215: a card that counts wrong passwords is not guessed at");
	}

	/* Random on a card that opened with a dictionary password: it keeps
	 * that password, the dictionary gets no new line (user, 2026-12-05) */
	{
		uint8_t old[4];
		long n0, n1;

		cm_mful_ntag215(&u);
		memcpy(old, "\x5A\x17\xC3\x2E", 4);
		(void)t2t_pwd_add(pdict, old, "Tokia");
		u.mem[131][3] = 4; memcpy(u.pwd, old, 4);
		cfg.mode = T2T_RANDOM;
		n0 = lines(pdict);
		rc = mful_write_card(&x, &d, &uo, &r);
		n1 = lines(pdict);
		CHECK(rc == 0 && r.pwd_set && !memcmp(r.pwd, old, 4) && !memcmp(u.pwd, old, 4),
		      "NTAG215: Random keeps the password the card opened with");
		CHECK(n1 == n0, "NTAG215: ... and adds no line to the dictionary");
		/* a card without a password still gets a new one */
		cm_mful_ntag215(&u);
		rc = mful_write_card(&x, &d, &uo, &r);
		CHECK(rc == 0 && r.pwd_set && memcmp(r.pwd, old, 4) && lines(pdict) == n1 + 1,
		      "NTAG215: an unprotected card gets a new random password");
	}

	/* New password on request: in the dictionary and the last file, so
	 * Previous writes it */
	{
		uint8_t np[4];
		long n0 = lines(pdict);

		CHECK(t2t_pwd_new(&cfg, np) == T2T_OK && lines(pdict) == n0 + 1
		      && t2t_pwd_known(pdict, np) == 1, "New password: stored in the dictionary");
		cm_mful_ntag215(&u);
		cfg.mode = T2T_PREVIOUS;
		rc = mful_write_card(&x, &d, &uo, &r);
		CHECK(rc == 0 && r.pwd_set && !memcmp(u.pwd, np, 4) && lines(pdict) == n0 + 1,
		      "New password: Previous puts it on the next card, no new line");
	}

	/* Remove password: opened with the dictionary, AUTH0 FF, PWD FFFFFFFF,
	 * PACK 0000, the data kept (the user, 2026-12-05) */
	{
		uint8_t pw[4] = { 0x3C, 0x91, 0x0E, 0x77 }, keep[4];

		(void)t2t_pwd_add(pdict, pw, "Tokia");
		cm_mful_ntag215(&u);
		u.mem[131][3] = 4; memcpy(u.pwd, pw, 4);
		memcpy(keep, u.mem[10], 4);
		rc = mful_remove_pwd(&x, pdict, &r);
		CHECK(rc == 0 && r.written == 3 && u.mem[131][3] == 0xFF
		      && !memcmp(u.pwd, "\xFF\xFF\xFF\xFF", 4) && !u.pack[0] && !u.pack[1],
		      "Remove password: no protection, factory PWD and PACK");
		CHECK(!memcmp(u.mem[10], keep, 4) && t2t_pwd_known(pdict, pw) == 1,
		      "Remove password: data kept, the password stays in the dictionary");
		{
			iso14443_3a_tag_t tg;

			(void)iso14443_3a_poll(&x, 1, &tg);
		}
		CHECK(mful_write_page(&x, 10, (const uint8_t *)"\1\2\3\4") == NFC_OK,
		      "Remove password: a write needs no password now");
		rc = mful_remove_pwd(&x, pdict, &r);
		CHECK(rc == 0 && r.written == 0, "Remove password: a tag without one is left alone");
		cm_mful_ntag215(&u);
		u.mem[131][3] = 4; memcpy(u.pwd, "\x01\x02\x03\x04", 4);
		rc = mful_remove_pwd(&x, pdict, &r);
		CHECK(rc == NFC_WERR_LOCK && u.mem[131][3] == 4,
		      "Remove password: an unknown password, the tag is untouched");
	}

	/* a weak own password is refused after the data, the card is not locked */
	cm_mful_ntag215(&u);
	cfg.mode = T2T_OWN; memset(cfg.own, 0xAB, 4);
	rc = mful_write_card(&x, &d, &uo, &r);
	CHECK(rc == NFC_WERR_PWD && !r.pwd_set && u.mem[131][3] == 0xFF, "NTAG215: a weak password refused, no protection set");

	/* the wrong size */
	cm_mful_ntag215(&u);
	file_ntag(&d, 45);
	rc = mful_write_card(&x, &d, &uo, &r);
	CHECK(rc == NFC_WERR_TYPE && u.writes == 0, "NTAG: an NTAG213 file is not written to an NTAG215");

	remove(dictu); remove(dicts); remove(pdict); remove(plast);
	printf("writetest: %s\n", fails ? "FAILED" : "all ok");
	return fails != 0;
}
