# The Android companion app

`Android/` in the repository is a phone app that works with the Zarata gadget (a Tools app that
records RSSI noise from the Sub-GHz radio). Zarata streams the readings over Bluetooth LE; the app
works out the delay and the dimension of the phase space, draws the attractor and a recurrence
plot, and can send either picture back to the Flipper's **Phone picture** screen.

The protocol is described in [`Android/docs/PROTOCOL.md`](../../Android/docs/PROTOCOL.md) and, from
the Flipper's side, in the Zarata chapter.

## Install

Build the APK as in [`Android/README.md`](../../Android/README.md), or open the folder in Android
Studio. There is no store release. Allow the Bluetooth permission when asked (on Android 8 to 11
the system asks for Location instead; the app does not use it).

## Use

1. On the Flipper open Zarata and its phone link (the BLE side needs the radio hookup).
2. In the app press **Connect**. It looks for the Zarata service, so the device's name does not
   matter. The status line shows `Connected (MTU 247)`.
3. Type a frequency in MHz and press **Start**. If nothing arrives within 3 s the Flipper refused
   the start (band not allowed, no radio, or no card).
4. The readings counter climbs; tau (the delay) and m (the dimension) refresh every 300 readings.
   The switch chooses mutual information or autocorrelation for tau.
5. **Send attractor** or **Send recurrence** shows that picture on the Flipper. **Save .zrs**
   writes the log (ZRS1) to the app's folder.
6. **Stop** ends the recording.

## Device tests (not done yet)

| What | OK looks like |
| --- | --- |
| Connect | status `Connected (MTU 247)` within 10 s of Connect, no name needed |
| Start at 433.92 | the counter climbs about 30 per second |
| A weak link (walk away 10 m) | readings continue; after a hole the app asks for a resend and the counter fills in |
| Start on a band the region forbids | `No data: start refused` after about 3 s |
| Send attractor | the Flipper's Phone picture shows the same picture as the preview, not mirrored or upside down |
| Hint line | shows `tau=.. m=..` |
| Save .zrs | the file is the size of the readings plus 16 bytes and the Flipper's own log of the same run starts with the same bytes |
