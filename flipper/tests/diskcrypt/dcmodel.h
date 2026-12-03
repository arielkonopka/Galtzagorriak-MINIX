/* dcmodel.h - a software model of the encrypted partition's ioctls
 * (<minix/diskcrypt.h>) for the PC tests of dckey.  The real thing is the
 * disk driver's sector layer and CPU2's key storage; this keeps the same
 * rules in files next to the "device" (a regular file):
 *	DEV.enc		exists: DEV is an encrypted partition (else ENOTTY)
 *	DEV.slot	the secure storage: the data key (32 bytes)
 *	DEV.sector0	the key-check sector (512 bytes), made by NEWKEY
 * and the environment: DCMODEL_NOKEY=1 acts as if the storage were wiped
 * (locked although DEV.slot exists), DCMODEL_NOKEL=1 the KEK slot
does not load (EIO).  No DEV.sector0: DC_BLANK. */
#ifndef DCMODEL_H
#define DCMODEL_H

int dc_ioctl(int fd, unsigned long req, void *arg);

/* AES key wrap (RFC 3394) with a 256 bit KEK of n = 32 bytes of key. */
void dc_kw_wrap(const unsigned char kek[32], const unsigned char *key,
		unsigned char out[40]);
int dc_kw_unwrap(const unsigned char kek[32], const unsigned char in[40],
		 unsigned char key[32]);

#endif
