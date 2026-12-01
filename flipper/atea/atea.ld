/* atea (T33b): the first 16 KB of the STM32WB55's flash.  The last 256
 * bytes hold the trusted update keys (tools/gzkeys.py: gzkeys.bin, 2 x 32
 * bytes, padded with zeros) at 0x08003F00; the system starts at
 * 0x08004000.  RAM from 0x20000008: 0x20000000 is the "DFU!" word of
 * hal_dfu_request (HAL_BOOT_WORD). */
MEMORY
{
	FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 0x3F00
	KEYS  (r)  : ORIGIN = 0x08003F00, LENGTH = 0x100
	RAM  (xrw) : ORIGIN = 0x20000008, LENGTH = 0x9FF8
}
ENTRY(Reset_Handler)
SECTIONS
{
	.isr_vector : { KEEP(*(.isr_vector)) } > FLASH
	.text : { . = ALIGN(4); *(.text .text.*) *(.rodata .rodata.*) . = ALIGN(4); } > FLASH
	.keys : { KEEP(*(.keys)) } > KEYS
	.bss (NOLOAD) : { . = ALIGN(4); _sbss = .; *(.bss .bss.* COMMON) . = ALIGN(4); _ebss = .; } > RAM
	_estack = 0x2000A000;
}
ASSERT(SIZEOF(.bss) <= 0x8000, "atea bss over 32 KB (the stack lives above it)")
