# The card: Rescue and an encrypted /home

**Status:** the user-space half is built; the key layer in the kernel (the local agent's part,
#584) is not there yet, so until it is, a new card gets a plain `/home` and everything below
about keys applies from that day.

## What the first start makes

The first start (`/etc/setup`) divides the SD card:

| Device | Mount | What it is |
|---|---|---|
| `/dev/hd2` | `/usr` | programs and packages, 2 GB |
| `/dev/hd3a` | (swap) | swap, see [Swap](swap.md) |
| `/dev/hd3d` | `/rescue` | **Rescue**, 32 MB, **never encrypted**: it works with `/home` locked |
| `/dev/hd4` | `/home` | your files; MINIX V3, 4 KB zones, one inode per 256 KB |

Updates never touch `/home`.

## The key

With the key layer the first start makes a random key for `/home`; every sector of it is
encrypted. The Flipper makes a **passphrase** (12 to 24 characters, each one on the on-screen
keyboard, no quotes) and shows it once, in groups, on the screen and the console. Write it on
paper. It is stored nowhere. A **key backup** (`/rescue/home.gzkey`, 68 bytes: the key wrapped
with the passphrase) is put in Rescue; copy it to your computer over USB (Rescue is the second
storage of [Files to a PC](usb-files.md)). Without the passphrase and the backup a card whose
radio stack was updated, or a replaced Flipper, cannot open `/home`.

## /home locked

If the key is not there at start, the screen says **/home locked** and nothing reads or writes
the partition (no check, no repair, no mount, no swap; the log says "locked", not "corrupt").
The menu:

- **Unlock with the key file:** the file in Rescue, the passphrase typed on the keyboard (or a
  line on the console). A wrong passphrase, or the key of another card, is refused and nothing
  changes. After success the key file is wiped from Rescue.
- **USB files:** copy the key file into Rescue from your computer first.
- **Format the card:** a new `/home` and a new key; **all your files are lost**. Asked twice.
- **Continue without /home.**

`dckey state /dev/hd4` tells plain, locked or open; `dckey gen` prints a passphrase;
`dckey check FILE` tells if FILE is a key backup.

## Before you rewrite the card

"Format the card" loses everything on `/home`. A rewrite of the SD card keeps it when this
Flipper still has its key, and keeps Rescue with the key backup (#606: before, the first start
made a new key over it, which was refused, and set up Rescue again, without the backup); on
another Flipper the card's `/home` comes up locked, with the menu above. For an empty `/home`
after a rewrite, use `sh /etc/setup -F` (Format the card) as root. Copy off first anyway (over
USB, see [Files to a PC](usb-files.md)): your files under `/home/flipper`, the key backup
`/rescue/home.gzkey` with its passphrase, and your settings that live outside `/home`:
`/etc/ble.conf` (Bluetooth) and `/var/timers` (alarms and reminders).
