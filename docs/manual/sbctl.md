# S&B remote: Storz & Bickel vaporizers (`sbctl`)

**S&B remote** (launcher, folder `Tools/`, package `sbctl`) is a remote control for the
Storz & Bickel vaporizers **Venty**, **Veazy**, **Volcano Hybrid** and **Crafty / Crafty+**. The
Flipper is the Bluetooth central: it scans, connects to the device you pick, shows its state and
sets the target temperature, the heater, the pump, boost, the light and the auto-off time. It is
your own device on your own desk: nothing is paired, no cloud and no vendor app is involved, and
nothing is written to the card.

    pkg install /lib/pkg/sbctl_1.0.tar     # adds S&B remote to Tools/

It needs Bluetooth on (Settings > Bluetooth, or `ble up`) and the full BLE stack on CPU2. The app
runs as the user `sbctl` in group `ble`, the only group besides root that may open `/dev/ble`.

> **Which models are tested.** The **Venty** (and the Veazy, which speaks the same protocol) is
> the reference: it is the model the project is developed against. The **Volcano** and the
> **Crafty** are written from the published protocol and **have not been tried on a real
> device**; the app marks them in the device test list (#109). If one of them misbehaves, switch
> the device off and on, and tell us what it did.

## Using it

1. Switch the vaporizer on (a Venty advertises while it is on).
2. Open **S&B remote** and press **OK on Scan**. The Flipper listens for six seconds; every S&B
   device it hears appears as a row with its model and signal (`Venty  -48 dBm`). Any key stops
   the scan early.
3. **OK on the device** connects (up to eight seconds, the screen shows it is busy). The device
   window then shows:

| Row | Does |
|---|---|
| `Now 185.4C Bat 80%` | the temperature now (Volcano, Crafty) and the battery, `chg` while charging. The Venty and the Veazy do not report the current temperature, so this line shows the battery only |
| **Target** | Left/Right change it by 1 °C, held it repeats; sent to the device 150 ms after the last change. Venty, Veazy and Crafty 40-210 °C, Volcano 40-230 °C: the app cannot ask for more |
| **Heater** | on/off (Volcano, Crafty). On the Venty and the Veazy: **Off, On, Boost, Super**: pick one with Left/Right |
| **Pump** | the Volcano's air pump on/off |
| **Light** | brightness: Venty and Veazy 1-9, Volcano and Crafty 0-100 % in steps of 10 |
| **Auto-off** | Volcano and Crafty, in minutes, never below 1: the app cannot turn the device's own auto-off off. The Venty and the Veazy keep theirs as set on the device |
| **Find device** | OK: the device flashes or buzzes (Venty, Veazy, Crafty) |
| last line | `Heating...`, `Ready` (the target is reached; the Flipper also posts the notice `Ready`), or `Heater off` |

Back leaves the device window: the app disconnects, **the heater is not touched**: it keeps
heating as you left it and the device's own auto-off ends it, as with the vendor's app. A second
Back ends the app. If the device goes out of range or is switched off, the window says
`Link lost` and returns to the list.

Example, a Venty in the evening: Scan, OK on `Venty`, Target 185 °C, Heater **On**, and a minute
later the Flipper says `Ready`: *lurruna prest*. Choose **Boost** for the next draw if you like.

## Limits and what is not here

- The temperature limits come from the model table in the program and are checked **before every
  write**; a value the device does not allow is refused (`Not accepted`).
- Not in this version: the Volcano's workflows, favourite temperatures, remembered devices (each
  start scans again), the background "notify when ready" with the app closed (`Ready` is posted
  while the window is open), firmware updates, and the vendor's cloud and analytics (never).
- The device must be in range (a few metres) and not connected to the vendor's app or a phone at
  the same time: these devices accept one central at a time.
- The Bluetooth keyboard runs only while Teklatua, Slides or Bad USB is open (or the jiggler
  started there), and the leash all the time: with one of them on, the radio is busy with it,
  so close it first if the scan finds nothing.
- The app keeps its list and the device's state in RAM only (about 3 KB while it is open) and
  writes no file: 0 flash writes.

## For app authors

The protocol is `flipper/apps/sbctl/sbproto.c`: pure C, no I/O, the models are tables in
flash (UUIDs, packet layouts, temperature limits). `sbgatt.c` is the BLE central and GATT client
on `/dev/ble`: scan, connect, find a characteristic by its 128-bit UUID, read, write, subscribe,
notifications; a key press cancels any wait. Both are host-tested (`make -C flipper/apps/sbctl
test`; the GATT client runs against a scripted controller). A new model is a table entry and
tests. The protocol follows the MIT-licensed `storzandbickel-ble` library; the vendor's own
code is not used.
