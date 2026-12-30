/* ccid - a contactless smart card reader as USB CCID sees one (PC/SC part 3
 * for NFC-A cards), for usbreader.  No system calls: the card is behind an
 * nfc_xfer_t, so the PC test (tests/ccid) runs the same code against the
 * software cards of tests/nfc.
 */
#ifndef CMDS_CCID_H
#define CMDS_CCID_H

#include <stddef.h>
#include <stdint.h>
#include "iso14443_3a.h"
#include "iso_dep.h"
#include "mf_classic.h"

#define CCID_HDR	10
#define CCID_DATA	261		/* a short APDU: 4 + 1 + 255 + 1 */
#define CCID_MSG	(CCID_HDR + CCID_DATA)

enum { CCID_NONE, CCID_T2T, CCID_CLASSIC, CCID_ISODEP, CCID_OTHER };

struct ccid {
	const nfc_xfer_t *x;
	uint8_t writes;			/* FF D6 allowed */
	uint8_t kind;			/* CCID_*: the card in the field */
	uint8_t powered;		/* the host has powered it */
	uint8_t authed;			/* a Classic session is open */
	uint8_t auth_block, auth_type;	/*   ... made with this */
	uint8_t auth_slot;
	mf_key_t key[2];		/* FF 82, gone with the program */
	iso14443_3a_tag_t tag;
	crypto1_t crypto;
	iso_dep_t dep;
};

/* Look for a card, or see that the one there still is.  1 when a card came
 * or went (the caller tells the host), else 0. */
int ccid_poll(struct ccid *c);

/* The host has gone or the reader is closing: field off, keys forgotten. */
void ccid_reset(struct ccid *c);

/* One PC_to_RDR message of n bytes (at least CCID_HDR) -> the answer in
 * out (CCID_MSG bytes room); its length. */
size_t ccid_message(struct ccid *c, const uint8_t *in, size_t n, uint8_t *out);

/* One APDU to the powered card: the answer with its status word. */
size_t ccid_apdu(struct ccid *c, const uint8_t *a, size_t n, uint8_t *r,
		 size_t room);

/* The data bytes of the tag in what `rfid` printed, whose first line is
 * "NAME B0 B1 ..."; their number (at most room), 0 when there is none. */
int ccid_tag_line(const char *out, uint8_t *id, int room);

/* The same for `ikey read`: the key's line is "Dallas|Cyfral|Metakom HEX";
 * a thermometer is no key. */
int ccid_key_line(const char *out, uint8_t *id, int room);

/* The ATR of the card in the field (PC/SC part 3), at most 32 bytes. */
size_t ccid_atr(const struct ccid *c, uint8_t *atr);

#endif /* CMDS_CCID_H */
