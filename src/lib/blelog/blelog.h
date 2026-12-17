/* blelog - the BLE survey log, format BLS1 (the user's request 2026-11-28).
 *
 * One documented file format for everything the survey logger sees, read by
 * the PC tool (tools/blelog.py), by the on-Flipper viewer later and by the
 * pet's "compare the Bluetooth devices around" task.  Pure C: no I/O, no
 * malloc; the caller owns the buffers and does the (buffered) writing.
 *
 *	header, 16 bytes:  "BLS1", version u8 (1), level u8, 0 u16,
 *			   start time u32 (Unix seconds, little endian), 0 u32
 *	level:		   0 passive listen (no transmission), 1 active scan
 *			   (scan requests: scan responses appear), 2 GATT
 *			   service listing (connects, never pairs)
 *	records:	   tag u8, length u8 (of the payload), payload.  A reader
 *			   skips a tag it does not know by its length.
 *	tag 1 ADV:	   ms u32 (since the start), event type u8 (HCI: 0
 *			   ADV_IND, 1 ADV_DIRECT_IND, 2 ADV_SCAN_IND, 3
 *			   ADV_NONCONN_IND, 4 SCAN_RSP), address type u8 (0
 *			   public, 1 random), address 6 bytes (as on the air:
 *			   the last byte is printed first), RSSI i8 dBm, the
 *			   advertising data (0..31 bytes, AD structures)
 *	tag 2 SVC:	   (level 2) ms u32, address type u8, address 6 bytes,
 *			   then service UUIDs, each: length u8 (2 or 16), bytes
 *	tag 3 NOTE:	   ms u32, text (start, stop, "scan restarted", ...)
 *
 * All integers are little endian.  A file may end in the middle of a record
 * (the card was pulled, power went): a reader stops at the last whole one.
 */
#ifndef BLELOG_H
#define BLELOG_H

#include <stdint.h>

#define BL_HDR		16
#define BL_ADV		1
#define BL_SVC		2
#define BL_NOTE		3
#define BL_DATA_MAX	31

/* The header for a log of the given level starting at Unix time start. */
void bl_header(uint8_t h[BL_HDR], int level, uint32_t start);

/* One LE advertising report packet (H4: 0x04, 0x3E, length, 0x02, count,
 * reports) as ADV records into out (max bytes); ms is the time since the
 * start.  Returns the bytes written (0 if the packet is something else, or
 * nothing fits; a report that is malformed ends the packet). */
int bl_from_hci(uint8_t *out, int max, const uint8_t *pk, int len, uint32_t ms);

/* A NOTE record (text cut to 200 characters); the bytes written, 0 if it
 * does not fit. */
int bl_note(uint8_t *out, int max, uint32_t ms, const char *text);

/* One record of buf[0..len): its tag in *tag, the payload in *p, its
 * length in *plen.  Returns the bytes it took, 0 at the end or at a
 * record that is cut off. */
int bl_next(const uint8_t *buf, int len, int *tag, const uint8_t **p, int *plen);

#endif
