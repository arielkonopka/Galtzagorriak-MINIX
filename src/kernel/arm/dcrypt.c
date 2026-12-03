/* Encrypted partitions of the SD card (#584): the sector layer under the
 * WINCHESTER task (disk.c).  The format and the ioctls are in
 * <minix/diskcrypt.h>.
 *
 * drvlib's partition() tells dc_ptype() the type of every partition it
 * sets up; a DC_PTYPE partition loses its first sector (the key-check
 * sector) there.  disk.c asks dc_gate() before a transfer, has
 * dc_sectors() decrypt what it read and encrypt what it writes (in the
 * caller's buffer: encrypted, written, decrypted back; no buffer of our
 * own), and opens a partition with dc_open().
 *
 * Keys: /home's data key, unwrapped at the first open after a boot with
 * the device KEK that CPU2 loads into AES1 (CPU2 may come up a few seconds
 * after the disk: waited for, once), and swap's, random at every boot and
 * shared by every 0x9F partition (cards >= 32 GB: hd3a swap, hd3b ...
 * blocks); there the IV counts the card's sectors, so no two sectors of
 * those partitions share one.
 * Both in RAM here; AES1 holds the one in use (dc_inkey). */
#include "../kernel.h"
#include "../driver.h"
#include "../drvlib.h"
#include "../proc.h"
#include <minix/diskcrypt.h>
#include "hal.h"
#include "dcrypt.h"

#define DC_WAIT		(5 * HZ)	/* for CPU2 after a boot, in ticks */
#define DC_NBIT		(DEV_PER_DRIVE + NR_PARTITIONS * NR_PARTITIONS)

PRIVATE u32_t dc_mask;		/* encrypted minors (dc_bit) */
PRIVATE u32_t dc_swmask;	/* those of type 0x9F */
PRIVATE short dc_home = -1;	/* the minor of /home */
PRIVATE u8_t dc_key[2][DC_KEYLEN];
PRIVATE u8_t dc_st[2];		/* DC_LOCKED, DC_OPEN, DC_BLANK */
PRIVATE u8_t dc_slot;		/* /home's KEK slot, from its key-check sector */
PRIVATE signed char dc_inkey = -1;	/* the key in AES1 */
PRIVATE u8_t dc_flags;
#define DC_WAITED	1	/* CPU2 was waited for once */
#define DC_TOLD		2	/* "locked" was said since the tables were read */

FORWARD _PROTOTYPE( int dc_bit, (int minor)				);
FORWARD _PROTOTYPE( int dc_which, (int minor)				);
FORWARD _PROTOTYPE( void dc_use, (int k)				);
FORWARD _PROTOTYPE( int dc_kek, (int slot, int wrap, const u8_t *in,
							u8_t *out)	);
FORWARD _PROTOTYPE( void dc_check, (const u8_t *key, u8_t *out)	);
FORWARD _PROTOTYPE( int dc_header, (struct device *dv, struct dc_hdr *h) );
FORWARD _PROTOTYPE( int dc_putkey, (int proc_nr, struct device *dv,
		const u8_t *key, struct dc_kw *kw, struct dc_hdr *h)	);


PRIVATE int dc_bit(minor)
int minor;
{
  if ((unsigned) minor < DEV_PER_DRIVE) return(minor);
  minor -= MINOR_hd1a;
  if ((unsigned) minor < NR_PARTITIONS * NR_PARTITIONS)
	return(DEV_PER_DRIVE + minor);
  return(-1);
}

PRIVATE int dc_which(minor)
int minor;
{
/* -1 plain, 0 /home, 1 swap, 2 another 0x9E one (always locked: one
 * /home per card). */
  int b = dc_bit(minor);

  if (b < 0 || !(dc_mask & (1UL << b))) return(-1);
  if (dc_swmask & (1UL << b)) return(1);
  return(minor == dc_home ? 0 : 2);
}


/*===========================================================================*
 *				dc_reset				     *
 *===========================================================================*/
PUBLIC void dc_reset()
{
/* The partition tables are read again: forget what they said, and the
 * keys (they are unwrapped again at the next open). */
  dc_mask = dc_swmask = 0;
  dc_home = -1;
  memset(dc_key, 0, sizeof(dc_key));
  dc_st[0] = dc_st[1] = DC_LOCKED;
  dc_inkey = -1;
  dc_flags &= ~DC_TOLD;
  hal_aes_forget();
}


