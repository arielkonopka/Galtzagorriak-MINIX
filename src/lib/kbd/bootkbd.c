/* bootkbd.c - a boot keyboard report into keys (#642); see bootkbd.h. */
#include <string.h>
#include "bootkbd.h"

#define M_CTRL	0x11		/* left or right Ctrl */
#define M_SHIFT	0x22
#define M_ALTGR	0x40		/* right Alt */

/* HID usage page 7 codes with a meaning of their own */
#define K_ENTER	0x28
#define K_ESC	0x29
#define K_BKSP	0x2A
#define K_TAB	0x2B
#define K_F12	0x45
#define K_RIGHT	0x4F
#define K_LEFT	0x50
#define K_DOWN	0x51
#define K_UP	0x52

#define B_UP	0x01		/* BTN_* (hal.h) */
#define B_DOWN	0x02
#define B_LEFT	0x04
#define B_RIGHT	0x08
#define B_OK	0x10
#define B_BACK	0x20

/* The character of key k with modifiers m in the layout, or -1: the .kl
 * file maps a character c to kl[2c] (key) and kl[2c + 1] (its modifiers:
 * 0x02 Shift, 0x40 AltGr), so look for the one with this key and these. */
static int layout_char(const unsigned char *kl, int k, int m)
{
	int want = (m & M_SHIFT ? 0x02 : 0) | (m & M_ALTGR ? 0x40 : 0), c;

	for (c = 32; c < 127; c++)
		if (kl[2 * c] == k && (kl[2 * c + 1] & 0x42) == want) return c;
	return -1;
}

static int put(int *out, int n, int max, int v)
{
	if (n < max) out[n++] = v;
	return n;
}

int bk_keys(unsigned char prev[6], const unsigned char *rep,
	    const unsigned char *kl, int console, int *out, int max)
{
	int m = rep[0], i, j, k, c, n = 0, held;

	for (i = 2; i < BK_REPORT; i++) {
		k = rep[i];
		if (k < 4) continue;		/* none, or an error roll-over */
		for (held = 0, j = 0; j < 6; j++) if (prev[j] == k) held = 1;
		if (held) continue;
		if (k == K_F12) { n = put(out, n, max, BK_BTN | B_BACK); continue; }
		if (k >= K_RIGHT && k <= K_UP) {
			static const char arrow[] = "CDBA";
			static const unsigned char btn[] = { B_RIGHT, B_LEFT,
							     B_DOWN, B_UP };

			if (console) {
				n = put(out, n, max, 0x1B);
				n = put(out, n, max, '[');
				n = put(out, n, max, arrow[k - K_RIGHT]);
			} else n = put(out, n, max, BK_BTN | btn[k - K_RIGHT]);
			continue;
		}
		switch (k) {
		case K_ENTER:
			n = put(out, n, max, console ? '\r' : BK_BTN | B_OK);
			continue;
		case K_ESC:
			n = put(out, n, max, console ? 0x1B : BK_BTN | B_BACK);
			continue;
		case K_BKSP:
			n = put(out, n, max, console ? '\b' : BK_BTN | B_BACK);
			continue;
		case K_TAB:
			n = put(out, n, max, '\t');
			continue;
		}
		if ((c = layout_char(kl, k, m & ~M_CTRL)) < 0) continue;
		if (m & M_CTRL) {
			if (c >= 'a' && c <= 'z') c -= 'a' - 1;
			else if (c >= 'A' && c <= 'Z') c -= 'A' - 1;
			else continue;
		}
		n = put(out, n, max, c);
	}
	memcpy(prev, rep + 2, 6);
	return n;
}
