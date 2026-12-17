#include <stdio.h>
#include <string.h>
#include "blelog.h"

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s\n", what); fails++; } } while (0)

int main(void)
{
	/* one report: ADV_IND, random address 01..06, data = flags + name "A", RSSI -61 */
	static const uint8_t one[] = { 0x04, 0x3E, 0x12, 0x02, 0x01,
		0x00, 0x01, 1, 2, 3, 4, 5, 6, 6, 0x02, 0x01, 0x06, 0x02, 0x09, 'A', 0xC3 };
	/* two reports in one packet: no data, RSSI -50; SCAN_RSP, data 0x03 0x03 0x0F 0x18, -70 */
	static const uint8_t two[] = { 0x04, 0x3E, 0x1F, 0x02, 0x02,
		0x00, 0x00, 9, 8, 7, 6, 5, 4, 0, 0xCE,
		0x04, 0x00, 1, 1, 1, 1, 1, 1, 4, 0x03, 0x03, 0x0F, 0x18, 0xBA };
	uint8_t h[BL_HDR], b[256], r[3][64];
	const uint8_t *p;
	int n, tag, pl, o, k;

	bl_header(h, 1, 0x01020304);
	CHECK(memcmp(h, "BLS1", 4) == 0 && h[4] == 1 && h[5] == 1, "header");
	CHECK(h[8] == 4 && h[11] == 1 && h[6] == 0 && h[12] == 0, "header time little endian");

	n = bl_from_hci(b, sizeof b, one, sizeof one, 1500);
	CHECK(n == 15 + 6, "one report length");
	CHECK(b[0] == BL_ADV && b[1] == 13 + 6, "tag and length");
	CHECK(b[2] == 0xDC && b[3] == 0x05 && b[4] == 0 && b[5] == 0, "ms 1500");
	CHECK(b[6] == 0 && b[7] == 1 && b[8] == 1 && b[13] == 6, "event type, address");
	CHECK((signed char) b[14] == -61 && b[15] == 2 && b[20] == 'A', "rssi and data");

	n = bl_from_hci(b, sizeof b, two, sizeof two, 7);
	CHECK(n == 15 + 19, "two reports");
	k = 0;
	for (o = 0; (pl = bl_next(b + o, n - o, &tag, &p, &k)) > 0; o += pl) {
		CHECK(tag == BL_ADV, "adv tag");
		memcpy(r[o ? 1 : 0], p, (size_t) k);
	}
	CHECK(o == n, "records walk to the end");
	CHECK(r[1][4] == 4 && (signed char) r[1][12] == -70 && r[1][13] == 3, "second report");

	CHECK(bl_from_hci(b, sizeof b, one, 10, 0) == 0, "cut packet gives nothing");
	CHECK(bl_from_hci(b, 10, one, sizeof one, 0) == 0, "no room");
	{
		uint8_t x[sizeof one];

		memcpy(x, one, sizeof one);
		x[1] = 0x0E;
		CHECK(bl_from_hci(b, sizeof b, x, sizeof x, 0) == 0, "not an LE meta event");
		memcpy(x, one, sizeof one);
		x[13] = 40;			/* data length over 31 */
		CHECK(bl_from_hci(b, sizeof b, x, sizeof x, 0) == 0, "data too long");
	}

	n = bl_note(b, sizeof b, 99, "start");
	CHECK(n == 11 && b[0] == BL_NOTE && b[1] == 9 && memcmp(b + 6, "start", 5) == 0, "note");
	CHECK(bl_next(b, n - 1, &tag, &p, &k) == 0, "a cut record ends the walk");
	CHECK(bl_next(b, 1, &tag, &p, &k) == 0, "one byte is no record");

	if (fails == 0) puts("blelog: all ok");
	return fails != 0;
}
