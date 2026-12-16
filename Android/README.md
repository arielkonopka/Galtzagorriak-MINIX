# Galtzagorriak for Android

A companion app for Galtzagorriak MINIX on the Flipper Zero. First feature: a phone-side partner
for the **Zarata** radio gadget. The Flipper records RSSI readings; the phone, with no RAM limits,
finds the delay and the embedding dimension, draws the attractor and a recurrence plot, and sends
a ready 128x64 picture back for the Flipper to show. The log comes live over Bluetooth LE, or as a
`.zrs` file copied from the Flipper's card.

The app is plain Java on the Android SDK: no Gradle, no Kotlin, no libraries, nothing downloaded
at build time. It shares nothing with the firmware in `src/` and `flipper/`.

## Layout

| Path | What |
| --- | --- |
| `src/org/galtzagorriak/zarata/core/` | Pure Java, no Android: the protocol bytes (`Proto`, `ZarataGatt`), the files channel (`FileLink`), the ZRS1 log (`Zrs1`) and its reassembly from the stream (`StreamAssembler`), the 128x64 page bitmap (`PageBitmap`), the analysis (`PhaseSpace`: mutual information, autocorrelation, false nearest neighbours, recurrence; `Chaos`: largest Lyapunov exponent, correlation dimension; `Projection`: an embedding of 3 or more dimensions on three axes, principal axes above 3; `Pecuzal`: the PECUZAL embedding with uneven delays; `Bands`: the ranges the radio can listen on) and the drawing (`Render`). Host-tested. |
| `src/org/galtzagorriak/zarata/` | The app: the BLE client (`ZarataBle`), the screen (`MainActivity`), the charts (`ChartView`: signal over time, delay portrait, recurrence plot, the delay curve, false neighbours by dimension), the orbit in 3 to 6 dimensions that turns under the finger (`Orbit3DView`), the preview of the Flipper's 128x64 picture (`PicView`). |
| `test/` | `CoreTest`, the host tests of the core (a `main`, no test library). |
| `docs/PROTOCOL.md` | The BLE protocol as the app uses it. |

## Build and test

The tests need only a JDK (17 or newer):

    Android/test.sh

The app also needs the Android SDK with platform `android-35` and build-tools `35.0.0`, in
`ANDROID_HOME` or `~/Android/Sdk`:

    Android/build.sh          # build/zarata.apk

The first run makes a signing key in `Android/signing/` (never committed; keep it, or a later
build cannot be installed over an earlier one). `DEBUG=1 Android/build.sh` makes a debuggable build (for `adb run-as`). Then enable USB debugging on the phone and
`adb install Android/build/zarata.apk`. Android 12 or newer.

## What is tested, what is not

- Tested (host, JVM): the protocol bytes, the stream reassembly with reordering, duplicates and
  holes, the log's "no reading" bytes, the page layout, and the analysis on a noisy sine (delay,
  dimension 2, recurrence).
- On a phone (Android 16) with the bench Flipper: connect, start, the live stream with its
  analysis, a picture sent to the Flipper, the Shell tab (`uname -a`, `ls -l /`, `^C` on a
  `sleep 60`) and the Files tab (a listing, a 19 KB log fetched whole and opened). Two-finger gestures of the 3-D view were not driven by a test.
- Not done: a foreground service for long recordings, sharing a log from the app, writing files
  to the Flipper.
- The mutual-information delay is the first minimum of a smoothed estimate. A pure sine has a flat
  floor there; real RSSI noise gives a clearer minimum. The autocorrelation choice is there for
  comparison.
