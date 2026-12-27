# Radio stacks on the SD card

The Flipper's second CPU (CPU2, a Cortex-M0+) runs the radio: Bluetooth LE,
or Thread, Zigbee, 802.15.4. Its program, the **wireless stack**, is a
signed, encrypted image from ST that only ST's FUS (firmware upgrade
services) can install. MINIX never runs its own code there. You can keep
several ST stacks on the SD card and see which ones fit. Switching between
them (`radio use`) is still planned (task T30b).

What works now:

- `radio-fetch.py` on your PC: download ST's stacks onto the card, with their checks.
- `radio list`, `radio add`, `radio rm` on the Flipper: check the images and
  reserve the flash a bigger stack would need (the **radio slot**).
- `pkg install --flash` and `pkg flash` keep out of the radio slot.

Planned: `radio use`, `radio repair`, `radio fus` (the FUS client, maintenance
mode), the stack line at boot (R2b.10), the Radio page in `settings`.

## 1. Getting the images (on your PC)

The Flipper has no internet, so the images come from your PC. The tool is
`flipper/tools/radio-fetch.py`. It downloads from ST's public `STM32CubeWB`
repository at one fixed release (now **v1.23.0**). It also carries a table
of that release's stacks, checked by hand: install address, the FUS version
each stack needs, size and SHA-256. A download whose SHA-256 differs from
the table is not written.

```
$ python3 flipper/tools/radio-fetch.py list
STM32CubeWB v1.23.0, install addresses for 1 MB parts
name                       KB       addr    fus  file
...
ble-full                  128 0x080D0000  2.0.0  stm32wb5x_BLE_Stack_full_fw.bin
ble-light                  99 0x080D7000  2.0.0  stm32wb5x_BLE_Stack_light_fw.bin
...
zigbee-ffd                335 0x080A0000  1.2.0  stm32wb5x_Zigbee_FFD_fw.bin
```

- `list --check` downloads the release notes of that tag again and stops if
  they and the table disagree.
- `list --fus 1.2.0` marks the stacks your FUS is too old for.

Copy stacks to the card (mounted on the PC at `/media/sd`, say). Each one
becomes a directory `radio/<name>/` with the image and a `manifest`:

```
$ python3 flipper/tools/radio-fetch.py get ble-light ble-full --to /media/sd/radio
radio-fetch: wrote /media/sd/radio/ble-light (100540 B)
radio-fetch: wrote /media/sd/radio/ble-full (130488 B)
```

An existing directory is replaced only with `--force`. With `--fus 1.2.0`
(the FUS version on your Flipper), stacks that need a newer FUS are refused
with a note that FUS must be updated first.

**No internet on the PC either?** A stock or Unleashed update directory
already holds a radio image. `from-fuf` takes the image and its address
from that directory's `update.fuf`:

```
$ python3 flipper/tools/radio-fetch.py from-fuf f7-update-0.99.1 --to /media/sd/radio --name ble-argia
```

(*argia*, "light": a name of your own for the stock light stack.)

You can name directories as you like with lower-case letters, digits and
`- _ .`. The `name` in the manifest must match the directory name.

### The manifest

A text file `manifest` with one `key<TAB>value` per line (spec R16.0.1):

```
name	zigbee-baserria
type	ble-zigbee-ffd
version	1.23.0
fus	2.0.0
addr	0x0807F000
size	460680
sha256	c2a9e3ca…
note	STM32CubeWB v1.23.0
```

`addr` is ST's install address on 1 MB parts (the Flipper's STM32WB55RG).
`fus` is the oldest FUS version that installs the image. `note` is
optional. Any other key is an error.

## 2. On the Flipper: `radio`

```
radio                  the flash layout: where CPU2 starts, programs, cache, the slot
radio list [-F 2.0.0]  the images in /home/flipper/radio and whether they pass the checks
radio add [-F 2.0.0] NAME    (root) check /home/flipper/radio/NAME, then update the slot
radio rm NAME          (root) delete /home/flipper/radio/NAME, then update the slot
radio install NAME     (root) replace CPU2's stack with /home/flipper/radio/NAME
```

