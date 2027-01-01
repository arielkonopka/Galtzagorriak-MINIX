# Hardware devices

The Flipper's hardware appears as files under `/dev`, so the shell and any program can use it.
This chapter grows as the drivers arrive; the apps built on them get their own chapters.

## iButton (`/dev/ibutton`)

Reads the ROM of a Dallas 1-Wire key (DS1990A and compatible) held on the iButton contacts.
Members of the `gui` group (the launcher's apps) and root may read it.

```
od -x /dev/ibutton
```

With a key on the contacts this prints its 8-byte ROM: the family code, the 6-byte serial
number and a CRC byte, the same number the stock iButton app shows under "Read". Each read
gives the ROM once, then end of file.

- With no key on the contacts the read fails at once with "No such device" (ENODEV).
- A bad touch (wrong CRC, or a line held low) fails with "I/O error" (EIO); touch again.

A read takes about 10 ms.

The `ikey` command works like the stock firmware's:

```
ikey read                    # wait (10 s) for a key, print "Dallas 01A2B3C4D5E6F7A8" and its family
ikey read -o key.ibtn        # the same, and save it as a stock .ibtn file (with its memory)
ikey write Dallas 01A2B3C4D5E6F7A8
ikey write key.ibtn          # a .ibtn file instead of the key's hex
ikey write -b tm01x Dallas 01A2B3C4D5E6F7A8
ikey copy key.ibtn           # the memory of a DS1992, DS1996 or DS1971 file onto such a key
ikey emulate Dallas 01A2B3C4D5E6F7A8
```

`ikey read` names the family from the ROM's first byte: DS1990, DS1992 (SRAM 128 B), DS1996 (SRAM
8 KB), DS1971 (EEPROM 32 B), DS1420, or DSGeneric for any other. A key may be named by its family
instead of `Dallas` (`ikey emulate DS1992 08A1B2C3D4E5F600`); the ROM is what is sent.

`ikey write` copies a key onto a blank held on the contacts and reads it back; keep the blank on
the contacts until it says "Write success" (a few seconds). The default tries the RW1990 (both
kinds, RW1990.1 and .2), then the TM2004. `-b tm01x` tries a TM01x blank; `-b tm2004` or `-b rw1990`
one family only; `-b all` all of them. The 16 hex digits are the whole ROM, the CRC byte last, as
`ikey read` prints it. `ikey copy` writes the memory from the file's `Sram Data` or `Eeprom Data`
a page at a time through the key's scratchpad and reads it all back; the ROM of such a key is not
changed. Emulating sends the ROM only, not the memory.

`ikey emulate` makes the Flipper the key: hold its iButton contacts to a reader (a door, an
intercom, another Flipper) and the reader gets the ROM, as if from the key itself. It says
"Read by a reader" each time a reader got the whole number, and runs until Ctrl-C (or `-t SECS`).
Readers that ask for the number directly (READ ROM) and those that search the line for keys
(SEARCH ROM) both work. While a key is emulated, reading `/dev/ibutton` and `ikey read`/`write`
say "Resource busy", and the Flipper stays out of its deep sleep: emulation uses more battery.
Programs do it with `ioctl(IBIOCEMU)` (`<minix/ibutton.h>`), which ends when they close the
device or exit.

**Cyfral and Metakom keys** (the Russian intercom keys, spec R6.7 part 3b) use the same command,
with the key as the stock firmware prints it (Cyfral 4 hex digits, Metakom 8):

```
ikey read                    # also prints "Cyfral A1B2" or "Metakom 0305090A"
ikey emulate Cyfral A1B2
ikey emulate -t 30 Metakom 0305090A
```

