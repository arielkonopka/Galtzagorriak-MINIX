# The launcher

The launcher is the main screen: the list of apps you see after the boot screen, and where you
come back to when an app ends. It is also the **desktop** (spec K.6): its pages sit in a row,

```
SETTINGS  <-  APPS  ->  HOME  ->  NOTES  ->  RUNNING
```

and Left/Right move along it. APPS, the app list, is the page you start on. HOME, NOTES (the
notifications) and RUNNING are described in [Desktop and modules](desktop.md).

![The app list](img/launcher-list.png)

## The app list

- **Up/Down** choose an app, **OK** starts it. Back (long, in any app) ends the app and brings
  you back here.
- The black title bar is the **status line**: on the left the battery (its level, the charge in
  percent and a bolt while it charges), in the middle the page's name, on the right the time,
  the number of unread notifications (`*2`), a module's short status and the position of the
  chosen app, e.g. `3/12`, as far as they fit, in that order.
- The line at the bottom says what the buttons do on this screen: `<Settings OK Run >Home`.
- With more apps than fit (8 rows), a thin line on the right edge shows which part of the list
  you see.
- Short notices, such as `unknown user` or `app crashed`, appear on the bottom line for 2
  seconds instead of covering the screen. The list stays visible.
- `no RAM: close an app` means the app did not start because there is no room for it in RAM
  right now. An app that is not in internal flash needs room for its code too (20 to 36 KB for a
  large one). Close an app parked in the background (open it and leave with Back), or end a
  USB session's long command, and try again. For an app you use every day, root can put it in
  flash once with `pkg flash /usr/bin/NAME`: then it needs RAM only for its data. Before, such a
  start just said `not found`.

