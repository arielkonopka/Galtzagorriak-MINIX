# BLE Devices: a Bluetooth explorer (`hbscan`)

**BLE Devices** (launcher, folder `Tools/`, package `hbscan`) looks at what a Bluetooth Low Energy
appliance offers: it scans, connects to the device you pick **without pairing**, lists its GATT
services and characteristics, reads what may be read, and saves the result to the card. It was
made for Haier washing machines (the app was renamed from "Haier BLE"; the package is still `hbscan`), and it is **read-only**: it never starts, stops or changes
anything.

    pkg install /lib/pkg/hbscan_1.0.tar     # adds BLE Devices to Tools/

(Not in `/lib/pkg`? See *A new app on an updated card* in
[Installing](install.md#updating-with-the-update-file).)

It needs Bluetooth on (Settings > Bluetooth, or `ble up`). The app runs as the user `hbscan` in
group `ble`.

## Why it does not control the washer

Nobody has published a Bluetooth protocol for Haier (hOn, Haier U+) washing machines. Every known
project (the hOn integrations for Home Assistant, `haismart-local`, `uplus-reborn`) talks to Haier's
cloud or to the machine over Wi-Fi (TCP port 56800, encrypted with a key from Haier's cloud), and
Haier's own pages say the machine connects over 2.4 GHz Wi-Fi. Bluetooth on these machines is most
likely only used to pair them in the hOn app. So there is no documented start, stop or schedule
command to send, and guessing commands to a real washer would be a risk. The app therefore shows what
your machine really offers over Bluetooth; if it offers something readable, a decoder can be written
from your log.

## Using it

1. Wake the washer (open the door or press a button; some only advertise while pairing is on in
   the hOn app).
2. **Scan** (OK): six seconds; each device appears as a row with its name and signal. A `*` marks
   names that look like Haier, hOn, Candy or Hoover. A device without a name shows `? ` and the last
   three bytes of its address.
3. **OK on a device** connects (up to eight seconds) and lists, one line each: `S 180A` a service,
   ` 2A24 R HW80-B14` a characteristic with its short UUID, what it allows (`R` read, `w` write
   without response, `W` write, `N` notify, `I` indicate) and the value read (text if printable,
   else hex). The last line says `Saved: hbscan/log.txt`.
4. **Listen 60 s** (when something can notify or indicate): switches that on (the only thing the app
   ever writes, a descriptor) and shows each value as it comes, live; any key stops it. Indications
   are confirmed.

### Reading a temperature sensor

Known sensor values are shown as numbers, in the list (what a read gave) and in Listen (what
arrives): `T 21.53C`, `RH 45.00%`, `P 1013.25hPa`, `Bat 87%`. Supported: the standard Environmental
Sensing characteristics (temperature 2A6E, humidity 2A6F, pressure 2A6D), the battery level 2A19,
the Health Thermometer's 2A1C and 2A1E (`T 36.50C`, or `F` when the device says so), and Xiaomi's
LYWSD03MMC (`T 21.53C H45%`, it notifies every few seconds). So: Scan, OK on the sensor, then
**Listen 60 s** for the live reading. Sensors that only broadcast the value in their
advertisements (no connection) are not covered yet.

Back leaves the device and disconnects; a second Back ends the app.

The log is `/home/flipper/hbscan/log.txt` (one file, overwritten at each connection): full 128-bit
UUIDs, handles, properties, values in hex, and the notifications with their time. Send it to us:
it is all a decoder needs. Nothing is written to the Flipper's flash.

## Limits

- Not every sensor uses these characteristics; an unknown one shows hex, and the log has it.
- Up to 8 devices, 8 services, 10 characteristics per service, 20 bytes of a value.
- A characteristic that needs pairing answers with an error and shows no value.
- Scanning is passive: a device that puts its name only in the scan response shows as `?`.
- Not tested on a real machine yet (device test list #109).

> **Result of the first test (2026-12-13).** A Haier washing machine did not appear in the scan at all, so it does not advertise over Bluetooth in normal use (probably only while pairing in the hOn app). The app stays as a general tool for any BLE device.
