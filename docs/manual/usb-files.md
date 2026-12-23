# Files to a PC over USB (MTP)

Plug the Flipper into a Windows or Linux computer, type `usbfiles on`, and its files show up the
way a phone's do:
as a portable device, with folders you can drag files into and out of. Nothing is installed on
the computer: Windows 10/11 and Linux (GNOME Files, KDE Dolphin, anything on libmtp) have the
driver built in. This is MTP, the Media Transfer Protocol (spec R10.4).

| Part | What | State |
|---|---|---|
| `mtpd` | the MTP server: the protocol, the files, the checks | **done** (T29a), tested on the PC and in QEMU |
| The USB side | the MTP interface next to the USB console and keyboard, **on demand** (`usbfiles`), `devd` starting `mtpd` | **done** (T29b, #572); tried on Linux (KDE Dolphin, GNOME/gvfs); Windows not yet tried |

## How it looks

**Windows:** in Explorer, under **This PC**, a device named after the Flipper (its host name)
appears with one storage, **SD card**. Open it like a folder: copy files in and out, make
folders, rename (F2) and delete. No driver, no `.inf`, no extra software.

**Linux:** GNOME Files and KDE Dolphin show the Flipper in the side bar (gvfs/KIO over libmtp);
`mtp-detect` and `jmtpfs` work too. The device's files are not a disk (`mount` is not used), so
nothing has to be "ejected"; unplug when the copy is done.

## What the computer sees

- One storage: **`/home/flipper`** on the SD card, the same tree as `/ext` (your apps' data,
  Sub-GHz files, Bad USB scripts, ...). Nothing outside it: not `/etc`, not `/bin`, not other
  users' homes.
- A second storage, **Rescue** (`/rescue`, plain, 31 MB): the key backup of an encrypted
  `/home` and what you copy there; see [Rescue and an encrypted /home](encrypted-home.md).
  With `/home` locked, only Rescue is offered.
- Folders and plain files only. Device files and FIFOs are not shown.
- Files you copy in belong to the owner of `/home/flipper`; on a card where that is root and
  the group may write (`root:gui`, the usual case), to **nobody** in that group (`nobody:gui`),
  as the apps' own files do. `mtpd` never runs as root. So you can write where the apps' group
  may (the top level, `nfc`, `subghz`, `ibutton`, ...), and what is private stays closed: the
  copy into `u2f` (mode 700) is refused.
- A file name the SD card cannot hold is refused with an error on the computer, never cut short.
  On the MINIX V2 file system that is **14 characters**; with the bigger `/home` of spec O
  (MINIX V3, **(planned, T27)**) **60 characters**, for example
  `galtzagorriak_etxeko_atea_irekitzeko_urruneko_agintea.sub`. Names with `/`, control
  characters, `.` or `..` are refused too.
- Files up to 4 GiB − 1 byte.
- Dates are sent in UTC (the Flipper's clock); the computer shows them in its own time zone.
- Free space: shown once the free-space counters of spec O.5 exist **(planned, T27)**; until then
  the storage reports "unknown" and Windows shows no bar.

The `/home` file system **stays mounted** while the cable is in: MTP works file by file, so apps,
the alarm and the shell keep running and see the files at once.

## An example: a Sub-GHz file

Copy `etxea.sub` (a Sub-GHz key file, made on the stock firmware or on another Flipper) from
the computer into the **SD card → subghz** folder. On the Flipper it is then
`/ext/subghz/etxea.sub`:

```
$ cat /ext/subghz/etxea.sub
Filetype: Flipper SubGhz Key File
Version: 1
Frequency: 433920000
...
```

The other way round works the same: a file you saved on the Flipper appears on the computer
within a few seconds (the Flipper tells it the storage changed, at most once every 2 s).

## What runs, and when

`mtpd` is not running while the cable is out, or while the computer does not ask for files: a
charger, a terminal program or a keyboard-only use cost nothing. A small program, `devd`
(started by `/etc/rc`, about 1 KB, no timer, so it never wakes the processor), sleeps until the
computer's first MTP words arrive, then starts `mtpd` and waits for it. When the cable is
pulled, the USB bus is reset or the computer suspends, `mtpd` is told the computer is gone: a
file being received is removed, `mtpd` ends and its 8 KB come back. Plug the cable in again
and the next request starts it again, with no action on the Flipper.

If Explorer shows the Flipper as an unknown device or a "USB Composite Device" without a
storage, unplug it and plug it in again once: Windows asks the device which driver to use
(the Microsoft OS descriptor, compatible ID `MTP`) the first time it sees it.

## Pulling the cable, cancelling

If the cable comes out (or you press Cancel on the computer) in the middle of a copy **to** the
Flipper, the half-written file is removed: you never find a cut-off file later. `mtpd` ends when
the cable goes and leaves no memory behind (about 7.4 KB while it runs, 0 otherwise).

A copy **from** the Flipper that is cut off ends at once too: `mtpd` stops sending as soon as the
computer is gone, and nothing of the old copy reaches the next connection. Plug the cable in
again, wait a few seconds and open the Flipper as usual.

## On demand: `usbfiles`

The Flipper starts **without** the MTP interface, so a computer shows no "new device" every
time you plug it in (or the Flipper restarts). As root on the console:

```
usbfiles on        # the computer sees the files (the USB console drops for a moment)
usbfiles off       # gone again, the same way
usbfiles status
```

To have it from every start, put `files=yes` in `/etc/usb.conf`: `/etc/rc` runs `usbfiles boot`.

On the Flipper itself: launcher, **SETTINGS** page, **USB files**, row **Files**: `off`, `on`
(now, until the next start) or `always` (also from every start; it writes `/etc/usb.conf`).
The change happens when you leave the screen with Back: the USB console drops for a moment.

On KDE the KIO MTP service takes the device as soon as it appears; another MTP tool (gvfs,
`mtp-detect`) running at the same time then finds it busy.

## Turning it off

- Settings, USB files, `off`; or `usbfiles off`. Without `files=yes` in `/etc/usb.conf` (the
  default) it is off at every start.
- While the desktop's PIN lock is on, the computer sees no storage, and it appears when you
  unlock, without replugging **(planned: the PIN lock does not exist yet)**.

## For developers: `mtpd` without USB

`mtpd` speaks MTP on any byte stream, framed as described in `man 8 mtpd`. On the PC:

```
make -C flipper/mtpd test          # tools/mtphost.py against mtpd on a pipe
make -C flipper/mtpd fuzz          # the container parser under libFuzzer
```

In QEMU, `/dev/mtpline` (minor 21 of major 6) is the second serial line; `make INIT=m2 minix-run` puts
`tools/mtphost.py` on it and the M2 test checks the result.

## If a computer cannot open MTP

`mtpd` writes a line into `/var/log/messages` when it starts and when it ends (`mtpd: started`,
`mtpd: ended: the host went`, or the reason it stopped: `cannot open the line`, `no storage root`).
If a computer says it cannot open the device, read the end of the log (`tail /var/log/messages`, or from
the card): a `started` with no `ended` means the session is still open on the Flipper's side; no
`started` at all means `devd` never saw the computer speak. Switching `usbfiles` off and on, or restarting
the Flipper, then makes a new session. Please report what the log shows (issue #593).

