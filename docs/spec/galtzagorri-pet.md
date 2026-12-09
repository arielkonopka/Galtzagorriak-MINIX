# Galtzagorri, the virtual pet (replaces Passport)

Design note, 2026-12-07. Status: proposal for the first PR; the core and its host tests come next, the
Sub-GHz meeting after that. The task catalogue (section 5) is meant to grow: new tasks arrive as data.

## 1. The idea

The first time you open **Passport** a small galtzagorri is born. Its first screen is almost empty: a
symbol in ASCII art and a line or two. If you were curious enough to open it, you keep it: there is no
off switch and no way to hand it back. It needs **water**, **food** and **work**:

| Need  | Dies after, with none | Notes |
|-------|----------------------|-------|
| Water | 10 days | |
| Food  | 20 days | beans first, other plant food later |
| Work  | 2 days at birth, up to 7 days when old | it grows hardier (section 3), and your own use of the Flipper counts as work |

A dead galtzagorri stays dead until a hard reset (section 7). Over time **items** appear (clothes first), and
two Flippers can meet over Sub-GHz; ten random traits decide whether their galtzagorriak like each other.
The device facts Passport showed (name, system, uptime, battery) stay, one screen down.

## 2. State, time and RAM (the part that must be small)

**Nothing runs while the app is closed.** The pet lives by arithmetic: state holds *timestamps*, and when
the app opens it compares them with the RTC (UTC, the project's time model). No daemon, no tick, no
write while closed. This is the whole RAM trick: the resident cost of a living pet is 0 B.

State file `/home/flipper/.pet`, two 96-byte slots with a counter and a CRC (the newer valid slot
wins, so a card pulled during a write loses at most one action). Fields (minutes since 2026-01-01 in 32
bits unless said):

- `born`, `last_water`, `last_food`, `last_work`, `died` (0 = alive)
- `seed` (32 bits) and the ten **traits**, 4 bits each (40 bits)
- `items` (bitmask 32 owned) and `worn` (which clothes are on)
- `done` (tasks finished, 16 bits), `streak`, trophies: biggest Mersenne exponent, number of noise
  finds, number of friends met
- `awake_seen`: the last value of the "awake" counter (section 3), to take the difference
- `friends`: up to 8 entries of 4 bytes (peer id 24 bits, liking 8 bits)

Writes: only on an action of yours (water, food, dress, finishing a task, a meeting): a few a day, each
96 bytes on the SD card, **never internal flash**. Big compute state goes to `/home/flipper/.pet.ck`
(section 5.C) and is written at most every 10 minutes while a task runs.

Two programs, so the big one costs RAM only while it works:

| Program | Role | RAM while running | On the card |
|---------|------|-------------------|-------------|
| `passport` | window app (spec K.8, same style as today's Passport: no stdio, no malloc): screen, needs, items, meetings | chmem 2048: stack with the 128 B buffers, about 100 B of pet, a task of 52 B in .bss | about 6 KB |
| `petwork` | runs one task, exits | 0.3 KB for housekeeping tasks, up to 4.5 KB for the Mersenne search (three numbers of 311 words) | about 10 KB |

Task, item and food definitions are **text files read line by line** (never held in RAM): the catalogue can
have hundreds of lines at a cost of 0 B RAM, found by seeking to a line chosen by the pet's seed and the
day. `petwork` is started by `passport` through the existing launcher/exec path, nice'd, and killed when
you leave the screen unless the task is allowed to continue (section 4).

## 3. Resilience and your own use

- **Hardier with age.** Work limit `W = 2 d + min(5 d, age_days / 20)`: 2 days at birth, 3 at day 20, 7 at
  day 100 and then constant. Water and food limits stay 10 and 20 days.
- **Using the Flipper is work.** The kernel keeps a counter of seconds with the backlight on ("awake";
  needs a read-only line in `/dev/power`, to be agreed with the local agent in #110; until it exists the
  pet falls back to the number of times the app was opened). Each awake minute pushes `last_work` forward
  by 4 minutes, at most 8 hours a day. So someone who uses the Flipper daily never has to assign work; the
  pet shows it says "you keep me busy". A Flipper left in a drawer needs the shifts.
- Water and food do **not** get a use credit; they are the part you must come for.

## 4. Running work: bounded, battery friendly, responsive

A **shift** is one task assigned from the app: the app offers 3 tasks drawn from the catalogue (seeded by
the day and the traits, never one of the last 16 done) and you pick one. Rules for every runner, so the UI
and Stop 2 do not regress:

- **Housekeeping and fiction tasks** take seconds or are pure waiting: the pet "works" for the stated
  minutes of wall time with the app open (or the screen dimmed), no CPU load, then the result is shown.
  They end when you leave the app unless the task says `bg` (a `timed` one-off job finishes it later;
  no resident process).
- **Compute tasks** (section 5.C) run at the lowest nice, only while the app is open **or** the charger is
  connected, never within 10 minutes of a timer or alarm, and stop at once on battery below 30 %.
  They checkpoint to the SD card at most every 10 minutes and resume where they stopped. While
  a compute task runs on battery the screen stays on the pet: Stop 2 is not entered, and the screen
  says so (it is the only case).
- **Radio tasks** (Sub-GHz noise, BLE) start only if the radio device can be opened exclusively; if
  something else uses it the task is not offered. They never transmit.
- A task has a hard time limit (`minutes` in the catalogue) and gives the pet its work credit when it
  ends or when you stop it after half the time.

## 5. The catalogue of work

One line per task in `/usr/share/pet/tasks` (tab separated, `#` comments), so updates add tasks without
touching code:

    id    kind    minutes    needs     flags   title (what the pet says)
    h01   sortmenu  1        launcher  -       Putting the menu in order
    c03   mersenne  20       power     ck      Hunting a Mersenne prime

`kind` names one of the runners built into `petwork`; a new *kind* needs a new `petwork` (arrives with an
atea update); a new *line* of an existing kind needs only a data update. `needs` (`launcher`, `radio`,
`ble`, `power`, `sd`, `none`) lets the app skip what cannot run now. `flags`: `ck` checkpoints, `bg` may
continue closed, `real` changes something on the Flipper.

### A. Housekeeping (really useful, `real`)

| id | What it does | Notes |
|----|--------------|-------|
| h01 | Sort the launcher menu | writes the order the launcher reads (a one-line `launcher.conf` list), reversible from Settings; the pet shows "before / after" |
| h02 | Sort the file names of the alarm music folder | only reads and writes the playlist (the alarm's list), never renames your files |
| h03 | Compare the Bluetooth devices around with the list of those already seen | uses the BLE survey log format; shows how many are new; the list on the SD card is updated |
| h04 | Find duplicate saved remotes / cards | NFC, RFID, Sub-GHz, iButton saves; only reports and offers the list |
| h05 | Find empty or zero-length files and orphan `.tmp` | reports; you delete from Archive |
| h06 | Count the card's free space per folder | feeds a "home" size line |
| h07 | Check that the rescue and backup areas are readable | read only, a few blocks |
| h08 | Trim the pet's and system's own logs | pet log kept to 4 KB; `/var/log` rotation is the system's, not touched |
| h09 | Check the clock against a Sub-GHz or BLE time hint | future, only if a source exists |
| h10 | List saved Wi-Fi/BLE names that have no use for a year | reports only |

### B. Analysis (needs the radio free, bounded)

| id | What it does | Notes |
|----|--------------|-------|
| a01 | **Hunt for an artificial signal in Sub-GHz noise** | sweeps 300 to 928 MHz in the allowed steps with the CC1101 RSSI, keeps a per-step baseline (median of 16 reads) in 2 KB, then looks for what differs from noise: a carrier (steady excess), bursts with a regular period, or two lines a fixed distance apart (FSK). A find is logged with frequency, level and shape (`noise` trophy). Receive only |
| a02 | Same on the 125 kHz and 13.56 MHz field | reads the field strength the NFC/RFID driver already gives |
| a03 | Compare 2.4 GHz BLE advertisers by regular interval | looks for beacons and trackers that repeat; ties into the BLE canary |
| a04 | Daily rhythm of the battery | reads `/dev/power` samples taken while the app was open; draws a small curve |
| a05 | Light/IR background | counts IR edges for a minute: "the room is quiet / a TV remote was near" |
| a06 | Tune the pet's own noise floor | repeats a01 in the quietest band and says which hour is the quietest |

### C. Compute toys (low priority, `ck`)

| id | What it does | Notes |
|----|--------------|-------|
| c01 | **The largest Mersenne prime it can find** | Lucas-Lehmer test of 2^p - 1 for the next prime exponent; p up to about 12000 fits (311 words x 3 = 3.7 KB); 521 takes about a second, 4423 about 15 s, 9689 about a minute, so each shift tests a few exponents and the record (`trophy`) only ever rises. Known exponents are found again, which is the joke: the pet "discovers" them in its own slow way |
| c02 | Digits of pi, e or sqrt 2 by a spigot | few bytes of state, shows the digits as they come |
| c03 | The longest Collatz run under a bound that grows | state is two numbers |
| c04 | Perfect numbers, twin primes, Goldbach pairs | tiny |
| c05 | Factor a semiprime it makes for itself | a trial division race |
| c06 | Langton's ant, Conway life, Lorenz (like Kaosa) for N steps | shows the picture at the end |
| c07 | Count beans: how many beans fit in the Flipper | a random walk that adds up; a joke with a result |

### D. Fiction and play (the cheapest, no CPU)

A fiction job the pet always plays: **hunting for the hidden wierszi** (`kind bertso`,
`GZ_K_BERTSO`, `src/lib/galtz`), the pet's little made-up rhyme: 4 lines of 2 words each, drawn
from the same 16-word dictionary. The rhyme is shipped only as `/usr/share/pet/bertso.hashes`,
one classic crypt(3) DES hash a line (`src/lib/galtz/desgame.c`, the same algorithm as
`pwdauth.c`'s `des_crypt()` - Tanenbaum's textbook DES, copied out on its own because it needs no
privilege and no shadow file here). Each run of the job tries more word pairs (16x16 = 256 an
unfound line) in a fixed, line-dependent order (an odd-multiplier permutation, no stored table:
`gz_bertso_pair`), so every line is bound to be found and nothing is ever retried. A found line
shows under Info; once all 4 are found the whole rhyme is there to read.

This replaces an earlier plan, a literal "crack the real root password" job: `pwdauth` (spec R3.3)
already refuses a `##root` shadow check to any caller but root itself or the account's own uid, and
the pet runs as `nobody`, so it could never pass that check, and giving it root for the job was
rejected (it would need to break R3.3 or hand a data-driven task privilege, both worse than a toy).
The wierszi keeps the spirit - a real brute-force hunt, an old weak algorithm, a win worth
something - without touching that boundary: the "password" is the pet's own rhyme, the file is its
own data, and the lesson (why MINIX moved real passwords to SHA-256-crypt) comes for free
(2026-12-07, by the user's own suggestion).


Knit a scarf for the Flipper (a progress bar), polish the buttons, sweep the corners of the screen,
carry stones to the SD card, count the pixels, argue with another galtzagorri's picture, practise
bowing. They are lines of a few words with a minutes value; the result is a one-line story that uses a
trait (a diligent one "finishes early", a sleepy one "yawns twice"). Some tasks are small games that
you play (tap in time; guess the bean count); doing well adds a little extra credit.

### E. Updates

New lines arrive in the data package `pet-data_N.tar` (or inside the signed update file): `tasks`,
`items`, `foods`. The pet shows "new work has come" once. New kinds are new `petwork` versions.

## 6. Items, foods and clothes

Foods: beans first (always available), then lentils, chickpeas, peas, carrots, mushrooms, apple,
hazelnuts, chosen by data (`/usr/share/pet/foods`) and unlocked by age or by work done; a pet has tastes
(the appetite and sweetness traits), so a favourite gives a small extra: the *same* day's food credit.
Clothes unlock slowly (a hat on day 3, a scarf on day 7, boots on day 14, a cloak after 20 tasks, and so
on), are shown on the ASCII figure and cost only a bit in `items`. More items may be sent by updates.

## 7. Death and hard reset

A galtzagorri that has gone past a limit is dead the next time the app opens: the figure is lying down,
the date is shown, and nothing can be done. **Only a hard reset revives**: in the project's words, a
factory reset. Concretely: erasing the pet's state is part of "reset to factory" (the first-boot wizard
path) and of rewriting the card; deleting the file by hand also works (the system does not guard it
against the user, it is a toy). A reset gives a new galtzagorri with new traits. Open question for the
user: whether Settings should have a plain "Hard reset" row for the pet alone; this note assumes yes,
buried under Settings > System with a confirmation.

## 8. Meeting over Sub-GHz (second PR)

Both Flippers open **Meet** and hold the radios near each other. Using the existing modem library
(`libmodem`) each side sends one 16-byte packet: id, traits (10 nibbles), age band, worn clothes. Each
computes the same liking: for every trait a pair weight (for some traits likeness helps: humour,
music, neatness; for some a difference helps: diligence vs. sleepiness, bravery vs. caution) and a
dash of chance from the two ids so that it is not decided only by the table. The pet shows
`like`, `neutral` or `dislike`, remembers the friend (8 slots), and a good meeting gives a small gift
(an item). The legal band and power are those of the regional tables (spec Q), a few milliwatts.

## 9. UI (spec K.2, R5.6a)

Black title bar "Passport" (the app keeps its name; the pet is the first screen), a bottom hint line,
full selection bar. Screens: the pet with a mood line and three small gauges (water / food / work in days
left); Care (Give water, Give food, Dress); Work (3 offered tasks); Friends; Info (the old Passport lines).
Hints use `^` and `v`.

## 10. Plan and open choices

1. This note (docs only).
2. Core PR: `src/lib/galtz` (pure C: time arithmetic, limits with resilience and use credit, state
   slots with CRC, traits, task line parser, liking function) with host tests; `passport` rewritten on
   it; housekeeping and fiction tasks; manual and CHANGELOG; base bump.
3. `petwork` with the compute and radio runners; second PR.
4. Meeting PR.

Choices I made that the user can overturn: the "awake" counter as the use signal (needs a kernel line
via #110); the hard reset meaning in section 7; compute tasks only on the charger or with the app open;
one gentle `remind`-style notice when a limit is within 12 hours (the pet is "calling"): on by default,
the only thing the pet writes outside its own folder, no off switch because you keep the kid.