These keys are not 1-Wire: they send their number over and over as long and short levels on the
contact. `ikey read` tries a Dallas key first, then records the contact's levels and decodes them.
`ikey emulate` plays the key's levels on the contact in a loop. A Metakom number needs every byte
with an even number of 1 bits (readers check it); `ikey` refuses any other.
`ikey write Cyfral A1B2` and `ikey write Metakom 0305090A` write a **TM01x** blank (the only kind
that takes them), compare it and then **finalize** it: a finalized blank cannot be written again.
**On the Flipper** reading looks at the contact through the same comparator the 125 kHz RFID
reader uses (as the stock firmware does): a window of 60 ms every try, the edges timed by DMA, so
nothing waits busily and a key press is still answered at once. Emulating plays the levels from a
timer interrupt, one segment at a time, a few percent of the CPU while it runs; the Flipper stays
out of its deep sleep meanwhile. Both are new (issue #490, part 2) and **have not been tried on a
real intercom key yet**: if `ikey read` finds nothing, switch the 5 V rail on first
(`echo otg on > /dev/power`, as root; the stock firmware does it for every iButton read), and tell
which way it worked. It works in QEMU. Programs use
`ioctl(IBIOCCAPT)` and `ioctl(IBIOCPLAY)` (`<minix/ibutton.h>`) with the line code in
`src/lib/ibkey`.

The iButton app in the launcher ([iButton](ibutton.md)) shows all of this on the screen.

## Voltages on the header pins (`/dev/adc`)

Measures the voltage on the GPIO header pins that have an analog input: PA7, PA6, PA4, PC3,
PC1 and PC0 (PB3 and PB2 have none). Anyone may read it.

```
cat /dev/adc
pa7=1650 pa6=- pa4=- pc3=- pc1=- pc0=> ref=2500
```

Values are in millivolts, from 0 to 2.5 V: the converter measures against the chip's internal
2.5 V reference (`ref`, as the stock firmware does), so a pin above 2.5 V shows `>`. A pin must
never get more than 3.3 V. Only a pin left in its default "off" state (`gpio N off`) is
measured; a pin set up as an input or output shows `-`, so reading never disturbs it. Each read
takes one fresh measurement (16 samples averaged, corrected with the chip's factory
calibration), usually in a few milliseconds while the reference settles, and the converter and
the reference are switched off again afterwards. Continuous sampling and an app with a
voltmeter screen are **(planned)** (spec R6.4, later parts).

### Sampling a pin at a fixed rate (`/dev/adcs`)

For programs that need a waveform (for example the camera finder's light-flicker check):
write the header pin (counted as `gpio` counts them, 0 = pin 2 … 7 = pin 16) and a rate in Hz
(100–100 000), then read: each 2 bytes are one sample, 0–4095 for 0–2.5 V (the reference shown
by `cat /dev/adc` as `ref=`).

```
echo 0 8000 > /dev/adcs                         # pin 2 (PA7) at 8 kHz
dd if=/dev/adcs bs=2000 count=1 | od -d | head  # 1000 samples, 125 ms
```

The samples go straight into the reading program's memory; the read waits until they are all
there. While a stream runs, infrared sending is not possible (they share a timer), and the
Flipper does not go into deep sleep.

## Temperature and humidity: the AM2301 sensor (`dht`)

An AM2301 (also sold as DHT21; the DHT22/AM2302 speaks the same protocol) measures the air
temperature and relative humidity. It has three wires; connect it to the header:

| Wire | Header pin |
|---|---|
| red (power) | 9 (3.3 V) |
| black (ground) | 8 (GND, next to pin 9), or 11 or 18 |
| yellow (data) | 2 (PA7), or any other free pin with `-p` |

The module has its own pull-up on the data wire; nothing else is needed. Then:

```
dht
temp=21.9 rh=40.4
```

Degrees Celsius and percent relative humidity, one line, exit 0; `dht: no answer` and exit 1
when the sensor does not answer (check the black and red wires first: without ground or power
the data wire still reads high, but nothing answers). `-p PIN` takes the header pin as `gpio`
does (`dht -p 4`); `-v` also prints the timed levels of each try. A frame with a bad checksum
is tried again, up to three times, 2 s apart (the sensor needs 2 s between reads). The kernel
times the answer (`GPIOCDHT` on `/dev/gpio`, `<minix/gpio.h>`) with interrupts enabled; a read
keeps the device task busy for about 7 ms.

With the sensor on pin 2 the desk clock shows the temperature and humidity on its title bar (*The desk clock* in the [Launcher](launcher.md) chapter). A read is refused (`Device busy`) while the pin is an output or a peripheral's. The desk clock reads only a pin that is off (`gpio 2 off`): a pin you set as an input, or an ADC recording, is left alone.

The sensor draws about 50 µA from pin 9 while idle, a few percent of what the Flipper uses
asleep; leave it unplugged for battery measurements that are compared with older ones. The
night test records it next to the battery and the clock: `tools/nightpower.py --ambient-cmd dht`.

`dht -w` watches: `AM2301 on pin 2`, then a line like `17.9 C  38.2 %` about every 3 s until it
is stopped (^C). The GPIO app shows these lines: **Sensor readout**, the pin, **Show readout**.

## A 1-Wire thermometer: the DS18B20 (`owtemp`)

A DS18B20 (also its older relatives DS18S20 and DS1822) is a thermometer on the 1-Wire bus,
often sold sealed in a thin metal tube on a cable. It shares the line of the iButton contacts:

| Wire | Header pin |
|---|---|
| red (power) | 9 (3.3 V) |
| black (ground) | 8, 11 or 18 (GND) |
| yellow (data) | 17 (1-Wire) |

The Flipper's 1-Wire line has its own pull-up; nothing else is needed. Then:

```
owtemp
temp=21.12
```

Degrees Celsius to a sixteenth of a degree (the DS18S20 to about a sixteenth through its
count register), one line, exit 0; `owtemp: no answer` and exit 1 when nothing answers on the
line. A read takes about a second (the 12-bit conversion takes 750 ms). `-v` also prints the
part's ROM (family code 28 for a DS18B20, 10 for a DS18S20, 22 for a DS1822) and its
scratchpad. Only one part may be on the line: `owtemp` addresses it with SKIP ROM and refuses
a ROM with a bad checksum, which is what two parts answering together give. Do not touch an
iButton key to the contacts while a thermometer is connected.

`owtemp -w` watches: the part's name, then a line like `17.43 C` every 2 s until it is
stopped (^C). The iButton app shows these lines: its Read finds the thermometer and offers
**Show readout**. `ikey read` names a thermometer and does not save it as a key.

All 1-Wire timing is the kernel's (`IBIOCRUN` on `/dev/ibutton`, `<minix/ibutton.h>`), so
`owtemp` needs the rights of the iButton apps (root or the `gui` group). Like `dht`, it prints
the line `tools/nightpower.py --ambient-cmd owtemp` reads.

On the user's Flipper a DS18B20 and the AM2301 lying side by side read 0.1 to 0.35 °C apart
once both had settled (about 15 minutes after they were handled); the DS18B20 in its metal
tube follows a change sooner.

## Sub-GHz radio, listening only (`/dev/subghz`)

The Sub-GHz chip (CC1101) can listen on one frequency and report the signal strength there. It
never transmits through this device.

```
echo 433920000 > /dev/subghz    # listen at 433.92 MHz (in Hz)
cat /dev/subghz                  # rssi=-95 peak=-60 freq=433919830
echo 0 > /dev/subghz             # stop
```

Frequencies are those the stock firmware accepts: 300–348, 387–464 and 779–928 MHz; anything else
is refused. `peak` is the strongest of the samples taken during the read (about 30 ms), so short bursts of a
remote are not missed. The frequency read back is what the chip really tuned (in steps of about 400 Hz). The
signal strength is in dBm: around −100 means quiet, a remote pressed nearby shows −40 or more. The
radio keeps listening until `echo 0`, or until nobody has read it for about a minute (it draws
about 15 mA while listening). The **Spectrum** app on the launcher sweeps it across a band
([Sub-GHz](subghz.md#spectrum-what-is-on-the-air-launcher-app)).

## 125 kHz RFID tags (`rfid`, `/dev/rfid`)

Hold a tag (a card, a key fob) flat against the middle of the Flipper's back:

```
rfid
EM4100 04 00 98 3D C5
  FC: 152 Card: 15813 CL:64
  DEZ 8: 09977285
  DEZ 10: 0009977285
```

The first line is the protocol and the tag's data as the stock app shows and saves it (`Data:` in
its `.rfid` files); the lines under it are what the stock app's info screen shows. `rfid -r` also
prints the timings, `-n N` makes up to N attempts of half a second (default 4, more while a tag
has been seen but not yet confirmed), `-o FILE` also saves the tag as a `.rfid` file. When those
short reads find nothing, `rfid` listens for up to 3 seconds more without a gap, which reads
tags whose frames are longer than one short read (EM4100 at RF/32, FDX-B, Viking, Jablotron,
Gallagher...) and the FSK ones (HID, AWID). That listening skips the first 450 ms, while the
field settles, as the stock reader does. If there is still nothing, `rfid` switches the field to
the one PSK tags need (62.5 kHz at 25 %) and listens 2 seconds more for Indala, Keri, Nexwatch
and Idteck. Without a tag it says "no tag", after about 8 seconds. `rfid -c psk` starts with the
PSK field, and `rfid -c 134` uses 134.2 kHz for FDX-B animal tags. Members of `gui`
and root may read `/dev/rfid`: each read turns the field on for half a second and returns the
times between the changes of the tag's signal, in µs, as 32-bit numbers; `ioctl(RFIDIOCCARRIER)`
chooses the field (`<minix/rfid.h>`), and closing the device sets it back to 125 kHz.

`rfid` knows the 25 protocols of the Unleashed firmware (its `lib/lfrfid`, compiled unchanged);
`rfid list` shows them:

| Protocol | Maker | Modulation | Read today | Emulate today |
|---|---|---|---|---|
| EM4100, EM4100/32, EM4100/16 | EM-Micro | Manchester RF/64, /32, /16 | yes | yes |
| Electra | Electra | Manchester RF/64 | yes | yes |
| FDX-B (animal tags) | ISO 11784/5 | diphase RF/32 | yes | yes |
| Viking, Gallagher, Noralsy | | Manchester RF/32 | yes | yes |
| Radio Key | Securakey | Manchester RF/40 | yes | yes |
| Jablotron | Jablotron | diphase RF/64 | yes | yes |
| GProxII | Guardall | biphase RF/64 | yes | yes |
| PAC/Stanley | | direct RF/32 | yes | yes |
| H10301, HIDProx, HIDExt, AWID, FDX-A, Pyramid, Paradox | HID and others | FSK | yes | yes (run list) |
| IoProxXSF | Kantech | FSK | yes | **(planned)** |
| Indala26, Indala224, Idteck, Keri, Nexwatch | Motorola and others | PSK | yes | yes (run list) |

Every protocol can be **written** (below). Apart from EM4100 at RF/64, the protocols have been
tested on the PC so far (`make lfrfidtest`); the checks with real tags and readers follow.
FSK and PSK frames are 540 to 3534 segments long, more than the 512 of the plain emulation;
`rfid emulate` plays them as a run list instead (equal segments in a row are one run: 17 to 201
runs), refilled into a small ring while the reader reads (`ioctl(RFIDIOCEMURUN)`). They have
been checked on the PC, not yet with a reader. IoProxXSF's encoder never repeats exactly, so it
has no loop to play yet.

Reading was checked on the device on 2026-11-19 with T5577 fobs written as HIDProx, AWID,
Indala26, Keri, PAC/Stanley, Electra and EM4100: all seven read. From a second Flipper that
emulates the tag, 18 of 25 protocols read; HIDProx, HIDExt, AWID, Pyramid and Indala224 do not
that way (a Flipper's emulation is a weaker signal than a tag's), and EM4100 at RF/16 is too
fast for the Flipper's receiver, on the stock firmware too.

For tags whose frames are long (FSK, PSK), `ioctl(RFIDIOCSTREAM)` captures without a gap: the
edges go round and round into a ring in the program's memory, `read` says which half is new, and
falling behind is reported (`EOVERFLOW`), never silently. `rfid -s 10` (with `-c psk` for PSK
tags) captures for 10 seconds and prints the halves, edges, overruns and the range of the times:
a quick check that nothing is lost. Long frames are emulated the same way in reverse: `ioctl(RFIDIOCEMURUN)` takes a list of runs
(segments of equal length and load) and the kernel refills a small ring from it while the reader's
own carrier plays it; `rfid emulate -runs EM …` uses it for an EM4100 number.

A tag no decoder knows can be recorded as it is: `rfid raw /home/flipper/tag.ask.raw` (10 s; `-t
SECS` for longer, `-c psk` for PSK tags, Ctrl-C ends it early) writes the signal in the same RAW
format as the Unleashed firmware (`.ask.raw`, `.psk.raw`), so the file can be looked at on a PC
(`flipper/tools/lfrawdump.py FILE`) or on a Flipper with Unleashed.

Writing a blank fob or card (T5577, the common kind; EM4305 is tried next, then the Hitag micro
"magic" chips ID8265, ID8210 and H5.5 with their three passwords, as the Unleashed firmware does;
`-hitag` goes straight to those):

```
rfid write EM 00 DE AD BE EF
written (T5577): EM4100 00 DE AD BE EF
```

Any protocol is written the same way: its name from `rfid list` (case, spaces, `-` and `/` do
not matter; `EM` is EM4100) and its data bytes, or `-f FILE` for a saved `.rfid` file:

```
rfid write viking 12 34 56 78
written (T5577): Viking 12 34 56 78
  ID: 12345678
rfid write H10301 2A 30 39
written (T5577), not read back: H10301 is FSK2a, which rfid reads after T19b
```

Each protocol uses its own block layout (the stock firmware's). A tag of a protocol `rfid` can
read is read back until it is right; an FSK or PSK tag is written once and said to be unchecked.
`-em4305` writes an EM4305 only (the protocols that have an EM4305 layout).

Or copy one tag onto another, without typing the number (any protocol `rfid` can read):

```
rfid copy
read EM4100 04 00 98 3D C5
now put the blank one on
written (T5577): EM4100 04 00 98 3D C5
```

The tag is read back afterwards; "not written" means a locked or password-protected tag (one
written by another cloner may be), or a kind that cannot be written. Each round writes the tag
both ways (T5577, then EM4305); `-n N` sets how many rounds (default 20), because a tag that
wants a password only answers now and then.

### The copier's password

By default `rfid copy` now protects the copy: it makes a **random password**, saves it in your
password dictionary **before** it writes anything, and gives it to the T5577 (the Settings choice
below). The dictionary is a text file on the SD card, one 8-digit hex word per line, `#` starts a
comment: `/home/flipper/lfrfid/assets/t5577_dict_user.lfrfid`. Passwords the copier made carry
`# copy`:

```
rfid copy
read EM4100 04 00 98 3D C5
now put the blank one on
tag password 3A91C07E (new, saved in the dictionary)
written (T5577, password set): EM4100 04 00 98 3D C5
```

`rfid copier` shows the choice, `rfid copier MODE` changes it (the RFID app has the same under
**Copier password**):

| Mode | The copy gets |
|---|---|
| `own` (default) | a new random password every time |
| `previous` | the password of the last copy (the last `# copy` line, so it survives a reboot) |
| `dict HEX` | one password you chose from the dictionary (`rfid copier list` shows them; a word that is not there is added) |
| `legacy` | no password, exactly as before this change; `rfid copy -nopass` does it for one copy |

The file is read a line at a time and only appended to, so it costs no RAM, and the only write is
one short line to the SD card per copy (nothing in the Flipper's own flash). If the line cannot be
saved, nothing is written to the tag. When the blank you put on already has a password (from an
earlier copy, say), and the plain write fails, `rfid copy` tries the 32 newest dictionary words on
it, once each, and tells you which one opened it. The random words have bit 31 clear (31 random bits
are plenty for a door fob; it also means the word can never be mistaken for the lock bit by a tag
that has no password). `-pass HEX`, `-lock` and `-nopass` on the command line win over the
setting; HIDExt and Indala224 fill block 7, so they are copied without a password and `rfid` says
so. **Lagun-ak** (friends): keep the dictionary, it is the only record of the passwords.

`-pass HEX` gives a T5577 that password as well (not for HIDExt and Indala224, which fill
block 7), so that nothing can rewrite it without the word (some door entry systems try to overwrite a copy they find). Write the password down:
changing the tag afterwards needs `-with HEX`, which sends it (the tag keeps the password
unless `-pass` gives a new one). `-lock` instead sets the chip's lock bit, which can
never be undone by anyone, you included. A write to `/dev/rfid` is
a list of field on/off times in µs (on first, an odd count), as `/dev/ir` takes marks and
spaces.

### Emulating a tag

`rfid emulate PROTOCOL BYTES` (or `rfid emulate -f FILE`) makes the Flipper pretend to be that
tag for a reader — hold its back to the reader, Ctrl-C stops:

```
rfid emulate EM 04 00 98 3D C5
emulating EM4100 04 00 98 3D C5; hold to a reader, Ctrl-C to stop
rfid emulate fdx-b 00 12 34 56 78 A0 7C 00 01 00 00
emulating FDX-B 00 12 34 56 78 A0 7C 00 01 00 00
  ID: 020-130630305792
  ...
(215 segments); hold to a reader, Ctrl-C to stop
```

The reader's own field is the clock: the kernel counts the reader's carrier and loads the
antenna in step with it (`ioctl` `RFIDIOCEMU` on `/dev/rfid`), so the waveform cannot drift and
the CPU does nothing while it runs. With no reader near, nothing is sent (a tag is passive).
One frame of the tag must fit 512 steps of the antenna: the protocols marked "Emulate today"
above do; the FSK and PSK ones are **(planned)**.

### The RFID app

The **RFID** app on the launcher ties reading, saving, writing and emulating together, for every
protocol `rfid` knows (the 25 in the table above: EM4100, Electra, HID, Indala, FDX-B ...):

- **Read** — hold a tag to the back. The screen shows the protocol, the data bytes (ten a line) and
  `rfid`'s info lines under them (an Electra's epilogue, a HID's facility code and card number ...).
  OK opens the keyboard with a name filled in (an EM4100: its number in hex, as before; another
  protocol: `Protocol_<hex>`, e.g. `Electra_1A2B3C4D5E6F7081`), cut to what the folder takes (14
  characters on a V1/V2 `/home`); **Ret** saves it to `/home/flipper/lfrfid/<name>.rfid` (the stock `.rfid`
  format, the folder Archive and the PC see over USB). A name another tag already has is refused, and
  the keyboard comes back. Files saved by older versions in `/home/lfrfid` are moved there the first
  time the app starts.
- **Saved** — the **folder picker**: it lists the `.rfid` files of `/home/flipper/lfrfid` and the folders
  (`name >`, as in the window apps), and `..` goes up, also above `/home/flipper`, as far as `/`; only what the app may read is shown, and
  Back returns to the app, as in the window apps (`..` is the way up). Every `.rfid` file is listed; one of a
  protocol the app cannot play says so when you open it. Pick a number to **Emulate** (hold the Flipper to a reader),
  **Write to tag** (onto a blank fob) or **Rename** or **Delete**.
- **Add manually** — type a number (Left/Right pick a byte, Up/Down change it) and save it.

Reading, writing and emulating are the `rfid` command underneath (`rfid`, `rfid write PROTO HEX`,
`rfid emulate PROTO HEX`), so the app does what the command does: a protocol `rfid` cannot emulate
or write says so on the screen, with `rfid`'s reason. FDX-B on its own 134.2 kHz carrier
(`rfid -c 134`) is not tried by **Read**.

### Clearing a password and reading blocks

A tag written by a hardware cloner is often locked with a password, so `rfid write` says
"not written". `rfid clear` takes the password off and makes the tag programmable again:

```
rfid clear
sweeping 126 known passwords...
cleared with 51243648 (a known password): programmable again
```

It writes block 0 with the password bit clear (which is the whole of removing a password) and
reads it back to check, trying no password first, then one given with `-with HEX`, then a
built-in list of the passwords hardware cloners and tools commonly set (from the proxmark3
project). It stops at the first that opens the tag. Many cloners use one of these known
passwords, so a tag they locked is usually recoverable; a truly random password (2^32 of them)
is not, and `rfid clear` says so. The tag's EM4100 number is untouched — only the password is
removed — so after `rfid clear` you can `rfid write` a new number. `-n N` sets how many times
each password is tried (default 20).

`rfid dump [BLOCK]` reads one of a T5577's eight blocks (0 by default) and prints its 32-bit
word; block 0 is the configuration, block 7 holds the password. `-with HEX` sends a password,
needed to read a protected tag's blocks:

```
rfid dump 0
block 0: 00148040
  RF/64, Manchester, 2 data blocks, password off (EM4100 layout)
```

The tag repeats the block's word for as long as the field is on, and the Flipper starts
listening a little after the command, partway into a repetition; the reader also cannot tell
the two polarities of the signal apart. So the word comes in at an unknown starting bit,
maybe inverted. Block 0 has a fixed layout, and `rfid dump` puts it right: of the 64
readings it prints a known configuration, or the only one the T5577 datasheet allows, with
what it means. Other blocks hold any data, so they are printed as read, with a note that
they may be rotated or inverted.

A tag that is read-only (a plain EM4100 chip, not a T5577), or protected and read without
`-with`, ignores the command and keeps broadcasting its number; `rfid dump` says so.

## The clock, its alarm and calibration (`/dev/rtc`, `rtc`)

The Flipper's real-time clock keeps UTC on the battery, also while the Flipper is off. Setting
the time (`date`) now writes it too, so the time survives a reset and power-off, and every
program reads the time from it.

Alarm A of the clock is for the timers and the alarm clock (spec F.2, `timed`: see
[Timers and alerts](timers.md)); the
`rtc` command is the tool underneath, for root and the group `timers`:

```
rtc                 # the alarm, the boot lead, how this boot started, the calibration
rtc alarm +600      # in 10 minutes
rtc alarm off
rtc lead 12         # a switched-off Flipper is started 12 s before the alarm
rtc cal -20         # 19 ppm slower (about 1.6 s a day)
```

- When the alarm fires, INIT gets `SIGRTC` and runs `/usr/lib/timed` if it is installed (also
  once at every boot, and after the time is set).
- **Alarm while off.** If the Flipper is switched off (`halt`, on battery) with an alarm set,
  the clock switches it on again, *lead* seconds early so it has finished booting by then (first
  10 s). `rtc` then says "this boot: by the alarm". On USB power the Flipper does not really
  switch off (the charger keeps it on), so this only works on battery.
- An alarm at most 27 days ahead; further ones fail with "Invalid argument" (timed arms the
  nearest one and moves on).
- The calibration is kept by the clock itself, also while off. One step is 0.954 ppm, about
  0.08 s a day; positive runs faster. Measure the drift against a good clock over some days.

### Raw signal (`/dev/subghzraw`)

What the receiver demodulates (on-off keying), as the times between its changes: 32-bit
little-endian microseconds, carrier first, the same format as `/dev/ir`. Tune with
`/dev/subghz` first; a read waits for the first change and ends after 0.1 s of silence or when
the buffer is full:

```
echo 433920000 > /dev/subghz
ir rx -r -d /dev/subghzraw
```

Without a signal strength threshold (planned) the receiver's noise toggles it too, so a read
fills up with noise at once; FSK remotes (many car keys) do not show at all.

## The speaker and its volume (`/dev/speaker`, `beep`)

Writing plays notes, 4 bytes each: the frequency in Hz and the duration in ms, both 16-bit little
endian; 0 Hz is a rest. Up to 64 notes per write; the write returns when they have played.

**Volume.** A note with the frequency `0xFFFF` sets the volume, 0–100, to its duration field and
plays nothing (a value above 100 counts as 100). It holds for the notes after it, in the same or
later writes, until the next such note or until the device is closed; closing goes back to the
system's default volume, so programs that never set a volume sound at that level. A note of
`0xFFFE` sets the volume the same way and also makes it the system's default, kept over a restart
(Sound in SETTINGS uses it). The default is 100 until something sets it. 100 is the full sound; the loudness follows a
cubic curve, as on the stock firmware (50 is about an eighth of the power, 20 is quiet but
audible, 0 is silent).

```
beep -v 20 1000 300     # a quiet 1 kHz beep
beep -v 100 -c          # the attention call at full volume
```

`alert` (reminders, alarms) uses it for the `Volume:` field and for the escalating ring.

**Four voices.** `synth` plays songs with up to four voices: [its own page](synth.md).

**Samples (WAV).** `beep -w FILE` plays a sound file through the piezo: plain PCM, 8 or 16 bit,
mono or stereo, 1 to 96 kHz. `-v` works as above. Mono at 8 kHz is plenty and plays best: the
piezo has no deep bass, it sounds quieter than a `beep` note, and a larger format may stutter,
because reading it from the card takes longer. A *kaixo* or a rooster fits well.

```
beep -w /home/flipper/kaixo.wav
beep -v 50 -w /home/flipper/kaixo.wav
```

For programs (`<minix/speaker.h>`): a write whose first note is `0xFFFD` carries unsigned 8-bit
mono samples after it, at the rate given in the note's duration field (15625 Hz is exact; other
rates play at the nearest 250000 / n). The write returns when the last sample has been taken, and
a write that follows at once goes on without a gap. A tone written while the last samples still
sound cuts them off.

## Random numbers (`/dev/random`)

Everybody may read it: the STM32WB's true random number generator, with its seed and clock error
checks (spec R3.1). `passwd` takes its salts from it, `pkg` its scratch names. A read may come
back short while the radio core holds the generator; read again for the rest. Writing is accepted
and dropped.

**In QEMU it is not random**: the emulated board has no generator, so the numbers come from a
generator seeded with the uptime in milliseconds (the same sequence for the same boot timing).
Good enough to test with, never for keys. For the same reason (QEMU is slow at SHA-256) `passwd`
in QEMU builds hashes with the fewest rounds, 1000 (`$5$rounds=1000$`); the Flipper uses 5000.

## The status LED (`/dev/led`)

The RGB LED next to the screen. Root and the `gui` group (the launcher's apps) may write it.

Three bytes set red, green and blue directly (0–255 each). A text line starts a pattern.
The first four run in the LED driver chip itself, so the CPU can sleep meanwhile; the colour
sequences (`rainbow`, `ikurrina`, `dual`, `dualsoft`, `morph`) are stepped by the kernel, which wakes the
CPU briefly up to 25 times a second:

```
echo blink red >/dev/led
echo pulse blue >/dev/led
echo 'double #ff8000' >/dev/led
echo 'morph #ff8000 blue' >/dev/led
echo off >/dev/led
```

| pattern | what it does                                  |
|---------|-----------------------------------------------|
| `blink` | a 0.1 s flash about once a second             |
| `fast`  | flashes about five times a second             |
| `double`| two short flashes, then a pause of about 1.6 s|
| `pulse` | fades in and out, about every 1.8 s           |
| `rainbow`| the six colours of the pride flag, 1 s each, gliding into the next in 0.2 s; `gzupdate` shows it while an update installs |
| `ikurrina` | red, green and white, the colours of the Basque flag (the ikurriña), 1 s each, gliding into the next in 0.2 s; `ikurina` works too. The kernel starts it with the boot screen and `/etc/rc` ends it when the launcher takes over |
| `dual A B` | switches between colours A and B every 0.5 s |
| `dualsoft A B` | A and B, 1 s each, gliding into the other in 0.2 s |
| `morph A B` | glides from A to B and back, 10 s for the round |
| `console C` | a short flash of colour C whenever data goes over the USB console, in either direction: you see that the computer is talking to the Flipper |
| `charge M [A [B]]` | the charging light (Settings > Power): what shows while the battery charges, `M` one of `off`, `colour A`, `morph A B`, `ikurrina`, `rainbow`. It does not light the LED now; the kernel shows it when the charger charges (it looks every 2 s) |
| `full off` or `full C` | with power in and the battery full: dark, or colour C |

In the shell, put a line with a `#rrggbb` colour in quotes: an unquoted `#` starts a comment, and
only the words before it would reach the LED.

Colours: `red`, `green`, `blue`, `yellow`, `cyan`, `magenta`, `white`, or any `#rrggbb` (hex,
as on the web, corrected for the LEDs so that `#ff8000` looks orange; very dark colours such as
`#080808` are refused; the charging light keeps 4 bits a channel). An unknown pattern or
colour fails with "Invalid argument" (EINVAL) and leaves the charging light as it was. Setting the colour with three bytes, or `off`,
stops the pattern; the screen's backlight does not (the chip has three
program engines: one fades the backlight, two run the LED). The pattern stops with a reset.
The charging light is the LED's own: a program that lights the LED has it until it writes `off`
(or three zero bytes), and then the charging light comes back if the battery is charging. Its
settings are kept in two of the RTC's backup registers (BKP17R, BKP18R), so they survive a
restart; at every start `/etc/rc` sends them again from Settings, if they were set there (lines
set with `echo` alone stay as they are).

`echo console cyan >/dev/led` is useful when the Flipper is driven from a computer (scripts,
`tools/twoflip.py`): every burst of USB console traffic flashes the LED for 40 ms, with at least
60 ms dark in between. It is off until you switch it on, ends with `echo off >/dev/led` or any
other pattern, and is not kept over a reboot (to have it always, add the line to `/etc/rc.conf`, which `/etc/rc`
reads at every boot).

How the 125 kHz RFID radio works, and what to check when a read or an emulation fails: the
[developer guide chapter 3a](../devguide/part1/03a-rfid-radio.md).

## `wirefind`: metal, mains and data cables (coming)

`wirefind` (in *Tools*) is a detector with three indicators on one screen, and none of them needs extra hardware:

- **Metal**: a wire or metal near the 125 kHz RFID coil detunes it. Hold the Flipper away from the wall, press OK to set the baseline, then bring it close.
- **Mains**: a live wire gives a 50 Hz hum (60 Hz, if you choose it) on an unconnected ADC pin. The beeper pitch follows the strength, and a sensitivity setting (0 to 7) lets you search far away first (aim: 10 to 20 cm in a wall, with a wire as antenna) and then narrow down. A plain wire in the pin helps, a 10 MOhm resistor to ground helps more, but neither is required.
- **Data**: a cable with fast signals makes the radio chip hear a little more noise on a few frequencies than it did away from the wall (experimental). Set the baseline away from the wall, as for metal.

A plain wire shows only *metal*, a live one *metal* and *mains*, a data cable *data*. The thresholds are tuned on the device. *Eskerrik asko*, ready when the sensors arrive.
