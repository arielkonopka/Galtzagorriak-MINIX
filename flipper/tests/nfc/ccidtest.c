/* ccidtest - usbreader's CCID side (cmds/ccid.c) on the PC: the messages a
 * computer sends, against the software cards of cm_mfc.h, cm_mful.h and
 * cm_t4.h.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ccid.h"
#include "cm_mfc.h"
#include "cm_mful.h"
#include "cm_t4.h"

static int fails;
#define CHECK(c, msg) do { if(!(c)) { printf("FAIL: %s\n", msg); fails++; } \
	else printf("ok   %s\n", msg); } while(0)

static struct ccid cc;
static uint8_t out[CCID_MSG];
static size_t outn;

/* one message; the answer's data length, or -1 when the command failed */
static int msg(uint8_t type, const void *data, size_t n)
{
	uint8_t in[CCID_MSG];
	static uint8_t seq;

	memset(in, 0, CCID_HDR);
	in[0] = type;
	in[1] = (uint8_t) n;
	in[2] = (uint8_t) (n >> 8);
	in[6] = ++seq;
	if(n) memcpy(in + CCID_HDR, data, n);
	outn = ccid_message(&cc, in, CCID_HDR + n, out);
	if(out[6] != seq || outn != CCID_HDR + (size_t)(out[1] | out[2] << 8))
		return -2;
	return (out[7] & 0xC0) ? -1 : (int)(outn - CCID_HDR);
}

/* an APDU: the status word, data in out + CCID_HDR, its length in *dn */
static int apdu(const void *a, size_t n, int *dn)
{
	int r = msg(0x6F, a, n);

	if(r < 2) return -1;
	if(dn) *dn = r - 2;
	return out[CCID_HDR + r - 2] << 8 | out[CCID_HDR + r - 1];
}
#define D (out + CCID_HDR)

static void start(nfc_xfer_t *x, int writes)
{
	memset(&cc, 0, sizeof cc);
	cc.x = x;
	cc.writes = (uint8_t) writes;
}

static const uint8_t get_uid[] = { 0xFF, 0xCA, 0, 0, 0 };

static int atr_ok(void)
{
	uint8_t x = 0;
	int i, n = out[1];

	for(i = 1; i < n; i++) x ^= D[i];
	return n > 4 && D[0] == 0x3B && x == 0;
}

static void test_nocard(void)
{
	static cm_mful_t k;
	nfc_xfer_t x;

	cm_mful_ntag215(&k);
	k.a.atqa[0] = 0;
	memset(&x, 0, sizeof x);
	start(&x, 0);			/* no transceive: nothing answers */
	CHECK(ccid_poll(&cc) == 0, "no card: no change");
	CHECK(msg(0x65, NULL, 0) == 0 && (out[7] & 3) == 2, "slot status: absent");
	CHECK(msg(0x62, NULL, 0) == -1 && out[8] == 0xFE, "power on: mute");
	CHECK(msg(0x6B, NULL, 0) == -1 && out[8] == 0, "unknown command refused");
}

static void test_ntag(void)
{
	static cm_mful_t k;
	static const uint8_t rd[] = { 0xFF, 0xB0, 0, 4, 16 };
	static const uint8_t wr[] = { 0xFF, 0xD6, 0, 4, 4, 1, 2, 3, 4 };
	static const uint8_t wr0[] = { 0xFF, 0xD6, 0, 2, 4, 0, 0, 0, 0 };
	static const uint8_t sel[] = { 0x00, 0xA4, 4, 0, 0 };
	nfc_xfer_t x;
	int n;

	cm_mful_ntag215(&k);
	memset(&x, 0, sizeof x);
	x.transceive = cm_mful_xfer;
	x.ctx = &k;
	start(&x, 0);
	CHECK(ccid_poll(&cc) == 1 && cc.kind == CCID_T2T, "NTAG arrives");
	CHECK(msg(0x65, NULL, 0) == 0 && (out[7] & 3) == 1, "present, not powered");
	CHECK(msg(0x62, NULL, 0) > 0 && atr_ok() && D[14] == 0x03
		&& (out[7] & 3) == 0, "power on: the Ultralight ATR");
	CHECK(apdu(get_uid, sizeof get_uid, &n) == 0x9000 && n == 7
		&& D[0] == 0x04 && D[6] == 0x80, "UID");
	CHECK(apdu(rd, sizeof rd, &n) == 0x9000 && n == 16
		&& !memcmp(D, k.mem[4], 16), "read 4 pages");
	CHECK(apdu(wr, sizeof wr, &n) == 0x6986 && k.writes == 0,
		"read-only: no write");
	CHECK(apdu(sel, sizeof sel, &n) == 0x6E00, "no APDUs to a memory tag");
	CHECK(ccid_poll(&cc) == 0, "still there");
	CHECK(msg(0x63, NULL, 0) == 0 && (out[7] & 3) == 1, "power off");
	CHECK(msg(0x6F, get_uid, sizeof get_uid) == -1, "no APDU unpowered");
	cc.writes = 1;
	CHECK(msg(0x62, NULL, 0) > 0, "power on again");
	CHECK(apdu(wr, sizeof wr, &n) == 0x9000 && k.mem[4][3] == 4, "write a page");
	CHECK(apdu(wr0, sizeof wr0, &n) == 0x6986 && k.wlog[2] == 0,
		"the lock bytes are never written");
	k.a.uid_len = 0;		/* gone: answers nothing useful */
	k.pages = 1;
	x.transceive = NULL;
	CHECK(ccid_poll(&cc) == 1 && cc.kind == CCID_NONE, "the card is gone");
}

