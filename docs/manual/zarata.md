# Zarata: radio noise

**Zarata** (Basque for "the noise") is an app in the `Tools/` folder. It listens to the radio
noise of the Sub-GHz chip at one frequency, draws it as a **delay portrait**, and can write the
readings to the card as a time series. A phone or a PC can take the same series over Bluetooth
and send a picture back for the Flipper to show. It only receives; nothing here transmits.

## What you see

Pick a frequency (433.920, 868.300, 315.000 or 915.000 MHz) and press **OK**. The Flipper reads
the signal strength (RSSI, in dBm) about **25 times a second**: a reading takes about 30 ms, and the app pauses 10 ms after each so that the other programs (the console, a command you type) still run.

The picture is the series against itself, shifted by **tau** readings: each dot is the pair
(the reading *tau* readings ago across, the newest reading up), for the last 128 readings; the
newest is the small cross. The scale follows the readings, so receiver noise fills the box
instead of sitting in a corner. Pure noise gives a blob. A source with a rhythm draws a shape,
and tau decides how open the shape is: that is the whole idea of a delay portrait (the
reconstruction of a phase space from one signal).

| Button | Does |
|---|---|
| Left / Right | tau less / more, by 1 (1 to 100) |
| Up / Down | tau more / less, by 10 |
| OK | start or stop the recording |
| Back | stop and go back to the frequency list |

The bottom line shows tau and, while recording, `REC` and the number of readings; the number
at its right is the newest reading in dBm. At 25 readings a second, tau 4 is about 0.16 s.

## The log (ZRS1)

OK writes `/home/flipper/zarata/Z000.zrs`, `Z001.zrs` and so on (the first free name). The
readings go to the card 256 at a time, so the card is written about once in nine seconds; the
file is complete as far as it goes if the power fails. A recording of one hour is 108 KB.

The file is one 16-byte header and then one byte per reading. All numbers are little endian.

| Offset | Size | Meaning |
|---|---|---|
| 0 | 4 | `ZRS1` |
| 4 | 4 | frequency in Hz |
| 8 | 2 | mean time between two readings in ms (about 40; measured by the recorder and written when it stops, 0 while it runs or if unknown) |
| 10 | 2 | flags, 0 so far (bit 0 will mean: the readings are the 30 ms peaks, not the instants) |
| 12 | 4 | start, UTC seconds since 1970 (0 if the clock was never set) |
| 16 | n | one signed byte per reading: RSSI in dBm, clamped to -127..0; -128 means the radio gave no reading |

The number of readings is the file size minus 16, so a file that is still growing can be read.
The reading is the RSSI at the start of each 30 ms read (what `/dev/subghz` calls `rssi=`),
not its peak.

`flipper/tools/zarata_show.py LOG.zrs --tau 5` draws a log as text on a PC, and it can send the
picture to a Flipper (below).

## Long surveys (ZRS2)

After the frequency Zarata asks for the mode. **Survey** is for hours, days and seasons: every
minute (or every ten minutes) the radio listens for **10 seconds**, one 8-byte record sums the
window up, and the radio sleeps until the next one. A day of one-minute records is 11.5 KB, a
year of ten-minute records 4.2 MB. The screen shows the number of records, the last window and
the battery; Back stops the survey (a window that was still running is dropped) and closes the
file. The records go to the card ten at a time (once in ten minutes at the fast rate).

The file is `/home/flipper/zarata/S000.zrs`, `S001.zrs` and so on. Little endian, a 16-byte header
and then the records:

| Offset | Size | Meaning |
|---|---|---|
| 0 | 4 | `ZRS2` |
| 4 | 4 | frequency in Hz |
| 8 | 2 | the period in seconds (60 or 600) |
| 10 | 1 | the window in seconds (10) |
| 11 | 1 | the record size, 8 (a reader that sees another number skips what it does not know) |
| 12 | 4 | start, UTC seconds since 1970 (0 if the clock was never set) |