/*===========================================================================*
 *				dc_ptype				     *
 *===========================================================================*/
PUBLIC void dc_ptype(minor, sysind, dv)
int minor;			/* the partition's device */
int sysind;			/* its type in the table */
struct device *dv;		/* as partition() set it up */
{
  int b = dc_bit(minor);

  if (b < 0 || (sysind != DC_PTYPE && sysind != DC_PTYPE_SWAP)) return;
  dc_mask |= 1UL << b;
  if (sysind == DC_PTYPE_SWAP) {
	dc_swmask |= 1UL << b;
	return;
  }
  if (dc_home < 0) dc_home = (short) minor;
  if (dv->dv_size > 0) {	/* the key-check sector is not the FS's */
	dv->dv_base++;
	dv->dv_size--;
  }
}


/*===========================================================================*
 *				dc_crypted				     *
 *===========================================================================*/
PUBLIC int dc_crypted(minor)
int minor;
{
  return(dc_which(minor) >= 0);
}


/*===========================================================================*
 *				dc_gate					     *
 *===========================================================================*/
PUBLIC int dc_gate(minor)
int minor;
{
/* May the partition be read and written?  OK, or EKEYLOCKED. */
  int k = dc_which(minor);

  if (k < 0) return(OK);
  return(k < 2 && dc_st[k] == DC_OPEN ? OK : EKEYLOCKED);
}


/*===========================================================================*
 *				dc_sectors				     *
 *===========================================================================*/
PUBLIC int dc_sectors(minor, enc, rel, base, buf, n)
int minor;			/* the partition */
int enc;			/* 1 encrypt, 0 decrypt */
unsigned long rel;		/* the first sector's number in the partition */
unsigned long base;		/* the partition's first sector on the card */
u8_t *buf;			/* n sectors, in place */
unsigned n;
{
/* AES-256-CBC, each sector with the IV AES_K(its number: in the partition
 * for /home, on the card for swap).  OK (also for a plain partition:
 * nothing to do), or EIO. */
  u8_t iv[16];
  int k = dc_which(minor);

  if (k < 0) return(OK);
  if (k > 1 || dc_st[k] != DC_OPEN) return(EKEYLOCKED);
  if (k == 1) rel += base;
  dc_use(k);
  for (; n > 0; n--, rel++, buf += SECTOR_SIZE) {
	memset(iv, 0, sizeof(iv));
	iv[0] = (u8_t) rel;
	iv[1] = (u8_t) (rel >> 8);
	iv[2] = (u8_t) (rel >> 16);
	iv[3] = (u8_t) (rel >> 24);
	if (hal_aes_crypt(1, (u8_t *) 0, iv, iv, 16) != 0
	    || hal_aes_crypt(enc, iv, buf, buf, SECTOR_SIZE) != 0)
		return(EIO);
  }
  return(OK);
}

PRIVATE void dc_use(k)
int k;
{
  if (dc_inkey != k) {
	hal_aes_setkey(dc_key[k], DC_KEYLEN);
	dc_inkey = k;
  }
}


/*===========================================================================*
 *				dc_open					     *
 *===========================================================================*/
PUBLIC void dc_open(minor, dv)
int minor;
struct device *dv;
{
/* At every open: swap gets its key for this boot, /home's is unwrapped
 * from the key-check sector with the device KEK.  If that fails the
 * partition stays locked (the open itself succeeds: the DCIOC* ioctls are
 * made on it), and the next open tries again. */
  struct dc_hdr h;
  u8_t key[DC_KEYLEN], chk[32];
  u32_t w;
  int i;

  switch (dc_which(minor)) {
  case 1:
	if (dc_st[1] == DC_OPEN) return;
	for (i = 0; i < DC_KEYLEN; i += 4) {
		if (hal_random(&w) != 0) return;
		memcpy(dc_key[1] + i, &w, 4);
	}
	w = 0;
	dc_st[1] = DC_OPEN;
	dc_inkey = -1;
	return;
  case 0:
	if (dc_st[0] == DC_OPEN) return;
	break;
  default:
	return;
  }
  if (dc_header(dv, &h) != OK) return;
  if (dc_kek(h.dh_slot, 0, h.dh_wrapped, key) == 0) {
	dc_check(key, chk);
	if (memcmp(chk, h.dh_check, sizeof(chk)) == 0) {
		memcpy(dc_key[0], key, DC_KEYLEN);
		dc_st[0] = DC_OPEN;
	}
  }
  if (dc_st[0] != DC_OPEN && !(dc_flags & DC_TOLD)) {
	printf("sd: /home locked: no key\n");
	dc_flags |= DC_TOLD;
  }
  dc_inkey = -1;
  hal_aes_forget();		/* (it pointed at key) */
  memset(key, 0, sizeof(key));
}

