# Installing Galtzagorriak MINIX on a Flipper Zero

This chapter of the manual explains how to put Galtzagorriak MINIX on a Flipper Zero as it
works **today** (main branch, version 0.1.x), how to update it, and how to go back to the stock
firmware. Steps marked **(planned)** do not exist yet; they are listed so you know what is coming.

Galtzagorriak MINIX **replaces** the Flipper firmware. It does not run next to it. MINIX has its own
apps for Sub-GHz, NFC, RFID, iButton, infrared and Bluetooth; the stock firmware's apps (`.fap`
files) and the official mobile app do not work with it. You can always return to the stock
firmware (section 8).

## 1. What you need

Hardware:

- A Flipper Zero.
- A microSD card of **4 GB or more** (the card that came with the Flipper is fine). The card
  is **erased**. MINIX uses at most the first 4 GB of it; a bigger card works, but the space
  after 4 GB stays unused (MINIX 2.0 addresses disk partitions with 32-bit byte offsets).
- A USB-C data cable and a PC.
- A microSD card reader for the PC.

PC, tested on Linux (Debian/Ubuntu). macOS should work the same way but is untested. On
Windows, use WSL or a Linux machine: `flsend` (section 7) needs a POSIX serial port.

| Package (Debian/Ubuntu) | Needed for |
|---|---|
| `gcc-arm-none-eabi`, `make`, `git` | building the system (not needed if you download the images) |
| `python3`, `python3-pil`, `xfonts-base` | the build tools; Pillow draws the icons of the packages, and `make splash` (the boot screen, only after a change of its picture) needs it and the X11 6x10 font |
| `dfu-util` | writing the firmware into the Flipper's flash |
| a serial terminal (`screen`, `picocom`, `minicom`) | logging in over USB |
| `qemu-system-arm` (optional) | trying the system on the PC without a Flipper |

    sudo apt install gcc-arm-none-eabi make git python3 python3-pil xfonts-base \
                     dfu-util screen qemu-system-arm

Your user must be allowed to open the Flipper's serial port (`/dev/ttyACM0`): add it to the
group `dialout` (`sudo usermod -aG dialout $USER`, then log in again). `dfu-util` needs access
to the USB device 0483:df11 (ST's DFU loader); if you have no udev rule for it (qFlipper installs
one), run the flash command with `sudo`.

## 2. Getting the images

### Downloading the images

GitHub builds the images for every change (workflow `build`, `.github/workflows/build.yml`):

- **A release** (tag `vX.Y.Z`): open *Releases* on the GitHub page of the project; the release
  has the files of the table below attached, with `SHA256SUMS`. Releases made before the
  workflow existed (v0.1.0) have no files.
- **The newest main branch**: open *Actions* → *build*, choose the newest green run on `main`,
  and download the artifact `galtzagorriak-flipper-...` at the bottom of the page (a zip; you
  must be logged in to GitHub). Artifacts are kept for 30 days.

Check the files after unpacking: `sha256sum -c SHA256SUMS`.

### Building them yourself

    git clone https://github.com/arielkonopka/Galtzagorriak-MINIX.git
    cd Galtzagorriak-MINIX/flipper
    make BOARD=flipper minix card base-flash base

This takes a minute or two and writes, under `build/flipper/minix/` (the downloads hold the
same files, without the directories):

| File | Size (approx.) | What it is |
|---|---|---|
| `card.img` | 7.3 MB | SD card image: partition table + the 32 MB root file system |
| `minix-base.bin` | 696 KB | **the firmware to flash**: kernel and servers, the shared C library, the programs used at boot (shell, launcher, login, ...), the radio's `subghz`, `rfid`, `nfc`, `alarm`, `remind` and `timed`, and the default settings (`/rom`) |
| `minix.bin` | 276 KB | the kernel, the servers and the shared C library only, without the programs in flash and without `/rom`; for developers |
| `pkgs/base_X.Y.tar` | 1.3 MB | the system programs as a package, for updating a card that is already in use (section 7) |
| `pkgs/hello_1.0.tar` | 10 KB | an example app package |

The programs in `minix-base.bin` run in place from flash, found at boot by the hash of their text
(`pkg bind /bin /usr/bin /usr/lib`): the boot set, then `subghz`, `alarm`, `remind` and `timed`, which
come from their packages, and `nfc` (the user's decision, 2026-12-02: from RAM `nfc`
left 34 KB free while it ran, from flash 68 KB). `infrared` was in this set until 2026-12-28; it runs from the card
again, to leave more of the flash free (the user's decision), and its 25 KB of code take RAM while it runs.
The build stops if the set would not fit the 384 KB that the flash has for
programs with the full BLE stack (348 KB are used, 2026-12-28: the four largest are built with link-time optimisation, and the built-in
programs lie one right after the other instead of each from its own 4 KB page. So `pkg flash` has at least 36 KB of room;
for more, take one out with `pkg unflash`; `free -v` shows the numbers. A built-in program taken out frees only
the pages it has to itself: the page it shares with a neighbour stays used. What `pkg flash` adds starts on a page
of its own, as before).
Everything else runs from the card, with its code in RAM (see "Programs in flash and in RAM" in
section 7).

Always use `card.img`, `minix-base.bin` and `base_X.Y.tar` **from the same build**. The
programs on the card use the C library in the flashed image (one copy for all of them), and they
run only with the library of their own build: with another one every program, the shell
included, fails to start ("cannot execute"). `pkg` refuses such a package ("pkg: base needs
shared libc ..., this system has ..."; the same for the GUI apps' library, "needs shared
libfuri ..."), and `free -v` shows both libraries (`shared libc:`, `shared libfuri:`) and their ids.

**A download and your own build are two different builds**, even from the same commit: the
library's id is a checksum of the compiled code, so it changes with the compiler. The images on
GitHub are built with Ubuntu 24.04's GCC; a build on your computer (or on another computer with
another GCC version) has another id. Pick one source and stay with it. Switching sources means
writing a new card. That keeps an encrypted `/home` the Flipper still has the key of, and erases a
plain one; back it up first either way (section 7, *Backing up your files*).

**(planned)** Signed release images (spec R17.2) and a stock-updater package (`.fuf`) that the
stock firmware or qFlipper can install from the SD card without `dfu-util` (spec R17.3).

### Trying it without a Flipper

The same system runs in QEMU (a Cortex-M4 board), with the SD card as a file:

    make minix disk        # BOARD=qemu is the default
    make minix-run         # set root's password at the first boot; the session ends after 60 s

## 3. Before you start: back up the stock SD card

The stock firmware keeps your data on the SD card: saved Sub-GHz, NFC, RFID, IR and iButton
files, BadUSB scripts, app data, and in `/ext/.int` its internal settings. Writing the MINIX card
image **erases all of it**. Copy the whole card to the PC first (for example with qFlipper's
file manager, or by copying the card's files in a card reader), or use a second card for MINIX.

Nothing else from the stock firmware is lost: MINIX never changes the option bytes, never touches
the Bluetooth radio stack (CPU2), and leaves the OTP area alone.

## 4. Writing the SD card

Put the card into the PC's card reader and find its device name (`lsblk`; for example `/dev/sdb`
or `/dev/mmcblk0`). **Check it twice: `dd` overwrites whatever device you give it.** Unmount the
card if the desktop mounted it, then write the image to the **whole card**, not to a partition:

    sudo dd if=build/flipper/minix/card.img of=/dev/sdX bs=1M conv=fsync

Put the card back into the Flipper.

## 5. Flashing the firmware

1. Connect the Flipper to the PC by USB.
2. Put it into **DFU mode**: hold **Left + Back** until the Flipper resets, then release **Back**
   and keep holding **Left**. On the PC, `dfu-util -l` now lists ST's DFU loader (USB id
   0483:df11). This works from the stock firmware and from any MINIX image. With MINIX (base
   7.13 or later) the screen says **Galtzagorria** and **updating...** while it waits in DFU
   mode, whichever way it got there (before base 7.77 it said Galtzagorriak); the stock
   firmware shows its own DFU screen.
