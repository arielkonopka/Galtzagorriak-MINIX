/*	minix/diskcrypt.h - encrypted partitions of the SD card (#584)
 *
 * The disk driver encrypts every sector of a partition of type DC_PTYPE
 * (/home) or DC_PTYPE_SWAP (swap) with AES-256-CBC in the STM32WB's AES1.
 * The IV of a sector is AES_K(its number, little-endian, in a 16-byte
 * block of zeros), under the data key itself (NIST SP 800-38A appendix C);
 * the number counts from the first sector the file system sees (0); for
 * swap it is the sector's number on the card.
 * Above the driver nothing changes: FS, fsck, mkfs, MM's swap and mtpd see
 * plain sectors.
 *
 * /home (DC_PTYPE): the partition's first sector is the key-check sector
 * (struct dc_hdr); the device (/dev/hdN) starts at the second one, so the
 * file system sees one sector less.  The 256-bit data key is on the card
 * only wrapped (RFC 3394 AES key wrap):
 *  - with the device's key-encryption key (KEK), in the key-check sector.
 *    The KEK is in CPU2's secure key storage (FUS user key, dh_slot) and
 *    never leaves CPU2 and AES1.  At the first open after a boot the
 *    kernel has CPU2 load it and unwraps the data key into its RAM;
 *  - with a passphrase KEK (PBKDF2 in userland) in the backup file (GZKB,
 *    written by /etc/setup from what DCIOCNEWKEY or DCIOCREWRAP return).
 * Swap (DC_PTYPE_SWAP): a random key at every boot, never stored, one for
 * all such partitions (swap, blocks: their IVs count the card's sectors);
 * no key-check sector.  MM's swapon takes it in mode SW_CRYPT.
 *
 * Locked (no key, the wrong key, CPU2 without the KEK): every read, write,
 * DIOCPRW, DIOCDISCARD and DIOCERASE of the partition fails with
 * EKEYLOCKED and nothing on the card is touched.  Ciphertext never leaves
 * the driver.
 *
 * The ioctls are made on the encrypted partition's device, by root.
 */
#ifndef _MINIX__DISKCRYPT_H
#define _MINIX__DISKCRYPT_H

#include <sys/types.h>
#include <sys/ioctl.h>

#define DC_PTYPE	0x9E	/* MBR/subpartition type: /home, data key */
#define DC_PTYPE_SWAP	0x9F	/* swap: a key of its own at every boot */

/* DCIOCSTATE */
#define DC_PLAIN	0	/* not an encrypted partition */
#define DC_LOCKED	1	/* no key (yet): EKEYLOCKED */
#define DC_OPEN		2	/* the key is in the kernel */
#define DC_BLANK	3	/* DC_PTYPE without a key-check sector: new */

#define DC_KEYLEN	32	/* AES-256 */
#define DC_WRAPLEN	40	/* a wrapped data key (RFC 3394: + 8) */

/* The key-check sector, the partition's sector 0 (the rest of it zero). */
struct dc_hdr {
  char dh_magic[4];		/* "GZDC" */
  u8_t dh_version;		/* DC_VERSION */
  u8_t dh_slot;			/* the KEK's slot in CPU2's key storage */
  u8_t dh_cipher;		/* DC_AES256CBC */
  u8_t dh_pad;			/* 0 */
  u8_t dh_wrapped[DC_WRAPLEN];	/* the data key, wrapped with the KEK */
  u8_t dh_check[32];		/* AES_K(DC_CHECK), ECB: right key? */
};
#define DC_MAGIC	"GZDC"
#define DC_VERSION	1
#define DC_AES256CBC	1
#define DC_CHECK	"GZDC key check: right key? v1 :)" /* 32 bytes */

/* The passphrase side: the kernel never sees the passphrase, only the KEK
 * derived from it (userland's PBKDF2), and hands out the data key only
 * wrapped with that KEK. */
struct dc_kw {
  u8_t dk_kek[DC_KEYLEN];	/* in: the passphrase KEK */
  u8_t dk_wrapped[DC_WRAPLEN];	/* DCIOCNEWKEY, DCIOCREWRAP: out;
				 * DCIOCUNWRAP: in */
  int dk_slot;			/* DCIOCNEWKEY, DCIOCUNWRAP: in, the device
				 * KEK's slot, 0: make a new KEK; out: the
				 * slot used (keep it for the next time) */
  char *dk_sector;		/* DCIOCNEWKEY, DCIOCUNWRAP: 512 bytes of
				 * the caller's RAM, the kernel's scratch for
				 * the key-check sector */
};

#define DCIOCSTATE	_IOR('d', 13, int)
/* A new data key for a DC_PTYPE partition: with dk_slot 0 a new KEK is
 * made in CPU2's key storage (FUS writes its flash once: only at the first
 * onboarding), the key-check sector written, the partition opened; out:
 * the data key wrapped with dk_kek, and the slot.  Everything on the
 * partition is lost (mkfs it next).  EEXIST if it is open; EIO if the
 * slot does not load (no such key: try 0). */
#define DCIOCNEWKEY	_IORW('d', 14, struct dc_kw)
/* Restore: unwrap dk_wrapped with dk_kek, check it against the key-check
 * sector (read only), then store the key there wrapped with the KEK of
 * dk_slot (0: a new one) and open.  EACCES: the passphrase or the file does not fit this
 * partition. */
#define DCIOCUNWRAP	_IORW('d', 15, struct dc_kw)
/* A new passphrase: the open partition's data key wrapped with dk_kek. */
#define DCIOCREWRAP	_IORW('d', 16, struct dc_kw)
/* The device KEK's slot named in the key-check sector (0: none), so a
 * "Format the card" can keep the KEK it has. */
#define DCIOCSLOT	_IOR('d', 17, int)

/* The backup file, `*.gzkey` (dckey, src/lib/diskcrypt; the cloud's
 * #588): little endian.
 *	0	"GZKB"
 *	4	format version, 1
 *	5	KDF: 1 = PBKDF2-HMAC-SHA-256
 *	6	2 bytes 0
 *	8	iterations (calibrated to about 1.5 s on the Flipper)
 *	12	salt, DC_SALTLEN bytes
 *	28	the data key wrapped with the passphrase KEK, DC_WRAPLEN bytes
 * 68 bytes in all. */
#define DC_SALTLEN	16
#define DC_BLOB_MAGIC	"GZKB"
#define DC_BLOB_VERSION	1
#define DC_KDF_PBKDF2	1
#define DC_BLOB_HDR	28
#define DC_BLOB_LEN	(DC_BLOB_HDR + DC_WRAPLEN)

/* fsck's exit status for an encrypted partition without its key: not
 * damaged, not repaired, nothing written (/etc/rc: "/home locked"). */
#define FSCK_LOCKED	16		/* (8 is "could not check") */

/* The names of #588's first header. */
#define DC_PARTTYPE	DC_PTYPE
#define DC_WRAPPED	DC_WRAPLEN

#endif /* _MINIX__DISKCRYPT_H */