static void test_classic(void)
{
	static cm_mfc_t k;
	static const uint8_t uid[4] = { 0x11, 0x22, 0x33, 0x44 };
	static const uint8_t load[] = { 0xFF, 0x82, 0, 0, 6,
		0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
	static const uint8_t bad[] = { 0xFF, 0x82, 0, 1, 6, 1, 2, 3, 4, 5, 6 };
	static uint8_t au[] = { 0xFF, 0x86, 0, 0, 5, 1, 0, 4, 0x60, 0 };
	static uint8_t rd[] = { 0xFF, 0xB0, 0, 4, 16 };
	static uint8_t wr[21] = { 0xFF, 0xD6, 0, 5, 16, 'h', 'i' };
	nfc_xfer_t x;
	unsigned s;
	int n;

	cm_mfc_init(&k, uid, 16);
	for(s = 0; s < 16; s++) {
		uint8_t *t = k.block[cmc_trailer(s)];

		memset(t, 0xFF, 6);
		t[6] = 0xFF; t[7] = 0x07; t[8] = 0x80; t[9] = 0x69;
		memset(t + 10, 0xFF, 6);
	}
	memcpy(k.block[4], "galtzagorri.....", 16);
	memset(&x, 0, sizeof x);
	x.transceive = cm_mfc_xfer;
	x.field = cm_mfc_field;
	x.ctx = &k;
	start(&x, 1);
	CHECK(ccid_poll(&cc) == 1 && cc.kind == CCID_CLASSIC, "Classic arrives");
	CHECK(msg(0x62, NULL, 0) > 0 && atr_ok() && D[14] == 0x01, "its ATR: 1K");
	CHECK(apdu(rd, sizeof rd, &n) == 0x6982, "read before authentication");
	CHECK(apdu(load, sizeof load, &n) == 0x9000, "load key");
	CHECK(apdu(bad, sizeof bad, &n) == 0x9000, "load a wrong key");
	au[9] = 1;
	CHECK(apdu(au, sizeof au, &n) == 0x6982, "wrong key refused");
	au[9] = 0;
	CHECK(apdu(au, sizeof au, &n) == 0x9000, "authenticate block 4");
	CHECK(apdu(rd, sizeof rd, &n) == 0x9000 && n == 16
		&& !memcmp(D, k.block[4], 16), "read block 4");
	CHECK(apdu(wr, sizeof wr, &n) == 0x9000 && !memcmp(k.block[5], "hi", 2),
		"write block 5");
	CHECK(ccid_poll(&cc) == 0, "still there, session and all");
	CHECK(apdu(rd, sizeof rd, &n) == 0x9000, "read after the check");
	au[7] = 8;
	rd[3] = 8;
	CHECK(apdu(au, sizeof au, &n) == 0x9000 && apdu(rd, sizeof rd, &n) == 0x9000,
		"another sector");
	wr[3] = 7;			/* a trailer of bad access bits */
	au[7] = 4;
	CHECK(apdu(au, sizeof au, &n) == 0x9000
		&& apdu(wr, sizeof wr, &n) == 0x6986 && k.block[7][0] == 0xFF,
		"a locking trailer is refused");
	ccid_reset(&cc);
	CHECK(cc.key[0].data[0] == 0 && cc.kind == CCID_NONE, "reset forgets the keys");
}

/* the 4A model checks the reader's CRC and appends its own */
static cm_4a_t c4;
static cm_t4_t t4;

static int x4(void *ctx, const uint8_t *tx, size_t bits, uint8_t *rx, size_t room,
	      size_t *rxb, uint32_t fwt, uint32_t flags)
{
	uint8_t f[300], a[300];
	size_t n = bits / 8, ab = 0;
	int r;

	(void)ctx;
	memcpy(f, tx, (bits + 7) / 8);
	if(flags & NFC_XF_CRC_TX) {
		n = cm_crc_add(f, n, CM_CRC_A);
		bits = 8 * n;
	}
	r = cm_4a_xfer(&c4, f, bits, a, sizeof a * 8, &ab, fwt, 0);
	if(r) return NFC_ERR_TIMEOUT;
	if(flags & NFC_XF_CRC_RX) ab -= 16;
	if(ab > room) return NFC_ERR_OVERFLOW;
	memcpy(rx, a, (ab + 7) / 8);
	*rxb = ab;
	return NFC_OK;
}

static void test_isodep(void)
{
	static const uint8_t sel[] = { 0x00, 0xA4, 0x04, 0x00, 7,
		0xD2, 0x76, 0x00, 0x00, 0x85, 0x01, 0x01, 0 };
	static const uint8_t get_ats[] = { 0xFF, 0xCA, 1, 0, 0 };
	nfc_xfer_t x;
	int n;

	cm_t4_init(&t4, &c4);
	memset(&x, 0, sizeof x);
	x.transceive = x4;
	start(&x, 0);
	CHECK(ccid_poll(&cc) == 1 && cc.kind == CCID_ISODEP, "a 14443-4 card arrives");
	CHECK(msg(0x62, NULL, 0) > 0 && atr_ok() && D[1] == 0x81 && D[4] == 0x80,
		"ATR with the ATS's historical byte");
	CHECK(apdu(sel, sizeof sel, &n) == 0x9000 && t4.ins[0xA4] == 1,
		"SELECT goes to the card");
	CHECK(apdu(get_ats, sizeof get_ats, &n) == 0x9000 && n == 6, "the ATS");
	CHECK(msg(0x6C, NULL, 0) == 7 && out[0] == 0x82 && out[9] == 1,
		"parameters: T=1");
	CHECK(msg(0x63, NULL, 0) == 0, "power off");
}

static void test_key_line(void)
{
	uint8_t id[32];

	CHECK(ccid_key_line("Reading iButton...\nPress Ctrl+C to abort\n"
		"Dallas 01A1B2C3D4E5F68F\nDS1990\n", id, sizeof id) == 8
		&& id[0] == 1 && id[1] == 0xA1 && id[7] == 0x8F, "a Dallas key");
	CHECK(ccid_key_line("Reading iButton...\nCyfral A1B2\n", id, sizeof id)
		== 2 && id[0] == 0xA1 && id[1] == 0xB2, "a Cyfral key");
	CHECK(ccid_key_line("Metakom 1122aaBB\n", id, sizeof id) == 4
		&& id[3] == 0xBB, "a Metakom key");
	CHECK(ccid_key_line("Dallas 28FF000000000000\nDS18B20 thermometer, "
		"not a key (owtemp)\n", id, sizeof id) == 0, "a thermometer");
	CHECK(ccid_key_line("Reading iButton...\nikey: Cyfral and Metakom "
		"keys: not implemented\nno key\n", id, sizeof id) == 0,
		"no key");
}

static void test_tag_line(void)
{
	uint8_t id[8];

	CHECK(ccid_tag_line("EM4100 01 02 A3 b4 05\n  FC: 002\n", id, sizeof id) == 5
		&& id[0] == 1 && id[2] == 0xA3 && id[3] == 0xB4 && id[4] == 5,
		"rfid's line: the data bytes");
	CHECK(ccid_tag_line("Radio Key 12 34\n", id, sizeof id) == 2
		&& id[0] == 0x12, "a name with a blank");
	CHECK(ccid_tag_line("no tag (no signal)\n", id, sizeof id) == 0, "no tag");
}

int main(void)
{
	test_tag_line();
	test_key_line();
	test_nocard();
	test_ntag();
	test_classic();
	test_isodep();
	printf("%d failed\n", fails);
	return fails != 0;
}