`radio add` checks the manifest, the image's size and SHA-256, the FUS
version (with `-F`), and whether the stack fits (below). `radio` does not
print the FUS version yet: give it with `-F` (as root,
`echo cpu2 >/dev/power; cat /dev/power` shows it in `cpu2=fus...`).

### Changing the stack: `radio install`

```
# radio install ble-full
ble-full 1.20.0: CPU2's stack will be replaced; the Flipper restarts several times.
Keep it powered until "installed".
```

One command does the whole change, about ten minutes: the running stack gives way to ST's
update service (FUS), FUS deletes it, MINIX writes the new image into flash and reads it back,
and FUS checks and installs it. The Flipper restarts five or six times on the way; after each
restart it goes on by itself (the job is the file `/etc/radio.todo`) and the console ends with
`radio: ble-full installed, the stack runs`. Then `radio` shows where CPU2's flash starts now.

- **Keep it on the cable or with a full battery, and stay near.** FUS mends an install cut by
  a power loss in most cases, not in all.
- A key pressed on the console does not stop it. If it gives up it says why
  (`radio: install stopped: ...`), removes the job and leaves what FUS reports; run it again.
- A larger stack leaves less room for installed programs: BLE full takes 36 KB more than BLE
  light.
- While CPU2 runs, the SD card's checksums are computed in software (the chip's CRC unit
  belongs to CPU2 then): a little slower, nothing else changes.

### Bluetooth LE: `ble`

```
ble up [-i MS] [NAME]   (root) start the stack and advertise under NAME every MS ms
ble down           stop advertising
ble boot           what /etc/rc runs: with `start=yes` in /etc/ble.conf, the stack (no advertising)
ble hid            what the launcher runs before an app that types: the keyboard, if Bluetooth is on
ble status         start at boot, name and interval as set, and whether CPU2 has a stack
ble scan [SECS]    listen for SECS seconds (10) and write the reports as HCI events
ble beep [NAME [SECS]]   make a key finder beep: NAME is what it advertises (iTAG)
```

**As a Bluetooth keyboard (#540).** With **Settings > Bluetooth: on** (`start=yes` in
`/etc/ble.conf`) the Flipper is a Bluetooth keyboard, mouse and media keys **while an app that
types is open**: Teklatua, Slides or Bad USB. Opening one starts `blehid` (the launcher runs
`ble hid`), which advertises and lets a paired computer or phone connect; leaving the app stops
it, unless the jiggler started there runs on (then the keyboard stays until it stops). While no
such app is open nothing advertises, and other apps (the S&B remote, `ble scan`, `ble beep`)
have the stack to themselves. To pair, open Teklatua and pair the Flipper from the computer or
phone (no PIN: it pairs like most remotes and keyboards); a new one is asked about on the
Flipper's screen, see "A new host" below. Teklatua's **Via** row chooses USB or
Bluetooth ([USB gadgets](usb-gadgets.md)); for the other apps a connected Bluetooth host that
listens wins over the cable. `blehid` from a shell runs it by hand; `blehid -k` or `ble down`
stops it. The stack is set up once at boot (`blehid -S`, from `ble boot`) and the keyboard
starts without resetting it: a reset of a stack that had a host connected left CPU2 answering
nothing now and then, until a restart. The pairings are kept in `/etc/flipper/bt.keys` on the card
(root only), so a paired computer connects again after a restart. **Settings > Bluetooth > Paired**
lists them (by address) and forgets one or all (`blehid -f N` or `blehid -f all` from a shell).
At boot `ble boot` puts them in place before anything starts the stack (`blehid -L`); a stack
started some other way first (`ble up`, or an app while Bluetooth was off) does not have them,
and `blehid` then leaves the card's copy as it is and says so: restart the Flipper.