PRIVATE int dc_header(dv, h)
struct device *dv;
struct dc_hdr *h;
{
/* The key-check sector, the one before the device: OK, EIO, or
 * EKEYLOCKED (none: DC_BLANK; another format: DC_LOCKED). */
  dc_slot = 0;
  if (dv->dv_base == 0
      || hal_disk_read_part(dv->dv_base - 1, 0, sizeof(*h), h) != 0)
	return(EIO);
  if (memcmp(h->dh_magic, DC_MAGIC, 4) != 0) {
	dc_st[0] = DC_BLANK;
	return(EKEYLOCKED);
  }
  dc_st[0] = DC_LOCKED;
  if (h->dh_version != DC_VERSION || h->dh_cipher != DC_AES256CBC)
	return(EKEYLOCKED);
  dc_slot = h->dh_slot;
  return(OK);
}

PRIVATE int dc_kek(slot, wrap, in, out)
int slot;
int wrap;			/* 1 wrap, 0 unwrap */
const u8_t *in;			/* a key, or a wrapped one */
u8_t *out;
{
/* With the KEK of a slot in CPU2's storage: 0, or -1.  CPU2 may not be up
 * yet after a boot (hal_aes_ready starts it): the first time it is waited
 * for, a few seconds at most. */
  int r, t;

  dc_inkey = -1;
  for (t = 0; !hal_aes_ready(); t++) {
	if ((dc_flags & DC_WAITED) || t >= DC_WAIT) {
		dc_flags |= DC_WAITED;
		return(-1);
	}
	hal_disk_nap();
  }
  dc_flags |= DC_WAITED;
  hal_aes_prepare();
  if (hal_aes_loadslot(slot) != 0) return(-1);
  r = wrap ? hal_aes_kw_wrap(in, DC_KEYLEN, out)
	   : hal_aes_kw_unwrap(in, DC_KEYLEN, out);
  hal_aes_unloadslot(slot);
  return(r == 0 ? 0 : -1);
}

PRIVATE void dc_check(key, out)
const u8_t *key;
u8_t *out;			/* 32 bytes */
{
  dc_inkey = -1;
  hal_aes_setkey(key, DC_KEYLEN);
  hal_aes_crypt(1, (u8_t *) 0, (const u8_t *) DC_CHECK, out, 32);
}


/*===========================================================================*
 *				dc_ioctl				     *
 *===========================================================================*/
PUBLIC int dc_ioctl(m_ptr, minor, dv)
message *m_ptr;
int minor;
struct device *dv;
{
/* DCIOC*: <minix/diskcrypt.h>.  ENOTTY for any other request. */
  struct dc_kw kw;
  struct dc_hdr h;
  u8_t key[DC_KEYLEN], chk[32];
  phys_bytes user;
  int k = dc_which(minor), r, v;
  unsigned n;

