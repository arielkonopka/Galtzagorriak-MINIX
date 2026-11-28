/* The shared libgui library in flash (<minix/shlibc.h> slot 3; ABI 4;
 * tools/mkshlibc.py): flipper/gui/gui.c, the drawing and input code of the
 * GUI programs, once instead of in each of them.
 *
 * Like ld/shfuri.ld: its text runs in place at SHGUI_BASE, starting with
 * its header and frozen entry table (.shlibc.hdr, gui.exports); it calls
 * the shared libc through the libc's stubs, so its per-process data (GOT,
 * data and the frame buffer: the "gui area") follows the libc and libble areas at r9.
 * A program that uses it (ld/user-shgui.ld) has both areas before its own
 * GOT.
 */
/* SHLIBC_AREA and the libc's variables (build/<board>/minix/shlibc) */
INCLUDE shlibc-syms.ld
/* SHBLE_AREA: libble's area comes first, used or not */
INCLUDE shble-syms.ld

SECTIONS
{
	. = SHGUI_BASE;
	.text : {
		_shlibc_start = .;
		KEEP(*(.shlibc.hdr))
		*(.text .text.*)
		*(.rodata .rodata.*)
		. = ALIGN(8);
		_shlibc_etext = .;
	}

	. = 0x10000000;
	.got : {
		. = . + SHLIBC_AREA + SHBLE_AREA;
		_shlibc_astart = .;
		*(.got.plt) *(.igot.plt) *(.got) *(.igot)
	}
	.data : {
		*(.data .data.*)
		*(.data.rel.ro .data.rel.ro.*)
		. = ALIGN(4);
	}
	.bss : {
		*(.bss .bss.* COMMON)
		. = ALIGN(8);
		_shlibc_end = .;
	}
	_shlibc_size = _shlibc_etext - _shlibc_start;
	_shlibc_area = _shlibc_end - _shlibc_astart;

	/DISCARD/ : {
		*(.ARM.exidx*) *(.ARM.extab*) *(.comment) *(.ARM.attributes)
		*(.init_array*) *(.fini_array*) *(.dynamic) *(.dynsym)
		*(.dynstr) *(.hash) *(.gnu.hash) *(.interp)
	}
}
