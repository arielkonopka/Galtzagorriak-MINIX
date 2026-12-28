# Infrared remotes: the `infrared` app

The **Infrared** app on the launcher does what the stock firmware's Infrared app does. It
learns the buttons of a remote, keeps them in files, sends them again, and has universal remotes
for TVs, audio players, projectors, air conditioners, fans and LED strips. It uses the stock
protocols and the stock file format: a remote saved on a stock Flipper works here, and one saved
here works on a stock Flipper (spec Phase 7, AC7.1).

The app runs from the card, not from the internal flash: its code (25 KB) takes RAM while the app
is open, so it needs about 41 KB of free RAM to start. If the launcher says there is no RAM, close
another app. Root can put it into flash again with `pkg flash /bin/infrared`
(see [Programs in flash and in RAM](install.md)).

Protocols (the stock firmware's own code, `src/lib/infrared`): NEC, NECext, NEC42, NEC42ext,
Samsung32, RC5, RC5X, RC6, SIRC, SIRC15, SIRC20, Kaseikyo, RCA, Pioneer. A signal that is none of
these is kept as raw timings (at most 1024, as stock).

## The menu

- **Learn New Remote.** First type the remote's name (for example `Telebista_Gela`; the
  suggestion is `Remote_N`). Point the remote at the Flipper's IR window and press a button. The
  screen shows the protocol and the address and command, or `RAW` and how many timings were
  read. OK saves the button: type its name on the keyboard (for example `Piztu` or
  `Bolumena_gora`); Back skips it. A name already used in the remote is refused. All buttons go
  into the one file `/home/flipper/infrared/NAME.ir`. Back at the "point the remote" screen ends
  learning. You can rename the file later in the Archive app (Infrared tab, Name).
  **Library match:** after the fourth button you learn (known protocols only, not RAW), the
  app looks in two places, once per learning session, and shows `Looking in the library...`.
  1. **The model's own file.** If the model index `assets/irdb.idx` has a model file (Flipper-IRDB,
     `assets/<Category>/<Brand>/<Model>.ir`) that contains all four learned codes, it asks with
     the model's name as the title, for example `BUSH TV VL32HDLED`, and **Use it, 49 keys**,
     **Next** (the next model that has the codes) or **Keep mine**. Use it makes your remote a
     copy of that file, named after the model (your own name stays if the model's name is
     already a remote). It stays a plain `.ir` file, so it also works on a stock Flipper and in
     qFlipper, and it does not change when the library is updated. The first line after the
     header says where it came from (`# from IRDB TVs/Bush/BUSH_TV_VL32HDLED.ir`).
  2. **Else one block of a universal database** (tv, audio, projectors, ac, fans, leds). The
     databases do not name their remotes, but each remote is a run of consecutive entries (one
     protocol and address, no button name twice). If three or four of your buttons are in one
     run, it asks `In library: TVs`, with **Use library** and **Keep mine**. Use library puts
     that run, and only that run, into your remote.
  Either way the learned buttons are **replaced** by the library's, with its names: one stays
  only if its code is not in the file (a RAW button, or a code the model does not have), and
  it is renamed `NAME_L` if the name is taken. The remote is written to `NAME.ir.tmp` and
  renamed, so a power cut keeps the old file. It is also asked when you add buttons to a saved
  remote (the name stays then). The files are read one line or one signal at a time, so it takes
  a few seconds and no memory; without the databases in `assets`, nothing is offered.