**A new host: OK first.** The Bluetooth stack accepts a pairing by itself, so any device nearby
could become a host of the keyboard. That is why the Flipper asks: when a computer or phone has
paired for the first time, **A new device has paired** and its address come up over whatever is on
the screen, also when it is locked. **Right and then OK** allow it, from then on without a question;
OK alone does nothing, so that one press in a pocket lets nobody in. **Back**, or 25 seconds without
an answer, removes the pairing and ends the connection. Until your OK the host gets nothing you type.
The screen lights up for the question and the Flipper buzzes once, except when vibration is off
(**Settings > Sound > Vibro**, or `Vibro: no` in `/etc/notify.conf`) or in the do-not-disturb hours
(`Dnd:` there). When nobody answered, a notification says so.
The computer or phone itself says "connected" already before you answer; that is normal. Phones
often show another address than the one you find in their settings. After a refusal the next new
hosts are refused without a question for a minute, then for two, four, up to an hour, so that a
device that keeps trying does not keep your screen (closing and opening Teklatua starts afresh).
The hosts that were paired before this version are allowed already. The question also comes when a
paired host has lost its side and pairs again, and for a host that wants the keyboard without
pairing. If the Flipper cannot tell which pairing belongs to a phone that hides its address, it asks
about the connection only, and a refusal then ends it but removes no pairing (**Settings > Bluetooth
> Paired** can). Allowed hosts are the lines of `/etc/flipper/bt.list`; one without an answer yet has
`new` at its end and is asked about when it connects.

