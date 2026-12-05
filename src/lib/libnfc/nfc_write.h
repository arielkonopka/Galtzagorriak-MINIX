/* nfc_write.h - writing to NFC cards: MIFARE Classic (also magic cards),
 * and NTAG / MIFARE Ultralight with the copier password.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Galtzagorriak MINIX, spec Phase 14.
 *
 * The reader side only: one nfc_xfer, no malloc, nothing resident (the
 * caller owns the card file and the found-keys table).  What it will do and
 * what it never does, on purpose:
 *
 *  - Classic: the data blocks of the file are written with a key the target
 *    gives up to the dictionaries (the same streaming attack as a read) and
 *    read back.  Block 0 (UID) only when asked, and only if its BCC is right:
 *    magic gen1a cards (the 0x40/0x43 backdoor, no keys at all) and gen2/CUID
 *    cards (a normal write to block 0); a genuine card just refuses.  Sector
 *    trailers (keys, access bits) only when asked, only when the access bits
 *    are consistent (a wrong set locks the sector for ever) and the key A in
 *    the file is not zero (a read masks key A, so zero means "never known");
 *    their keys go into the user dictionary BEFORE they reach the card.
 *  - Ultralight/NTAG: the user pages and, on a blank card, the CC page.  Never
 *    pages 0-2 (UID, lock bytes), never the dynamic lock bytes, never the
 *    OTP bits of a card that is not blank: those cannot be taken back.  The
 *    copy gets a password only through t2t_pwd (dictionary first); the
 *    protection (AUTH0) is the very last write, and a PWD_AUTH proves it.
 *  - Nothing is ever sent to a card the file does not match (type, size).
 */
#ifndef _LIBNFC_NFC_WRITE_H
#define _LIBNFC_NFC_WRITE_H

#include "nfc_file.h"
#include "mf_attack.h"
#include "mf_ultralight.h"
#include "t2t_pwd.h"

#define NFC_WERR_TYPE	-20	/* the card is not the type/size of the file */
#define NFC_WERR_NOKEY	-21	/* no dictionary key opens the sector */
#define NFC_WERR_BAD	-22	/* refused: it would brick the card */
#define NFC_WERR_PWD	-23	/* the password could not be made or set */
#define NFC_WERR_LOCK	-24	/* the card is protected, no password found */

struct nfc_wreport {
	uint16_t written;	/* blocks / pages written and read back equal */
	uint16_t skipped;	/* not in the file, or left out on purpose */
	uint16_t failed;	/* refused by the card, or read back different */
	uint8_t magic;		/* 1: a gen1a card (backdoor) */
	uint8_t uid_done;	/* block 0 written */
	uint8_t pwd_set;	/* a password protects the copy now */
	uint8_t pwd[4];		/* ... this one (it is in the dictionary) */
	int err;		/* the first error: nfc_err or NFC_WERR_* */
};

/* ---- MIFARE Classic ---- */

struct mf_wopts {
	const char *dict_user;	/* NULL: MF_DICT_USER; new keys go here */
	const char *dict_sys;	/* NULL: MF_DICT_SYS */
	uint8_t uid_block;	/* also try block 0 (magic cards) */
	uint8_t trailers;	/* also write the sector trailers */
	uint8_t no_verify;	/* do not read back */
	uint8_t all;		/* every block of d is known (Format: the zero
				 * blocks above 64 of a 4K are data too) */
	uint8_t force;		/* a tag that answers SAK 00 with a 4-byte
				 * UID is taken as the file's Classic type: a
				 * CUID card whose block 0 was spoiled (#556) */
};

/* Write one block in the Crypto-1 session `c` (after mf_authenticate to its
 * sector): WRITE (0xA0) then the 16 bytes, each answered by an ACK.
 * NFC_OK, or NFC_ERR_PROTO when the card says NAK (access bits). */
int mf_write_block(const nfc_xfer_t *x, crypto1_t *c, uint8_t block,
		   const mf_block_t *in);

/* Are the access bits of this trailer self-consistent (the three nibbles
 * and their inverses)?  A wrong set makes the sector unusable. */
int mf_access_ok(const uint8_t trailer[16]);

