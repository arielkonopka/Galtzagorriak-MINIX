# Galtzagorriak for Android

A companion app for Galtzagorriak MINIX on the Flipper Zero. First feature: a phone-side partner
for the **Zarata** radio gadget. The Flipper streams RSSI readings over Bluetooth LE; the phone,
with no RAM limits, finds the delay and the embedding dimension, draws the attractor and a
recurrence plot, and sends a ready 128x64 picture back for the Flipper to show.

This folder is a separate Gradle build. It shares nothing with the firmware in `src/` and
`flipper/`.

## Layout

| Path | What |
| --- | --- |
| `core/` | Pure Kotlin/JVM, no Android: the protocol (`Protocol.kt`), ZRS1 log reassembly (`Zrs1.kt`), the 128x64 page bitmap (`PageBitmap.kt`), the analysis (`PhaseSpace.kt`: mutual information, autocorrelation, false nearest neighbours, recurrence) and the renderer (`Render.kt`). Host-tested. |
| `app/` | The Android app (Jetpack Compose): BLE client (`ZarataBle.kt`), state (`MainViewModel.kt`), screen (`MainActivity.kt`). |
| `docs/PROTOCOL.md` | The BLE protocol as the app uses it. |

## Build and test

`core` needs only a JDK (17 or newer) and Gradle 8.x:

    cd Android
    gradle :core:test

The app needs the Android SDK, so it is only included when `ANDROID_HOME` is set (or with
`-PwithApp`). With Android Studio, open this folder; or

    export ANDROID_HOME=~/Android/Sdk
    cd Android
    gradle :app:assembleDebug     # app/build/outputs/apk/debug/app-debug.apk

Then enable USB debugging on the phone and `adb install` the APK. Android 8 or newer, Bluetooth
LE. No Gradle wrapper is committed (a binary jar); use Gradle 8.x, or run `gradle wrapper` once.

## What is tested, what is not

- Tested (host, JVM): the protocol bytes, the stream reassembly with reordering, duplicates and
  holes, the page layout, and the analysis on a noisy sine (delay, dimension 2, recurrence).
- **Not built, not run:** the `app/` module (no Android SDK in the cloud session that wrote it) and
  the BLE connection to a real Flipper. Expect small compile fixes on the first build. The device
  tests are listed in `docs/manual/android.md`.
- Not done: PECUZAL (the delay and dimension come from mutual information and false nearest
  neighbours for now), a SHOW preview of what the Flipper really draws, saving and sharing from the
  UI beyond a plain `.zrs` file, a foreground service for long recordings.
- The mutual-information delay is the first minimum of a smoothed estimate. A pure sine has a flat
  floor there; real RSSI noise gives a clearer minimum. The autocorrelation switch is there for
  comparison.
