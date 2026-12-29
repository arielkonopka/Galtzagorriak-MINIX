# SPI flash chips: spiflash

**spiflash** dumps, programs and verifies 25xx SPI flash chips (PC BIOS chips, serial
EEPROMs) on the GPIO header, through the kernel's `/dev/spi` and `/dev/spiprog` devices.

## Wiring

The chip goes on the header as stock firmware's SPI flash app:

| Header pin | Signal | Chip pin |
|-----------|--------|----------|
| 2 | MOSI (PA7) | SI |
| 3 | MISO (PA6) | SO |
| 4 | CS (PA4) | /CS |
| 5 | SCK (PB3) | CLK |
| 9 | 3.3 V | VCC |
| 8 | GND | GND |

The chip's **WP** and **HOLD** go to 3.3 V. **3.3 V chips only:** a 1.8 V chip needs an
adapter. While a program holds the SPI pins, the GPIO app cannot set pins 2 to 5.

## Commands

```
spiflash -i              JEDEC id, status registers, SFDP header
spiflash -r FILE         dump the chip to FILE
spiflash -w FILE         program FILE into the chip
spiflash -v FILE         verify the chip against FILE
spiflash -s BYTES        chip size for -r (default 4 MB, max 16 MB)
spiflash -c KHZ          clock in kHz (default 1000, max 2000)
```

- **`-i`** reads the JEDEC id (manufacturer, memory type, capacity), the three status
  registers and the SFDP header. Without a chip it fails.
- **`-r`** reads the chip in pieces of at most 1024 bytes, each its own transaction with
  its own address. The kernel cuts a read to what takes 10 ms at the clock.
- **`-w`** erases 4 KB sectors (opcode 20), then programs 256-byte pages (opcode 02), with
  a write enable (06) before each, polling the status register until the chip is not busy.
  After programming it verifies the chip against the file, so a write-protected chip that
  ignored every erase and program is reported.
- **`-v`** reads the chip and compares against the file, reporting the first differing
  offset.
- **`-s`** sets the chip size for `-r`. Above 16 MB the 3-byte addresses wrap; 4-byte
  opcodes are not implemented yet.

## Safety

The kernel refuses any opcode but its safe lists (`<minix/spi.h>`):

- A read can never change a chip: `/dev/spi` accepts only the read opcodes (9F, 05, 35,
  15, 03, 0B, 13, 0C, 5A).
- A program can neither erase all of the chip (no C7/60) nor write its status registers
  (no 01/31/11), which can lock some chips for good.
- A page program may not run over its 256-byte page; a chip wraps to the page's start and
  overwrites what is there.

## RPC (tethered mode)

The `rpcd` daemon exposes the same devices to the phone and PC over the RPC protocol
(`spi.proto`): **Configure**, **KeepOpcode**, **Read** and **Write**. The phone can read a
chip; it can program one only when `rpcd` runs with the `spiprog` group (the
`/dev/spiprog` device is `root:spiprog 660`). Without that group the Write command answers
`ERROR_NOT_IMPLEMENTED`.
