/* t2tlisten.c - host tests for the NTAG / Ultralight card emulation
 * (t2t_listen.c, issue #682): stock .nfc files from tools/twoflip_data are
 * loaded and answered as a reader sees them, through libnfc's own reader
 * (mful_get_version, mful_read_card) and with hand-built frames for the
 * rest: wrap, FAST_READ, signature, counter, password protection with
 * AUTHLIM, WRITE, locks, COMPATIBILITY_WRITE, HALT, Ultralight C.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Galtzagorriak MINIX.  Run by `make test`, ASan/UBSan.
 */
#include <stdio.h>
#include <string.h>

#include "nfc_file.h"
#include "mf_ultralight.h"
#include "t2t_listen.h"

#define DATA "../../tools/twoflip_data/nfc/"

static int fails;
#define CHECK(c, msg) do { if(!(c)) { printf("FAIL: %s\n", msg); fails++; } \
	else printf("ok   %s\n", msg); } while(0)

static nfc_device_t d;
static t2t_emu_t e;
static uint8_t out[256];

/* The reader front end: frames without CRC in and out (the flags say the
 * CRC is the driver's job, as for the chip). */
static int xf(void *ctx, const uint8_t *tx, size_t tx_bits, uint8_t *rx,
	      size_t rx_room, size_t *rx_bits, uint32_t fwt, uint32_t flags)
{
	int r = t2t_emu_frame(ctx, tx, (int)(tx_bits / 8), rx, (int)(rx_room / 8));

	(void)fwt; (void)flags;
	if(r == 0) return NFC_ERR_TIMEOUT;
	if(r < 0) { rx[0] = (uint8_t)T2T_NIBBLE(r); *rx_bits = 4; return NFC_OK; }
	*rx_bits = (size_t)r * 8;
	return NFC_OK;
}

static int load(const char *name)
{
	const char *err = NULL;
	char path[96];

	snprintf(path, sizeof path, DATA "%s", name);
	if(nfc_file_load(&d, path, &err) != 0) {
		printf("cannot load %s: %s\n", path, err ? err : "?");
		return -1;
	}
	t2t_emu_init(&e, d.ul_page, d.ul_pages, d.ul_ver, d.ul_sig, d.ul_cnt2);
	return 0;
}

static int fr(const uint8_t *f, int n)
{
	return t2t_emu_frame(&e, f, n, out, sizeof out);
}