`ble up` makes the Flipper visible to phones and computers (by hand: Bluetooth on does not
advertise until an app types). The name is the argument, else
the line `name=...` in `/etc/ble.conf`, else `Galtzagorriak MINIX`; at most 26 characters.
It advertises once a second: `-i MS` (20 to 10240), else a line `interval=MS` in
`/etc/ble.conf`. Shorter makes a phone find it sooner and costs battery: on the bench, about
4.6 mA on battery at 1000 ms against about 6.7 mA at 100 ms (the gauge's average, 2026-11-30).
It lasts until the next restart. With `start=yes` in `/etc/ble.conf`, `/etc/rc` starts the
stack at every boot without advertising (`ble boot`, in the background, so the boot is not
slowed; with no stack on CPU2 it says so and ends). **Settings > Bluetooth** writes `name=` and `start=` there
(see [Launcher](launcher.md)); `ble status` shows what is set. Advertising uses the battery. Nothing can connect to the Flipper yet; the Flipper itself
can connect to a key finder (`ble beep`).

```
# ble up
# ble scan 10 | blescan
ADDRESS            RSSI BARS       KIND       NAME
C0:11:22:33:44:55  -38 [########]            iTAG
DE:AD:BE:EF:00:01  -83 [##      ] Apple
```

`ble beep` finds a lost key finder (the cheap "iTAG" tags and others with the standard
*Immediate Alert* service): it looks for the device that advertises the name, connects, sets
its alert to "high" for SECS seconds (3; at most 60) and then to "off", and disconnects.

```
# ble beep
# ble beep iTAG 10
ble: no such device near (is it on?)
# ble beep 12:34:56:78:9A:BC 3
```

With an address (as `blescan` prints it; `/r` after it for a random address) there is no scan
first.

Nothing is paired and nothing is kept. Many of these tags also beep once when the connection
ends; that is the tag, not the Flipper. To walk towards a tag instead, use `blescan -F`.

It all needs a BLE stack on CPU2 (`ble: no BLE stack on CPU2` otherwise: see `radio install`),
and BLE full to scan or to beep; BLE light can only advertise. Bluetooth on (Settings) or
`ble up` once after a restart first.

### A Bluetooth keyboard for the Flipper: `blekbd`

A Bluetooth LE keyboard (most Logitech and Lenovo ones that say "Bluetooth" or "BLE"; a keyboard that
only speaks Bluetooth Classic cannot work, the Flipper has no Classic radio) types into the
Flipper: on the **Console** page the keys go to the shell as if typed on the USB terminal (a login
shell and `mined` work with no PC), and on every other screen the arrows are the D-pad, **Enter** is
OK, **Esc** and **Backspace** are Back, and letters go to the console. **F12** is Back everywhere,
so it also leaves the Console page. Bluetooth must be on (Settings > Bluetooth).

```
# blekbd pair              # put the keyboard in pairing mode first; the Flipper shows
                           # "Type 123456 on the keyboard, Enter" (screen note and console)
# blekbd pair -l de-DE     # the keyboard's layout (a Bad USB .kl name; en-US by default)
# blekbd                   # later: press a key on the keyboard, then run this (it waits 60 s)
# blekbd -r &              # the same, and when the keyboard sleeps or goes out of range look for it
                           # again: 10 s every 20 s for as long as it runs (the radio rests between)
# blekbd forget            # the bond and the kept keyboard go at once
```

Running `blekbd -r &` once (put it in `/etc/rc.local` or your own startup script) keeps the keyboard
usable all day, also with the Console page open: wake the keyboard with a key, and it types again
within about 20 seconds. Without `-r`, `blekbd` ends when the keyboard goes.

If the Flipper has lost the keyboard's bond (the Bluetooth bonds were cleared), `blekbd` says
`the bond of the kept keyboard is gone: blekbd pair` and takes no keys until you pair again.

The rules it keeps: pairing only when you start it, with the passkey shown on the Flipper; keys
only from a link the Flipper opened itself to the keyboard you paired and only once the link is
encrypted with that bond. A device that connects to the Flipper (the Flipper as a keyboard for a
computer, `blehid`) is never taken as input. `blekbd` runs together with `blehid` (Teklatua, Slides
or Bad USB over Bluetooth) and with the BLE Devices app: see "Several Bluetooth programs at once"
below. After pairing, the stack's security settings go back to what `blehid` uses, so Teklatua
pairs with a computer exactly as before (the settings belong to the whole stack: pair the keyboard
when no computer is just pairing with the Flipper). The kept
keyboard is `/etc/flipper/kbd` (its address and layout, mode 600). A boot keyboard sends no key
repeat, so a held key types once. The latency-measuring system (`make latcheck`) leaves the
keyboard out, for room: there `blekbd` says the device does not take keys. **(First version, 2026-12-11: not yet tried on the device.)**

### Several Bluetooth programs at once: `bleown`

The Bluetooth stack on CPU2 has one queue of events for the whole Flipper, and the kernel keeps
nothing about it, so two programs reading it took each other's events. That is why `blekbd` once
refused to run while `blehid` ran. Now one small program, `bleown`, is the only reader, and every
Bluetooth program (`blekbd`, `blehid`, `blelog`, `ble`, Zarata's `blezarata`, BLE Devices, the
vaporizer remote) talks to it. You do not start it: the first program that needs Bluetooth does,
and it ends by itself 5 seconds after the last one has gone. While it runs it uses about 1 KB of
RAM; with nothing using Bluetooth it uses none.

What each program gets: the answer to its own commands, the events of its own links (the keyboard
for `blekbd`, the connected computer for `blehid`), and the advertisements while it scans. So you
can type on a Bluetooth keyboard while the Flipper is also a keyboard for your computer, or while
BLE Devices looks at a sensor. A program that ends, or is stopped, has its links closed. Two things
stay the stack's, not the program's: it advertises one name at a time (`blehid` and Zarata's phone
link cannot both be the one that a phone finds), and a stack reset (`ble up`, `ble boot`) is
refused while another program has a link, instead of cutting it.

`bleown` also keeps the **bonds**. They are loaded from the card (`/etc/flipper/bt.keys`) before
the stack starts, and saved about 3 seconds after pairing and when `bleown` ends, so a keyboard
paired with `blekbd` alone is still paired after a restart (before, only `blehid` saved the
bonds). `blekbd forget` and `blehid -f` are saved the same way. If `bleown` is not installed, the
programs open the radio themselves as before, one at a time.

### Phone leash: a warning when the phone goes out of reach

The Flipper can warn you when you walk away from your phone, or the phone from it. Pair the
phone with the Flipper first (**Settings > Bluetooth** to `leash`, or `on` with Teklatua open,
then pair it from the phone's Bluetooth settings; the pairing is kept on the card, as for the
keyboard). Then
choose **Settings > Bluetooth: leash** (or put `leash=yes` and `start=yes` in `/etc/ble.conf`;
`hid=yes` as well makes the Flipper a keyboard too). `blehid -l` does it from a shell.

While the paired phone is connected, the Flipper rings an **alarm** (`Phone leash`, see
[Timers and alerts](timers.md); it rings over whatever app is open, also during do-not-disturb)
when:

- **the link is lost out of reach** (the phone has not answered for a few seconds): `Phone out of
  range`; or
- **the signal stays weak** (only if you set `leash_rssi=`): `Phone is far away`.

```
# /etc/ble.conf
name=Galtzagorriak MINIX
start=yes
leash=yes
leash_rssi=-85      # dBm; 0 or absent: only the loss of the link (default)
leash_grace=10      # seconds below it before the alarm (default 10)
```

The signal is read every 2 s and smoothed; -85 dBm is about 5 to 10 metres through a wall, but it
depends on the phone, so try your own values with `blehid -l` in a shell (it prints what it
sees). The alarm rings once; when the signal is back above `leash_rssi` + 5 it can ring again.

What it does **not** do: turning Bluetooth off on the phone (or unpairing there) is a normal
disconnection and does not ring; a device that connects but is not paired rings nothing; and a
phone that does not reconnect on its own after you leave and come back may need a tap in its
Bluetooth settings (some phones drop a keyboard when the screen is off, and reconnect when it
wakes). Advertising and the link use the battery as the plain Bluetooth does.

### Looking at memory: `peek`

```
peek ADDR [BYTES]          (root) BYTES (64) from the hex address ADDR, as 32-bit words
peek -s WORD START END     where the 32-bit WORD is between START and END
```

A tool for bring-up: flash, RAM, and the read-only registers `/dev/mem` allows.

### The radio slot

The stock light stack takes the top ~200 KB of flash. A bigger stack (full
BLE, Zigbee) starts lower. To make sure a later switch never overwrites
installed programs, `/etc/radio.slot` holds the lowest install address of
the stacks on the card that pass the checks (one number, written by
`radio add` and `radio rm`; no file: no slot). The flash between the slot
and the running stack is the **radio slot**:

- `pkg install --flash` and `pkg flash` never put a program there. If a
  program doesn't fit, `pkg` says
  `radio slot: flash from 0x0807F000 reserved for CPU2 stacks on the card`,
  and the program runs from RAM as usual.
- There is no run-time text cache any more: the flash between the
  programs and CPU2 (less a margin of 4 pages) is all for the programs you
  install (`pkg flash`), and nothing is written there on its own. With a
  radio slot, installs stop at the slot, so a switch to the bigger stack
  loses no program.
- `pkg flash` reports `No space left on device` only when the flash is
  really full. After a card was rewritten, the old card's programs still
  hold their pages until an install needs the room; it then drops them
  (they are gone from the card anyway) and goes on.
- If CPU2 ever starts lower than before (a bigger stack), at the next boot
  MINIX treats every installed program and cache copy that now lies past
  the end as gone. Such a program runs from RAM again until you
  `pkg flash` it once more. The console says
  `flash: program at 0x… past the region (SFSA moved): dead`. MINIX
  marks these programs dead in flash once (8 bytes each), so switching
  back to the smaller stack cannot bring back a copy that CPU2 or the
  cache has overwritten in the meantime. With the slot this does not
  happen, because no program is put there in the first place.
- `radio add` refuses a stack that would leave less than 32 KB of cache or
  reach the system, the shared libraries or the launcher. Example: on a
  1 MB part, `ble-thread` (static, 0x0806B000) fits, `ble-thread-dyn`
  (0x08069000) does not.

`radio rm` of the lowest stack makes the slot smaller and returns the space
to `pkg`.

Nothing here writes internal flash or talks to CPU2. `radio` keeps nothing
in memory after it exits.

## 3. The phone link (planned)

The official Flipper mobile app will talk to MINIX over Bluetooth LE, using
its own protocol: the stock serial service and a subset of the stock RPC
(spec R15.7). Nothing has to be installed on the phone. This needs CPU2
running a BLE stack (Phase 15), so it does not work over the air yet.
What exists is the part above the radio: the `rpcd` program on MINIX and
the same code on a PC:

- **libflipperpb**: the stock protobuf (version 0.25, the one stock firmware
  1.3.4 uses), generated with nanopb.
- **The RPC core** (`src/lib/rpcd`): one frame up to 1100 B in each
  direction, 6.1 KB of state per session. It answers:
  - `ping`, `protobuf_version` (0.25), `device_info` (the stock keys plus
    `firmware_origin: Galtzagorriak MINIX`), `power_info`;
  - get and set date and time. A date the phone sends is checked first
    (2000–2099, a real day of the month); it is never taken blindly as
    stock does;
  - storage `info`, `stat`, `list`, `read`, only below `/ext` (paths with
    `..` are refused).
  Anything else gets `ERROR_NOT_IMPLEMENTED` and the link stays up, so the
  app uses what is there.
- **The BLE serial service** (`src/lib/bled`): the stock service and its
  characteristics, MTU handling, and the flow-control credit (the phone
  never sends more than the 1 KB receive buffer has room for).

Pairing data will be kept on the SD card (R15.4), never in internal flash.

### `blescan`: the devices around, and a tracker finder

```
blescan [-t] [FILE]          read the controller's HCI events from FILE (or standard
                             input) until it ends, then list the devices around you,
                             strongest first; -t only the trackers
blescan -F ADDR [FILE]       finder: one line with bars for every report of the device
                             ADDR (AA:BB:CC:DD:EE:FF): the more `#`, the closer
```

```
$ blescan -t /tmp/scan.hci
ADDRESS            RSSI BARS       KIND       NAME
DE:AD:BE:EF:00:01  -60 [#####   ] Tile       Tile
C0:11:22:33:44:55  -78 [###     ] Find My
$ blescan -F C0:11:22:33:44:55 /tmp/scan.hci
[##      ] -80 dBm (avg -80)
[####    ] -70 dBm (avg -78)
```

Walk around with the Flipper and watch the bars grow (hot and cold) to find a lost tracker
(*galdu duzun giltza*, the lost key).

What it knows from the advertisement alone, no connecting: the address, the signal strength
(averaged over the last reports, so the bars do not jump), the name, and a *kind* when the packet
says so: **Find My** (Apple's network: AirTags and others, manufacturer data `4C 00 12`), **Tile**
(service `FEED`/`FEEC`), **SmartTag** (Samsung, service `FD5A`), **Find Hub** (Google's network,
Eddystone service data with frame `40`/`41`), plus plain Eddystone, iBeacon and other Apple
packets. These are guesses from what the packet claims, not proof; a tag that rotates its
address (Apple and Google tags do, every few minutes to 24 hours) shows up as a new device each
time, so use `-F` with the address you see now. At most 16 devices are kept; a weaker newcomer
does not push out a stronger one.

**Status.** The command and its library (`src/lib/blescan`, tested on the PC with recorded
HCI frames) are ready. The source is a stream of HCI events (H4, LE Advertising Report): a file,
a pipe, or the Flipper's own radio: `ble scan 10 | blescan` (above; it needs the BLE full
stack). It needs about 4 KB of memory and writes nothing to flash.

**Not possible: the Flipper as a Bluetooth speaker.** The Flipper's chip has Bluetooth Low
Energy only, not the Classic profile (A2DP) that MP3 players and phones use for music, so it
cannot play their sound. It can still play tunes of its own on the piezo.

### `rpcd` on MINIX

```
rpcd [device]       serve one RPC session on device (default: standard
                    input and output) until it closes or hangs up
```

`rpcd` is the RPC core with the MINIX side added: `device_info` gives
`firmware_version` (the Galtzagorriak release), `firmware_origin` and
`firmware_base`; `power_info` reads `/dev/power` (charge, voltage,
current). Storage requests see `/ext` as `/home/flipper`, the same tree
the stock firmware calls `/ext`. `rpcd` has the rights of the user who
starts it, so it reads only what that user may read.

Setting the time follows R15.7. The phone sends its local time, and MINIX
uses its own `TZ`:

- a difference of 2 s or less is only logged;
- a difference close to a whole number of quarter hours, 45 minutes or
  more, means the phone is in another time zone: `rpcd` logs a notice
  and leaves the clock alone;
- any other difference steps the clock, but only if `rpcd` runs as root.
  Otherwise the app gets an error.

It needs about 16 KB of memory while it runs (6.1 KB of that is the
session) and writes nothing to internal flash. Nothing starts `rpcd` yet.
The second USB serial port and BLE will start it when they exist (planned).
The QEMU self-test (`m2test`) sends it stock frames through a pipe.

### Testing with `rpc.py`

`flipper/tools/rpc.py` speaks the same frames as the app. Today it talks to
the PC build of the RPC core, or to any command that runs `rpcd` with its
input and output on a pipe (`--exec`). Later it will talk to the Flipper's
second USB serial port, and over BLE through a bridge:

```
$ python3 flipper/tools/rpc.py --exec 'RPCD_EXT=/media/sd flipper/tests/rpcd/build/rpcdhost' info
format_major: 3
...
firmware_origin: Galtzagorriak MINIX
$ python3 flipper/tools/rpc.py --exec ... ls /ext
d          0 radio
-          6 agurra.txt
$ python3 flipper/tools/rpc.py --port /dev/ttyACM1 ping kaixo     (planned)
```

Commands: `ping`, `version`, `info`, `power`, `time`, `settime`, `ls`,
`stat`, `df`, `cat`. Build the PC side with
`make -C flipper/tests/rpcd test`.

## Canaries: jamming and followers

The *canary* apps listen and warn, they never transmit (one exception: **Beep** of the tag canary, below, which connects to a finder only when you press it). The rules:

- **Jamming** (`subghz` canary): if the chosen band is loud (default: -60 dBm or stronger) for at least half of the last 6 seconds, or has had no quiet gap of 0.1 s or longer for 6 seconds, the Flipper says so, and says when the band is quiet again for 2 seconds. A short burst, such as the doorbell of your neighbour in Bilbo, does not raise it, and neither does a jammer that pauses now and then: its loud time adds up. If the Flipper sleeps between samples the count starts again, so a sleeping gadget never cries wolf.
- **Follower** (`ble` canary, the **Tag canary** app below): a device that your scans meet again and again, at least 6 times a minute or more apart, for 15 minutes or longer, is flagged once, for example a tracker that travelled with you from the bus to the *etxea*. Someone who only walked past is not flagged.

### Jam canary: is this band being jammed?

The **Jam canary** app (launcher, Tools, next to Spectrum) listens on one band and warns when it
stays loud. Pick the band (433.92 MHz EU, 868.35 MHz EU or 315.00 MHz US) with **Up/Down** and
press **OK**. It listens only, it never sends.

- The screen shows the level (a bar from -110 to -30 dBm, the limit marked by a line), `Quiet`,
  `Loud 1.4 s` while the band is above the limit, and `JAMMING!` once the band has been loud for
  at least half of the last 6 seconds, or has had no quiet gap of 0.1 s or longer for 6 seconds.
  Then the LED is red and the Flipper buzzes once a second, until the band has been quiet for
  2 seconds. `Alarms:` counts them since you started.
- **Left/Right** move the limit between -90 and -40 dBm in steps of 5 (default -60). In a place
  with a strong transmitter nearby, raise it; for a far, weak jammer, lower it. Changing it
  restarts the count.
- A neighbour's doorbell or a car key is a burst of a fraction of a second, so it never raises
  the alarm. A real jammer stays on the band, even if it pauses now and then: its loud time
  adds up, and a jammer that keys faster than a real transmission never leaves a long enough
  quiet gap.
- Back stops listening and returns to the list; the radio goes to sleep when you leave. Nothing
  is saved. Listening for hours keeps the radio on, so it uses battery; the pocket mode with the
  screen off is not there yet.

Example: you lock the car in the car park of the Euskalduna, and the Flipper, held in your
hand on 433.92 MHz, shows a steady `Loud 3.0 s`, `JAMMING!`: something is blocking the key.
Walk a few steps away: if it clears within 2 seconds, it was local.

### Tag canary: the trackers around you

The **Tag canary** app (launcher, package `tagcan`: `pkg install /lib/pkg/tagcan_1.1.tar`)
lists the BLE trackers your Flipper hears, marks the ones that travel with you, helps you find
one and makes a key finder beep. It needs Bluetooth on (Settings > Bluetooth, or `ble up`) and
the full BLE stack.

- **Watch** scans for 8 seconds every 65 seconds (about 12 % of the time) while the window is
  open; **Scan now** does one burst at once. Back ends the app and the watching. Watching uses
  battery: the radio is on for the bursts, and the app says so on its screen. A night of it has
  not been measured yet (#109).
- The list shows each tag: its kind (Find My, Tile, SmartTag, Find Hub, or Finder for the cheap
  "iTAG" key finders), its name if it has one, four bars for the signal and how long it has been
  around (`12m`, `2h`). A tag that **travels with you** is marked `!`, listed first, and the
  Flipper says `A tag follows you!` (a note on the desktop's NOTES page too). The rule is the
  follower rule above: heard six times, a minute or more apart, over 15 minutes.
- Find My and Find Hub tags change their address every few minutes, so the rule cannot follow
  an address for them: for these two kinds it follows the kind ("some Find My tag keeps showing
  up") and counts only sightings closer than about -75 dBm (a few metres), because many phones
  and laptops of other people send Find My packets too. A flag for them means *look in your
  bag*, not *you are being followed*.
- **OK on a tag** opens its page: the signal, **Find** and **Beep 3 s**. **Find** scans for 3
  seconds again and again and shows eight bars and `Cold`, `Warm`, `Very close`: walk, and more
  bars means closer. For a tag that changes its address, Find may lose it.
- **Beep** connects to the finder, sets its Immediate Alert (service 1802) to "high" for 3
  seconds and disconnects (the same as `ble beep AA:BB:CC:DD:EE:FF`, add `/r` for a random
  address). The page then says `Beeped`, or `No beep:` with the reason on the next line (what
  `ble beep` reported, such as `it did not answer the connection`); a beep that has not ended
  after 30 seconds is stopped and says `no answer in time`. It is only for the cheap finders
  (kind Finder). For the big networks the page says
  we cannot: Apple's Find My, Tile, Samsung's SmartTag and Google's Find Hub only let the
  owner's account (or their own app) ring a tag; a call for a non-owner is not something we
  ship from public documentation. What we can do for those is *Find*.
- Nothing is written to a file and no address leaves the Flipper; the list is gone when the app
  ends. The app runs as the user `tagcan` in group `ble`, the only group besides root that may
  open `/dev/ble` (mode 660; `base` makes the group, the package the user).
