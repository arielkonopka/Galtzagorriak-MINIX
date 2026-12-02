/* diskcrypt.h - the encrypted partition (issue #584): transparent sector
 * encryption of /home (and swap) in the disk driver, the key in CPU2's
 * secure key storage and in AES1, never in RAM during normal use.
 *
 * The user's design, 2026-12-02:
 *
 * - An encrypted partition has the MBR type DC_PARTTYPE.  The device the
 *   file system sees starts one sector later (sector 0 of the partition is
 *   the key-check sector, below), so mkfs, fsck and mount work unchanged
 *   on /dev/hd4.
 * - With no key loaded every read and write of the partition fails with
 *   EKEYLOCKED, never with ciphertext.  Nothing above the driver may then
 *   write to it: fsck stops (exit FSCK_LOCKED), /etc/rc does not mount,
 *   repair or restart.
 * - The ioctls are for root, on the partition's device.  The data key is
 *   made and loaded in the kernel; user space only ever sees a key
 *   encryption key (KEK) derived from the passphrase (PBKDF2, in user
 *   space: dckey) and the wrapped data key (AES key wrap, RFC 3394), so
 *   the data key never reaches a program.
 *
 * The backup file (`*.gzkey`, in the plain "Rescue" partition) is the
 * header below (DC_BLOB_HDR bytes) followed by the wrapped key
 * (DC_WRAPPED bytes).  dckey (flipper/cmds/dckey.c, src/lib/diskcrypt)
 * writes and reads it.
 */
#ifndef _MINIX_DISKCRYPT_H
#define _MINIX_DISKCRYPT_H

#include <sys/ioctl.h>

#define DC_PARTTYPE	0x9E		/* MBR type of an encrypted partition */

#define DC_KEYLEN	32		/* the data key: AES-256 */
#define DC_WRAPPED	40		/* AES-KW of it: key + the 8 byte check */
#define DC_SALTLEN	16

/* DCIOCSTATE */
#define DC_PLAIN	0		/* not an encrypted partition */
#define DC_LOCKED	1		/* encrypted, no key loaded */
#define DC_OPEN		2		/* encrypted, the key is loaded */

/* DCIOCNEWKEY: make a data key with the hardware RNG, store it in the
 * secure storage, load it (the partition is DC_OPEN afterwards) and
 * return it wrapped with the KEK.  The key-check sector is written by the
 * driver here (the partition is new, mkfs follows). */
struct dc_newkey {
	unsigned char kek[DC_KEYLEN];		/* in */
	unsigned char wrapped[DC_WRAPPED];	/* out */
	unsigned char slot;			/* out: the key slot used */
};

/* DCIOCUNWRAP: unwrap with the KEK, check the key against the partition's
 * key-check sector (read only), and only if it is right store it in the
 * secure storage and load it.  EACCES: wrong KEK or the key does not fit
 * this partition; nothing is changed and nothing is written. */
struct dc_unwrap {
	unsigned char kek[DC_KEYLEN];		/* in */
	unsigned char wrapped[DC_WRAPPED];	/* in */
	unsigned char slot;			/* out */
};

/* DCIOCREWRAP (key open): the same data key wrapped with another KEK;
 * for changing the passphrase.  Needs the old wrapped copy: the key itself
 * cannot be read back from the secure storage. */
struct dc_rewrap {
	unsigned char oldkek[DC_KEYLEN];	/* in */
	unsigned char wrapped[DC_WRAPPED];	/* in: old; out: new */
	unsigned char newkek[DC_KEYLEN];	/* in */
};

#define DCIOCSTATE	_IOR('D', 1, int)
#define DCIOCNEWKEY	_IORW('D', 2, struct dc_newkey)
#define DCIOCUNWRAP	_IORW('D', 3, struct dc_unwrap)
#define DCIOCREWRAP	_IORW('D', 4, struct dc_rewrap)

/* The key-check sector (sector 0 of the partition, 512 bytes):
 *	0	"GZDC"
 *	4	format version, 1
 *	5	key slot
 *	6	2 bytes 0
 *	8	32 bytes: DC_CHECKVAL encrypted with the data key (the same
 *		mode as the data, sector number 0)
 *	40..	0 */
#define DC_MAGIC	"GZDC"
#define DC_VERSION	1

/* The backup file (a wrapped key): all numbers little endian.
 *	0	"GZKB"
 *	4	format version, 1
 *	5	KDF: 1 = PBKDF2-HMAC-SHA-256
 *	6	2 bytes 0
 *	8	iterations (calibrated to about 1.5 s on the Flipper)
 *	12	salt, DC_SALTLEN bytes
 *	28	the wrapped key, DC_WRAPPED bytes
 * 68 bytes in all. */
#define DC_BLOB_MAGIC	"GZKB"
#define DC_BLOB_VERSION	1
#define DC_KDF_PBKDF2	1
#define DC_BLOB_HDR	28
#define DC_BLOB_LEN	(DC_BLOB_HDR + DC_WRAPPED)

/* fsck's exit status for an encrypted partition without its key: not
 * damaged, not repaired, nothing written (/etc/rc: "/home locked"). */
#define FSCK_LOCKED	16		/* (8 is "could not check") */

#endif /* _MINIX_DISKCRYPT_H */