Record `i` is the window that began at start + `i` x period. One record, 8 bytes:

| Byte | Meaning |
|---|---|
| 0..4 | RSSI in dBm, signed: the minimum, the 10th percentile, the median, the 90th percentile, the maximum of the window's readings (-128 each if the window gave no reading) |
| 5 | the battery temperature in half degrees Celsius, signed (49 = 24.5 C) |
| 6 | the battery voltage as (mV - 2800) / 8, unsigned (3912 mV = 139) |
| 7 | flags: bit 0 USB power present, bit 1 charging, bit 2 the window gave no reading |

The temperature and the voltage are there because the chip's RSSI drifts with both: a seasonal
change in the noise is only a change in the air once these are taken out. USB power and charging
change the noise floor too, so they are in the flags. If the Flipper is switched off, the file
just ends; start a new survey and join the files by their start times.

The battery temperature is the Flipper's own (the gauge), so it follows the room only slowly,
and the Flipper's own warmth, if it sits on a charger. For a better reference, record `dht` (an
AM2301) beside it; a future version may read it itself.

`zarata_show.py` reads ZRS1 only so far. Not tested on the device: how much current a survey
draws between windows (the screen goes dark by itself; see the row in issue #109).

## Bluetooth: a phone or a PC as a partner

The Flipper offers one GATT service. The client can start the stream and receive the same bytes
as the file, and can send a picture for the Flipper to draw. The service is written for any
client: the Android companion, a script, a PC.

| | UUID | Kind |
|---|---|---|
| service | `ba01039a-98e4-40f2-af9f-2fe0b22d48fb` | |
| STREAM | `6357f401-a949-4adb-88bc-0b2a5b2e75d6` | notify, Flipper to client |
| CONTROL | `2fbc51e5-85c6-46cf-969b-6206900a186d` | write |
| SHOW | `807794ba-86b8-4ee7-930f-b1358a1f5a81` | write without response |

Ask for an ATT MTU of 247. With the default 23 everything still works, in smaller frames.

**STREAM** value: `offset` (u32) and then the bytes of the ZRS1 log from that offset. The first
frame has offset 0 and carries the header; the readings follow. A frame holds at most 64 log
bytes (MTU - 7 if smaller). A frame the link could not take is dropped but the offset moves on,
so the client sees a gap in the offsets and can ask for the missing part. The header's interval is
0 in the stream; measure it from the arrival of the frames (about 40 ms).

**CONTROL** value:

| Bytes | Does |
|---|---|
| `01` freq (u32, Hz) | start: tune, open a log on the card and stream it. The first STREAM frame (offset 0) is the answer; if none comes in 2 s the start was refused (a frequency outside the Flipper's bands, no radio, no card) |
| `02` | stop |
| `03` offset (u32) | send the log again from offset, at most 16 frames; ask again from where it ended |

While a client records, OK on the Flipper does nothing ("The phone is recording"). A client that
disconnects ends its stream and the log is closed.

**SHOW** value: draws straight into the Flipper's screen; nothing is kept.

| Bytes | Does |
|---|---|
| `00` | clear the screen |
| `01` x y [x y ...] | pixels, x 0..127, y 0..63 (others are ignored) |
| `02` off (u16) bytes | the 1024-byte bitmap of the screen in the Flipper's page layout, from byte `off` on, in pieces (200 bytes is safe). Byte `128 p + c` is the column `c` of rows `8p..8p+7`, bit 0 the top row |
| `03` text | a caption of up to 20 printable ASCII characters on the bottom line |
| `04` | present: show what was drawn |

A value that is too short, too long or out of range is ignored whole. The easy way to show any
picture is `00`, the bitmap in pieces (`02`), maybe a caption (`03`), then `04`.

The Flipper switches to the **Phone picture** view when a client connects ("Connected, Waiting
for a picture" until the first frame) and back to the portrait when it disconnects; **Back**
leaves the picture at any time. The radio keeps listening in both views.

### The Bluetooth side: `blezarata` (for developers)

The service is a state machine (`src/lib/zarata/zaratagatt.c`, host-tested over a fake link) that
Zarata runs itself. The part that talks to CPU2 is `flipper/cmds/blezarata.c`: Zarata starts it
when you switch **Phone link** on and stops it when you switch it off or leave the app, so the
service is there only then and nothing stays in memory otherwise (`blezarata -k` stops it by hand, `-v` prints the stack's events, `-p PID`
ends it when that process has ended). It adds the Zarata service to the running stack without a
reset, so the keyboard's setup and the bonds stay, keeps the handles in `/tmp/zarata.gatt`, and
moves records between the stack and the app through two FIFOs, `/tmp/zarata.dn` (to the app) and
`/tmp/zarata.up` (from the app): one record is `ch` (1 byte), `len` (1 byte) and `len` bytes.
Down: ch 1 a CONTROL write, ch 2 a SHOW write, as the client wrote it; ch 3 the state, three
bytes: connected (0 or 1) and the MTU (u16). Up: ch 0 a STREAM value to notify. It does not start
while `blehid` runs (a keyboard, the leash): one program owns `/dev/ble`'s events at a time. It is
set-uid root because `/dev/ble` is root's and the app runs as nobody.

On the bench Flipper (a phone with the Android companion): the phone connects (MTU 156),
a start from the phone tunes, records and streams, and a picture from the phone is drawn. The
advertising packet carries the service UUID only, not the name (both do not fit in the packet).
A phone that is bonded to the Flipper as its keyboard connects by itself as soon as it
advertises. **The service asks for no pairing**: anyone within range can connect while Phone
link is on, start a recording (a new file on the card each time) and draw on the screen. That is why
**Phone link is off every time Zarata starts**: the last row of the frequency list reads
`Phone link: off`; OK there switches it on (and off again). Switching it on first shows
**Phone link: allow**: tick with OK what the phone may do without asking (Shell, Read files, Write
files, Readers and pins, Set the clock), then OK on `Switch on`; Back leaves the link off. What is
not ticked is still asked on the screen when the phone wants it (and asked again for the next phone,
as before); the ticks hold until the link is switched off, and the list is empty at every switch
on. If Bluetooth is off or in use, the
bottom line says so and the link stays off. The link works next to Teklatua over Bluetooth: a phone that already types through the Flipper (Teklatua, the jiggler) uses Zarata on the same connection, and switching the link off leaves that connection to the keyboard. Switch it off, or leave the app, when you do not want
the service there.
While it is on, Zarata listens for the Bluetooth side's sign of life (one every 2 s); if none
comes for 5 s it opens the connection to it again and starts it if it is gone, so a phone only
has to connect again.

### The phone link: a shell and the files

While Zarata is open, the Flipper offers a second service for the Android companion, a link
that carries more than one subject:

| | UUID | Kind |
|---|---|---|
| service | `8d2adc83-db03-4221-a862-ae8a2263dc20` | |
| OUT | `24816161-1ab7-4589-818a-fed795c2fa1c` | notify, Flipper to phone |
| IN | `665a7ef4-22c2-4b7a-b0b0-198494e8e2a1` | write, on an encrypted link only |

A value is a channel number (1 byte) and up to 63 bytes. `blezarata` passes channels 4 and up
between the phone and the app as FIFO records of the same channel, so a new subject needs
nothing new in the Bluetooth side. Four are served, while one of Zarata's menus is on the screen
(not during a recording, but for what the list says below):

- **4, a shell.** The first bytes from the phone make the Flipper ask "The phone asks for a
  shell"; **OK** starts `/bin/sh -i` as the app's user with the channel as its input and
  output, **Back** refuses. While it runs the screen says so, and Back ends it; it also ends
  when the phone disconnects. There is no terminal behind it: no echo and no line editing; a
  value of the one byte 3 (^C) interrupts what the shell runs.
- **5, the files.** A request is one value: `L` path lists a directory (the answer is one `E`
  record for each entry: kind `d` or `f`, size u32 LE, name), `G` path sends a file (`I` size
  u32 LE, then `D` records with the bytes), `X` stops; every answer ends with `Z` and a status
  (0, or the errno). The first request of each connection asks on the Flipper, "The phone asks
  for the files"; after OK the phone reads what the app's user may read.
  `P` path gives the Flipper a file, under `/home/flipper` only, and asks once more ("The phone
  asks to write files"). The Flipper answers `A` and a u32 count of the bytes it has taken (0 when
  the file is open); the phone sends `W` records with the bytes, each answered by `A` with the new
  count, and keeps a few records ahead of the count at most; `C` and the size (u32 LE) closes.
  The bytes go to `path.part`, which gets the name only when the size agrees, so a transfer that
  breaks leaves the file that was there. Nothing can be removed through this channel.
- **6, the readers.** `R` and a command line runs one of `rfid`, `ikey`, `ir`, `gpio` or `nfc` for the
  phone, and nothing else: the words are parted at spaces and given to the program as they are,
  no shell reads them, and the program starts in `/home/flipper` as the app's user. The first
  request of each connection asks, "The phone asks to use the Flipper's readers and pins". The
  Flipper answers `S` when the program has started, `O` records with what it prints (output and
  errors), and `Z` with its exit status at the end (126: not one of the five; 13: refused; 255:
  stopped). `X` from the phone, **Back** on the Flipper or the phone going away stops it as
  Ctrl-C would, so that an emulation or a read leaves its reader in order; a program that does
  not end within a second is killed. One runs at a time, from a menu only: during a recording
  the answer is `Z` 16 (busy).
- **7, the clock.** `Q` asks the time: the Flipper answers `T` and the seconds since 1970 (u32, unsigned: good until 2106;
  LE) at the moment its second changes, so a phone that notes when the answer came knows the
  Flipper's clock to the delay of the link, and two such measurements some hours apart give the
  drift of the clock. `S` and seconds sets the clock, after "The phone asks to set the Flipper's
  clock" (the seconds the asking took are added); `Z` and a status answers (0 set, 13 refused,
  1 not set). The app runs as nobody and cannot set the clock: it hands the allowed request to
  `blezarata`, which is root's, as a record on their FIFO. The FIFOs belong to the user who
  started the bridge (the app's) with mode 0600, so other local users can neither write such a
  record nor read what a phone sends.

The files and the clock are served from the menus, from the live view and beside a running shell
or reader's command; a shell or a command is started from a menu only. A phone that is also bonded as the Flipper's keyboard keeps the radio
link when its app closes, so the Flipper does not see it leave: a shell stays until **Back**,
and the files stay allowed until that link drops or Zarata is closed.

On the bench Flipper: `uname -a`, `ls -l /`, a `sleep 60` ended by `^C`, a listing, and a 19 KB
log fetched in about 12 s with the same bytes as on the card, also while the shell ran. From the
phone's pages: `rfid -n 40 -o lfrfid/last.rfid` read a tag and the file it left was fetched (111
bytes); a read with no tag ended with status 1 and its message after 20 s; the clock was measured
and set (within a second of a PC's clock afterwards). Not tried on a device yet: giving the
Flipper a file, `ikey`, `ir`, `gpio`, writing and emulating.

Both only work while Phone link is on, and ask on the Flipper's own screen because the Zarata service itself asks for no pairing: a
shell or the files are given only by the person who holds the Flipper.

## Limits

- About 25 readings a second, not more: a read takes 30 ms and a 10 ms pause follows.
- The Flipper keeps 128 readings for the picture. The analysis (the choice of tau, the false
  nearest neighbours) is done by the phone or the PC, not on the Flipper.
- The log is not encrypted; it is on `/home` like your other files.
