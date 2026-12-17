# The Android companion app

`Android/` in the repository is a phone app that works with the Zarata gadget (a Tools app that
records RSSI noise from the Sub-GHz radio). The app takes Zarata's readings, live over Bluetooth LE
or from a `.zrs` log file, works out the delay and the dimension of the phase space, draws the attractor and a recurrence
plot, and can send either picture back to the Flipper's **Phone picture** screen.

The protocol is described in [`Android/docs/PROTOCOL.md`](../../Android/docs/PROTOCOL.md) and, from
the Flipper's side, in the Zarata chapter.

## Install

Build the APK as in [`Android/README.md`](../../Android/README.md) (`Android/build.sh`: plain Java and
the Android SDK tools, no Gradle) and install it with `adb install`. There is no store release.
Android 12 or newer. The app asks for the Bluetooth permission at the first Connect; it has no
Internet permission.

## Use: a log file

This needs no Bluetooth. Record in Zarata on the Flipper, copy the `.zrs` file from
`/home/flipper/zarata/` to the phone (over USB), press **Open .zrs** (Radio, Files) and choose it. The status line
shows the frequency and the number of readings, and the two pictures appear when the analysis is
done (it needs at least 200 readings).

## Use: live over Bluetooth

1. On the Flipper open Zarata and its phone link (the BLE side needs the radio hookup).
2. In the app press **Connect**. It looks for the Zarata service, so the device's name does not
   matter. The status line shows `Connected (MTU 247)`.
3. Choose the frequency: drag the marker along the three bars (the ranges the Flipper's radio can
   listen on, 300-348, 387-464 and 779-928 MHz; nothing between them can be chosen), step with the
   buttons under it, or take one of the four usual frequencies. Press **Start**. If nothing arrives within 2.5 s the Flipper refused
   the start (band not allowed, no radio, or no card).
4. The readings counter climbs; tau (the delay) and m (the dimension) refresh every 300 readings.
   The check box chooses mutual information or autocorrelation for tau.
   Under the delay portrait the same orbit is drawn in 3 dimensions as a body: one finger turns
   it, two fingers pinch to zoom and twist to tilt it; **4-D**, **5-D**, **6-D** embed it in more
   dimensions and show three directions of it at a time, first the three widest, with one axis
   drawn for each dimension (they are not at right angles in such a picture, and an axis that
   leans out of the view is shorter; the line under the title says how much of the spread the
   view shows now). Above 3 dimensions the embedding itself turns as well, so the dimensions
   that are out of the picture come into it: by itself until the picture is touched, and then
   with two fingers dragged together. **Reset** brings back the first view.
   **PECUZAL** under that picture shows the orbit in the PECUZAL embedding instead: its delays are
   chosen one at a time and need not be even (the tile **PECUZAL delays** lists them; the last chart
   shows the continuity statistic with the chosen delays marked). A series that no delay helps, as
   white noise, gets none.
5. **Send attractor** or **Send recurrence** shows that picture on the Flipper. **Save .zrs** (Radio, Files)
   writes the log (ZRS1) to the app's folder.
6. **Stop** ends the recording.

## The tabs

The top line is the state of the link and **Connect**. Under it are two rows of tabs: the
subjects, and the pages of the chosen subject.

| Subject | Pages |
|---|---|
| **Radio** | **Tuning** (the frequency, Start and Stop), **Measurements**, **Phase space**, **Flipper's screen** (the pictures to send), **Files** (Open .zrs and Save .zrs on the phone, and the recordings on the Flipper: a tap fetches one and opens it in the analysis) |
| **RFID**, **NFC**, **1-Wire**, **Infrared** | **Files**: what the Flipper has saved of that kind (`lfrfid`, `nfc`, `ibutton`, `infrared` in `/home/flipper`). A tap fetches a file and shows its text, so the phone is the Flipper's large display for a saved card, key or remote. Reading, writing and emulating from the phone are not there yet. |
| **System** | **Shell** and **Files** (any directory, from `/home/flipper`) |

The pages that reach the Flipper need Zarata open there with **Phone link** on:

- **Shell**: a shell on the Flipper. Type a command and press **Send**, or tap one of the ready
  ones (`uname -a`, `ls -l /`, `free`, `date`). The first one makes the Flipper ask "The phone
  asks for a shell"; press **OK** there. The shell does not echo, so the app shows what you sent.
  **^C** interrupts a running command. **Back** on the Flipper ends the shell.
- **Files** (every one of them): **Refresh** lists, a tap on a directory enters it, **Up** leaves
  it, **Home** goes back to where the page starts. The first request waits for **OK** on the
  Flipper. A tap on a file fetches it into the app's folder (`flipper/`): a Zarata log (`.zrs`)
  is opened in the analysis at once, the start of a text file is shown under the path. A log of
  19 KB takes about 12 s. Nothing on the Flipper can be changed from here.

## Device tests (not done yet)

| What | OK looks like |
| --- | --- |
| Open .zrs with a log from the card | the frequency and count match the Flipper's file; both pictures appear |
| Connect | status `Connected (MTU 247)` within 10 s of Connect, no name needed |
| Start at 433.92 | the counter climbs about 30 per second |
| A weak link (walk away 10 m) | readings continue; after a hole the app asks for a resend and the counter fills in |
| Start on a band the region forbids | `No data: the Flipper refused the start` after about 2.5 s |
| Send attractor | the Flipper's Phone picture shows the same picture as the preview, not mirrored or upside down |
| Hint line | shows `tau=.. m=..` |
| Save .zrs | the file is the size of the readings plus 16 bytes and the Flipper's own log of the same run starts with the same bytes |
