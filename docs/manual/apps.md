# Small apps: Music Player, Clock, Dice, Passport, U2F

These are ports of stock firmware apps (issue #420). Each one is a window app: the launcher draws
it in the same style as every other list, with the title bar at the top and the button hints at
the bottom. Long Back always ends the app.

A page of text with several actions under it (Passport's main screen, a saved file's page) shows
**OK Choose** in the hint line. Up/Down scroll the text, as on any text page. OK puts the cursor
on the first action. Up/Down then move it from action to action, a second OK does the chosen
one, and Back returns to scrolling the text. A page with only one action does it with the first OK.

They come in three packages, so you only install what you want:

    pkg install /lib/pkg/music_1.0.tar     # Music Player
    pkg install /lib/pkg/utils_1.7.tar     # Clock, Dice, Passport
    pkg install /lib/pkg/u2f_1.0.tar       # U2F (below)

Installing adds the launcher lines (`/etc/apps`), and `pkg remove` takes them away again. The apps
run as `nobody` in group `gui`, except U2F, which runs as `u2f`.

## Music Player

It plays songs on the speaker, from `/ext/music_player` (on MINIX `/home/flipper/music_player`,
the stock card's place). It reads two formats, as the stock Music Player does:

- **Flipper Music Format** (`.fmf`):

      Filetype: Flipper Music Format
      Version: 0
      BPM: 120
      Duration: 4
      Octave: 5
      Notes: 8P, 8G5, 4A#5., C6

- **RTTTL** (`.txt` or `.rtttl`), the old ringtone format: `name:d=4,o=5,b=120:8p,8g,4a#.,c6`.

Each note is written `[duration] letter [#] [dots] [octave] [dots]`. The duration is 1 to 128,
where 4 is one beat. The letter is `A`–`G`, or `P` for a rest. The octave is 0 to 8. A part you
leave out takes the header's value (`Duration`, `Octave`, or RTTTL's `d=`, `o=`). One dot makes a
note 1.5 times as long, and each further dot adds half of what the previous one added.

- **The list** shows the songs, paged when there are many. OK plays one. The first row,
  **Songs folder**, opens the [folder picker](#the-folder-picker): choose any folder you may read and
  the app plays the songs from there from now on. The choice is kept in `/home/flipper/.music-folder`
  (one line); if that folder is gone, the app goes back to `/home/flipper/music_player`.
- **The playing screen** shows the song's name and its state (`Playing, 120 BPM`, `Done`,
  `Stopped`, or `Error: bad note, line 6`). **Volume** (0–100 %) changes at once with
  Left/Right. OK on **Stop** stops the song, and OK on **Play again** starts it over. Back goes to
  the list and stops the sound.

The song is never loaded whole: the app reads the file as it plays, so a long song costs no more
memory than a short one. Notes go to the speaker in pieces of at most 100 ms, so Stop and Volume
take effect within 100 ms. The volume is kept only while the app runs, and nothing is written.
The package brings one song, `scale.fmf`, to try it out. Copy your own songs there over USB
([Files to a PC](usb-files.md)), with `pkg get`, or with an SD card reader.

## The folder picker

Window apps can ask for a file or a folder with one shared picker (libgm, `gm_pick`). It is one
window: the first row of a folder pick is **Use this folder**; then **..** (one folder up, also above
the app's own folder, all the way to `/`), the folders (marked `>`) and, when the app asks for a file,
the files of its type. OK on a folder goes into it, OK on a file chooses it, and **Back** returns to
the app without choosing (Back is the desktop's: it goes one window back, so it does not step up a
folder). Only what the app may use is listed: a folder it may not enter and a file it may not read
are left out (the check uses the app's own user and group), and names that start with a dot are
hidden. Rows are read from the folder one page of 8 at a time, so a folder of thousands of files
costs no RAM.

Music Player uses it to choose where its songs are, and every app that opens a file you choose uses it for that: [RFID](devices.md), [NFC](nfc.md), [iButton](ibutton.md), [Sub-GHz and Sub-GHz Remote](subghz.md), [Infrared](infrared.md) and [Teklatua's scripts](usb-gadgets.md). Each of them opens its Saved list (Teklatua: its scripts) in the folder of the file you opened last, also after the app was closed: the folder is kept in a hidden `.lastdir` file in the app's own folder (written only when it changes, made with the folder if it is not there yet), and if that folder is gone the picker starts in the app's own folder. The window apps use `gm_pick`; Infrared and RFID, which draw their own screens, use `ui_pick`, which draws the same screen (title bar, eight rows, `>` after a folder and after `..`, the hint line) and has the same keys: Up and Down move, OK opens or chooses, Back returns to the app. **One rule for every app, new ones too:** wherever an app lets you pick a file or a folder, it uses this picker, and the same one in folder mode (**Use this folder**) to choose where to save. For app writers: `gm_dirrow` (a folder as rows
asked for by index), `gm_dirup`, `gm_dirjoin`, `gm_pick`, and `gm_dirsave`/`gm_dirload` to keep a
chosen folder (for example an app's folder for its assets) in a one-line file the app names; they
are in `src/lib/gm` with a host test (`flipper/tests/gmdir`). A path that is handed on to another
app with Open must fit one window record (about 115 characters); the picker itself takes paths up
to 255.

## Clock

The time in big digits, with the weekday and the date below it. OK switches the date between
`Sat 21 Nov 2026` and `2026-11-21`. The screen changes once a minute. Unlike stock's clock it
shows no seconds, so the device stays asleep between minutes. The app itself wakes only once an
hour and at midnight, to change the date.

## Dice

Pick the **Die** (Coin, d4, d6, d8, d10, d12, d20, d100) and the **Count** (1–9) with Left/Right,
then press OK on **Roll**. The result line shows each die, or `H`/`T` for a coin, and the sum. The
numbers come from `/dev/random`, the Flipper's hardware random number generator, and every face is
equally likely.

## Passport

Open it for the first time and a small **galtzagorri** is born. The first screen is nearly empty:
a dot, and for the **first five minutes** only **Water** and **Info** are there; a line says `It wakes in N min` and
that food and work come then (water is the only thing it needs at once). After five minutes it shows a face, the three needs and
**Give food**, **Work** and **Dress**. If a line says `(not saved: error N)` the card is not keeping the pet's file (`/home/flipper/.pet`) and it is born again at every opening: 13 means no permission on the folder, 30 a read-only card, 28 a full one.
If **Work** says `No task list: install utils`, install the package again (below).
If you were curious enough to open it, you keep it: there is no way to hand it back.

It needs three things. **Water** (Give water, 10 days at most without), **food** (Give food, 20
days; beans first, then lentils, chickpeas, peas, carrots, mushrooms, apples and hazelnuts as it
grows; each galtzagorri has a favourite that gives it a little extra) and **work** (Work, 2 days
at birth, up to 7 days when it is old; it grows hardier, a day more for every 20 days of life).
The screen shows how long each need can still wait. **Work** offers three jobs: knitting a scarf
for the Flipper, polishing the buttons and so on; pick one and the pet works for the minutes shown.
Back stops it; stopped after half the time still counts for half. The jobs are lines in
`/usr/share/pet/tasks` (one per line, tab separated: id, kind, minutes, needs, flags, title), so an
update can bring more. **Dress** lets it wear what it has earned: a hat on day 3, a scarf on day 7,
boots on day 14, a cloak after 20 jobs, glasses after 50. One of the jobs is **hunting for a
hidden poem**: a little made-up rhyme, 4 lines of 2 words each, kept on the card only as the
classic crypt(3) DES hash of each line (the algorithm nobody uses any more - too weak for real
passwords, which is exactly why it can be brute-forced for fun; see spec). Each run of the job
tries more word pairs from its own 16-word dictionary; found lines show under Info as they are
recovered, and once all 4 are found the whole rhyme is there to read. Nothing to do with the real
root account: these are the game's own data file, not `/etc/shadow`, and no privilege is needed to
try a guess.

**Using the Flipper counts as work.** Every minute the screen is on pushes the work clock forward
by four minutes, up to eight hours a day, so if you use the Flipper daily the galtzagorri never needs
a job. (Until the kernel reports the screen time in `/dev/power`, each time you open Passport
counts as five minutes.)

Nothing runs while Passport is closed: the pet's state is a few timestamps in `/home/flipper/.pet`
compared with the clock when you open it, so it costs no memory, and it is written only when you do
something. **Set the clock first** (Settings): without it the pet cannot be born. If it goes past a
limit it dies, and only a **hard reset** brings it back (a factory reset, or deleting
`/home/flipper/.pet` yourself). *Zer moduz, txiki?* The old Passport lines (name, system, how long
it has been on, battery) are under **Info**.

Install the package again (`utils_1.7.tar`) to get the pet and its job list.

## U2F

U2F makes the Flipper a two-factor security key for websites, as on stock.

    pkg install /lib/pkg/u2f_1.1.tar

It needs a system of the same release (a new kernel, not only the packages).

1. Plug the USB cable into the computer and open **Tools > U2F**. While the app is open the
   Flipper is a U2F key **and nothing else**: the serial console, files over USB and the USB
   keyboard are away. Back ends it, and they return.
2. On the site, choose to add a security key (or to log in with it). When the site asks, the
   Flipper shows **Register** or **Log in**. OK on **Confirm** allows it, and Back refuses. The
   OK counts for 10 seconds; the question goes away if the site stops asking.

Linux, Windows and macOS need no driver. A site may call it a "security key". Nothing is signed
without your OK, unless the site only checks whether a key is yours, or asks for a login without
presence. There is no PIN (U2F has none), and it is not a passkey (FIDO2): a site that wants
FIDO2 only will not take it.

*Giltza* (key): the Flipper is now yours to the sites you register.

The app runs as its own user `u2f` (group `usb`). The program is set-uid root only to open the
USB line, and gives that up before it does anything else.

If the app says `USB busy, or old system`, end the USB drive (`usbdrive off`) or update the
system. If the console does not come back after the app was killed, open U2F once more and leave
it with Back, or run `usbdrive off` on the Flipper.

### The key files

All in `/ext/u2f` (on MINIX `/home/flipper/u2f`, owned by `u2f`, mode 700):

| File | What | Who makes it |
|---|---|---|
| `assets/cert.der` | the attestation certificate, DER, at most 768 bytes | the app, at its first start (or you) |
| `assets/cert_key.u2f` | its private key, stock's format with `Type: 2` (not encrypted) | the app, at its first start (or you) |
| `minix.key` | the device key: 32 random bytes from `/dev/random` | the app, at its first start |
| `minix.cnt` | the login counter | the app, at every login |

- **No certificate or key is shipped.** At its first start the app makes its own pair: a
  P-256 key and a self-signed certificate named `Galtzagorriak U2F`. Sites take it as it is.
  To use a pair of your own instead, delete both files and copy yours as root, then
  `chown u2f` and `chmod 600` them. Logins you registered keep working: they depend on
  `minix.key`, not on the certificate. With only one of the two files there the app waits for the
  other. `cert_key.u2f` looks like this (32 bytes in hex):

      Filetype: Flipper U2F Certificate Key File
      Version: 1
      Type: 2
      Data: 1A 2B ... (32 bytes)

  A `cert_key.u2f` of `Type: 0` or `1` is encrypted with a key that only the stock Flipper's radio
  core (CPU2) holds. MINIX does not use CPU2 for this, so the app refuses such a file and says so.
- Stock's own `key.u2f` and `cnt.u2f` are encrypted the same way, so MINIX leaves them alone and
  keeps its own `minix.key` and `minix.cnt` next to them. A card moved back to stock still has the
  stock keys. The other side of this: sites registered on stock must be registered again on
  MINIX, and the other way round.
- `minix.key` and `minix.cnt` are mode 0600 and live on the SD card, never in internal flash. Each
  file is written to a new `.tmp` file that then replaces the old one, so a power cut leaves the
  old file or the new one. A login is one small write to the card.
- The counter is saved before the signature leaves. If it cannot be saved, the site gets an
  error and nothing is signed, so no counter value is ever used twice. If `minix.cnt` (or
  `minix.key`) exists but cannot be read, the app stops and says so instead of starting again
  from 0. Fix or remove the file by hand. It says the same when it gets no random numbers for a new
  `minix.key` (nothing is written: open the app again), and for a `minix.key` of zeros.
- Anyone who can read the SD card can copy `minix.key`, so keep the card safe. On stock the key is
  encrypted by CPU2.