  switch (m_ptr->REQUEST) {
  case DCIOCSTATE:
  case DCIOCSLOT:	n = sizeof(int); break;
  case DCIOCNEWKEY:
  case DCIOCUNWRAP:
  case DCIOCREWRAP:	n = sizeof(kw); break;
  default:		return(ENOTTY);
  }
  user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS, n);
  if (user == 0) return(EFAULT);
  if (n == sizeof(int)) {
	if (m_ptr->REQUEST == DCIOCSLOT) {
		if (k == 0 && dc_st[0] != DC_OPEN) (void) dc_header(dv, &h);
		v = k == 0 ? dc_slot : 0;
	} else {
		v = k < 0 ? DC_PLAIN : k > 1 ? DC_LOCKED : dc_st[k];
	}
	phys_copy(vir2phys(&v), user, (phys_bytes) sizeof(v));
	return(OK);
  }
  if (k != 0) return(EINVAL);		/* only /home has a key to keep */
  phys_copy(user, vir2phys(&kw), (phys_bytes) n);

  r = OK;
  switch (m_ptr->REQUEST) {
  case DCIOCREWRAP:
	if (dc_st[0] != DC_OPEN) { r = EKEYLOCKED; break; }
	memcpy(key, dc_key[0], DC_KEYLEN);
	break;
  case DCIOCNEWKEY:
	if (dc_st[0] == DC_OPEN) { r = EEXIST; break; }
	for (v = 0; v < DC_KEYLEN; v += 4) {
		u32_t w;
		if (hal_random(&w) != 0) { r = EIO; break; }
		memcpy(key + v, &w, 4);
	}
	break;
  case DCIOCUNWRAP:
	if (dc_st[0] == DC_OPEN) { r = EEXIST; break; }
	if ((r = dc_header(dv, &h)) != OK) break;
	dc_inkey = -1;
	hal_aes_setkey(kw.dk_kek, DC_KEYLEN);
	if (hal_aes_kw_unwrap(kw.dk_wrapped, DC_KEYLEN, key) != 0) {
		r = EACCES;		/* a wrong passphrase */
		break;
	}
	dc_check(key, chk);
	if (memcmp(chk, h.dh_check, sizeof(chk)) != 0) r = EACCES;
	break;				/* (another partition's key) */
  }
  if (r == OK && m_ptr->REQUEST != DCIOCUNWRAP) {
	dc_inkey = -1;			/* the copy for the passphrase */
	hal_aes_setkey(kw.dk_kek, DC_KEYLEN);
	if (hal_aes_kw_wrap(key, DC_KEYLEN, kw.dk_wrapped) != 0) r = EIO;
  }
  if (r == OK && m_ptr->REQUEST != DCIOCREWRAP)
	r = dc_putkey(m_ptr->PROC_NR, dv, key, &kw, &h);
  if (r == OK) {
	memcpy(dc_key[0], key, DC_KEYLEN);
	dc_st[0] = DC_OPEN;
	dc_slot = (u8_t) kw.dk_slot;
  }
  dc_inkey = -1;
  hal_aes_forget();
  memset(key, 0, sizeof(key));
  memset(kw.dk_kek, 0, sizeof(kw.dk_kek));
  if (r == OK) phys_copy(vir2phys(&kw), user, (phys_bytes) n);
  memset(&kw, 0, sizeof(kw));
  return(r);
}

PRIVATE int dc_putkey(proc_nr, dv, key, kw, h)
int proc_nr;
struct device *dv;
const u8_t *key;		/* the data key */
struct dc_kw *kw;		/* dk_slot: the KEK (0: a new one) */
struct dc_hdr *h;		/* scratch */
{
/* Write the key-check sector: the data key wrapped with the device KEK
 * and its check value.  OK, EIO, or EFAULT. */
  phys_bytes sec;
  struct proc *rp;
  int r, t;

  sec = numap(proc_nr, (vir_bytes) kw->dk_sector, (vir_bytes) SECTOR_SIZE);
  if (sec == 0) return(EFAULT);
  if (dv->dv_base == 0) return(EIO);
  if (kw->dk_slot == 0) {
	/* CPU2 writes its flash: one command only, never repeated (each
	 * would take a slot), once CPU2 is up. */
	for (t = 0; !hal_aes_ready(); t++) {
		if (t >= DC_WAIT) return(EIO);
		hal_disk_nap();
	}
	if ((kw->dk_slot = hal_aes_newkey()) <= 0) return(EIO);
  }
  memset(h, 0, sizeof(*h));
  memcpy(h->dh_magic, DC_MAGIC, 4);
  h->dh_version = DC_VERSION;
  h->dh_slot = (u8_t) kw->dk_slot;
  h->dh_cipher = DC_AES256CBC;
  if (dc_kek(kw->dk_slot, 1, key, h->dh_wrapped) != 0) return(EIO);
  dc_check(key, h->dh_check);
  memset((void *) sec, 0, SECTOR_SIZE);
  memcpy((void *) sec, h, sizeof(*h));
  rp = proc_addr(proc_nr);
  rp->p_physio = TRUE;		/* the buffer stays put (no shadow swap) */
  r = hal_disk_write(dv->dv_base - 1, (void *) sec, 1);
  rp->p_physio = FALSE;
  return(r == 0 ? OK : EIO);
}
