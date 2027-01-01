# Reminders and the alarm clock (`remind`, `alarm`)

Two apps on top of [timers and alerts](timers.md) (spec 7b.1, 7b.2). Both keep nothing in RAM
while they are closed: each reminder or alarm is a timer file in `/var/timers`, `timed` fires it
and `alert` rings. You only open an app to change your reminders or alarms, see what you have
done today, or use the desk clock.

## Installing

```
pkg install /lib/pkg/timed_2.6.tar     # needed by both
pkg install /lib/pkg/remind_1.5.tar
pkg install /lib/pkg/alarm_2.5.tar
```

Each package adds its own user (`remind`, uid 21; `alarm`, uid 22; both in group `timers`), a line
on the launcher (**Kanpaia**, "bell" in Basque, for the reminders, and **Ordua**, "the hour",
for the alarm clock) and its data directory
`/home/flipper/apps_data/remind` or `…/alarm` (mode 700, the app's user). The programs go into
the internal flash at install time (`Flash: yes`), so their code is not copied into RAM.
`pkg remove` takes the app off the launcher; your timers, your data and the user stay, and
installing the package again brings everything back.

Kanpaia and Ordua are [window apps](launcher.md) (spec K.8, `Type: window`): their launcher lines
are `Kanpaia:remind:@bell:=/usr/bin/remind` and `Ordua:alarm:@alarm:=/usr/bin/alarm`, so the
launcher starts each directly as its own user and draws its windows itself. An app can only touch
its own timers and files. Installing `remind` 1.1 or `alarm` 1.1 over 1.0 turns the old launcher
line into the new one.

## Remind (Kanpaia)

The launcher draws every window, moves the cursor and changes the values; Kanpaia only describes
them and sleeps until you press OK, so the keys never wait for it. Back goes one window back and
closes the app on the first one. Nothing of it stays in RAM after that.

**Main window:**

| row | right side | OK |
|---|---|---|
| Today | reminders marked done today | the reminders that ring today, by their next time (`rang`: none left today) |
| Upcoming | how many reminders there are | every reminder by its next time: `14:30` today, `Tu 09:00` this week, `11-24 09:00` later, `--` never again |
| History | marked done in the last 7 days | the last 64 times you marked one done, newest first |
| + New reminder | | an empty form |

Long lists come 8 rows at a time; the launcher fetches the next page when the cursor reaches the
edge, so the RAM stays the same however many reminders or log lines there are. OK on a reminder in
any list opens its form.

**Form** (Up/Down: row; Left/Right or OK: change; OK on a time, date or days row edits it one
field at a time; Back: cancel):

| row | values |
|---|---|
| Text | OK opens the keyboard (up to 40 characters; default "Drink a glass of water") |
| Repeat | `once`, `daily`, `interval` |
| Date | `once`: the day |
| Time | `once`, `daily`: when it rings; `interval`: the start of the window (default 09:00) |
| Until | `interval`: the end of the window (default 17:00) |
| Every | `interval`: 5 … 240 minutes in 5-minute steps (default 30) |
| Days | `daily`, `interval`: the days of the week |
| Snooze | off, 5, 10, 15, 30 minutes for Up/Down on the alert |
| Sound, Vibro, LED | what the alert uses (do-not-disturb and `/etc/notify.conf` still apply) |
| Save, Delete | OK on them; Delete only on a reminder that exists |

Save checks the form first: a text, a time still to come for `once`, at least one day, and Time
before Until for `interval`. When something is missing, the form's title tells you what, and
nothing is written. Kanpaia keeps up to 32 reminders (`remind-1` … ); a reminder file written by
older versions with Ring at To (`Inclusive: yes`) keeps it.

When a reminder rings, **OK** on the alert counts it as done: `alert` appends one line,
`TIME remind-N`, to `/home/flipper/apps_data/remind/log`, as the user `remind`. Back
(dismiss) and snooze do not count.

From the shell:

```
remind -s        # today 3
                 # week 0 2 5 4 0 1 3   (6 days ago … today)
```

## Alarm (Ordua)

Ordua is a window app: it only describes its screens, and the launcher draws them in the same
style as its own lists, moves the cursor and changes the values. Up/Down move, Left/Right change
the value of the row under the cursor, OK on a time or days row edits it field by field, OK on
a label row opens the keyboard. The hint line at the bottom says what the keys do on that row.
Back goes back one screen; on the list it closes Ordua, which then takes no RAM at all.

**List:** the first row is **Desk clock**, or, while an alarm is on, when the next one rings
(`Next today 11:10`, `Next Mon 11:00`): after saving you see at once that an alarm set for
weekdays only will ring on Monday. Then **+ New alarm** (not shown once there are 14 alarms), then your alarms
with their time, label and days (`MTWTF--`), `once` or `off`. OK edits one.

**Edit form:**

| row | values |
|---|---|
| Time | the time, local; OK, then Up/Down change the hour or the minute, Left/Right move between them, OK ends |
| Repeat | `on days` (with Days) or `once` (the next time it comes) |
| Days | OK, then Left/Right move along `MTWTFSS`, Up/Down switch the day on or off, OK ends |
| Label | the keyboard, up to 12 characters (new alarms: `Alarm`) |
| On | off keeps the alarm but switches it off |
| Ring settings | opens the next screen |
| Save, Delete | OK on them; both go back to the list |

Back on the form leaves it without saving. Save with `on days` and no day checked says so and
keeps the form.

**Ring settings** (Back returns to the form; Save there keeps them):

| row | values |
|---|---|
| Mode | `escalating` (new alarms): it gets stronger the longer you do not answer. The rings come closer (5, 5, 4, 4, 3, 3, 2, 2 s apart, then every second), a single beep becomes the full sound, then LED and screen flash join in, and the volume rises from a fifth of **Volume** to all of it. `steady`: everything at once, at **Volume**, a ring every second. In both modes the vibration starts at once (see **Vibro**) |
| Stage | `escalating`: 10 (default) … 120 s per stage, in steps of 10; with 10 s the sound and volume reach full together with the rhythm, about 30 s in |
| Volume | 10–100 % in steps of 10 (a cubic curve, as on the stock firmware: 50 % is much quieter than 100 %) |
| Beep | on/off: the speaker |
| Sound | `melody` (the tune) or `single` (beeps of one note) |
| Melody | the built-in `beep`, `chime`, `rise`, `classic`, `gentle`, `pips`, and the three **1980s digital-watch** tunes `watch` (a rising arpeggio, as an hourly chime), `hourly` (double chirps) and `jingle` (a short square-wave tune), and four **pocket-game** blips, `catch` (rising blips), `eggs` (the egg-catching rhythm), `game` (the game-over slide) and `duel` (a fast two-tone race), then short arrangements of old tunes, `marsel` (La Marseillaise, the French anthem, first phrases, fast), `saints` (When the Saints Go Marching In), `ode` (Ode to Joy), `elise` (Für Elise), `bolero` (Ravel's Bolero, both themes as in the user's cello and piano sheet, about 36 s: the longest tune, the alarm plays it through once), `korob` (Korobeiniki), `moon` (Beethoven's Moonlight Sonata: the triplet arpeggio, then the melody, a little faster than adagio), `spy`, an original spy-film style riff, `toccata` (the opening of Bach's Toccata and Fugue in D minor, transposed to E minor, as in the guitar sheet: the mordent, the run down, again an octave lower) and `rising` (the House of the Rising Sun, the traditional melody, in C minor), and `chirp`, fast chirps up and down at 2 to 4 kHz, where the piezo is loudest (the most annoying one: for heavy sleepers), then your own tone files (below) |
| Own chirp | opens the chirp editor (below) |
| Vibro | `off`, `on` or `rhythm`. `on`: the vibration runs from the first ring in its own rhythm, 0.2 s on and 1 s off at first, the pulse growing and the pause shrinking evenly over 10 s to 0.5 s on and 0.1 s off, then so to the end. `rhythm`: while the melody plays, the vibration plays along with it: `bolero` has its own snare-drum part (the side drum's two bars, a long stroke on each main beat and short ones on the triplets), any other tune gets a pulse on each new note; between rings and with a single tone it falls back to the `on` rhythm |
| LED blink, Screen flash | on/off each; the screen flash blinks the backlight and leaves it as it was afterwards. With the vibration on, an alarm's screen lights together with each pulse |
| Snooze | off, 5, 10, 15, 20, 30 minutes |
| Ring for | 1, 5, 10, 15, 30, 60 minutes before it gives up |
| Test | rings with these settings in 2 to 3 s, as the alarm will once it is at full strength: the melody at **Volume**, the vibration, LED and screen flash from the start (an escalating alarm's quiet first stages are skipped). Back stops it, and it gives up after a minute; no snooze. The alarm need not be saved first, and the test does not save it (it is a one-off timer `alarm-test`, which `timed` rings and deletes) |

An alarm **always rings** as set — its outputs and its own volume — also in do-not-disturb and
when the volume of reminders (`/etc/notify.conf`, `Volume`) is 0. It does not need Ordua or the
launcher: `timed` and `alert` ring it, over whatever app is open. The alert shows the title on
the top bar, the time in large digits and the text centred below it.

**Your own tone:** put an RTTTL file `tone.rtttl` (or `tone.txt`) or a Flipper music file
`tone.fmf` into `/home/flipper/apps_data/alarm/` (as root or the user `alarm`, readable by
`alarm`); the Melody row offers it after the built-in ones, by the tune's own name (at most
three files: the one the alarm has, then those of `tone.fmf`, `tone.rtttl`, `tone.txt` and
`chirp.txt` that are there). An alarm made by the older Ordua with
another file name keeps it, and the Melody row shows it. A tune may have up to 160 notes and the
file up to 1344 bytes.

**Chords** (the user's wish, 2026-12-07): join the pitches of a chord with `+`, and the alarm
plays it as an arpeggio, the pitches in turn, fast:

```
akordy:d=4,o=5,b=102,a=25:1c5+f5+g#5,1c5+d#5+g5,2c5+f5+g#5,2a#4+d5+f5,1c5+d#5+g5
```

The length and dot go with the chord (`4c.+e`); a chord has no rest in it. `a=` in the settings
is how long each pitch sounds, 5 to 100 ms (default 25: 40 ms sounds like a trill, 15 ms almost
like one chord); in a `.fmf` file it is the line `Arpeggio: 25`. Each pitch of a chord counts as
one of the 160 notes. A chord's pitches are not extra vibration pulses with Vibro `rhythm`: the
chord is one note.

**Own chirp** (an idea of the user's): build a two-tone alarm sound and try it at once.

| Row | What it does |
|---|---|
| Shape | `sweep` (glides from A to B and back) or `jump` (A, then B) |
| Tone A, Tone B | the two tones, 200 to 4000 Hz in steps of 100 (the piezo is loudest at 2 to 4 kHz) |
| Rate | cycles a second, 1 to 20 |
| Sound | the part of each cycle that sounds, 10 to 100 %; the rest is quiet |
| On A | the part of the sound on A (a sweep: going up), 10 to 90 % |
| Length | 1 to 5 seconds a ring (at most 64 notes: a high rate with a long length is cut) |
| Try | plays it now, at the alarm's volume |
| Save as melody | writes `chirp.txt` into `/home/flipper/apps_data/alarm/` and makes it the alarm's melody; then Save the alarm |

`chirp.txt` is a short text that any tone field reads, e.g.:

```
Chirp: sweep
A: 2100
B: 4000
Rate: 2
Duty: 80
Balance: 50
Length: 2
```

How much of a tune rings: an alarm plays up to 15 seconds of it at each ring (and at most 64
notes), a reminder or a notice up to 3 seconds; the rest is cut. The piezo is loudest between
about 1 and 4 kHz: write a tune in octaves 6 and 7 (`c6` is 1047 Hz); below 500 Hz it is
hardly heard.

An alarm that is **off** is kept as `/home/flipper/apps_data/alarm/alarm-N.off`, so `timed`
never looks at it; switching it on moves it back to `/var/timers/alarm-N`. Ordua uses the ids
`alarm-1` to `alarm-14`.

**Desk clock:** the launcher draws a large clock and keeps it to the minute, with the date and
weekday (and the temperature) in the title bar, today's holiday under the time and the name day on the bottom line; Ordua
gives the next alarm (`Next today 07:00`, or `Next Tue 07:00` when it is on another day;
`No alarm on`). The alarm's label is shown only by a clock skin that asks for it. See *The desk
clock* in the Launcher chapter. Ordua sleeps meanwhile (no wake-ups). Back returns to the
list. The backlight follows the system setting (Settings → Display). When an alarm has rung
over the desk clock, the lock screen or the launcher, it is drawn again at once when the alarm screen goes (it used to
show the old time until the next minute).
The time is in seven-segment digits. The desk clock can also be the launcher's lock screen
(Settings → Auto off → `Lock clock: desk clock`): the launcher then opens Ordua at the desk clock
when it locks, and only Back, OK, Back in a row leave it.

The two small circles are configurable (Settings → Auto off): `Lock dots` draws a circle for the alarms and one for the reminders (filled when armed, an outline when not) and, right of the time, a 5-pixel pie for each: the time left to the next alarm or reminder over two 12-hour laps (see the Launcher chapter). `Lock clock: watch` or `custom` draws the desk clock from a layout file (an 80s digital watch, or your own): see *Clock skins* in the Launcher chapter.

From the shell:

```
alarm -n         # alarm-1 1794985200 07:00 Wake up   (id, time in seconds, local time, label)
```

## Limitations

- **RAM while open** (`free -v` before and after): Kanpaia **4.0 KB** (it was 15.6 KB as a
  full-screen app), Ordua **4.3 KB** (it was 16.1 KB; ACK8.3: at most 4.5 KB): no GUI
  library, screen buffer or thread, only the form, the time-zone data of `localtime` and the
  stack. Both take nothing while closed.
- The desk clock works out the next alarm and the next reminder when it opens, and again within a
  minute after one of them was due. A snooze is not shown. An alarm that you add or remove from the
  shell, or a reminder that you remove there, counts when the desk clock opens the next time; after
  you add or change a reminder's file by hand, run `remind -p` as root.
- The timer file of a reminder can be read by Kanpaia only, because your text is in it. Next to it
  Kanpaia keeps a public note, `/var/timers/.remind-N`, with the times and the sound and
  snooze settings, but never your text; the desk clock reads that. `remind -p` (as root) writes the
  notes again, for example after you copied timer files back.
- The desk clock no longer sets the backlight itself (the old Left/Right `auto`/`dim`/`on`);
  a `Light:` line left in `apps_data/alarm/settings` is ignored.

## Where they write

Everything is on the SD card: the timer files in `/var/timers`, the reminder log (one ~20-byte line
per OK) and off alarms in `/home/flipper/apps_data/<app>/`.
Nothing is written to the internal flash at run time; the programs are written there once, by
`pkg install`.

### Sound files as alarm tones (coming)

After the watch melodies, an alarm will be able to play a WAV file from the SD card through the beeper: plain PCM, 8 or 16 bit, mono or stereo, 8 kHz is plenty (the piezo has no deep bass anyway). Short files only, a few seconds: a *kaixo* or a rooster. `beep -w` already plays such files ([The speaker](devices.md#the-speaker-and-its-volume-devspeaker-beep)); alarms do not use them yet.

**Notes on the tunes (2026-12-06).** `troll` is gone: an alarm that still says `Tone: troll` plays `bolero` and shows it in the Melody row. An alarm rings a tune for up to 45 s (a reminder 3 s), and a tune may now have up to 128 notes (it was 64). A repeated note is cut a little short so that you hear each stroke. Pitches are the nearest whole Hz of equal temperament (A4 = 440 Hz); the low notes of `bolero` (262 to 400 Hz) are quieter on the piezo than the high ones, as always. On 2026-12-07 `bolero` was set right against the sheet: one wrong note (B for A in the second bar), a missing bar (G F E D E F G A G) and a last C two bars long instead of an eighth.

**Feast days.** On 6 December and on 24, 25 and 26 December every alarm (and its snoozes) plays Jingle Bells, whatever its Melody row says: the trumpet line of the user's trumpet and piano sheet, 16 bars, about 40 s. It is not in the Melody list and cannot be chosen; on other days the alarm's own tune plays. Reminders keep their tones. A tune may have up to 160 notes (Jingle Bells has 159), and an own tone file may be up to 1344 bytes (it was 512, so a file of more than about 100 notes fell back to the beep).
