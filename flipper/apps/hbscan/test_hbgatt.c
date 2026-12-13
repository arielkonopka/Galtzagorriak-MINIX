/* Host tests of the pure parts of hbgatt.c: reports, names, discovery events. */
#include <stdio.h>
#include <string.h>
#include "hbgatt.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main(void)
{
	unsigned char pk[64];
	struct hb_dev d;
	struct hb_svc s[4];
	struct hb_chr c[4];
	int n;

	/* an advertising report: type, addr type, addr, data (flags + name), rssi */
	memset(pk, 0, sizeof pk);
	pk[0] = 4; pk[1] = 0x3E; pk[3] = 0x02; pk[4] = 1; pk[5] = 0; pk[6] = 1;
	pk[7] = 1; pk[8] = 2; pk[9] = 3; pk[10] = 4; pk[11] = 5; pk[12] = 6;
	pk[13] = 12;
	pk[14] = 2; pk[15] = 1; pk[16] = 6;
	pk[17] = 8; pk[18] = 9; memcpy(pk + 19, "HW80-B1", 7);
	pk[26] = 0xC8;
	pk[2] = 23;
	CHECK(hb_adv(pk, 27, &d) == 1);
	CHECK(strcmp(d.name, "HW80-B1") == 0);
	CHECK(d.rssi == -56 && d.likely == 1 && d.addr[0] == 1 && d.addr[6] == 6);
	pk[13] = 3; pk[14] = 2; pk[15] = 1; pk[16] = 6; pk[17] = (unsigned char) 0xC8;
	CHECK(hb_adv(pk, 18, &d) == 1 && d.name[0] == 0 && d.likely == 0 && d.rssi == -56);
	pk[3] = 0x01;
	CHECK(hb_adv(pk, 18, &d) == 0);
	CHECK(hb_likely("Haier-WM") && hb_likely("hOn washer") && !hb_likely("JBL Flip"));

	/* services: one 16-bit (180A) and one 128-bit */
	memset(pk, 0, sizeof pk);
	pk[1] = 0xFF; pk[3] = 0x0A; pk[4] = 0x0C; pk[5] = 1; pk[7] = 13; pk[8] = 6;
	pk[9] = 1; pk[10] = 0; pk[11] = 5; pk[12] = 0; pk[13] = 0x0A; pk[14] = 0x18;
	pk[15] = 6; pk[16] = 0; pk[17] = 9; pk[18] = 0; pk[19] = 0xA1; pk[20] = 0xFF;
	n = hb_parse_groups(pk, 21, s, 0, 4);
	CHECK(n == 2 && s[0].start == 1 && s[0].end == 5 && s[0].ul == 2);
	CHECK(s[0].uuid[0] == 0x0A && s[0].uuid[1] == 0x18);
	CHECK(s[1].start == 6 && s[1].uuid[0] == 0xA1 && s[1].uuid[1] == 0xFF);
	CHECK(hb_parse_groups(pk, 21, s, 0, 1) == 1);	/* room for one */
	pk[8] = 5;
	CHECK(hb_parse_groups(pk, 21, s, 0, 4) == 0);	/* odd size: nothing */

	/* characteristics: 16-bit entries (7 bytes), then a 128-bit one (21) */
	memset(pk, 0, sizeof pk);
	pk[1] = 0xFF; pk[3] = 0x06; pk[4] = 0x0C; pk[7] = 15; pk[8] = 7;
	pk[9] = 2; pk[10] = 0; pk[11] = 0x02; pk[12] = 3; pk[13] = 0; pk[14] = 0x24; pk[15] = 0x2A;
	pk[16] = 4; pk[17] = 0; pk[18] = 0x12; pk[19] = 5; pk[20] = 0; pk[21] = 0x25; pk[22] = 0x2A;
	n = hb_parse_chars(pk, 23, c, 0, 4);
	CHECK(n == 2 && c[0].h == 2 && c[0].vh == 3 && c[0].props == 2 && c[0].ul == 2);
	CHECK(c[0].uuid[0] == 0x24 && c[0].uuid[1] == 0x2A && c[1].props == 0x12);
	pk[8] = 21;
	memset(pk + 9, 0, 21);
	pk[9] = 7; pk[11] = 0x1A; pk[12] = 8; pk[14] = 0x77; pk[29] = 0x55;
	n = hb_parse_chars(pk, 30, c, 1, 4);
	CHECK(n == 1 && c[1].h == 7 && c[1].vh == 8 && c[1].ul == 16 && c[1].uuid[0] == 0x77 && c[1].uuid[15] == 0x55);
	CHECK(hb_parse_chars(pk, 8, c, 0, 4) == 0);	/* too short */


	/* decoding of sensor values */
	{
		char o[24];
		static const unsigned char u6e[2] = { 0x6E, 0x2A }, u1c[2] = { 0x1C, 0x2A };
		static const unsigned char u6f[2] = { 0x6F, 0x2A }, u19[2] = { 0x19, 0x2A };
		static const unsigned char u6d[2] = { 0x6D, 0x2A };
		static const unsigned char xm[16] = { 0xA6, 0xA3, 0x7D, 0x99, 0xF2, 0x6F, 0x1A, 0x8A,
			0x0C, 0x4B, 0x0A, 0x7A, 0xC1, 0xCC, 0xE0, 0xEB };
		unsigned char v[8];

		v[0] = 0x31; v[1] = 0x08;		/* 2097 = 20.97 C */
		CHECK(hb_decode(u6e, 2, v, 2, o, sizeof o) > 0 && strcmp(o, "T 20.97C") == 0);
		v[0] = 0xCE; v[1] = 0xFF;		/* -50 = -0.50 C */
		CHECK(hb_decode(u6e, 2, v, 2, o, sizeof o) > 0 && strcmp(o, "T -0.50C") == 0);
		v[0] = 0x94; v[1] = 0x11;		/* 4500 = 45.00 % */
		CHECK(hb_decode(u6f, 2, v, 2, o, sizeof o) > 0 && strcmp(o, "RH 45.00%") == 0);
		v[0] = 87;
		CHECK(hb_decode(u19, 1 + 1, v, 1, o, sizeof o) > 0 && strcmp(o, "Bat 87%") == 0);
		/* pressure 101325.0 Pa = 1013250 in 0.1 Pa = 0x0F7602 */
		v[0] = 0x02; v[1] = 0x76; v[2] = 0x0F; v[3] = 0;
		CHECK(hb_decode(u6d, 2, v, 4, o, sizeof o) > 0 && strcmp(o, "P 1013.25hPa") == 0);
		/* health thermometer: flags 0, mantissa 365, exponent -1 = 36.5 C */
		v[0] = 0; v[1] = 0x6D; v[2] = 0x01; v[3] = 0; v[4] = 0xFF;
		CHECK(hb_decode(u1c, 2, v, 5, o, sizeof o) > 0 && strcmp(o, "T 36.50C") == 0);
		v[0] = 1; v[1] = 0x6D; v[4] = 0x00;	/* exponent 0: 365 F */
		CHECK(hb_decode(u1c, 2, v, 5, o, sizeof o) > 0 && strcmp(o, "T 365.00F") == 0);
		v[1] = 0xFF; v[2] = 0xFF; v[3] = 0x7F; v[4] = 0;	/* NaN */
		CHECK(hb_decode(u1c, 2, v, 5, o, sizeof o) == 0);
		/* Xiaomi: 2153 = 21.53 C, 45 % */
		v[0] = 0x69; v[1] = 0x08; v[2] = 45;
		CHECK(hb_decode(xm, 16, v, 5, o, sizeof o) > 0 && strcmp(o, "T 21.53C H45%") == 0);
		CHECK(hb_decode(u6e, 2, v, 1, o, sizeof o) == 0);	/* too short */
		v[0] = 1;
		CHECK(hb_decode(u6e, 2, v, 2, o, 5) == 4);		/* cut to fit */
	}

	printf(fails ? "hbgatt: %d FAILED\n" : "hbgatt: all ok\n", fails);
	return fails != 0;
}
