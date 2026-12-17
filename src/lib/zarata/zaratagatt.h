/* SPDX-License-Identifier: GPL-3.0-or-later
 * zaratagatt - the Zarata GATT service as a pure state machine over an
 * abstract link, as bled's bleserial is for the serial service.  No CPU2
 * access: the controller side (a daemon over raw HCI, as blehid) calls the
 * zg_* events and sends what the ops ask for, so the same code runs on the
 * Flipper and in the host test (flipper/tests/zarata).
 *
 * One service, three characteristics (all of the Flipper's side is a
 * GATT server; the phone, a PC or a test script is the client):
 *
 *   service  ba01039a-98e4-40f2-af9f-2fe0b22d48fb
 *   STREAM   6357f401-a949-4adb-88bc-0b2a5b2e75d6   notify
 *   CONTROL  2fbc51e5-85c6-46cf-969b-6206900a186d   write
 *   SHOW     807794ba-86b8-4ee7-930f-b1358a1f5a81   write without response
 *
 * STREAM value: offset u32 LE, then bytes of the ZRS1 log (zaratacore.h)
 * from that offset: the first frame starts at offset 0 with the 16-byte
 * header, then the readings.  A frame never holds more than ZG_CHUNK bytes
 * or MTU - 7.  A notification the link could not take is dropped, the
 * offset still moves on: the client sees the gap in the offsets and can
 * ask again.
 *
 * CONTROL value:
 *   01 freq u32 LE   start: tune to freq (Hz), record a log, stream it
 *   02               stop (the radio sleeps, the log is closed)
 *   03 offset u32 LE send the log again from offset (at most ZG_RESEND
 *                    frames per request; ask again from where it ended)
 *
 * SHOW value (draws into the screen at once; nothing is kept):
 *   00               clear
 *   01 x y [x y ..]  pixels, x 0..127, y 0..63 (others are ignored)
 *   02 off u16 LE, bytes   1024-byte bitmap of the screen in page layout
 *                    (byte = 8 pixels of a column, bit 0 the top one, page
 *                    p covers rows 8p..8p+7, column c is byte 128 p + c),
 *                    bytes from off on, in pieces
 *   03 text          a caption of up to 20 printable ASCII characters
 *   04               present: show what was drawn
 * A value that is too short, too long or out of range is ignored whole.
 */
#ifndef ZARATA_GATT_H
#define ZARATA_GATT_H

#include <stdint.h>

#define ZG_SVC_UUID	"ba01039a-98e4-40f2-af9f-2fe0b22d48fb"
#define ZG_STREAM_UUID	"6357f401-a949-4adb-88bc-0b2a5b2e75d6"
#define ZG_CONTROL_UUID	"2fbc51e5-85c6-46cf-969b-6206900a186d"
#define ZG_SHOW_UUID	"807794ba-86b8-4ee7-930f-b1358a1f5a81"

#define ZG_CHUNK	64	/* log bytes in one STREAM frame, at most */
#define ZG_RESEND	16	/* frames one CONTROL 03 sends, at most */
#define ZG_MTU_MIN	23	/* ATT default; the frame then holds 16 */
#define ZG_TEXT_MAX	20
#define ZG_BITMAP	1024	/* 128 x 64 / 8 */

/* The link's records, between the app and the controller side (a pair of
 * FIFOs, /tmp/zarata.up to the bridge and /tmp/zarata.dn from it): one
 * record is  ch u8, len u8, len bytes.  Up: ZG_CH_STREAM, the frame to
 * notify.  Down: ZG_CH_CONTROL and ZG_CH_SHOW, a client's write as it came,
 * and ZG_CH_STATE, three bytes: connected (0 or 1), the ATT MTU u16 LE. */
enum { ZG_CH_STREAM, ZG_CH_CONTROL, ZG_CH_SHOW, ZG_CH_STATE, ZG_CH_SHELL,
       ZG_CH_FILES, ZG_CH_TOOL, ZG_CH_CLOCK };	/* TOOL: a reader's command for the phone: R line; O output, Z status, X stop */
