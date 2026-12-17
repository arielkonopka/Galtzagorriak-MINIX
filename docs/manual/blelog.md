# BLE survey logger (`blelog`)

`blelog` listens to every Bluetooth Low Energy advertisement the Flipper hears and writes it to a
file on the card, in one documented format (**BLS1**), for a PC tool, a viewer on the Flipper later
and the little galtzagorri's "compare the Bluetooth devices around" task. It never pairs and never
connects. It needs Bluetooth on (Settings > Bluetooth, or `ble up`) and root (`su`), and it must not
run together with `blehid`.

    blelog                     10 minutes, into /home/flipper/ble/B001.bls (the lowest free number)
    blelog -n 3600 walk.bls    an hour, into walk.bls (it must not exist yet)
    blelog -n 0                until you kill it (the data are on the card within 5 seconds)

The card is written in few, buffered pieces: a 512-byte buffer is written when it is nearly full and
every 5 seconds, so a pulled card or a power cut loses at most the last 5 seconds and the file stays
readable up to its last whole record. Nothing is written to flash.

**Levels.** The header says how the log was made: 0 passive listening (nothing is transmitted), 1
active scan (the controller asks for scan responses, which are logged too), 2 a GATT service listing
(connects, never pairs; off by default). `blelog` writes level 1 for now, because the scan on the
Bluetooth processor is ST's general discovery, the same one *BLE Devices* uses. A truly passive scan
and the service listing come later, each only on request.

## The file format BLS1

Everything is little endian.

| Part | Bytes | Content |
|---|---|---|
| Header | 16 | `BLS1`, version (1), level, 0 (2 bytes), start time (Unix seconds, 4 bytes), 0 (4 bytes) |
| Record | 2 + n | tag (1 byte), n (1 byte), n bytes of payload |

A reader skips a tag it does not know by its length.

| Tag | Name | Payload |
|---|---|---|
| 1 | ADV | time in ms since the start (4), event type (1: 0 ADV_IND, 1 ADV_DIRECT_IND, 2 ADV_SCAN_IND, 3 ADV_NONCONN_IND, 4 SCAN_RSP), address type (1: 0 public, 1 random), address (6, as on the air: the last byte is printed first), RSSI in dBm (1, signed), the advertising data (0 to 31 bytes of AD structures) |
| 2 | SVC | level 2: time (4), address type (1), address (6), then service UUIDs, each a length (2 or 16) and the bytes |
| 3 | NOTE | time in ms (4), text (`start`, `stop`) |

## On the PC

`flipper/tools/blelog.py FILE.bls` lists the devices (reports, first and last seen, weakest,
average and strongest signal, name); `--csv` prints every report; `--notes` the start and stop
notes. Copy the file from the card with MTP (`usbfiles`) or the card reader.

Not tested on the device yet: how many reports per second a crowded place gives and what the
card does with them.
