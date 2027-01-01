# The Flipper as a USB drive (an image file)

Put a disk image or a CD image on the SD card, start **USB drive** on the Flipper, and the computer
on the cable sees an ordinary USB stick or a USB CD-ROM drive holding it. Nothing is installed on
the computer, and its BIOS can boot from it (spec R10.3).

It needs base 9.7 (a new `minix-base.bin`). Tried on a Flipper as a disk on a Linux computer;
a CD-ROM, starting a PC from it and Windows were **not tried yet**.

## On the Flipper

1. Copy the image to `/home/flipper/images` (with [USB files](usb-files.md), or on the card).
2. Start **USB drive** in the launcher.
3. **Image**: choose the file.
4. **Show as**: *By name* makes a name ending in `.iso` a CD-ROM and anything else a disk;
   *Disk* and *CD-ROM* say otherwise. A Linux installer's `.iso` often boots better as a *Disk*
   (the "hybrid" images meant to be written to a USB stick).
5. **Read-only**: on by default. Off, the computer can write into the image file (a disk only).
6. **Start**. **Back** stops.

The window says what happens: `Waiting for the computer`, `The computer reads it`,
`Ejected by the computer`, `The computer is gone`.

## What changes while it runs

- The Flipper is a mass storage device **and nothing else**: the USB console, the keyboard, mouse
  and game pad, and USB files are gone until it stops. That is what a BIOS wants.
- Eject it on the computer before pulling the cable if it was writable.
- The computer reads the *image*, never the card's own file systems. It cannot grow the image.
- The speed is that of USB full speed and of the card: about 280 KB a second, measured on Linux
  (2026-12-30). A small rescue or firmware image is comfortable; a DVD is not.

## Making an image

On a Linux computer, a 16 MB stick with a FAT file system:

```
$ truncate -s 16M stick.img
$ mkfs.vfat stick.img
$ sudo mount -o loop stick.img /mnt    # copy files in, then
$ sudo umount /mnt
```

Copy `stick.img` to `/home/flipper/images`.

## From the shell

```
usbdrive [-w] [-c | -d] FILE    # until the computer ejects it or ^C
usbdrive off                    # stop one that runs
usbdrive status
```

`-w` writable, `-c` a CD-ROM, `-d` a disk. Only root and the group `gui` may use it, and the
file is opened with your own rights. On the USB console the command takes the console away with
it; put `&` after it there. It then ends when the computer ejects the drive, or a minute after
the computer is gone.

## For developers

The kernel only enumerates as mass storage (`0483:5720`, class 08/06/50) and moves packets over
`/dev/mtpline`, in the same framing as `mtpd`'s. The protocol (Bulk-Only Transport and SCSI) is
`flipper/cmds/msc.c`: `make -C flipper/tests/host run-msctest run-usbtest`, and end to end in
QEMU `flipper/tools/drivetest.py`.
