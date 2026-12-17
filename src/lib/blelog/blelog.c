#include <string.h>
#include "blelog.h"

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t) v;
	p[1] = (uint8_t) (v >> 8);
	p[2] = (uint8_t) (v >> 16);
	p[3] = (uint8_t) (v >> 24);
}

void bl_header(uint8_t h[BL_HDR], int level, uint32_t start)
{
	memset(h, 0, BL_HDR);
	memcpy(h, "BLS1", 4);
	h[4] = 1;
	h[5] = (uint8_t) level;
	put32(h + 8, start);
}

int bl_from_hci(uint8_t *out, int max, const uint8_t *pk, int len, uint32_t ms)
{
	int n, i, dl, w = 0, o = 5;

	if (len < 6 || pk[0] != 0x04 || pk[1] != 0x3E || pk[3] != 0x02) return 0;
	n = pk[4];
	for (i = 0; i < n; i++) {
		if (o + 10 > len) break;
		dl = pk[o + 8];
		if (dl > BL_DATA_MAX || o + 9 + dl + 1 > len) break;
		if (w + 2 + 13 + dl > max) break;
		out[w] = BL_ADV;
		out[w + 1] = (uint8_t) (13 + dl);
		put32(out + w + 2, ms);
		out[w + 6] = pk[o];			/* event type */
		out[w + 7] = pk[o + 1];			/* address type */
		memcpy(out + w + 8, pk + o + 2, 6);
		out[w + 14] = pk[o + 9 + dl];		/* RSSI */
		memcpy(out + w + 15, pk + o + 9, (size_t) dl);
		w += 15 + dl;
		o += 10 + dl;
	}
	return w;
}

int bl_note(uint8_t *out, int max, uint32_t ms, const char *text)
{
	int l = (int) strlen(text);

	if (l > 200) l = 200;
	if (max < 2 + 4 + l) return 0;
	out[0] = BL_NOTE;
	out[1] = (uint8_t) (4 + l);
	put32(out + 2, ms);
	memcpy(out + 6, text, (size_t) l);
	return 6 + l;
}

int bl_next(const uint8_t *buf, int len, int *tag, const uint8_t **p, int *plen)
{
	if (len < 2 || 2 + buf[1] > len) return 0;
	*tag = buf[0];
	*plen = buf[1];
	*p = buf + 2;
	return 2 + buf[1];
}