/* CLOCK: Q from the phone asks the time, answered by T secs u32 LE as the
 * second changes; S secs u32 LE sets the clock (asked on the screen), Z
 * status answers.  The app hands an allowed S to the bridge as the same
 * record on the up FIFO: the bridge is root's and sets the clock, and does
 * not pass that record on. */

/* The phone link (the user, 2026-12-15: Zarata on the phone is to handle
 * the Flipper as a whole: a shell, the files, later the card readers): a
 * second service next to Zarata's with one characteristic each way, whose
 * values are  ch u8, bytes  (at most ZG_CHUNK in all).  ch is the link's
 * channel, ZG_CH_SHELL and up, and the record on the FIFOs has the same
 * channel and the bytes, in both directions: a new subject is a new
 * channel number, nothing new in the Bluetooth stack.  IN asks for an
 * encrypted link.
 * ZG_CH_SHELL: the bytes of a shell's input and output.  The first bytes
 * from the phone ask for one; the app starts it only after OK on the
 * Flipper, as its own user. */
#define ZG_SHELL_SVC_UUID	"8d2adc83-db03-4221-a862-ae8a2263dc20"
#define ZG_SHELL_OUT_UUID	"24816161-1ab7-4589-818a-fed795c2fa1c"	/* notify */
#define ZG_SHELL_IN_UUID	"665a7ef4-22c2-4b7a-b0b0-198494e8e2a1"	/* write */

struct zg_ops {
	void *ctx;
	/* a STREAM frame (offset + bytes): 0, or -1 when the link is busy */
	int (*notify)(void *ctx, const uint8_t *b, unsigned n);
	/* CONTROL 01: tune, open the log, then zg_put() the header; 1 if
	 * done, 0 to refuse (no radio, band not allowed, no card) */
	int (*start)(void *ctx, uint32_t hz);
	void (*stop)(void *ctx);			/* CONTROL 02 */
	/* up to n log bytes from offset off; the number read, 0 if none */
	int (*reread)(void *ctx, uint32_t off, uint8_t *b, unsigned n);
	/* SHOW */
	void (*clear)(void *ctx);
	void (*pixel)(void *ctx, int x, int y);
	void (*bits)(void *ctx, unsigned off, const uint8_t *b, unsigned n);
	void (*text)(void *ctx, const char *s);
	void (*present)(void *ctx);
};

struct zg {
	const struct zg_ops *ops;
	uint16_t mtu;
	uint8_t connected;
	uint8_t streaming;
	uint32_t total;		/* log bytes produced since start */
	uint32_t sent;		/* of those, the offset the next frame starts at */
	uint8_t n;		/* bytes waiting in buf */
	uint8_t buf[4 + ZG_CHUNK];
};

void zg_init(struct zg *z, const struct zg_ops *ops);
/* link events */
void zg_connect(struct zg *z, unsigned mtu);	/* a client connected */
void zg_mtu(struct zg *z, unsigned mtu);
void zg_disconnect(struct zg *z);		/* stops the stream too */
/* a write of the client to a characteristic (ZG_CH_CONTROL or ZG_CH_SHOW) */
void zg_write(struct zg *z, int ch, const uint8_t *b, unsigned n);
/* the log's bytes as they are produced (the header first); frames go out
 * when one is full */
void zg_put(struct zg *z, const uint8_t *b, unsigned n);
void zg_flush(struct zg *z);			/* send what waits */
void zg_end(struct zg *z);			/* the app ends the stream itself */
/* The next record of b (n bytes): its length in bytes (2 + len) with its
 * channel and data, 0 if it is not complete yet (read more), -1 if it can
 * never fit in max bytes (the caller drops what it holds).  The framing both
 * ends of the link use. */
int zg_rec_next(const uint8_t *b, unsigned n, unsigned max, int *ch,
		const uint8_t **data, unsigned *len);
/* The complete records of a down FIFO's bytes (b, n); the number of bytes
 * used, the rest (a record cut short) is for the next call. */
unsigned zg_feed(struct zg *z, const uint8_t *b, unsigned n);
unsigned zg_chunk(const struct zg *z);		/* log bytes per frame now */

#endif /* ZARATA_GATT_H */
