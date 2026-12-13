/* t2t_listen.h - an NTAG / MIFARE Ultralight card as the answering side
 * (card emulation, issue #682).
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Galtzagorriak MINIX.
 *
 * Pure frame in, frame out: no device, no allocation, no stdio.  The page
 * array is the caller's (the nfc app's loaded .nfc card) and is changed in
 * place by WRITE, so what a reader wrote is visible only in RAM; nothing
 * touches a file unless the caller saves it.  Frames have no CRC_A: the
 * front end (the driver or the host test) strips the reader's and appends
 * the answer's.
 *
 * Supported (NTAG21x and Ultralight EV1 data sheets): READ, FAST_READ,
 * GET_VERSION, READ_SIG, READ_CNT (counter 2), PWD_AUTH with AUTHLIM,
 * WRITE, COMPATIBILITY_WRITE, HALT; static lock bits and the OTP page;
 * AUTH0 / PROT protection.  Not yet: dynamic lock bytes, the counter
 * counting, Ultralight C (3DES AUTHENTICATE).
 */
#ifndef _LIBNFC_T2T_LISTEN_H
#define _LIBNFC_T2T_LISTEN_H

#include <stdint.h>

/* t2t_emu_frame() return: > 0 = that many answer bytes (add CRC_A),
 * 0 = no answer, < 0 = a 4-bit answer without CRC: nibble = -ret - 1. */
#define T2T_ACK		(-1 - 0xA)
#define T2T_NAK0	(-1 - 0x0)	/* invalid argument */
#define T2T_NAK4	(-1 - 0x4)	/* authentication counter overflow */
#define T2T_NAK5	(-1 - 0x5)	/* write error (locked) */
#define T2T_NIBBLE(r)	((-(r)) - 1)

typedef struct t2t_emu {
	uint8_t (*pg)[4];	/* the pages, total `pages` */
	const uint8_t *ver;	/* GET_VERSION answer (8), NULL: Ultralight */
	const uint8_t *sig;	/* READ_SIG answer (32), NULL: zeros */
	uint32_t cnt2;		/* READ_CNT counter 2 (24 bits) */
	uint16_t pages;
	uint8_t authed;		/* PWD_AUTH succeeded */
	uint8_t halted;		/* HLTA seen: the front end stops answering */
	uint8_t cw;		/* COMPATIBILITY_WRITE: the page + 1 awaited */
	uint8_t fails;		/* failed PWD_AUTH since the last good one */
	/* counters for the screen */
	uint8_t n_auth_ok, n_auth_bad, n_write;
	uint16_t n_frames;
} t2t_emu_t;

/* `ver` and `sig` stay the caller's (not copied).  An all-zero `ver` is
 * treated as none (an Ultralight or Ultralight C file has zeros). */
void t2t_emu_init(t2t_emu_t *e, uint8_t (*pg)[4], uint16_t pages,
		  const uint8_t *ver, const uint8_t *sig, uint32_t cnt2);

/* One reader frame (no CRC) -> one answer in out (room bytes). */
int t2t_emu_frame(t2t_emu_t *e, const uint8_t *in, int n,
		  uint8_t *out, int room);

/* A fresh anticollision round (the reader sent WUPA / REQA): the
 * authentication and a half-done COMPATIBILITY_WRITE are forgotten. */
void t2t_emu_reset(t2t_emu_t *e);

#endif /* _LIBNFC_T2T_LISTEN_H */
