# The Flipper as a card reader of a computer (NFC, RFID, iButton)

Start **USB reader** in the launcher, plug the Flipper into a computer, and it is one of two
things:

- **Smart card reader (NFC)**: a standard USB (CCID) contactless reader, as PC/SC programs know
  them.
- **Type RFID tags** / **Type NFC card IDs** / **Type iButton keys**: a "keyboard wedge", as a
  code scanner is. The number of each tag you hold to the Flipper, or of each key that touches its
  contacts, is typed into whatever has the cursor, followed by Enter.

It needs base 9.9 (a new `minix-base.bin`); iButton typing needs base 10.0. Tested on the PC and in QEMU, **not yet on a Flipper**
or against a real computer.

## Smart card reader

1. **PC may write cards**: off by default. Off, the computer can only read memory tags.
2. **Smart card reader**: start. **Back** stops.

While it runs the Flipper is a reader **and nothing else** (`0483:5742`): the USB console, the
keyboard and USB files are gone until it stops. Hold the card to the back of the Flipper.

| Computer | What to do |
|---|---|
| Windows | nothing: the class driver (`usbccid`) takes it |
| macOS | nothing: the built-in CCID driver takes it |
| Linux | `pcscd` only drives readers listed in libccid, so add this one once (below) |

On Linux, edit `/usr/lib/pcsc/drivers/ifd-ccid.bundle/Contents/Info.plist` (the path differs a
little between distributions) as root. Add one line to each of three lists, at the end of each
list, so that the three entries are at the same position:

```
ifdVendorID        <string>0x0483</string>
ifdProductID       <string>0x5742</string>
ifdFriendlyName    <string>Galtzagorriak MINIX reader</string>
```

Then `sudo systemctl restart pcscd`; `pcsc_scan` shows the reader and the card. An update of
libccid overwrites the file, so the lines have to be added again then.

### What works

Only **NFC-A** cards (ISO 14443-A): MIFARE, Ultralight/NTAG and 14443-4 smart cards. FeliCa,
ISO 14443-B and ISO 15693 are not offered yet.

| Command | Meaning |
|---|---|
| `FF CA 00 00 00` | the card's UID |
| `FF CA 01 00 00` | the ATS (14443-4 cards) |
| `FF B0 00 PP 10` | read: 4 pages of an Ultralight/NTAG from page `PP`, or block `PP` of a MIFARE Classic |
| `FF D6 00 PP 04 ..` | write an Ultralight/NTAG page (pages 0-2 never) |
| `FF D6 00 BB 10 ..` | write a MIFARE Classic block (never block 0, nor a trailer with broken access bits) |
| `FF 82 00 0S 06 ..` | load a MIFARE key into slot `S` (0 or 1), forgotten when the reader stops |
| `FF 86 00 00 05 01 00 BB 60 0S` | authenticate block `BB` with key A (`61`: key B) from slot `S` |
| anything else | goes to a 14443-4 card as it is (short APDUs: up to 255 bytes of data) |

A write is refused (`69 86`) unless **PC may write cards** is on. That switch does not touch what
a 14443-4 card does with its own commands.

## Keyboard wedge

**Type RFID tags** reads 125 kHz tags; **Type NFC card IDs** types the UID of 13.56 MHz cards.
**Typed as**: *Hex* types all the data bytes (`0102A3B4C5`); *Decimal* the last four bytes as ten
digits, as most office readers do. A tag is typed once; take it away and hold it again to repeat.

**Type iButton keys** reads Dallas, Cyfral and Metakom keys on the pad at the top edge (or wired
to pin 17, data, and pin 18, GND, as in [iButton](ibutton.md#hookup)). *Hex* types the number as
the iButton app shows it: a Dallas key is 16 digits, family code first and CRC last (the lid of a
key prints it the other way round). *Decimal* types ten digits: for a Dallas key the low 32 bits
of its serial number. A 1-Wire thermometer is not typed.

The Flipper stays a normal USB device meanwhile (console, keyboard), and if a computer is
listening over Bluetooth the number goes there instead. The keys are those of a US keyboard
layout: on a computer set to a layout with other digit keys (French AZERTY, for one), the digits
come out wrong.

RFID and NFC share a path inside the Flipper, so only one of them runs at a time, and not while
the **RFID** or **NFC** app is reading.

## From the shell

```
usbreader card [-w]          # the smart card reader, -w: may write
usbreader keys [-n|-i] [-d]  # the wedge; -n NFC cards, -i iButton keys, -d decimal
usbreader off                # stop a card reader that runs
usbreader status
```

Only root and the group `gui` may use it. On the USB console `card` takes the console away with
it; put `&` after it there.

## For developers

The kernel only enumerates as a CCID device and moves packets over `/dev/mtpline`; slot changes
are event frames, sent on the interrupt endpoint. CCID and the card commands are
`flipper/cmds/ccid.c` over libnfc: `make -C flipper/tests/nfc ccidtest`, and in QEMU
`flipper/tools/readertest.py`.