3. Write the firmware:

       dfu-util -a 0 -s 0x08000000:leave -D build/flipper/minix/minix-base.bin

   (`make BOARD=flipper minix-flash` does the same with the bare `minix.bin`.)
   When `dfu-util` finishes, the Flipper starts MINIX by itself. `dfu-util` may end with
   "Error during download get_status" (exit code 74) even though the flash worked: the chip
   restarts before it answers the last request. If `File downloaded successfully` is printed
   above it, all is well.

If the Flipper does not reach DFU mode with Left + Back (for example a broken image that crashes
very early), use the hardware combination: hold **Left + Back + OK**, release **Back** and
**Left**, keep holding **OK**.

## 6. First boot

The LCD shows the Galtzagorriak boot screen and the boot messages. On a fresh card,
`/etc/setup` then prepares the rest of the card. This happens once and takes a minute or two:

1. It adds three partitions after the root file system, each starting on a 4 MiB boundary
   (the card's usual erase unit), and **reboots by itself**:

   | Partition | Mounted on | Size | Use |
   |---|---|---|---|
   | `/dev/hd1` | `/` | 32 MB | the system, `/etc` settings |
   | `/dev/hd2` | `/usr` | 2 GB | programs and packages |
   | `/dev/hd3` | (swap) | see below | swap for idle programs, off by default ([Swap](swap.md)) |
   | `/dev/hd4` | `/home` | the rest | your files, MINIX V3 |

   On a card below 8 GB swap is 64 MB, right after `/usr`, and `/home` takes the rest. On an
   8 GB or larger card swap sits **at the end of the card** and takes half of the space after
   `/usr`, at most 4 GiB − 1 MiB; `/home` lies between `/usr` and swap. `/home` is a MINIX V3
   file system (names up to 60 characters, larger than 4 GB), and its block map already has
   room up to the end of the card, so it can later take swap's space too (`setup -H`, see
   [The SD card](sdcard.md#converting-home-to-minix-v3-setup--h)). Before this version `/home`
   was MINIX V2, at most 4 GB.

   On a card of **32 GB or more** swap is larger: `/dev/hd3` at the end of the card holds four
   swap subpartitions `/dev/hd3a` to `/dev/hd3d` of 4 GiB − 1 MiB each (about 16 GiB), and
   `/home` again takes all the space between `/usr` and swap: on a 128 GB card (about 117 GiB) about 99 GiB.
   Programs swap to `/dev/hd3a`; the [memory blocks](blocks.md) of apps use all four.

2. After the reboot it shows "Preparing the card..." and tells the card that `/usr`, swap and
   `/home` are empty (`erase`, see [Swap](swap.md)): a card that was full before, from a camera
   or a phone, then has its whole free pool for wear levelling. **(planned on the Flipper,
   T18b)**: until the SD driver can erase, setup says "this card or driver cannot erase, going
   on" and goes on. Then it makes the file systems on `/usr` and `/home` and continues booting.
   Then `/etc/rc` binds the programs in flash (`pkg bind`, about 2 s the first time) and starts
   the launcher. The boot never waits for the console, so a Flipper with no USB host comes up as
   usual.
3. **The first boot makes a random root password** (8 characters from letters, digits and
   `! . , ; : @ # $ % ^ & *`). It is shown **once**, on the Flipper's screen and on the console,
   before the screen with the `/home` passphrase: write it down, then press OK. It is stored
   nowhere, only its hash is kept on the card in `/etc/shadow`. Change it any time with `passwd`
   (log in as root, type `passwd`). A card whose `/home` and Rescue were kept (written again over
   an encrypted `/home`) keeps its old password.
   An older card whose root has no password: the console asks for one
   **before its first login prompt**, as below. The console asks for one **before its first login
   prompt**: connect USB, open the serial port (see *Logging in* below), and you see
   "root has no password yet. Press Enter to set one." Press Enter and type the password twice.
   It is kept in `/etc/shadow`, readable only by root; `/etc/passwd` holds `##root` in its
   place. Until it is set, `login` lets nobody in. The same happens after updating an older card
   whose root had no password.

Do not unplug or reset the Flipper during these steps. If one fails, the boot continues without
`/usr` and `/home` and says so on the console; rewrite the card (section 4) and start again.

Once booted, the LCD shows the **launcher**: Up/Down select an app, OK starts it, Back leaves it.
An app that does not react to Back can still be closed: **hold Back for a second**. The app is
asked to end (SIGTERM), and stopped for good 3 seconds later if it has not. While an app runs it
owns the screen and the buttons; other programs cannot draw over it.
The launcher is a small desktop with three pages side by side, SETTINGS, APPS and HOME;
a short Left or Right moves between them. [The launcher](launcher.md) describes it in full.
Among the apps is *Console* (the system console on the LCD, 31x10 characters in a frame; it shows
what the USB console prints from the moment you open it, and says "USB console: waiting for
text" until then). *About*, on the SETTINGS page, shows the system version (e.g. `Galtzagorriak 0.1.1`), the MINIX version it is
based on, the machine and ABI number, the host name and the uptime; `uname -a` and `ver` print
the same on the console. After 5 minutes without a key the backlight fades out; the next key only turns it on.

### Logging in

Connect the Flipper by USB and open its serial port; the speed setting does not matter for USB:

    screen /dev/ttyACM0

`picocom /dev/ttyACM0` and `minicom -D /dev/ttyACM0` work as well, with their default settings:
the console ends each line with CR LF itself (output post-processing `OPOST`/`ONLCR`, as on any
Unix terminal; `stty -opost` switches it off, full-screen programs and file transfer do so on
their own). Do not turn on "add carriage return" in the terminal program, or you get blank lines.

Press Enter, and log in as **root** with the password set at the first boot. `passwd` changes
it. A wrong password is refused after 2 seconds, to make guessing slow.

The keys are those of a Linux terminal: **Ctrl-C** stops the running command, **Backspace**
rubs out a character (whether the terminal sends DEL or Ctrl-H), **Ctrl-U** clears the line,
**Ctrl-D** at the start of a line ends the input, Ctrl-\\ quits with a core dump. (MINIX 2.0
used DEL to stop a command, which is what Backspace sends today; `stty erase ^H intr ^?` brings
that back for the session.)

To see on the Flipper when the computer talks to it (handy when a script drives it, or to tell a
slow command from a dead cable), let the status LED flash with the USB console's traffic:

    echo console cyan >/dev/led     # any colour; on until "echo off >/dev/led" or a reboot

Each burst of traffic, in either direction, gives a short flash; no traffic, no light. Add the
line to `/etc/rc.conf` to have it at every boot. Details: [Devices](devices.md), the status LED.

The serial pins 13 (TX) and 14 (RX) on the GPIO header also carry the console, at 115200 8N1.
Useful first commands: `ver` (version, build and the cause of the last reset), `df`, `free`,
`pkg list`.

**The clock keeps UTC.** Local time comes from the time zone in `/etc/TZ`, a POSIX rule; choose
it on the launcher under SETTINGS > Time (see [The launcher](launcher.md)), or write it yourself,
for example for Central Europe:

    # Europe/Warsaw
    CET-1CEST,M3.5.0,M10.5.0/3

INIT gives it as `TZ` to everything it starts, and `/etc/profile` reads it for login shells. A
`TZ` set in `~/.profile` still wins for that user. Without `/etc/TZ` the time shown is UTC.
`date` prints local time, `date -u` UTC. To set the clock (as root; or on SETTINGS > Time): `date MMDDYYhhmm` takes local time, `date -u MMDDYYhhmm` or a trailing `Z` UTC
(`date 0119380314Z`: 2038-01-19 03:14 UTC); `MMDDCCYYhhmmss` gives the century too. Programs
use 64-bit times, so nothing breaks in 2038; files keep times from 1970 to 2106-02-07.

In `/tmp` and `/usr/tmp` (sticky directories, mode 1777) everybody may create files, but only a
file's owner (or root) may delete or rename it.
A hard link (`ln`) to a file of another user needs read and write permission on that file; without
it `ln` says `Not owner`. Root may link anything. (A link to a file one may not write was a way to
make a program of its owner write into it under another name.)

The first start (`/etc/setup`) makes a random root password and shows it once, and sets up the
encrypted `/home` (see [Rescue and an encrypted /home](encrypted-home.md)). **(planned)** A fuller
first-boot wizard on the LCD that also asks for hostname, region, date, time zone and location (spec
Phase 18b). Until then the clock starts from whatever the RTC holds; after the stock firmware that is your **local** time,
but MINIX reads it as UTC: set it once with `date -u ...Z`.

## 7. Installing apps and updating the system

Packages (`name_version.tar`) are sent from the PC over the USB console:

1. Log in as root on the console and leave it at the shell prompt.
2. **Close the terminal program** on the PC (it must not hold the port).
3. On the PC: `flipper/tools/flsend build/flipper/minix/pkgs/hello_1.0.tar`
   (`-p /dev/ttyACMn` for another port). `flsend` types `pkg get` on the Flipper, sends each
   file with a CRC check and resends damaged ones. About 100 KB/s.

On the Flipper: `pkg list`, `pkg info NAME`, `pkg files NAME`, `pkg remove NAME`.

`pkg` receives into `/usr/var/pkg/in` and unpacks in `/usr/var/pkg/tmp`, both root's only (it
refuses to use them otherwise), and installs only the packages received in that run. It checks a
package before unpacking anything and refuses it, with the reason, if a member has an absolute
path, a `..` component, a name too long for `tar`, or is a link or device; package names and
`Depends:` names are 1–32 letters, digits and `._+-`. `pkg remove` deletes only the files the
package installed.

A package is installed only when its setup script (`postinst`) ran and ended without an error.
The base package's `postinst` repairs a card made earlier: it adds the lines that `/etc/rc` and
`/etc/apps` lack (`pkg bind /bin`, the `/rom` mount, `settings apply`, Card detect), each with
`sed` and a new file moved over the old one, and says `base: ...` for each repair it made.
Otherwise `pkg` says why and exits 1: `pkg: NAME: postinst cannot start: REASON` (for example when
there is no room in RAM, even after waiting 10 s) or `pkg: NAME: postinst failed: exit N` (128 + the signal number if it was killed). Then
`pkg: NAME VERSION is not set up: pkg install FILE again`: the files are in place, and the same
command runs the script again. When RAM is short for a moment, `pkg` and the shell wait and try
again (1 s apart, up to 10 s) before they give up. While a subshell of yours runs in the
background (for example `( ... ) &`), the shell cannot wait this way: it says
`NAME: no memory to start it` at once; run the command again a moment later.

### Programs in flash and in RAM

A program runs in one of two ways:

- **From internal flash**, in place: only its data takes RAM, every copy of it shares the code, it
  starts without reading the card, and it can be swapped and parked. These are the programs built
  into the firmware (`minix-base.bin`: the shell, the launcher, `fsck`, `subghz`, `rfid`, `nfc`, `alarm`,
  `remind`, `timed`, ...) and the ones root puts there: `pkg flash /usr/bin/NAME` (and
  `pkg unflash` to take one out), or a package installed with `pkg install --flash`.
- **From RAM**: everything else. Its code is read from the card each time it starts and takes RAM
  as long as it runs, once per running copy. It cannot be swapped or parked, and it does not start
  when the card is out.

The internal flash is written **only when you install something** (`pkg flash`,
`pkg install --flash`, an update). Nothing writes it while the system runs: the run-time text
cache, which used to copy a program into flash by itself after its third run, is gone (the
user's decision, 2026-12-02: no needless writes to a memory that cannot be replaced). So a program
you use often no longer gets faster by itself: if you want it in flash, say so with `pkg flash`.

**What stays in flash: `/etc/flashset`.** The file lists the programs wanted in flash, one path
a line, in the order they were asked for. `pkg flash` and a package that asks for flash add a
line, `pkg unflash` and `pkg remove` take it out; you can also edit it (`mined /etc/flashset`).
After an update or a new system image the flash holds only the built-in set again, so `/etc/rc`
runs `pkg flashset` at every start: it puts the listed programs back, those that are missing.
A program that is there costs one question and no write, so a normal start writes nothing. If
the room runs out, the ones lower in the list run from RAM and the console says which.

**What a package says.** A package tells `pkg` where its programs run with one line of its
control file:

| `Flash:` | Meaning |
|---|---|
| `required` | It cannot run from RAM (`subghz`: 149 KB of code). `pkg install` first checks that it fits and refuses if not: `needs N KB of flash, M KB are free`. Make room with `pkg unflash` and install again. |
| `preferred` (or `yes`) | Into flash if there is room, else it runs from RAM. |
| `no` | Never into flash, also not when an older version was there. |
| (no line) | From RAM; an upgrade of a program that was in flash stays in flash. |

`free -v` shows how much room is left (`installed programs: N, used of total KB`), and so does
Info > FLASH. `pkg budget` still answers, with the number of pages installs have erased; the daily
budget it used to set is gone, and `fcache_budget=` in an old `/etc/rc.conf` is ignored.

What changes in daily use: a large program that is not in flash (`mined`, `settings`)
takes 20 to 36 KB more RAM while it runs. With the alarm, the reminders and one app that fits.
With a second large app or a long pipeline in a USB session beside it, a start can be refused:
the shell says `NAME: no memory to start it` and the launcher `no RAM: close an app`. Close
something, or put the large program in flash.

After flashing this firmware over an older card: if the first boot says
`fsck: no memory to start it` and `reboot fsck`, restart once. The card's old `/etc/rc` checked
the card before it bound `fsck` to its code in flash; the base package (6.37 or later) repairs the
file (`base: /etc/rc now binds fsck before the first check`).

### Backing up your files

Your files live in `/home` on the SD card. Before anything that rewrites the card (a new card
image, switching between downloaded and self-built images, an ABI change), copy them off:

- **The whole card**, to restore it exactly as it was (any Linux PC with a card reader):

      lsblk -o NAME,SIZE,TRAN,MODEL       # find the card, e.g. sdb; never the system disk
      sudo dd if=/dev/sdX of=flipper-sd-$(date +%F).img bs=4M status=progress

- **Only the files**: `/home` is encrypted on a card set up by the current version, so a card
  reader shows noise. Use [Files to a PC over USB](usb-files.md) (MTP, no card reader, no
  drivers on Windows or Linux): copy `/home/flipper` out, and back in after the new card's first
  boot. The whole-card image above is the other way, and it also holds the encrypted `/home`;
  it opens only in the Flipper that has the key, so keep the key backup from Rescue and its
  passphrase too (see [Rescue and an encrypted /home](encrypted-home.md)). A card with a plain
  `/home` (set up before the encryption) can still be mounted on Linux:
  `sudo mount -t minix -o ro /dev/sdX4 /mnt` (`/dev/mmcblk0p4` on a built-in reader).

### Updating to a newer build without erasing the card

Rewriting the card (section 4) always works. An encrypted `/home` whose key this Flipper still
holds is kept, and so is Rescue with the key backup: the first start says `setup: /home has its
key: kept, with Rescue` and makes `/usr` again. Most settings, the timers, root's password and your
packages come back from the copy in `/home` (*A copy of your settings in /home*, below; 0.1.4 and
older made no such copy). `/etc/ble.conf`, `/etc/TZ` and your own changes to `/etc/apps` are not in
it: copy them to `/home` first. A plain `/home` is erased. To keep your files without rewriting the card:

(**From 0.1.4 to 0.1.6 or later: DFU and a new card image, not the update file.** 0.1.4 cannot install any
`.update` file: it writes the file over the table of the swap and Rescue partitions and then starts
the old system again. If you tried it, the steps here repair the card. An encrypted `/home` is kept:

1. Log in as root. `dckey state /dev/hd4` must say `open`. With `plain`, `/home` will be
   erased. In both cases copy your files to the computer first (*Backing up your files*, above).
2. Copy `/rescue/home.gzkey` to the computer and have its passphrase at hand. (After a tried update
   `/rescue` is empty: the file is still on the card and is back after step 4.)
3. Save the settings into `/home` (`tar` says `Cannot open` for one your card does not have and
   goes on), and write down what `pkg list` shows:

       cd /
       tar cf /home/root/settings.tar etc/flipper etc/notify.conf etc/launcher.conf etc/rc.conf etc/hostname.file etc/ble.conf etc/TZ var/timers
       pkg list
       halt

4. Write the new `card.img` (section 4) and flash the new `minix-base.bin` (section 5), both from
   the newest release (0.1.6 or later). The image covers only the start of the card; `/etc/setup` then makes the same partitions
   again, erases `/usr` and swap, and leaves `/home` and Rescue alone. It must say
   `setup: /home has its key: kept, with Rescue`.
5. The console asks for a new password for root. Log in, put the settings back and install your
   packages again; the new card has them in `/lib/pkg`:

       cd /
       tar xf /home/root/settings.tar
       ls /lib/pkg
       pkg install /lib/pkg/timed_2.7.tar
       reboot

The key is in this Flipper, not on the card: in another Flipper `/home` comes up locked, and the
key backup with its passphrase opens it. From 0.1.6 on the update file works, except once: the step to ABI 7 needs a DFU write too, below.)

(**Rescue of a card set up by 0.1.4** keeps its old size after this: a file system of 32 MB in a
partition that is now 31 MB, because the last MB holds the copy of the old system (*Going back*,
below). Nothing is wrong while Rescue is nearly empty, but files that need its last MB are damaged:
do not fill it. `df` shows it: 32248 blocks for `/rescue`, 31241 after the repair. Setup does not
repair it by itself, because Rescue may hold the only key backup. To do it by hand, with less than
30 MB in Rescue: copy its files to the computer, close its folder there, and as root

    cd /rescue && tar cf /usr/r.tar . && tar tf /usr/r.tar

Only when this lists all your files (each start makes Rescue again from `/usr/.rescue.tar`, also from
an incomplete one):

    cd /
    mv /usr/r.tar /usr/.rescue.tar
    rescuearea

This makes Rescue again and puts the files back.)

(**From 0.1.1 to 0.1.2, and from 0.1.2 to 0.1.4,** the steps below do not work: each step
changes the ABI, the shared C library and the place of the installed programs at once. Back up `/home` as above,
write the new card image (section 4), flash the new `minix-base.bin` (section 5) and install
your app packages again. The release notes in `CHANGELOG.md` say when a release needs this.)

(Not across an ABI change: the new system cannot run the old programs and the old `pkg` refuses
the new package, "pkg: base needs ABI 2, this system is ABI 1". The step from ABI 1 to ABI 2
(64-bit time, base 3.68) needs a rewritten card and `minix-base.bin` of the same build; copy what
you need from `/home` first. The step from ABI 2 to ABI 3 (32-bit inode numbers, T27a) is the
same: rewrite the card. `ver` and the *About* app show the ABI.)

(Not either when the shared C library changed: `pkg` refuses the new package with "pkg: base needs
shared libc X, this system has Y". Then too rewrite the card and flash `minix-base.bin` of the
same build. Builds that do not touch the library keep its id, and the steps below work, but only
when they are made with the same compiler: a build from another computer (another GCC version) has
another id. If you flash first anyway, the Flipper starts without a console (`init: console: Exec
format error`) until you rewrite the card.)

(**One-time full reload (ABI 7, 2026-12-28): more room for the system.** The system image was
full, so the libraries and the installed programs moved up by 16 KB (libc at `0x0802F000`,
programs from `0x08048000`). The system may now take 172 KB, and the built-in programs 384 KB
instead of 400. Everything built before has to be replaced: `pkg` refuses an older package with
"needs ABI 6", and an old program gives `exec format error`. Use the new `minix-base.bin` or the
new `.update` file, together with the base package of the same build (9.0 or later); rebuild and
reinstall your own programs and packages. What you had added with `pkg flash` must be flashed
again. `/home` is not touched.

**From 0.1.6 the update file alone is not enough: this once it needs a DFU write as well.** The boot
stage of 0.1.6 cannot write into pages that the DFU write of 0.1.6 left empty; it stops in the
middle with `Flash write error. Recovery: connect to a PC (DFU)` (a Flipper, 2026-12-28). So:

1. Copy the `.update` file to `/home/flipper`. On the screen's question press **Back**.
2. In the console, as root: `gzupdate apply -n /home/flipper/Galtzagorriak-X.Y.Z.update`. It shows
   the first lines of the release notes and asks `Install? (y/N)`: type a small `y`. ("Press BACK"
   in those lines is about the question on the screen, not about this one.) It prepares the card and
   does not restart, although its last line is `gzupdate: X.Y.Z staged, restarting to install`.
   **Go on only when you see that line.** With any other last line (`not installed`, no memory)
   nothing is prepared: do not write the flash yet, restart the Flipper and do this step again.
3. Write the `minix-base.bin` **of the same release** by DFU (section 5).
4. When the Flipper has started, restart it once with Left + Back. Do not choose the format if a
   `/home locked` screen comes up before this restart: the restart opens `/home` again.
5. The new system finishes the update by itself (a few minutes: base programs, app packages).

If you wrote the new `minix-base.bin` without step 2, the Flipper starts without the launcher and
the console, because the card still has the old programs. Write the `minix-base.bin` of 0.1.6 by DFU
and begin again at step 1.

If you installed from the screen and it stopped with that error, nothing on the card is lost: go on
with step 3. This way (error, DFU, restart) was tried on a Flipper; `/home` was as before. The way
with `apply -n`, and the way back after a left out step 2, were tried in QEMU with a real 0.1.6
(2027-01-01; without app packages and without an encrypted `/home`), not yet on a Flipper.)

(**ABI 6, 2026-12-03, the same single reload as ABI 5:** the libraries moved up again by 16 KB
(libc at `0x0802B000`), because the updater atea needs 16 KB in front of the system image and
the system would not have fit behind it. The installed programs start at `0x08044000` and have
400 KB: 16 of the 32 KB that ABI 5 gave them stay. `printroot` and `test` left the built-in
set to make the room (one runs once at start, the other is built into the shell); 396 KB were
used then, 360 KB since base 7.32. `pkg` refuses an older package with "needs ABI 5". If you never loaded ABI 5, nothing
changes for you: one DFU of `minix-base.bin` and one card rewrite with base 7.3 or later.)

(**One-time full reload (ABI 5, 2026-12-02): more flash for programs.** The room the system image
and the libraries did not use (16 KB of the image's 172, 4 of libfuri's 56, 12 of libble's 16)
went to the installed programs: they start at `0x08040000`, 32 KB lower, and have 416 KB
instead of 384. Everything in front of them moved, so nothing built before runs: `pkg` refuses
an older package with "needs ABI 4", and an old program gives `exec format error`. Coming from
an older build: flash `minix-base.bin` (not only `minix.bin`), rewrite the card with the base
package of the same build (7.0 or later), and put back what you had in flash (`pkg flashset`
does it from `/etc/flashset`). A build in your own tree needs `make clean` once. This is the
same single reload as for the removal of the run-time text cache.)

(**One-time full reload (ABI 4, flash savings part 2):** the shared libraries now sit in a table of
four slots, and two new ones, libgui (the drawing and key code of the GUI apps, once instead of in
each) and libble (the BLE scanner, more to come), use room that the system image (now 172 KB),
the libc (36 KB) and libfuri (56 KB) did not need. The installed programs still start at
`0x08048000`, but everything in front of them moved, so nothing built before runs. Coming from an
older build: flash `minix-base.bin` (not only `minix.bin`), rewrite the card with the base package
of the same build (6.1 or later), and install again whatever you had put in flash with `pkg flash`.
`pkg` refuses an older package with "needs ABI 3". A build in your own tree needs `make clean`
once: the program stubs are not rebuilt when only a library's address changes. Do this once, together
with the first build that has the text cache change (it reaches into the cache's old room).
The cache itself is gone since 2026-12-02; its last 32 KB went to the installed programs.)

(Since the shared libfuri + libapp, issue #201, the programs installed in internal flash start
32 KB later, at `0x08048000`. Coming from an older build, flash `minix-base.bin` (not only
`minix.bin`) and install the app packages (`remind`, `alarm`, `timed`) again: what was installed
before is not found at the new place.)


1. Build the new version (section 2).
2. Send the new system package: `flipper/tools/flsend build/flipper/minix/pkgs/base_X.Y.tar`.
   Its install script also updates `/etc/rc` and `/etc/profile` on older cards and says so.
3. In the console, as root: `reboot -d`. The Flipper restarts into DFU mode, no buttons needed.
4. Flash the new `minix-base.bin` as in section 5, step 3.
5. Coming from base 7.78 or older: once the new system runs, as root,
   `chmod 1755 /bin/launcher /bin/devd /bin/update /bin/getty`, then `reboot`. Since base 7.79 these
   four programs, which run all the time, carry the sticky bit, and MM loads them at the top of
   RAM so that the free memory stays in one piece. The old system installed the package in step 2
   and could not give a program that bit. The update file (below) sets it by itself.
   Coming from base 7.79 or 7.80 with the timed package 2.5 installed (`pkg list`): send
   `timed_2.6.tar` as well. Version 2.5 had that bit by mistake; timed runs only briefly.

`reboot -d` also turns on *dev mode*: until the next normal `reboot` or `halt`, a watchdog reset
(a hang) goes back to DFU mode, so a broken new image returns there by itself. Without dev mode
a hang just reboots the Flipper, like the stock firmware.

### Updating with the update file

Every release comes with one signed file, `Galtzagorriak-X.Y.Z.update`, on its GitHub release page,
with a `.sha512` next to it. The file is signed with the project's release key (its public half is
`flipper/keys/release.pub`); the Flipper refuses a file signed with any other key. It holds the whole system from one build: the firmware for the
Flipper's flash, the base programs on the SD card, the official apps and the release notes.

> **Not on 0.1.4.** That release cannot install an update file, and trying it breaks its swap and
> Rescue table. Go from 0.1.4 to the newest release with DFU and a new card image (*From 0.1.4 to 0.1.6 or later*, above).
> **Not alone from 0.1.6 to 0.1.7 or later (ABI 7).** That step needs a DFU write as well, this once:
> follow *One-time full reload (ABI 7)*, above, instead of the steps here.
>
> The step that writes the flash at the next start is `atea`, the boot stage in the first 16 KB of
> flash; it comes with `minix-base.bin`, so that DFU write puts the right one there.

**The steps:**

1. Download `Galtzagorriak-X.Y.Z.update` from the release page.
2. Connect the Flipper over USB. In Windows Explorer it shows up as a portable device. Drag the
   file onto it. Any name ending in `.update` works.
3. When the PC lets go of the cable (or at the next start) the Flipper looks for a `*.update` file in
   `/home/flipper`, checks it (about 1–2 seconds per MB) and shows a window: `System update`,
   `0.8.2 → 0.9.0`, the first lines of the release notes (for example
   `0.9.0: alarm snooze, "Egun on!" on the welcome screen`), and `OK install  Back later`.
   Nothing is installed until you press **OK** on the Flipper. A file on its own, an MTP host or a
   remote shell cannot start an update. **Back** means later: the Flipper asks about that
   same file again after a day (at a start, or when the PC lets go of the cable). No answer for two
   minutes means later too, so an open question does not stand in the way of an alarm (up to 0.1.6 it
   stays open and the alarm is silent: answer it before the night). A file it refuses (bad signature, older than
   the running system, another board) is shown once, with the reason. When the Flipper has too
   little free memory even to check the file (after a long time on), the window says only that an
   update file is here; the check comes after the restart. Before base 7.78 such a file was shown
   as refused, without a reason, and not asked about again.
4. After OK (taken when you let go of the button) the Flipper restarts first, so the update is
   prepared in fresh memory. From here on the screen says `Galtzagorria updating...` with what goes
   on now below (e.g. `Copying 40%`), and the launcher does not start: no program can take the
   memory that the update needs. After a few minutes it restarts once more and writes the flash
   (about 10 seconds for a full release). If the update cannot be installed, the screen says why
   and OK opens the launcher. **Do not take the battery out from OK until the new system starts.** If
   the power goes while the update is prepared, nothing is installed and you start it again
   (*Settings > System > Update*); if it goes while the flash is written, the next start carries on. An
   `atea` from an older `minix-base.bin` shows only `Saving the old system` while it writes.
5. The new system starts. On its first start it switches the base programs on the card (one line
   `gztree: ...` per file on the console), installs the new version of every app package you had
   (from the same file; apps you never installed stay out) and starts as usual. Your files in `/home`, your
   settings and your alarms stay. The installed `.update` file is removed from `/home/flipper` at the next start, or
   when the PC lets go of the cable (since base 9.8 also when memory is short; before, the Flipper could offer the same
   file again and then say `Not enough memory to install, even after a restart`: press OK and remove the file).

   The LED shows the rainbow while the update installs: from the OK until the restart, and again on
   the first start while the app packages go in, until the launcher appears.

From the console you can do the same as root:

```
gzupdate check /home/flipper/Galtzagorriak.update    # only check, change nothing
gzupdate apply /home/flipper/Galtzagorriak.update    # check, ask, prepare, restart
```

**A copy of your settings in /home.** When the Flipper goes off in order, `homekeep save` puts a copy
of your settings (`/etc/flipper`, notifications, launcher and `rc.conf` settings, hostname), the timers
of the alarm and reminders with their owners and modes, root's password hash and the names of your
installed packages into `/home/root/.keep` (mode 700; as safe as `/home`, which may be encrypted). That
is at a power off with Back and Right, at a low battery, at `halt` and `reboot`, and before an update
restarts it. It takes about a second. Left + Back, which only resets the processor, and a battery that
is pulled make no copy: then the one from before stays. To make one now, run `homekeep save` as root.

When the card is written again over a `/home` that kept its key, the first start puts the settings,
timers and root's password back (`homekeep restore`) and installs your packages again from an `.update`
file of the same build. You need not do anything for that after an update: the file you installed goes
from `/home/flipper` into `/home/root/.keep`. After an installation by DFU, or when you write the card
of another release, copy the `.update` file of that release to `/home/flipper` before you rewrite the
card (answer **Back** to its question). Packages that did not come back (no file, or not in it) stay
out, the console says so, and their names stay in `/home/root/.keep/missing`. This is tried once, not
at every start. Install them from the new card (`pkg install /lib/pkg/NAME_VERSION.tar`), or copy the
update file to `/home/flipper` and run, as root,
`gzupdate restore /home/flipper/FILE.update /home/root/.keep/missing`. At the next copy a name goes
from the list when its package is installed; the next card rewrite tries the rest again. To forget
them, delete the file.

**Your apps after an update.** At the first start of the new system `gzupdate` installs again every app package you have, from the update file, when its version differs **or** when the copy you have was built for other shared-library ids (libc, libfuri, libble, libgui) than the one in the file. So an update that changes the libc needs no card rewrite and your apps keep working; packages you never installed stay out. An installed package that is built for other library ids and is not in the update file cannot run: `gzupdate` says so on the console and in NOTES (`X needs installing again: not in this update`; a package of the file that could not be installed: `X was not installed: use pkg install`); install it again with `pkg install`. `make update` refuses a file whose app packages were built for another libc or libfuri.

**A new app on an updated card.** An update does not fill `/lib/pkg`: it still holds the packages of
the card image you wrote, and `pkg` refuses those when the libraries have changed. So the
`pkg install /lib/pkg/...` lines of this manual are for a card written with the same version. On an
updated card take a package you never had from the update file, which stays on the card, as root
(for example `loti`; the name without the version, one a line):

    echo loti >/tmp/new
    gzupdate restore /usr/.gzupdate/cur.update /tmp/new

Or download its `.tar` from the page of the release you run and send it with `flsend` (above).

**Settings files an update does not replace.** `/etc/rc`, `/etc/profile` and the launcher's list `/etc/apps` are your card's own, so an update leaves them in place. At the first start of the new system `gzupdate` runs the base package's repair script, which adds only what is missing: a new app's line in the launcher, a corrected line in `/etc/rc`, a new `/dev` file. The console shows a `base: ...` line for each change; changes to `/etc/rc` work from the start after that. A standard app's line you deleted from `/etc/apps` comes back at the next update. If the script cannot start (`gzupdate: the next start finishes the update`), restart the Flipper: it tries again by itself. (Before base 8.04 an update file did not do this, so new apps were missing from the launcher: the next update adds them.)

After an update `pkg list` and `pkg info base` show the base version that now runs.

**The screen asks too.** When a `.update` file is in `/home/flipper`, the Flipper asks about it on its screen at each start and when the PC lets go of the card, also while you work on the console. OK there restarts the Flipper, and the next start installs the update and restarts once more. So with a file in that folder use either the screen or `gzupdate apply`, not both. Only one install runs at a time: a second one says `another update is being installed` and changes nothing. `apply -n` leaves out only its own restart. `/var/log/messages` has an `updask` line for each restart that came from the screen.

**Where the file is staged.** `gzupdate apply` copies the file raw to the card's first swap area
and `atea` reads it from there at the next start. On a card made with a swap container (`mkpart` "82/4",
which every card set up by `setup` since the encrypted `/home` is) that area is the first swap
subpartition `hd3a`, and the container's own first sector, the table of `hd3a`...`hd3d` and the Rescue
partition, is never written: `gzupdate` refuses to stage if it cannot find the area, if the file does not
fit, or if the first sector of the target holds a partition table. If the old system comes up again
after an update (`atea` refused it, or there was no card), `gzupdate commit` in `/etc/rc` says
`the update to epoch N was not installed`, removes the trial flag and puts the previous `cur.update`
back, instead of calling the update committed. It also remembers that update (`/usr/.gzupdate/failed`):
the same file is not offered again, `gzupdate check` says `this update did not start; the previous system
is back`, and only a newer update is accepted. After every start, `gzupdate commit` removes the staged
trees of all other epochs (`/.gzupdate/N`, `/usr/.gzupdate/N`), so old updates do not pile up on the card.
A tree it could not remove (too little memory just then) goes at a later start.

**Going back.** Before it writes a new system, `atea` saves the running one (the image in the Flipper's
flash, about 400 KB, written to the card in a few seconds; the screen says `Saving the old system`)
into a raw 1 MB area at the very end of the swap container, behind Rescue. It is not a file and not
mounted: `mkpart -r` leaves it out of Rescue (which is 31 MB). If the new system does not come up
three times in a row (it never reaches the launcher, so `gzupdate commit` never runs), `atea` writes
the saved system back and starts it: `The new version did not start. Going back`. It also does that when
the system in flash is damaged and nothing is staged. A card made before this change has no such
area. `rescuearea` (started by `devd` at every start; it does nothing on a card that has the area) makes
one without losing a file: it saves Rescue's files to `/usr/.rescue.tar`, reads the archive back, cuts
1 MB off the end of Rescue's table entry (`mkpart -R`), restarts, makes Rescue again and puts the files
back. If a step fails it stops, says why on the console and leaves `/usr/.rescue.failed` (it does not
try again); until then `atea` says `No rollback copy on this card` and installs as before. A new copy is saved at the next update, but not while the system on trial has not yet
committed (the last good copy stays). `atea` is part of `minix-base.bin`, so this needs one DFU
flash.

**What the messages mean** (`gzupdate: ...`, one line, and nothing is changed):

| Message | Meaning |
|---|---|
| `not signed by a trusted key` | The file was not signed by the project's key or your own key. It may come from somewhere else. |
| `bad signature`, `... damaged (hash mismatch)`, `padding not zero`, `truncated file` | The file was changed or did not copy completely. Copy it again and check it against the `.sha512` file. |
| `for another board (...)` | The file is for another device (for example the QEMU build). |
| `another update is being installed; the Flipper restarts when it is ready` | An update you confirmed on the screen, or another `gzupdate apply`, is running. Wait for it. |
| `already installed` | This release is already running. |
| `older than the running system (...)` | This is an older release. See "Going back" below. |
| `needs at least X.Y.Z (running ...)` | The release is too old to update from this file. First install release X.Y.Z, or use DFU. |
| `not an update file` | The file is something else. |

**Going back to an older release.** `atea` installs an older signed file only after you confirm it
on the Flipper itself: the screen shows `Older version. OK = install` (30 seconds, Back or no press
cancels). A program cannot do this without your button press. If a new release does not start three
times in a row (the system tells `atea` it came up at the end of the start), `atea` stops with
`The new version does not start`: **OK** goes to DFU mode, **Back** tries once more. Going back
by itself to the previous file (kept as `/usr/.gzupdate/prev.update`) is not done yet: the file
system is not there when `atea` runs, so it is a later step; for now flash the old
`minix-base.bin` with DFU.

**What `atea` shows.** Nothing, normally: it adds no time to a start (it reads one backup register
and starts the system). While it installs an update it shows `Galtzagorria updating...`
with `Saving the old system`, `Writing the new one` (or `No rollback copy on this card`) and
`Starting the system`. When something is wrong it shows the title `atea` and one line:
`Insert the SD card`, `Staged file changed`, `Update does not fit the flash`, the reason of a
refused file (the same words as the table above), `Flash does not read back. Recovery: connect to a
PC (DFU)`. A power cut in the
middle only repeats the step at the next start: the first flash page of the system is erased first
and its vector written last, so a half-written system never starts.

**When DFU is still needed:** the first time you install a build that has `atea` (it takes the
first 16 KB of flash and the system now starts at 0x08004000, so the whole `minix-base.bin` is
written once, as with every DFU flash; the libraries and installed programs keep their addresses);
when the project's key changes; when the card is broken or missing (the Flipper
then says `Insert the SD card`, or `Recovery: connect to a PC (DFU)`).

**If you build the system yourself:** make a key pair once with `flipper/tools/gzsign --new-key`.
It writes `~/.config/galtzagorriak/update.key` (private: keep it safe, never commit it or copy it
to the Flipper) and `update.pub`. `make BOARD=flipper update` then builds
`build/flipper/minix/Galtzagorriak.update`, signs it with your key and checks it. Your build
trusts your `update.pub` as well as the project's key, so your Flipper accepts your own files. To
sign in another place, pass the private key with `--key FILE` or the variable `GZ_UPDATE_KEY`.
Without a key `make update` stops and says how to make one.

## 8. Recovery and going back to the stock firmware

| Problem | What to do |
|---|---|
| MINIX hangs | The watchdog resets the Flipper after 2 s. Or hold Left + Back for a hardware reset. |
| A new image does not boot | Left + Back, keep Left: DFU mode; flash a working `minix-base.bin`. If that does not work: Left + Back + OK, keep OK. |
| `/usr` or `/home` not mounted, or the card is damaged | Rewrite the card (section 4). This erases your files on it. |
| Forgotten root password | Rewrite the card (the password lives in `/etc/shadow` on the card). A kept encrypted `/home` brings the old password back with it (*A copy of your settings in /home*, above). |

**Back to the stock firmware:**

1. Put the Flipper into DFU mode (Left + Back, keep Left).
2. In **qFlipper**, choose **Repair**. It installs the current stock firmware (and the radio stack
   if needed).
3. The stock firmware cannot read the MINIX card. Format it (Settings → Storage → Format SD Card
   on the Flipper, or FAT32/exFAT on the PC) and copy your backup back (section 3).
4. The stock clock may now show UTC instead of local time until you set it again (for example by
   connecting the mobile app).

## 9. What works and known limitations (today)

What works on the Flipper (details in [Hardware devices](devices.md) and the other chapters):

- Screen, backlight with fade-out, RGB status LED, buttons, vibration, speaker.
- The launcher desktop with settings, reminders and an alarm clock, timers and alerts ([Timers and alerts](timers.md)).
- 125 kHz RFID: read, write T5577 cards and emulate, all 25 LF protocols (`rfid`).
- iButton: read, write and emulate, with the stock protocols (`ikey`).
- NFC: read, write, edit and emulate cards ([NFC](nfc.md)).
- Infrared send and receive with the stock protocols (`ir`).
- Sub-GHz: receive, record and transmit, in the bands of your country only ([Sub-GHz](subghz.md)).
- Bluetooth LE: the Flipper as a keyboard and mouse, a Bluetooth keyboard for the Flipper, tags,
  a scanner, and a link to the Android companion ([Zarata](zarata.md)).
- USB: the serial console, and the Flipper as a keyboard, mouse or media keys
  ([USB gadgets](usb-gadgets.md), Scripts).
- GPIO header (`gpio`), the hardware self test ([The self test](selftest.md)).
- Power: deep sleep when idle (with no USB cable), real power-off with `halt` (hold **Back** or
  plug in USB to start again), battery readings in the *Power* app ([Power and battery](power.md)).

Not yet, or not sure:

- Many functions have not been tried on a real device: issue #109 on GitHub has the list, and
  `CHANGELOG.md` says so for each.
- A new time zone reaches programs started after the change; open shells keep the old one until
  the next login (section 6).
- The on-screen keyboard exists only where a screen asks for text (for example the `/home` passphrase); for general typing use the USB console.
- **(planned)** Connecting the official Flipper mobile app over Bluetooth (time sync, device
  info, files; spec R15.7). The Zarata phone link and the [Android companion app](android.md) are
  a different, working phone connection.
- **(planned)** Installing MINIX on a second Flipper from a MINIX Flipper over Bluetooth, without a
  PC (spec Phase 21).
- **(planned)** Wi-Fi devboard support (spec Phase 22, deferred).
