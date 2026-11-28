/* The shared libble library in flash (<minix/shlibc.h> slot 2; ABI 4;
 * tools/mkshlibc.py): the BLE code the BLE programs share (now the scanner
 * core of src/lib/blescan).
 *
 * Like ld/shfuri.ld: its text runs in place at SHBLE_BASE, starting with its
 * header and frozen entry table (.shlibc.hdr, ble.exports); it calls the
 * shared libc through the libc's stubs, so its per-process data (GOT, data:
 * the "ble area", kept small) follows the libc area at r9.  libgui's area
 * follows this one (ld/shgui.ld), so a program that uses libgui but not
 * libble leaves this area unused.
 */
/* SHLIBC_AREA and the libc's variables (build/<board>/minix/shlibc) */
INCLUDE shlibc-syms.ld

SECTIONS
{
	. = SHBLE_BASE;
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
		. = . + SHLIBC_AREA;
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