/* A trailer from a file that is safe to write: access bits consistent and
 * key A not zero.  A zero key B is allowed (the card may keep it hidden). */
int mf_trailer_safe(const uint8_t trailer[16]);

/* Block 0 that is not a brick: the BCC byte of a 4-byte UID is right, the
 * UID is not all zeros and the SAK byte is a Classic one (bit 3 or 4: an
 * all-zero block has a right BCC, and SAK 00 makes readers take the card
 * for an Ultralight). */
int mf_block0_ok(const uint8_t b0[16], uint8_t uid_len);

/* Add a key to a dictionary file unless it is there (a line at a time).
 * 0, or -1 on an I/O error. */
int mf_dict_add_key(const char *path, const mf_key_t *key);

/* The gen1a backdoor, on a card that has just been powered up (field cycled):
 * 0x40 (7 bits) and 0x43.  NFC_OK if it answers, else an error.  Then plain
 * (unciphered) block write and read, no key. */
int mf_gen1a_open(const nfc_xfer_t *x);
int mf_gen1a_write(const nfc_xfer_t *x, uint8_t block, const mf_block_t *in);
int mf_gen1a_read(const nfc_xfer_t *x, uint8_t block, mf_block_t *out);

/* The 4-byte number the Crypto-1 nonce is mixed with: a 4-byte UID as it is,
 * a 7-byte UID its last four bytes (as stock). */
uint32_t mf_uid_cl1(const uint8_t *uid, uint8_t uid_len);

/* Write the Classic file `d` to the card in the field.  `f` is the caller's
 * found-keys table (scratch).  Returns NFC_OK when nothing failed, else the
 * first error (also in r->err); r says how far it got. */
int mf_write_card(const nfc_xfer_t *x, const nfc_device_t *d, mf_found_t *f,
		  const struct mf_wopts *o, struct nfc_wreport *r);

/* ---- NTAG / MIFARE Ultralight ---- */

struct mful_wopts {
	const struct t2t_cfg *pwd;	/* the password rules; NULL = legacy */
	const char *dict;		/* NULL: T2T_DICT_USER (to open a locked card) */
	const uint8_t *auth_pwd;	/* a known password of the target, or NULL */
	uint8_t no_verify;
};

#define MFUL_CMD_WRITE		0xA2
#define MFUL_CMD_PWD_AUTH	0x1B

/* WRITE one 4-byte page.  NFC_OK, or NFC_ERR_PROTO on NAK. */
int mful_write_page(const nfc_xfer_t *x, uint8_t page,
		    const uint8_t data[MFUL_PAGE_SIZE]);
/* PWD_AUTH: NFC_OK and pack[2], or NFC_ERR_PROTO. */
int mful_pwd_auth(const nfc_xfer_t *x, const uint8_t pwd[4], uint8_t pack[2]);
/* The pages a copy may write: user pages 4..N (N = total-6 for a card with
 * a configuration, 15 for the plain Ultralight); the first config page is
 * total-4, -1 for a card without one. */
int mful_user_end(uint16_t total_pages);
int mful_cfg_page(uint16_t total_pages);

/* Remove the password of the NTAG in the field (Extra actions, the user
 * 2026-12-05): opened with the dictionary `dict` (NULL: T2T_DICT_USER),
 * then AUTH0 = FF (no page protected) first, PWD back to FFFFFFFF and PACK
 * to 0000 as from the factory.  The password stays in the dictionary.
 * NFC_OK (r->written 3; 0: it had no protection), NFC_WERR_TYPE (no
 * configuration pages), NFC_WERR_LOCK (no password found, or the card
 * counts wrong ones), NFC_ERR_TIMEOUT, NFC_ERR_PROTO. */
int mful_remove_pwd(const nfc_xfer_t *x, const char *dict,
		    struct nfc_wreport *r);

/* Write the Ultralight/NTAG file `d` to the card in the field. */
int mful_write_card(const nfc_xfer_t *x, const nfc_device_t *d,
		    const struct mful_wopts *o, struct nfc_wreport *r);

#endif /* _LIBNFC_NFC_WRITE_H */
