/* SPDX-License-Identifier: GPL-3.0-or-later
 * desgame - the classic Unix crypt(3) DES hash, for the galtzagorri's
 * "wierszi" game only (docs/spec/galtzagorri-pet.md): nothing to do with
 * real authentication.
 *
 * This is the same algorithm as pwdauth.c's des_crypt() (Andy Tanenbaum's
 * "Computer Networks", the textbook DES used by the original Unix crypt),
 * copied here on its own because pwdauth.c is the real authentication
 * path (setuid root, spec R3.3) and this is a toy: a fixed, small set of
 * word-pair hashes shipped as data, which the pet brute-forces for fun by
 * calling this function directly (no exec, no privilege, no shadow file).
 * It is also why the pet's hunt is honest, not rigged: 56-bit DES with an
 * 8-character password limit and a 2-character salt is exactly the weak,
 * retired algorithm the game needs, the same one `passwd`'s own comment
 * calls "the original DES crypt, still accepted for old password files" -
 * MINIX moved real passwords to SHA-256-crypt ($5$) for that reason.
 *
 * Host-buildable (tools/mkbertso.c) and device-buildable (passport):
 * standard C only, no I/O, not reentrant (one static result buffer, as
 * the real crypt(3) is).
 */
#ifndef GZ_DESGAME_H
#define GZ_DESGAME_H

/* key: up to 8 significant bytes (more are mixed in but do not add
 * strength - the same limit as the original crypt(3)).  salt: at least 2
 * bytes of [./0-9A-Za-z].  Returns a 13-byte, NUL-terminated string (the
 * 2-byte salt followed by 11 hash bytes), good until the next call. */
char *gz_descrypt(const char *key, const char *salt);

#endif
