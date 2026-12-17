# Zarata BLE protocol (phone side notes)

The canonical description is the Flipper side's manual page, `docs/manual/zarata.md` (branch
`claude/project-thread-3oplgv` until it is merged), and its headers `src/lib/zarata/zaratagatt.h`
and `zaratacore.h`. This page records what the Android code assumes, and where in the code.
If the two ever differ, the Flipper side wins; fix `Proto.java`, `ZarataGatt.java` and `Zrs1.java` in `src/org/galtzagorriak/zarata/core/`.

## Service

Look for the service UUID, not a name (the advertised name is not fixed).

| Part | UUID | Access |
| --- | --- | --- |
| Service | `ba01039a-98e4-40f2-af9f-2fe0b22d48fb` | |
| STREAM | `6357f401-a949-4adb-88bc-0b2a5b2e75d6` | notify |
| CONTROL | `2fbc51e5-85c6-46cf-969b-6206900a186d` | write |
| SHOW | `807794ba-86b8-4ee7-930f-b1358a1f5a81` | write without response |

Request MTU 247. STREAM frames are at most 4 + min(64, MTU - 7) bytes.

## STREAM (Flipper to phone)

`offset u32 LE` followed by the bytes of the ZRS1 log from that offset. The first frame (offset 0)
carries the header. A lost frame shows as an offset gap; `StreamAssembler` tracks the holes and
`firstGap` is the offset to resume from.

ZRS1 log, all little endian: 16-byte header, then one signed `int8` dBm per reading (`-128` = no
reading; the phone fills it with the previous value).

| Offset | Size | Field |
| --- | --- | --- |
| 0 | 4 | `ZRS1` |
| 4 | 4 | `freq_hz` u32 |
| 8 | 2 | `interval_ms` u16 (mean time between readings, about 33; 0 = unknown, always 0 in a live stream) |
| 10 | 2 | flags u16 (0) |
| 12 | 4 | start u32 (UTC unix seconds, 0 = clock not set) |

## CONTROL (phone to Flipper)

| Bytes | Meaning |
| --- | --- |
| `01 freq u32` | start recording at `freq` Hz |
| `02` | stop |
| `03 offset u32` | resend from `offset` (at most 16 frames per request) |

There is no acknowledgement: after a start, the first STREAM frame (offset 0) is the answer. If
nothing arrives for about 2 s, the start was refused (band, no radio, no card). The app waits
2.5 s and says so.

## SHOW (phone to Flipper)

The Flipper draws straight into its screen buffer; bad values are ignored whole.

| Bytes | Meaning |
| --- | --- |
| `00` | clear |
| `01 (x y)...` | points |
| `02 offset u16 LE, bytes` | part of a 1024-byte 128x64 bitmap in page layout |
| `03 text` | up to 20 ASCII characters on the hint line |
| `04` | present |

Page layout: 8 pages of 128 bytes, column `c` of page `p` is byte `128 p + c`, bit 0 is the top row
of its page (`PageBitmap`). The app sends `00`, the eight or more `02` chunks (chunk size
`MTU - 6`, at most 241), `03` and `04`, in that order (`ZarataShow.picture`).

## The phone link (shell, files)

A second service, `8d2adc83-db03-4221-a862-ae8a2263dc20`: OUT
`24816161-1ab7-4589-818a-fed795c2fa1c` (notify) and IN `665a7ef4-22c2-4b7a-b0b0-198494e8e2a1`
(write with response; the Flipper takes it on an encrypted link only). A value is a channel byte
and up to 63 bytes (`ZarataBle.writeLink` cuts longer input into such values).

- Channel 4, the shell: bytes for `/bin/sh` and bytes from it. The one-byte value `03` interrupts.
- Channel 5, the files (`FileLink`): the phone sends `L` path, `G` path or `X`; the Flipper
  answers `E` kind (`d`/`f`), size u32 LE, name for each entry of a directory, or `I` size u32 LE
  and `D` bytes for a file, and ends with `Z` status (0 or the Flipper's errno; 13 also for a
  refusal on its screen). A path is at most 62 bytes: a request is one value. A file whose bytes
  do not add up to the size it named is reported as failed, since a notification can be lost.
  `P` path gives the Flipper a file: after its `A` count (u32 LE, 0: the file is open) the phone
  sends `W` records of up to 62 bytes, each answered by `A` with the bytes taken so far, and
  never more than 8 records ahead of the last count (`FileLink.WINDOW`); `C` size u32 LE closes,
  and `Z` 0 says the file was kept under its name.
- Channel 6, the readers (`ToolLink`): `R` and a command line of at most 62 bytes (`rfid`,
  `ikey`, `ir`, `gpio` or `nfc`; words parted by single spaces, no quoting), `X` stops. The Flipper
  answers `S` (started), `O` bytes (what the command prints), `Z` status (the exit status; 13
  refused, 16 busy with the radio, 126 not one of them, 255 stopped). One request at a time:
  the Flipper hears no second `R` while a command runs. A `Z` 255 with no `S` before it belongs
  to a command given up earlier and is passed over.
- Channel 7, the clock (`ClockLink`): `Q` is answered by `T` seconds since 1970 (u32 LE), sent as
  the Flipper's second changes; the phone takes its own time at the arrival. `S` seconds sets the
  clock, `Z` status answers (0, 13 refused, 1 not set).

Checked against the bench Flipper: the shell with `^C`, a directory listing, and a fetch of a
19 KB log (about 12 s, the same bytes as on the card), also while the shell ran; a tag read
through channel 6 and its file fetched; the clock measured and set. Not yet: `P`, and the
commands other than a read with `rfid`.

## Not yet checked against a real device

Everything above is taken from the Flipper thread's description and host tests on both sides; no
phone has talked to a Flipper yet (the radio side of the Flipper needs its CPU2 hookup first).