- **Folders.** Related apps sit in a folder, so the list stays short: `Tools/` (remotes, the
  spectrum, Zarata, GPIO), `Games/` (Snake, Harriak, Leizea, Kaosa, Hegan, Muinoa and others) and `System/` (console, lights, power, charging, about). A folder shows
  a `/` after its name; **OK** opens it, the title bar shows its name, and **Back** goes up to
  where you were. Apps started from a folder bring you back into that folder. The same in the
  [Stock style](#stock-style).

**Left** opens **SETTINGS**, the system settings, **Right** the **HOME** page. Left and Right
count only as a short press on their own, when you let go: holding Left+Up to turn off the
backlight (see [Buttons and gestures](buttons.md)) does not turn the page.

## HOME and modules

HOME shows the **tiles** of the desktop's modules: small programs, often shell scripts, that
put one line each on this page, such as the battery or the next bus. Up/Down move the bar,
Left goes back to APPS, Right to NOTES. With no module running it says `no tiles`. Writing a
module: [Desktop and modules](desktop.md).

A module writes its lines with the `guimod` command:

```
guimod tile NAME TEXT ...      set or change the module's tile
guimod status NAME TEXT ...    a short text (6 characters) on the status line
guimod notify NAME TEXT ...    a notification: on the NOTES page, counted on the status line
guimod close NAME              its tile and status go
```

The example module `/usr/share/examples/gui/battile.sh` (package `gmdemo`) is a battery tile
in three lines:

```
IFS='= '
while read key soc rest </dev/power
do guimod tile battery "Battery $soc%"; sleep 60; done
```

Start it with `sh /usr/share/examples/gui/battile.sh &`. When the module ends or is killed,
its tile goes (at the next key, or within a minute while HOME is shown). A module is your user
plus its name, so it can change only its own tiles; at most 16 tiles and statuses together.

A notification shows its text on the bottom line for 2 seconds, counts on the status line
(`*1`) until you open it, and stays on the NOTES page (the last 8) until you clear it there.

**When the screen is redrawn.** Only when something changes: a key, a record from a module
that changes what is shown, and the minute of the clock. With the light off, or while an app is
open, the launcher does not wake up at all; the time disappears from the title bar while the
light is off and comes back with the next key. Records sent while a full-screen app is open wait
in `/var/run/gui` (up to 7 KB) and are shown when you come back; `guimod` never waits for them.


## SETTINGS

The page lists the groups of settings: Display, Sound, LED, Time, Power, Storage, Gestures,
Launcher, Auto off, Region, About, Bluetooth, USB files and **Update**. OK opens one, Back returns to the app list. The ones marked
`(later)` are not there yet; Power opens today's Power app (the battery). **Update** asks about the
`.update` file in `/home/flipper` at once (OK installs, Back leaves it), or says `No update file` or `Up to
date`. When you press Back on the update question at a start, a note `Update ready: Settings > System >
Update` appears on the NOTES page and the question comes back by itself after a day.

**Display**, **Sound** (titled Sound & Vibro), **LED**, **Time** (Time & Date), **Auto off**
(Power-off), **Region**, **About** and **Bluetooth** are window apps (the `setgroup` program): the
launcher draws their screens in its own style, so they look like every other list. Up/Down
choose a line, Left/Right change its value, which takes effect at once, OK on a date or time
starts editing it (Left/Right choose the field, Up/Down change it, OK ends), Back leaves.

| Group | Line | Values |
|---|---|---|
| Display | Brightness | 10-100 % |
| | Timeout | the light goes off after 5 s ... 5 min without a key, or never |
| | Light | auto (the timeout), off or on: the forced modes of the button gestures; not kept over a restart |
| Sound | Volume | 0-100 %, the volume of every program that does not set its own (alarms set theirs) |
| | Vibro | on or off: whether notifications and alarms vibrate (a short buzz when you turn it on). Off, games do not vibrate either |
| | Game vibro | on or off: whether games vibrate (Galtzagorriak does when Loti loses life) |
| | Test beep | OK plays three notes |
| LED | Brightness | 10-100 %, how bright a notification's or alarm's light is |
| | Notify LED | on or off: off, notifications and alarms leave the LED dark |
| | Test | OK shows white at that brightness for a moment |
| Time | Date | the local date; when the edit ends (OK) the clock moves to it at once and keeps the time of day (years up to 2099, as the clock chip counts) |
| | Time | the local time of day (hours, minutes); when the edit ends the clock is set at once, with the seconds at 0 |
| | Zone | the time zone: OK opens a list of about 80 places (`UTC`, `Europe/Warsaw`, `America/New_York`, ...), starting at the current one (`*`); OK chooses one. `other` is a zone you wrote into `/etc/TZ` yourself, kept as it is. The list is the text file `/usr/share/zones` on the card, a place and its POSIX rule a line (`Europe/Warsaw CET-1CEST,M3.5.0,M10.5.0/3`); add your own lines there. Without the file only `UTC` is offered |
| | Clock | 24 h or 12 h, for the clock apps |
| | Date fmt | D.M.Y, M/D/Y or Y-M-D, the order of a date's fields for the clock apps |
| Auto off | Auto off | never, 10 min ... 4 h: power off after so long without a key (kept now; acting on it waits for the shutdown work, (planned)) |
| | Auto lock | never, 1 min ... 30 min: the launcher locks after so long without a key. The screen shows `LOCKED`, the time and, on a holiday, its name (see *Holidays* below); there is no unlock hint on the lock screen. Press Back, OK, Back in a row (a wrong key starts again; stock uses Back three times). It counts from your last key on the launcher, and from the moment a program you started ends. Only the launcher locks: a program that is running keeps its keys |
| | Lock by hand | Works with Auto lock `never` too. On the APPS page (the top level, not inside a folder) press **Back, OK, Back** one after another, each within 1.5 s of the last: the keys lock at once. The first Back does nothing there, and the OK of the gesture starts no program; if the third key does not come, press OK again to start the program. Or open SETTINGS and choose **Lock keys** (last row). Unlock as above (Back, OK, Back). Only the launcher locks, as with Auto lock |
| | Lock clock | `small`: the lock screen shows `LOCKED` and the time in the small font. `desk clock`: Ordua's Desk clock is the lock screen (see *The desk clock* below); no key reaches Ordua while it is locked. Without the `alarm` package the launcher shows the time in segment digits itself. `watch` and `custom` are the desk clock drawn from a skin: an 80s digital watch, or a layout file of your own (see *Clock skins* below). A file that says `Lock clock: desk clock` keeps working as before |
| | Lock dots | `on`: on the desk clock, two 4-pixel circles left of the time (upper: Ordua's alarms, lower: Kanpaia's reminders; filled when at least one is armed, an outline when none is) and two 5-pixel pies right of it showing how long is left to the next alarm (upper) and to the next reminder (lower). A pie is 5 pixels wide and reads like a clock face of 12 hours, filled clockwise from the top in half-hour steps (rounded to the nearest): 6 h left is exactly the right half, 7 h a bit more. With more than 12 h left it is the second lap: only the outer ring is drawn, filled for the time beyond 12 h, so 24 h or more is a full empty ring. The pies follow the clock: they lose a step every half hour while the lock screen stays up, and when an alarm or a reminder has come, the next one takes its place within a minute. Nothing due: no pie. `off`: no circles and no pies. A file without this line means `on` |
| | Lock temp | `on`: the temperature on the right of the desk clock's black bar, from an AM2301 on header pin 2, a 1-Wire thermometer on pin 17, else the battery's (see *The desk clock* below). `off`: none. A file without this line means `on` |
| | Charge LED | what the LED shows while the battery charges: `off` (nothing, as before), `colour` (Colour 1, steady), `morph` (a slow glide from Colour 1 to Colour 2 and back, 5 s each way), `ikurrina` (red, green and white, as at the start) or `rainbow`. It starts within about 2 s of the charger starting and goes when the cable comes out. An alert that uses the LED (an alarm, a reminder) has it while it rings, and the charging light comes back after it |
| | Colour 1, Colour 2 | the colours of `colour` and `morph`, typed as hex: `#ff8000` or `ff8000`. Something that is not a colour is ignored. The LED shows 4 bits a channel (`#ff8000` and `#f08000` look the same) |
| | When full | with the cable still in and the battery full: `off` (dark) or `colour` (Full RGB, steady) |
| | Full RGB | the colour for a full battery, hex as above (default `#00ff00`, green) |
| Region | Set | the radio region in `/etc/flipper/region` (set it with the Country row below, or `region set CC`, see [Sub-GHz](subghz.md)) |
| | Kernel | the region the kernel applies now |
| | Transmit | `region rules`, or `off (rx only)` when no region is set |
| | Country | OK opens the list of the countries that have a table on the card; choosing one sets the region (as `region set -y CC`, no console needed). **Kernel** and **Transmit** follow at once (if a frame is on the air at that moment, at the next start). |
| Bluetooth | Bluetooth | `off` (default) or `on`: whether Bluetooth LE runs. `on` starts the stack at once and at every boot (`/etc/rc` runs `ble boot`) without advertising; an app that types (Teklatua, Slides) makes the Flipper a Bluetooth keyboard while it is open, and other apps (the S&B remote) can scan and connect ([Radio](radio.md)). `off` stops it all. **Advertising uses the battery** (about 4.6 mA on battery at the default 1 s interval; measured 2026-11-30). Needs a BLE stack on CPU2 (see [Radio stacks](radio.md)); without one nothing happens. |
| | Bluetooth: leash | the choice `leash` advertises all the time and watches the paired phone: an alarm rings when it goes out of reach ([Phone leash](radio.md)). Written as `leash=yes` in `/etc/ble.conf` |
| | Name | the name phones see, 1 to 26 characters (OK opens the keyboard), default `Galtzagorriak MINIX`. Both lines are kept in `/etc/ble.conf` (`name=`, `start=yes`), written when you leave the screen and only if something changed. |
| About | Base | the version of the base package |
| | ABI | the version of the program format (spec J.3) |
| | Kernel | the system image's version and build id, as `ver` prints it |
| | Free RAM | free memory and the largest free block, as `free` |
| | libc, libfuri | the shared libraries in flash: their size and the RAM each program needs for them (`free -v`) |
| | Serial | the chip's 64-bit unique id |
| | Licence | GPLv3; the MINIX base is BSD-3 |

**The charging light** is kept in `/etc/flipper/charge.led` (not in `power.conf`) as the two lines
the kernel takes, and the kernel keeps them over a restart too. From the shell:

```
echo 'charge morph #ff8000 #0000ff' >/dev/led
echo charge rainbow >/dev/led
echo 'full #00ff00' >/dev/led
echo full off >/dev/led
```

The values are kept in `/etc/flipper/display.conf`, `sound.conf`, `led.conf`, `time.conf` and
`power.conf` on the SD card, written once when you leave the screen and only if something
changed, and applied at every start (`settings apply` in `/etc/rc`); nothing goes to internal
flash. The volume also lives in a backup register of the clock chip, so it holds without a card.
Vibro, Notify LED and Brightness are read by every alarm and notification when it rings. Deleting
a file brings the defaults back (100 %, 15 s; volume 100 %, Vibro and Game vibro on; LED 100 %, on; 24 h,
D.M.Y; Auto off and Auto lock never). There is only English today, so there is no Language line. Opening a screen and leaving it without a change writes no settings to the card. (The
two pipes between the launcher and a window app still cost one inode on the card's root file
system for now, about 3 KB of writes at the next sync; a coming file-system change takes that
away.) The screens open only from the SETTINGS page: `setgroup` talks to the launcher, not to a
terminal. From the shell, `settings get GROUP ...` prints a group's keys as they are now and
`settings set GROUP KEY VALUE` changes one (applied at once, the file written only if it is a
change):

```
$ settings set led Brightness 30
Brightness: 30
Notify LED: on
$ settings set sound Vibro off
Volume: 100
Vibro: off
Game vibro: on
$ settings get time power
# time
Clock: 24 h
Date fmt: D.M.Y
# power
Auto off: never
Auto lock: never
```

The clock itself keeps UTC; the date and time on the Time screen are local time in the chosen
zone. A new zone is written to `/etc/TZ` when you leave the screen:

```
# Europe/Warsaw
CET-1CEST,M3.5.0,M10.5.0/3
```

Every program started after that (by INIT, the launcher or a new login) shows the new local time,
and the timers of `timed` are computed again; a shell that is already open keeps its old `TZ`
until you log in again. Zones whose rules the C library cannot express (Israel, Egypt, Chile,
Morocco) are not in the list: write their rule into `/etc/TZ` by hand if you need them.

While a settings screen is open it takes about 2.5 KB of RAM once its code runs from flash (the
system copies it there after it has been opened a few times): no screen buffer, no heap, 1.5 KB
of stack.

## The Info app

Info (About) shows the system name, version and uptime on its first page. Left and Right (or Up and
Down) go on to three more: **CARD** (free of the whole space of `/`, `/usr` and `/home`; a `~` after
a size means the count is still an estimate from the card's last mount), **RAM** (free RAM and the
largest hole, as `free`) and **FLASH** (installed programs and their space, the room left for
`pkg flash`, the pages installs have erased, where CPU2's flash starts). Back leaves.

## System: Console, Lights, Charging

Three small apps in the **System** folder (the others there are Power, [Power and battery](power.md),
and About, above).

- **Console** shows the system console, the text of the USB terminal, live on the Flipper's screen
  (31 columns, 10 lines). While it is open the console counts as that size, so full-screen programs
  such as `mined` fit; the old size comes back when you leave. Without a computer you need a
  [Bluetooth keyboard](radio.md) to type: on this page its keys go to the shell. **Back** leaves.
- **Lights** tries the status LED and the screen's backlight. **Left** and **Right** choose the LED:
  off, red, green, blue, white or gold. **Up** and **Down** make the backlight brighter or darker, in
  steps of 32 out of 255. **Back** leaves: the LED goes off, the backlight stays as you set it.
- **Charging** shows the charging picture: the battery on the Flipper's own screen fills to the
  charge, its last column blinks while it charges, and the percentage is in the top left corner.
  **Back** leaves. The colour of the LED while charging is set in Settings > Power, not here.

## The launcher's own settings

![The settings page](img/launcher-settings.png)

Launcher, on the SETTINGS page:

| Setting | What it does |
|---|---|
| Icons | the small pictures before the app names |
| Hints | the button line at the bottom and the position in the title bar |
| Battery | the battery on the title bar |
| Style | `pine` (the look above) or `stock` (the look of the stock firmware's menus, see [Stock style](#stock-style)) |
| Repeat | how fast a held Up or Down moves through a list: `off`, or a period of 350, 300, 250, 200, 152 (the default), 120 or 90 ms; the first step comes after 0.4 s. OK or Right: faster (and round from the fastest to `off`), Left: slower. It takes effect at once, on this same page. The same period applies in every app: the lists and menus of window apps, the file pickers, and (all four arrows) the on-screen keyboard. An app that is already open picks up a change the next time it shows a list |

Up/Down choose a setting (hold them to go on), OK (or Left/Right) switches it, Back returns to SETTINGS. The
settings are kept in `/etc/launcher.conf` on the SD card, which is written only when you go back
to the app list with something changed:

```
Icons: on
Hints: on
Battery: on
Style: pine
Repeat: 152
```

You can also edit that file from the shell; the launcher reads it again after the next app ends.
With all three off, the screen looks as it did before icons existed.

The battery value is read when the screen is redrawn, at most once a minute; the launcher never
wakes up only to update it.

## Stock style

With `Style: stock` the launcher looks like the stock firmware's menus. It is the same launcher
(one program, no restart): the same apps, keys, pages and settings; only the drawing changes.
Switch it on the launcher's settings page (SETTINGS, Launcher, `Style`): the page redraws at once,
and `/etc/launcher.conf` is written when you go back to the app list.

- **The app list** looks like the stock main menu: the app before, the selected app in a
  rounded frame in the bold font, the app after, a scroll bar on the right. There is no title bar
  and no hint line. Up/Down move (past the end it wraps), OK starts, Left/Right still change the
  page.
- **The other pages** (SETTINGS, the launcher's own settings, HOME) look like a stock submenu:
  the page name at the top, three rows, the selected one in a black rounded box.
- **Messages** ("not found", "unknown user", a notification) show in a small box over the list
  for 2 seconds or until the next key.
- **Apps follow the style.** The launcher starts each app with `FURI_STYLE=stock` or
  `FURI_STYLE=pine` in its environment, matching `Style:`, so apps built on libfuri draw their
  menus and dialogs in the same look.
- **Icons** are 10×10. The built-in `rfid`, `nfc`, `subghz`, `ir`, `ibutton`, `usb`, `file`,
  `settings`, `music` and `console` have the stock firmware's pictures; the other built-in icons
  and your own 8×6 ones are drawn in the middle of the cell. An app can bring a 10×10 icon of its
  own (the `##` form below).
- The text uses the two stock fonts (Helvetica Bold for the selected app, HaxrCorp 4089 for the
  rest).

The same three apps in the Pine style:

```
█████████████████████████████████████████████████████████▀██▀▀██▀▀███▀▀█████████████████████████████████████████████████████████
████████████████████████████████████████████████████████ ▀ █ ▀▄█ ▀▄█▄▀██████████████████████████████████████████████████████████
████████████████████████████████████████████████████████ █ █ ███ ███▀▀▄█████████████████████████████████████████████████████████
█▀████▀██████▀███▀▀█████▀████████▀▀█▀█▀█████████████████████████████████████████████████████████████████████████████████████████
██▄▀██ █ █▀ █ ██▄▀██ █ █ ▄▀█▀▀▀█ █▀█ ▀ █▄▄ █████████████████████████████████████████████████████████████████████████████████████
█▀▄█████▄▀▀▄████▀▀▄█▄▀ █ ▀▄█████▄▀ █ █ █▀ ▀█████████████████████████████████████████████████████████████████████████████████████
▀▀▀▀▀▀█▀▀▄ ▀█▀▀▀▀█▀▀▀█▀▀███▀▀▀▀▀█▀▀▀█▀█▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀
       ▀▄█▄▀    ▀█  ▀ █ █▄      █▄▀ █▄█ ▀▀█
        █▄█     ▄█▄ ▄█▄ ▄▄▀     █ █ █ █ ▄█▄
       ▄▄  ▄      ▄ ▄▄▄  ▄
      █  █  █   █▄█ █▄  █ ▀
      █  █  █   █ ▀ █   ▀▄▀
       ▀▀  ▀
```

and in the Stock style:

```
                                                                                                                              ▀
                                                                                                                              ▀
       ▄      ▄                                                                                                               ▀
      █ ▄▀  ▀▄ █       ▄▄▄       ▄           ▄▄▄  ▄   ▄                                                                       ▀
      █ █ ██ █ █      █   ▀ ▄  ▄ █▄▄        █   ▀ █   █ ▄▄▄▄                                                                  ▀
      ▀▄  ▄▄  ▄▀       ▀▀▀▄ █  █ █  █ ▀▀▀▀▀ █  ▀█ █▀▀▀█  ▄▄▀                                                                  ▀
          ██          ▀▄▄▄▀ ▀▄▄█ █▄▄▀       ▀▄▄▄▀ █   █ █▄▄▄                                                                  ▀
          ▀▀                                                                                                                  ▀
                                                                                                                              ▀
                                                                                                                              ▀
  ▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄   ▄█▄
▄▀                                                                                                                        █▄ ███
█                                                                                                                         ██ ███
█          ▄▄▄                                                                                                            ██ ███
█      ▄▄▄    ▀▄       ▄██  ▄█▀█▄ ██▀▀▀    ██    ██  ██                                                                   ██ ███
█     █ ▄ ▀▀▄  █        ██     ██ ██▄▄     ██▄█▀ ██▄▄██ ▀▀▀██                                                             ██ ███
█     ▀▄ ▄▀▄ █          ██   ▄█▀  ▄  ██    ███▄  ██  ██  ▄█▀                                                              ██ ███
█      ▀▄ ▀ ▄▀          ██  ██▄▄▄ ▀█▄█▀    ██ ▀█▄██  ██ ██▄▄▄                                                             ██ ███
█        ▀▀▀                                                                                                              ██ ███
█                                                                                                                         ██ ███
▀▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄██ ███
  ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀   ▀
                                                                                                                              ▀
                                                                                                                              ▀
             ▄                                                                                                                ▀
       ▄   ▄  ▀▄      ▄   ▄ ▄▄▄▄▄  ▄▄▄                                                                                        ▀
      █▀▄   █  █      █▄  █ █     █   ▀                                                                                       ▀
      █  ▀▄▄▀  █      █ ▀▄█ █▀▀▀  █                                                                                           ▀
       ▀   ▀  ▄▀      █   █ █     ▀▄▄▄▀                                                                                       ▀
             ▀                                                                                                                ▀
                                                                                                                              ▀
                                                                                                                              ▀
```

A message in the Stock style:

```
                                                                                                                              ▀
                                                                                                                              ▀
       ▄      ▄                                                                                                               ▀
      █ ▄▀  ▀▄ █       ▄▄▄       ▄           ▄▄▄  ▄   ▄                                                                       ▀
      █ █ ██ █ █      █   ▀ ▄  ▄ █▄▄        █   ▀ █   █ ▄▄▄▄                                                                 ▄█▄
      ▀▄  ▄▄  ▄▀       ▀▀▀▄ █  █ █  █ ▀▀▀▀▀ █  ▀█ █▀▀▀█  ▄▄▀                                                                 ███
          ██          ▀▄▄▄▀ ▀▄▄█ █▄▄▀       ▀▄▄▄▀ █   █ █▄▄▄                                                                 ███
          ▀▀                 ▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄                           ███
                            █▀                                                                   ▀█                          ███
                            █                                                                     █                           ▀
  ▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄█                                                                     █▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄    ▀
▄▀                          █                                                                     █                       █▄  ▀
█                           █                                                                     █                       ██  ▀
█          ▄▄▄              █                ▄                                                    █                       ██  ▀
█      ▄▄▄    ▀▄       ▄██  █      ▄  ▄ ▄▄▄  █  ▄ ▄▄▄   ▄▄  ▄  ▄  ▄ ▄▄▄    ▄  ▄  ▄▄  ▄▄  ▄▄▄      █                       ██  ▀
█     █ ▄ ▀▀▄  █        ██  █      █  █ █  █ █▄▀  █  █ █  █ █  █  █ █  █   █  █ ▀▄  █▄▄█ █        █                       ██  ▀
█     ▀▄ ▄▀▄ █          ██  █      ▀▄▄█ █  █ █ ▀▄ █  █ ▀▄▄▀ ▀▄▄▀▄▄▀ █  █   ▀▄▄█ ▄▄▀ ▀▄▄  █        █                       ██  ▀
█      ▀▄ ▀ ▄▀          ██  █                                                                     █                       ██  ▀
█        ▀▀▀                █                                                                     █                       ██  ▀
█                           █                                                                     █                       ██  ▀
▀▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄█                                                                     █▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄▄██  ▀
  ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀█                                                                     █▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀   ▀
                            █▄                                                                   ▄█                           ▀
                             ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀                            ▀
             ▄                                                                                                                ▀
       ▄   ▄  ▀▄      ▄   ▄ ▄▄▄▄▄  ▄▄▄                                                                                        ▀
      █▀▄   █  █      █▄  █ █     █   ▀                                                                                       ▀
      █  ▀▄▄▀  █      █ ▀▄█ █▀▀▀  █                                                                                           ▀
       ▀   ▀  ▄▀      █   █ █     ▀▄▄▄▀                                                                                       ▀
             ▀                                                                                                                ▀
                                                                                                                              ▀
                                                                                                                              ▀
```

The Stock style has only been tested in QEMU so far. Nobody has checked yet how readable it is
on the Flipper's LCD.

## The list of apps: `/etc/apps`

One line per app:

```
Label:user:icon:/program arg ...
Label:user:/program arg ...          (no icon: the older form, still valid)
Label:user:icon:=/program arg ...    (a window app, see below)
```

Every app runs as the user on its line. Full-screen apps and the window apps of `nobody` run in group `gui` (screen,
buttons, LED and the device nodes that are `root:gui`: Sub-GHz, iButton, GPIO); a window app of a user with a group of
its own (`alarm`, `remind`: `timers`; the USB apps: `usb`) keeps that group, and its set-gid helpers add `gui`. An app
gets the rights it needs to work, no more. `/home/flipper` is `root:gui 775`, so the apps can make their folders.

A line `[Label:icon]` starts a **folder** and the app lines after it are inside it, up to the next
`[]` (or the next `[...]`); one level only. The icon is any of the forms below, or none (`[Games]`).
End the last folder with `[]`: an app that a package adds later is put at the end of the file, and
lands on the top level then. A package can name the folder its app belongs to: a label written
`Tools/Teklatua` puts the app into the folder `Tools` wherever the line stands (the packages
Teklatua, Slides, U2F, Passport, Self test, Tag canary and S&B remote use `Tools/`, Dice uses `Games/`).
The folder may be defined anywhere in the file; if the file has no such folder, the app shows on the
top level under the name after the slash. A folder is known by the first 15 characters of its name. A `[]` before the next `[Folder]` is not needed: the
next folder line ends the one before.

```
[Tools:@tools]
Sub-GHz Remote:nobody:@subghz:=/bin/subrem
Snake:nobody:@game:=/bin/snakeui
[]
Archive:nobody:@file:=/bin/archive
```

There is **no limit on the number of entries**: the launcher does not keep the list in memory, it reads
`/etc/apps` again for every screen it draws (and for Ordua's lock-screen clock and Archive's Open),
and a long list costs a little time, not RAM. Every line is read as a whole, up to 159 characters.
The list shipped with the system has six
apps and the two folders `Tools` and `System` on the top level; if your SD card has an older flat
`/etc/apps`, it keeps working as it is, and you can copy `/rom/etc/apps` over it to get the folders.

The program must be an absolute path (starting with `/`). The app runs as `user`, in group `gui`.
With `=` before the program it is a **window app**: it runs as `user` in that user's own group
and never touches the screen.
The icon is one of:

- **empty** (`Label:user::/program`): no icon;
- **`@name`**: a built-in icon, e.g. `@bell`;
- **`#` and 12 hex digits**: your own 8×6 picture, one byte per row from the top, the left pixel
  in the highest bit, e.g. `#183C3C7E0018` (a small bell);
- **one or two characters**, drawn in the list font, e.g. `>_` or `Zz`;
- **`##` and 40 hex digits**: a 10×10 picture for the [Stock style](#stock-style), two bytes per
  row from the top, the left pixel in the highest bit (the low 6 bits of every second byte are
  unused), e.g. `##0700008070408C40A24089005500490022001C00`. The Pine style shows no icon for
  it, unless one of the forms above follows the 40 digits, e.g.
  `##0700008070408C40A24089005500490022001C00@rfid`. A package gives it with
  `mkpkg.py --icon10` (a 10×10 PNG, the `fap_icon` of a stock app, copied without downscaling).

A broken icon (an unknown name, bad hex digits, three characters) shows as no icon; the app
still starts.

The built-in icons:

![The built-in icons](img/launcher-icons.png)

`app`, `console`, `info`, `light`, `power`, `battery`, `rfid`, `nfc`, `subghz`, `ir`,
`ibutton`, `gpio`, `usb`, `ble`, `clock`, `alarm`, `bell`, `timer`, `sensor`, `game`,
`music`, `tools`, `file`, `settings`.

`/etc/apps` is read from the SD card, or from `/rom/etc/apps` if the card has none. Updating the
system adds icons to the base apps' lines as they were shipped; lines you changed stay as they
are.

Installing or removing a package that has a launcher line never rewrites `/etc/apps` in place:
its script writes the new list to `/etc/apps.new`, puts it on the card with `sync` and renames it
over `/etc/apps`. If the power goes off in the middle, the launcher has the old list or the new
one; a leftover `/etc/apps.new` can be deleted. If a script could not write the new list it says
so, and the package's line stays: delete it by hand.

## Window apps

Some apps do not draw on their own: they only describe their screens, and the launcher draws
them (spec K.8). Such an app needs no graphics code, so it takes about 4 KB of RAM while open
instead of about 15 KB. Its package says `Type: window`, and its line in `/etc/apps` has `=`
before the program. The example `gmdemo` package (`pkg install /lib/pkg/gmdemo_1.1.tar`) puts
**Demo** on the list.

A window app's screens look like the launcher's: the title bar, a selection bar, values in
brackets on the right and a hint line that names the buttons for the row under the cursor:

| Row | Buttons |
|---|---|
| an entry that opens something (`>` before it) | OK opens it |
| a number, a choice, on/off (`[40 %]`, `[rise]`, `[on]`) | Left/Right change it (OK too) |
| a time, a date, week days (`[07:30]`, `[2026-11-17]`, `[MTWTF--]`) | OK starts editing: Left/Right choose the part, Up/Down change it, OK ends |
| a text (`[Wake up]`) | OK opens the keyboard |
| a button row (`> Save`) | OK presses it |

- **The keyboard**: four rows of letters, digits and signs, then `Aa` (capitals), `Del`, `Spc`
  and `Done`. The arrows move, OK types the key under the cursor, `Done` keeps the text, Back
  leaves it as it was.
  In an app that types into a computer ([Teklatua](usb-gadgets.md)) every key goes out at once,
  so Back only closes the keyboard.
- **A pad** (Teklatua's mouse): a screen with a few lines of text where every button goes to
  the app, held or not; the hint line says `Keys go to the app  Back`. Back pressed alone and
  let go at once still leaves it.
- **Back** goes to the previous screen of the app at once, and on its first screen it closes the
  app. Back always works, even when the app does not answer.
- Values change on the screen at once. The app gets the changed values when you leave the screen
  or press a button row.
- When the app takes longer than 0.15 s to answer, a small hourglass appears on the right of the
  title bar; the screen still responds. An app that is still running 2 s after Back closed it is
  stopped (`SIGTERM`).
- Long lists are loaded a page (at most 16 rows) at a time; the title bar shows the position in the
  whole list, e.g. `17/40`.
- A **clock** screen shows the time in large digits and redraws once a minute while it is shown.
- **Opening a file in another app** (issue #413): a window app may send `run LABEL FILE`
  (`gm_run()`), as Archive's Open does. Its window ends, and the launcher starts the app of
  `/etc/apps` whose label is LABEL, as that line's user, with FILE (an absolute path) as its
  last argument. Only apps on the list can be started this way, and an app opened like this
  cannot open a further one. An unknown label shows `no such app`. When the opened app ends
  (without a notice), the launcher starts the app that asked again, from its first window, as
  stock's Back does (issue #419): Archive after Open, Sub-GHz after its Frequency analyzer.

**Watching the traffic.** With `GuiLog: on` in `/etc/launcher.conf` the launcher copies every
record it gets from a window app (`gui< ...`) and every event it sends (`gui> ...`) to the
console. It is off when the line is missing, and the settings page keeps it as it is.

Writing a window app: the [Development Guide, chapter 7](../devguide/part1/07-desktop-modules.md).

## The desk clock

Ordua's Desk clock, and so the lock screen with `Lock clock: desk clock`, shows from the top:

```
      2026.12.31 THURSDAY  23.4C 45%  date, weekday, temperature (black bar)

           07:00                 the time, with the circles and pies

      (holiday, if any)          today's public holiday
      Next today 07:30           the next alarm, or "No alarm on"
 -----------------------------
      Name day: Sylwester        today's name day
```

The temperature on the right of the black bar comes from the first of these that answers, read once a minute (wiring in [devices.md](devices.md)):

1. an AM2301 (DHT21, DHT22) with its data wire on header pin 2, with the humidity (`23.4C 45%`);
2. a 1-Wire thermometer (DS18B20; also DS18S20, DS1822) on header pin 17 (`23.4C`, about two seconds after the minute turns);
3. the battery's own temperature, marked `BAT 27.5C`: that is the inside of the Flipper, warmer than the room while charging.

The AM2301 read pulls pin 2 low for a moment and leaves it off, so the clock does it only while pin 2 is off (as after the start, or after `gpio 2 off`) and no ADC recording runs; the 1-Wire thermometer is asked only while no other program has the iButton contacts or the 125 kHz part. Otherwise the battery is shown. With something else wired to pin 2, choose `Lock temp: off` (Settings → Power-off), which reads none of the three and centres the date.

The colon between the hours and minutes blinks (a second on, a second off) while a program of the RUNNING page, such as the jiggler, is running, and while the USB files are on (Settings → USB, or `usbfiles on`), with or without a cable; otherwise it stays lit and the screen is drawn once a minute. With the backlight off it stays lit too; while something runs or the files are on, the clock then looks every three seconds whether the light is back. A skin draws its own time and does not blink.

The holiday line is empty on a day without one. The alarm's label is not shown. A country without name days (only Poland has them so far) leaves the bottom line empty on the lock screen; opened from Ordua it says `Back`.

## Clock skins

The desk clock (Ordua's Desk clock, and so the lock screen when `Lock clock` is not `small`) is drawn by the desktop. With `Lock clock: watch` it takes its layout from the file `/usr/share/skins/watch`, an 80s digital watch: a frame, the seven days of the week with today inverted, the time in segment digits, and under it the next alarm. `Lock dots` still decides whether the circles and pies of the alarms and reminders are drawn. With `Lock clock: custom` the layout is read from `/etc/flipper/skin`, a file of your own; copy the shipped one as the start (`cp /usr/share/skins/watch /etc/flipper/skin`, then `mined /etc/flipper/skin`, as root). The base package puts `/usr/share/skins/watch` back at every update, and never touches `/etc/flipper/skin`. If the chosen file is missing or has no command that works, the clock is drawn as before, so a mistake cannot leave a blank screen. The file is read once a minute, when the clock is redrawn; it takes no RAM between two draws (a file longer than 1 KB is cut there, a line longer than 95 characters is skipped).

The screen is 128 x 64 pixels, `x` from the left and `y` from the top. The title bar is `y` 0 to 6 and the hint line starts at 56: draw in between. One command a line, numbers in decimal, `#` starts a comment, a line that is not understood is skipped:

| Command | What it draws |
|---|---|
| `time X Y` | the time, `HH:MM`, in segment digits 16 x 24 each (80 pixels wide) with its top left corner at `X`, `Y` |
| `text X Y STR` | `STR` in the small 4 x 6 font; write `c` instead of `X` to centre it. `itext` is the same in light on dark |
| `days X Y` | `SU MO TU WE TH FR SA`, 10 pixels apart (68 wide), today inverted |
| `hline X0 X1 Y`, `vline X Y0 Y1` | a line |
| `box X0 Y0 X1 Y1`, `fill X0 Y0 X1 Y1` | an outline, a filled rectangle |
| `circle X Y N` | the 4-pixel circle of the alarms (`N` 1) or the reminders (`N` 2): filled when one is armed, an outline when none is |
| `pie X Y N` | the 5-pixel pie of the time left to the next alarm (`N` 1) or reminder (`N` 2), as above |

In `STR`: `%H` and `%M` the hour and minute, `%d` the day, `%m` the month (two digits each), `%y` the year, `%a` the weekday (`THU`), `%b` the month (`DEC`), `%1` the next alarm (`Next today 07:30`, `No alarm on`) and `%2` its label, `%h` today's holiday or name day, `%%` a percent sign. The font has ASCII only. `circle` and `pie` are not drawn when `Lock dots` is `off`. For example, a plain clock with the date under it:

```
time 24 14
text c 44 %a %d %b %y
```

## Holidays and name days

The desk clock shows today's holiday under the time and today's name day on the bottom line (above). The small lock screen and a clock skin have one bottom line: the holiday, for example `Labour Day` or `Basque Language Day`, or on a day without one the name day. Name days are for Poland so far (`/usr/share/namedays`, `PL 07-26 Name day: Anna`, same line format); edit that file like the holidays one. The unlock hint is not printed: the unlock gesture is always Back, OK, Back. The names come from the text file `/usr/share/holidays` for the country in `/etc/flipper/region` (public holidays of Poland, Spain, Germany, France and the US fixed dates are in it) plus lines marked `*` for every country: the Basque days *Aberri Eguna* (shown as `Basque Homeland Day`), *San Inazio* (`St. Ignatius Day`), *Euskararen Eguna* (`Basque Language Day`), *Santo Tomas* (`St. Thomas Day`) and *Olentzero*. The shipped names are in English, like the rest of the interface. A line is `PL 11-11 Name` (a fixed day) or `PL E+60 Name` (60 days after Easter Sunday; `E-2` is Good Friday), names without diacritics (the small font is ASCII). Add your own lines, name days or birthdays, to the file as root (`mined /usr/share/holidays`), with your country's lines before the `*` ones: the first line that fits today wins. An update of the base package puts the shipped file back, so keep a copy of your lines. The file is read once a day.
