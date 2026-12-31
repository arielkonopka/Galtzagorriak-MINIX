# Galtzagorriak MINIX manual

The user and system manual of Galtzagorriak MINIX for the Flipper Zero. It describes the system
as it works on the main branch; planned features are marked **(planned)** with the spec section
that brings them.

1. [Installation](install.md): building, the SD card, flashing, first boot, updating, recovery
   and going back to the stock firmware, known limitations.
2. [Power and battery](power.md): reading the battery current and the idle draw.
3. [Hardware devices](devices.md): the `/dev` files for the Flipper's hardware (iButton, header pin voltages, the AM2301 temperature and humidity sensor `dht`, the DS18B20 thermometer `owtemp`).
   - [Four voices on the piezo](synth.md): `synth` and its song files.
4. [Buttons and gestures](buttons.md): holding two buttons to force the backlight off or on (planned).
5. [The SD card](sdcard.md): power loss, the boot-time check, pulling the card out, the card on a computer.
6. [Swap](swap.md): idle programs on the SD card (`swap=plain`), what is never swapped, `free -v`.
6b. [Memory blocks](blocks.md): app data in 4 KB blocks on the SD card (`blk=on`), `<blk.h>` and `libblk` for app authors.
7. [Timers and alerts](timers.md): `/var/timers`, `timed`, `alert`, do-not-disturb (`/etc/notify.conf`).
8. [The self test](selftest.md): the hardware self test (`stest` package, `selftest -a`).
9. [Reminders and the alarm clock](remind-alarm.md): the `remind` and `alarm` apps, the desk clock.
10. [The launcher](launcher.md): the app list, icons, the settings page, `/etc/apps`, window apps, the desktop (HOME, status line, modules, `guimod`).
11. [Data modems](modem.md): files between two Flippers over RFID (Sub-GHz, NFC and BLE planned), `gmodem`.
12. [USB gadgets](usb-gadgets.md): the Flipper as a USB keyboard, mouse and media keys (`/dev/hidkbd`, `/dev/hidmouse`, `/dev/hidcons`, layouts), Teklatua with its Bad USB scripts, the on-screen remote.
13. [Sub-GHz remotes](subghz.md): `subghz` (receive and decode the Unleashed protocols, send),
    the radio region, rolling codes and your own key file.
14a. [Rescue and an encrypted /home](encrypted-home.md): the card's partitions, the key and its backup, the /home locked screen, `dckey`.
14. [Files to a PC over USB](usb-files.md): MTP, Windows and Linux copy files with their own drivers (`mtpd` and the USB side).
14d. [A USB drive from an image file](usb-drive.md): the Flipper as a USB stick or CD-ROM drive (`usbdrive`), also for booting a PC.
14e. [The Flipper as a card reader](usb-reader.md): a PC/SC smart card reader for NFC cards, or a keyboard wedge that types RFID, NFC and iButton numbers (`usbreader`).
14f. [The Flipper as a MIDI device](usb-midi.md): generators (logistic map, cellular automaton, Euclidean drums) and a small note pad (**MIDI**).
14b. [NFC](nfc.md): reading, saving and emulating contactless cards, the MIFARE Classic dictionary, `mfkey` (the radio parts planned, spec Phase 14).
14c. [Card detect](carddet.md): `Card detect` in Tools: is it an RFID tag, an NFC card or a dual-frequency fob? Reads and saves both, writes the pair.
15. [Desktop and modules](desktop.md): the desktop's pages (HOME, NOTES, RUNNING), notifications, writing a module in shell or C.
16. [Radio stacks](radio.md): ST's CPU2 stacks on the SD card, `radio-fetch.py`, `radio list`/`add`/`rm`, the radio slot (`radio use` planned).
17. [Infrared remotes](infrared.md): the `infrared` app (learn, saved and universal remotes, debug), stock `.ir` files, group `ir`.
18. [The Archive app](archive.md): the files under `/home/flipper` by type, rename, delete, favourites, open in their app.
19. [iButton keys](ibutton.md): the iButton app (read, saved, add manually, write, emulate), stock `.ibtn` files.
19b. [Encrypting files to your OpenPGP key](pgpenc.md): `pgpenc`, your public key on the card, `gpg -d` on the PC.
20. [The GPIO header](gpio.md): the GPIO app (pin levels and modes, the JTAG/SWD pin scan).
20b. [SPI flash chips](spiflash.md): `spiflash` (dump, program and verify 25xx chips), the RPC SPI commands.
21. [Small apps](apps.md): Music Player (`.fmf`, RTTTL), Clock, Dice, Passport (the galtzagorri pet); U2F (the Flipper as a security key) and its key files.
22. [Games](games.md): Harriak, Leizea, Kaosa, Hegan, Meatzari, Biltegia, Muinoa, Espaziontzia, Xake and Snake.
23. [Zarata](zarata.md): radio noise as a delay portrait, the ZRS1 RSSI log, the Bluetooth service for a phone or a PC.
24. [S&B remote](sbctl.md): `sbctl`, a Bluetooth remote for Storz & Bickel Venty, Veazy, Volcano and Crafty (Venty first; the others untested).
25. [BLE Devices](hbscan.md): `hbscan`, a read-only Bluetooth explorer: scan, list what a device offers, save a log.
26. [BLE survey logger](blelog.md): `blelog`, every advertisement heard written to the card in the BLS1 format.
27. [The Android companion app](android.md): `Android/`, the phone side of Zarata (BLE stream in, phase-space pictures back).

Scripting: Berry was dropped (it does not fit). Scripts are `sh` on the Flipper, or run from a PC.

More chapters (the apps, the shell and commands, packages, settings, the
hardware devices, time and location) follow as the features settle. Release notes are in
[`CHANGELOG.md`](../../CHANGELOG.md); the design is in [`docs/spec/`](../spec/README.md).
Writing software for the system, or working on it: the
[Galtzagorriak MINIX Development Guide](../devguide/README.md).

Keeping it current: see the standing rule "Docs follow behaviour" in
[`docs/spec/next-tasks.md`](../spec/next-tasks.md).