int main(void)
{
	static uint8_t pg[256][4];
	nfc_xfer_t x = { xf, NULL, NULL, NULL, &e };
	const mful_type_t *t;
	uint16_t got = 0;
	uint8_t c[8];
	int r, i;

	if(load("Ntag215.nfc")) return 1;
	CHECK(e.ver != NULL && e.pages == 135, "Ntag215.nfc: 135 pages, GET_VERSION present");
	t = mful_get_version(&x);
	CHECK(t && !strcmp(t->name, "NTAG215"), "libnfc's reader identifies the emulated NTAG215");
	r = mful_read_card(&x, 135, pg, &got);
	CHECK(r == NFC_OK && got == 135, "libnfc's reader reads all 135 pages");
	for(i = 0, r = 0; i < 135; i++) {
		if(i == 133 || i == 134) continue;	/* PWD, PACK read as 0 */
		if(memcmp(pg[i], d.ul_page[i], 4)) r++;
	}
	CHECK(r == 0, "every page read equals the file's (PWD/PACK aside)");
	CHECK(!memcmp(pg[133], "\0\0\0\0", 4) && !memcmp(pg[134], "\0\0\0\0", 4),
	      "PWD and PACK read as zeros");

	CHECK(e.pg[131][3] == 4 && !(e.pg[132][0] & 0x80),
	      "the file's own AUTH0 = 4 (writes need PWD_AUTH), PROT off");
	c[0] = 0x30; c[1] = 133;
	CHECK(fr(c, 2) == 16 && !memcmp(out + 8, d.ul_page[0], 4),
	      "READ at page 133 wraps to page 0 after the last page");
	c[1] = 135;
	CHECK(fr(c, 2) == T2T_NAK0, "READ past the end: NAK 0");
	c[0] = 0x3A; c[1] = 4; c[2] = 7;
	CHECK(fr(c, 3) == 16 && !memcmp(out, d.ul_page[4], 16), "FAST_READ 4..7");
	c[2] = 3;
	CHECK(fr(c, 3) == T2T_NAK0, "FAST_READ end before start: NAK 0");
	c[0] = 0x3C; c[1] = 0;
	CHECK(fr(c, 2) == 32 && !memcmp(out, d.ul_sig, 32) && d.ul_sig[0] == 0x42,
	      "READ_SIG gives the file's signature");
	c[0] = 0x39; c[1] = 2;
	CHECK(fr(c, 2) == 3 && out[0] == 0 && out[2] == 0, "READ_CNT counter 2");
	e.cnt2 = 0x010203;
	CHECK(fr(c, 2) == 3 && out[0] == 3 && out[1] == 2 && out[2] == 1,
	      "READ_CNT is little endian");
	c[1] = 0;
	CHECK(fr(c, 2) == T2T_NAK0, "READ_CNT of counter 0: NAK 0");

	/* WRITE: this card is locked and write-protected as captured, so
	 * open it up first (no lock bits, AUTH0 = FF, CC and OTP blank) */
	{
		uint8_t w[6] = { 0xA2, 10, 1, 2, 3, 4 };

		memcpy(d.ul_page[2] + 2, "\0\0", 2);
		memcpy(d.ul_page[3], "\xE1\x10\x3E\x00", 4);
		d.ul_page[131][3] = 0xFF;
		CHECK(fr(w, 6) == T2T_ACK, "(AUTH0 = 4 earlier: WRITE would have been NAK)");

		CHECK(fr(w, 6) == T2T_ACK && !memcmp(d.ul_page[10], w + 2, 4),
		      "WRITE page 10: ACK and in RAM");
		w[1] = 1;
		CHECK(fr(w, 6) == T2T_NAK0, "WRITE page 1 (UID): NAK");
		w[1] = 135;
		CHECK(fr(w, 6) == T2T_NAK0, "WRITE past the end: NAK");
		w[1] = 3; memcpy(w + 2, "\x00\x0F\x00\x00", 4);
		CHECK(fr(w, 6) == T2T_ACK && d.ul_page[3][1] == 0x1F
		      && d.ul_page[3][0] == 0xE1, "OTP page 3: bits are only set");
		/* lock page 10 (L-10 is lock byte 3 bit 2), then write it */
		w[1] = 2; memcpy(w + 2, "\x00\x00\x00\x04", 4);
		CHECK(fr(w, 6) == T2T_ACK, "lock bytes written");
		w[1] = 10; memcpy(w + 2, "\x09\x09\x09\x09", 4);
		CHECK(fr(w, 6) == T2T_NAK5 && d.ul_page[10][0] == 1,
		      "a locked page cannot be written");
		w[1] = 11;
		CHECK(fr(w, 6) == T2T_ACK, "an unlocked page still can");
		/* BL-15-10 freezes the lock bits L-15..L-10 */
		w[1] = 2; memcpy(w + 2, "\x00\x00\x04\x00", 4);
		fr(w, 6);
		memcpy(w + 2, "\x00\x00\x00\xFC", 4);
		fr(w, 6);
		CHECK(d.ul_page[2][3] == 0x04, "block-locking bits freeze the lock bits");
	}
	/* COMPATIBILITY_WRITE */
	{
		uint8_t a[2] = { 0xA0, 20 }, b[16] = { 7, 7, 7, 7, 1, 1, 1, 1 };

		CHECK(fr(a, 2) == T2T_ACK, "COMPATIBILITY_WRITE step 1: ACK");
		CHECK(fr(b, 16) == T2T_ACK && !memcmp(d.ul_page[20], b, 4),
		      "step 2: 16 bytes, the first four land in page 20");
		CHECK(fr(a, 2) == T2T_ACK && fr(b, 5) == T2T_NAK0,
		      "a short second frame: NAK");
		c[0] = 0x30; c[1] = 20;
		CHECK(fr(c, 2) == 16 && e.cw == 0, "no write left pending");
	}

	/* Password: AUTH0 = 10 (pages from 10 write-protected), PROT, AUTHLIM 3 */
	{
		uint8_t a[5] = { 0x1B, 'p', 'a', 's', 's' }, w[6] = { 0xA2, 30, 5, 6, 7, 8 };

		d.ul_page[131][3] = 10;
		d.ul_page[132][0] = 0x80 | 3;
		memcpy(d.ul_page[133], "pass", 4);
		memcpy(d.ul_page[134], "\xAB\xCD", 2);
		t2t_emu_reset(&e);
		c[0] = 0x30; c[1] = 8;
		CHECK(fr(c, 2) == T2T_NAK0, "PROT: a READ running into AUTH0 is refused");
		c[1] = 4;
		CHECK(fr(c, 2) == 16, "a READ below AUTH0 is fine");
		CHECK(fr(w, 6) == T2T_NAK0, "WRITE above AUTH0 refused without PWD_AUTH");
		a[1] = 'x';
		CHECK(fr(a, 5) == T2T_NAK0 && fr(a, 5) == T2T_NAK0 && e.n_auth_bad == 2,
		      "a wrong password: NAK, counted");
		a[1] = 'p';
		CHECK(fr(a, 5) == 2 && out[0] == 0xAB && out[1] == 0xCD && e.n_auth_ok == 1,
		      "the right password gives PACK");
		CHECK(fr(w, 6) == T2T_ACK && d.ul_page[30][0] == 5,
		      "after PWD_AUTH the protected page can be written");
		c[1] = 8;
		CHECK(fr(c, 2) == 16, "and read");
		t2t_emu_reset(&e);
		c[1] = 8;
		CHECK(fr(c, 2) == T2T_NAK0, "a new anticollision round forgets the authentication");
		a[1] = 'x';
		fr(a, 5); fr(a, 5); fr(a, 5);
		CHECK(e.fails == 3, "AUTHLIM 3: three failures in a row (a good one earlier reset it)");
		a[1] = 'p';
		CHECK(fr(a, 5) == T2T_NAK4, "AUTHLIM reached: even the right password is NAK 4");
	}
	c[0] = 0x50; c[1] = 0;
	CHECK(fr(c, 2) == 0 && e.halted, "HLTA: no answer, the front end stops");
	c[0] = 0x99;
	CHECK(fr(c, 1) == T2T_NAK0, "an unknown command: NAK 0");

	/* Ultralight C: GET_VERSION is all zeros, so none: no answer */
	CHECK(load("Ultralight_C.nfc") == 0 && e.ver == NULL, "Ultralight_C.nfc: no GET_VERSION");
	c[0] = 0x60;
	CHECK(fr(c, 1) == 0, "GET_VERSION: no answer (as the original Ultralight)");
	c[0] = 0x30; c[1] = 4;
	CHECK(fr(c, 2) == 16, "READ works");

	/* Ultralight EV1 11 */
	CHECK(load("Ultralight_11.nfc") == 0 && e.pages == 20, "Ultralight_11.nfc: 20 pages");
	t = mful_get_version(&x);
	CHECK(t && !strcmp(t->name, "MF0UL11"), "reader identifies the emulated Ultralight 11");

	printf("t2tlisten: %d failed\n", fails);
	return fails != 0;
}
