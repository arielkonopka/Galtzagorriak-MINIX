/* The shared C library in flash (Galtzagorriak MINIX, spec Phase 2b,
 * R2b.9).
 *
 * One copy of the C library's code runs in place from a fixed flash
 * address, right after the 188 KB of atea and the system image; minix.bin carries it.  It
 * starts with this header and the entry table: one word per exported
 * function, the function's address.  The table's order is frozen for an ABI
 * (flipper/libc.exports, append only): a program calls slot n through a
 * 12-byte stub in its own text (tools/mkshlibc.py), so it needs no GOT
 * entry (RAM) per function.
 *
 * The library's writable data - its GOT, errno, stdio, malloc and atexit
 * state - is per process: the first sh_area bytes of every data segment
 * (the "libc area", at r9, which the program and the library share).  The
 * program carries the area's initial contents in its own data, so a
 * program fits only the library build it was linked with: a.out flag
 * A_LIBC, and a_tbase holds the build's id (sh_id).  MM's exec refuses
 * any other with ENOEXEC (mm/exec.c), before allocating anything.
 *
 * The second shared library, libfuri + libapp (the "furi" library, spec
 * R2b.9, R5.2, 7b; flipper/furi.exports, ld/shfuri.ld), has the same
 * header at SHFURI_BASE, right after the libc's slot.  It calls the libc
 * through the libc's stubs, so its per-process data (the "furi area")
 * follows the libc area at r9 and its build id covers the libc's.  Only
 * the furi apps carry it: a_dbase of their long header holds its id
 * (0: the program does not use it).  Two more slots (ABI 4): libgui
 * (flipper/gui/gui.c, the GUI programs' drawing and input code, once
 * instead of in each of them) and libble (the BLE scanner core so far).
 */
#ifndef _MINIX_SHLIBC_H
#define _MINIX_SHLIBC_H

#ifdef BOARD_FLIPPER
#define SHLIBC_BASE	0x0802F000UL	/* FLASH_BASE + 188 KB: 16 KB
					 * for atea (#572), then the
					 * 172 KB system image */
#else
#define SHLIBC_BASE	0x0002F000UL	/* QEMU: flash at 0 */
#endif
/* The slot table (ABI 4; the sizes are those of ABI 5, 2026-12-02: the
 * slack of the system image, libfuri and libble went to the installed
 * programs, which started 32 KB lower; ABI 6, 2026-12-03: all slots 16 KB higher
 * again, the room in front is the updater atea's, #572, so the programs
 * keep 16 of those 32 KB; ABI 7, 2026-12-28: 16 KB higher once more, for
 * the system image; the programs start at SHLIB_END): SHLIB_NSLOT library slots, one after the other
 * from SHLIBC_BASE.  Slot n's header is at SHLIB_BASE(n); a program names
 * the build id of every library it uses in the long a.out header, word n
 * (hdr.a_tbase slot 0, a_dbase 1, a_trsize 2, a_drsize 3; 0: not used);
 * only slot 0, the libc, is required.  The per-process areas of the
 * libraries a program uses follow each other at r9 in the order of their
 * start offsets (each library is linked for one start: the sum of the
 * areas of the libraries it sits on, tools/mkshlibc.py --dep). */
#define SHLIB_NSLOT	4
#define SHLIBC_MAX	0x9000UL	/* 36 KB */
#define SHLIBC_MAGIC	0x434C5A47UL	/* "GZLC" */
#define SHFURI_BASE	(SHLIBC_BASE + SHLIBC_MAX)	/* + 224 KB */
#define SHFURI_MAX	0xD000UL	/* 52 KB */
#define SHFURI_MAGIC	0x464C5A47UL	/* "GZLF" */
#define SHBLE_BASE	(SHFURI_BASE + SHFURI_MAX)	/* + 276 KB */
#define SHBLE_MAX	0x1000UL	/* 4 KB: libble, the BLE code the
					 * BLE programs share */
#define SHBLE_MAGIC	0x424C5A47UL	/* "GZLB" */
#define SHGUI_BASE	(SHBLE_BASE + SHBLE_MAX)	/* + 280 KB */
#define SHGUI_MAX	0x2000UL	/* 8 KB */
#define SHGUI_MAGIC	0x474C5A47UL	/* "GZLG" */
#define SHLIB_END	(SHGUI_BASE + SHGUI_MAX)	/* + 288 KB */

#define SHLIB_BASE(n)	((n) == 0 ? SHLIBC_BASE : (n) == 1 ? SHFURI_BASE \
			 : (n) == 2 ? SHBLE_BASE : SHGUI_BASE)
#define SHLIB_MAX(n)	((n) == 0 ? SHLIBC_MAX : (n) == 1 ? SHFURI_MAX \
			 : (n) == 2 ? SHBLE_MAX : SHGUI_MAX)
#define SHLIB_MAGIC(n)	((n) == 0 ? SHLIBC_MAGIC : (n) == 1 ? SHFURI_MAGIC \
			 : (n) == 2 ? SHBLE_MAGIC : SHGUI_MAGIC)

struct shlibc_hdr {
  unsigned long sh_magic;	/* SHLIBC_MAGIC */
  unsigned short sh_abi;	/* GZ_ABI it was built for */
  unsigned short sh_nslot;	/* entries in sh_slot[] */
  unsigned long sh_id;		/* build id: CRC-32 of text and area */
  unsigned long sh_size;	/* bytes of text, from SHLIBC_BASE */
  unsigned long sh_area;	/* bytes of per-process data at r9 */
  unsigned long sh_resv;
  unsigned long sh_slot[1];	/* function addresses (Thumb bit set) */
};

#define SHLIBC_HDR	((struct shlibc_hdr *) SHLIBC_BASE)
#define SHFURI_HDR	((struct shlibc_hdr *) SHFURI_BASE)
#define SHBLE_HDR	((struct shlibc_hdr *) SHBLE_BASE)
#define SHGUI_HDR	((struct shlibc_hdr *) SHGUI_BASE)
#define SHLIB_HDR(n)	((struct shlibc_hdr *) SHLIB_BASE(n))

#endif /* _MINIX_SHLIBC_H */