- **Saved Remotes.** The `.ir` files, chosen with the [folder picker](apps.md#the-folder-picker) (`..` goes up, also above `/home/flipper/infrared`; Back returns to the menu), then the buttons of the one
  you pick. OK sends the selected button; the LED is blue while it is sent. **Right** opens the
  button's actions: **Rename**, **Delete** (asks once), and **Add button**, which learns more
  buttons into this remote. The file is rewritten through `NAME.ir.tmp` and `rename`, so a
  power cut leaves the old remote whole.
- **Universal Remotes.** Pick a kind (TVs, Audio Players, Projectors, Air Conditioners, Fans,
  LEDs) and a button (Power, Mute, Vol_up, ...). The app sends every signal of that name in the
  kind's database, one after the other, as stock does, and shows how many it has sent. Back
  stops it. The databases are stock's files, read one signal at a time, never loaded whole.
- **Debug.** Shows every frame received: the protocol, address and command (or `unknown`), the
  number of timings and the first four. Back leaves.

## Files

| Path | What |
|---|---|
| `/home/flipper/infrared/*.ir` | your remotes (`Filetype: IR signals file`, version 1) |
| `/home/flipper/infrared/assets/tv.ir`, `audio.ir`, `projectors.ir`, `ac.ir`, `fans.ir`, `leds.ir` | the universal remote databases (`Filetype: IR library file`) |
| `/home/flipper/infrared/assets/<Category>/<Brand>/<Model>.ir` and `irdb.idx` | the model database (Flipper-IRDB, optional) and its index |

Copy the databases from a stock Flipper's SD card (`/ext/infrared/assets/`, or the Unleashed
firmware's `applications/main/infrared/resources/infrared/assets/`) to
`/home/flipper/infrared/assets/`, for example with MTP ([Files to a PC](usb-files.md)) or
`rz`. Without one, the universal remote says "no database". An example of a remote file
with one button learned as a known protocol and one as raw timings:

```
Filetype: IR signals file
Version: 1
#
name: Piztu
type: parsed
protocol: NECext
address: EE 87 00 00
command: 5D A0 00 00
#
name: Bolumena_gora
type: raw
frequency: 38000
duty_cycle: 0.330000
data: 504 3432 502 483 500 484 510
```

## The model index (optional)

The full Flipper-IRDB is about 8900 files (114 MB), too many to search on the Flipper, so the
app reads a small index made on a computer. Put the IRDB tree in `assets` on the card (the same
folders the stock card has), then on the computer:

```
flipper/tools/irdbindex.py PATH/TO/assets > irdb.idx
```

and copy `irdb.idx` to `assets/` (MTP or `rz`). Each line is one model file: the number of
buttons, its path, and for each protocol and address the commands it has. Lines are at most
1000 characters; a model with more distinct commands than fit is matched on the ones that do,
so it can be missed but never wrongly offered. Rebuild it when you change the tree.

## Signals with repeat bursts

Many remotes send a burst and then one or more short repeat bursts 40 to 110 ms later. All of
them belong to the signal. Learn (in the app and `ir learn FILE NAME`) therefore waits for 150 ms
of silence before it takes a signal as complete, as the stock firmware does, so a learned raw
signal keeps its repeats. `ir rx` shows each burst as a frame of its own (30 ms of silence ends
one); `ir rx -g 150` shows them joined, as Learn saves them.

## Who may use it: group `ir`

`/dev/ir` belongs to group `ir` (mode 660). The app is set-gid `ir`. It opens `/dev/ir` only
when the user who runs it is in group `ir` in `/etc/group`, either listed by name or with `ir`
as their own group, or is root. Otherwise it shows "cannot open /dev/ir". The launcher's apps
run as `nobody`, which is in the group as installed:

```
ir:*:13:root,nobody
```

To keep a user away from infrared, take their name out of that line. The `ir` command
(`ir rx`, `ir send FILE NAME`, ...) opens `/dev/ir` directly, so it works for root and members
of group `ir`. Cards made before this change get the group, and `/dev/ir` moves into it, when
the base package is installed (`base.postinst`).

## For testing (QEMU)

QEMU has no infrared hardware. `infrared -L` runs the app with a loopback instead of
`/dev/ir`: each frame it sends is the next frame it reads. `infrared -t FILE` sends every signal
of FILE over the loopback, decodes it and prints `infrared: N ok, M bad`. `infrared -c` only
tries to open `/dev/ir` as the app would, and exits with 1 when the user may not.

## Limits

- On the device, the carrier, the duty cycle and the gaps between repeats come from the
  kernel's `/dev/ir` driver. They are still to be checked against a real TV and with a camera.
- Learn names the file `Remote_N.ir`; stock asks for a remote name first.
- Universal remotes cannot be saved as a remote yet, and there is no "edit" (move or delete one
  button). For now, use the Archive app or `mined`.
