# The Android companion app

`Android/` in the repository is a phone app that works with the Zarata gadget (a Tools app that
records RSSI noise from the Sub-GHz radio). The app takes Zarata's readings, live over Bluetooth LE
or from a `.zrs` log file, works out the delay and the dimension of the phase space, draws the attractor and a recurrence
plot, and can send either picture back to the Flipper's **Phone picture** screen.

The protocol is described in [`Android/docs/PROTOCOL.md`](../../Android/docs/PROTOCOL.md) and, from
the Flipper's side, in the Zarata chapter.

## Install

Build the APK as in [`Android/README.md`](../../Android/README.md) (`Android/build.sh`: plain Java and
the Android SDK tools, no Gradle) and install it with `adb install`. There is no store release, but
from 0.1.6 on a release on GitHub has the APK attached as `zarata-vX.Y.Z.apk`, next to
`galtzagorriak-vX.Y.Z.apk`, the game. An app you built yourself is signed with your own key: uninstall
it before you install the one from the release (its settings go).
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
| **Radio** | **Tuning** (the frequency, Start and Stop), **Measurements**, **Statistics**, **Phase space**, **Flipper's screen** (the pictures to send), **Files** (Open .zrs and Save .zrs on the phone, and the recordings on the Flipper: a tap fetches one and opens it in the analysis) |
| **RFID** | **Files**, **Read**, **Write**, **Emulate** |
| **NFC** | **Files**, **Read**, **Write**, **Emulate** |
| **1-Wire** | **Files**, **Read**, **Write**, **Emulate** |
| **Infrared** | **Files**, **Remote**, **Learn** |
| **GPIO** | **Pins** |
| **System** | **Shell**, **Clock**, **Files** (any directory, from `/home/flipper`) |

### The current file

Each subject has one current file, shared by all its pages, and its line is at the top of each
of them: its name, its size, and whether the Flipper has it as it is here. Three things replace
it: **Read** (what the reader saw), a tap on a file in the Flipper's list, and **Open from
phone**. Two buttons under the line keep it: **Save to phone** (the phone asks where) and **Save
to Flipper** (in the directory the list shows, under the name on the Files page; the first time
the Flipper asks "The phone asks to write files"). On **Files** the name can be changed and, for
a text of up to 16 KB, the content too: what is typed is the current file at once. **New**
starts an empty text.

Under the buttons the page says what the card is, in large type: its kind and number, and for
an NFC tag with pages (NTAG, Ultralight) the NDEF message it carries, a link as a link to tap.
The current files and the page that was open are kept when the screen is left: Android ends a
screen now and then, and the app comes back as it was (to be connected again).

**Write**, **Emulate** and **Remote** use the current file. If the Flipper does not have it as
it is (it came from the phone, or was changed), it is saved there first, under its name. So a
card read at one reader can be saved on the phone, opened again another day and emulated,
without leaving the subject's pages.

### The readers

These pages run the Flipper's own commands and show what they print, in large type. The first
one of a connection makes the Flipper ask "The phone asks to use the Flipper's readers and
pins". One command runs at a time; **Stop** ends it. They work while Zarata shows its list of
frequencies, not during a recording (the page then says the Flipper is busy).

- **Read** (RFID: `rfid -n 40`, 20 s; 1-Wire: `ikey read -n 80`, 20 s): what was read is kept on
  the Flipper as `last.rfid` or `last.ibtn` (or under the name given) and becomes the current
  file.
- NFC's **Read** is `nfc -r`: one look, so with no card on the Flipper's back it says so at once;
  its **Write** is `nfc -w` and its **Emulate** `nfc emulate -t 60 -f`.
- **Write** (`rfid write -f`, `ikey write`) writes the current file to a blank; **Emulate**
  (`rfid emulate -f`, `ikey emulate -t 60`) makes the Flipper be it until Stop.
- **Remote** lists the signals of the current file (`ir list`) as buttons; a tap sends one (`ir
  send`). **Learn** adds a signal received from a remote to the current file (`ir learn`), or to
  `learned.ir` when there is none.
- **Pins** shows the eight pins of the header with their levels (`gpio`), and sets each: `in`,
  `up`, `down` (an input: free, pulled up, pulled down), `0`, `1` (driven: mind what is wired to
  it), `off`.

A file or a signal with a space in its name cannot be given to a command: rename the file first.

### Statistics

Mean, standard deviation, skewness and excess kurtosis of the readings; a histogram on the
readings' own grid (RSSI comes in steps) with the normal distribution of the same mean and
deviation over it; and four tests, read at the 5 % level. Two ask whether the readings are
spread as a normal distribution is: Pearson's chi-square on the histogram (bins joined until each
expects 5 readings; the mean and deviation are fitted, so 3 degrees of freedom are taken off)
and Jarque-Bera. Two ask whether a reading tells anything about the next: the runs test about
the median and Ljung-Box on the first 20 autocorrelations. The first two take the readings as
independent, which the other two check: for noise that follows itself, read them with care.

### The clock

**System, Clock** compares the Flipper's clock with the phone's. **Measure** (also done once at
each connection) asks the Flipper's time, which it tells at the moment its second changes, so
the difference is known to the delay of the link (some tens of ms). The measurements are kept
between runs of the app. From the first of a count to the last, once they are 10 minutes apart,
comes the drift: in parts per million, in seconds a day, and as the steps of `rtc cal` (0.954
ppm each) that would mend it. **Set from phone** sets the Flipper's clock after OK on its screen
and starts a new count; so does a jump no drift explains (the clock was set elsewhere). A day
between two measurements gives a drift good to about 1 ppm.

The pages that reach the Flipper need Zarata open there with **Phone link** on:

- **Shell**: a shell on the Flipper. Type a command and press **Send**, or tap one of the ready
  ones (`uname -a`, `ls -l /`, `free`, `date`). The first one makes the Flipper ask "The phone
  asks for a shell"; press **OK** there. The shell does not echo, so the app shows what you sent.
  **^C** interrupts a running command. **Back** on the Flipper ends the shell.
- **Files** (every one of them): **Refresh** lists, a tap on a directory enters it, **Up** leaves
  it, **Home** goes back to where the page starts. The first request waits for **OK** on the
  Flipper. A tap on a file opens it as the subject's current file; a Zarata log (`.zrs`) is also
  opened in the analysis at once. A log of 19 KB takes about 12 s.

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
