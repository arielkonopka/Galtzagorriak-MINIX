# Galtzagorriak on the phone

The same game as on the Flipper, built from the same sources, with the street in
the colours of an 8-bit Atari.

- `engine/`: the game's C sources compiled with `phone.h` in front. The screen
  goes out on stdout, the buttons come in on stdin, and a scene becomes the next
  one by running the program again, as on the Flipper.
- `engine/touch.c`: a finger on the picture becomes presses of the same buttons.
  The game's sources only say what a touch means on each picture (`LOTI_TOUCH`,
  nothing on the Flipper), so the rules cannot differ. `test/touch.c` touches
  every street of the city.
  The stick is there too: the app only says how far it leans (`Stick.java`), the
  engine makes steps or a held arrow of it.
- `tools/mkcolour.py`: the colour tiles and sprites, shaded along the same
  Hilbert curve as the Flipper's.
- `src/`: the Android app. It draws the frames, two measuring cylinders for life
  and magic, OK and Back, the stick under the finger, and the arrows where a game
  wants two of them at once (`TOUCH_BOTH`).

`make test` builds the engine for the computer, tries the fingers and plays a little. `./build.sh`
builds the APK (Android SDK and NDK; arm64, Android 13 or newer).

## Releases

A `v*` tag builds this app and Zarata (`Android/`) and attaches both APKs to the
release. For an update to install over the app already on the phone, both must be
signed with the same key every time. Make it once, keep it safe, and never
commit it:

    keytool -genkeypair -keystore apk.jks -alias galtz -keyalg EC \
        -groupname secp256r1 -validity 10000 -dname CN=Galtzagorriak
    base64 -w0 apk.jks

In the repository's settings, environment `release`, add the secret
`APK_KEYSTORE` (that base64 text) and `APK_KEYSTORE_PASSWORD`.

Not there yet: sending the saved game to the Flipper and back over Bluetooth.
The saved game is in the app's own folder, in the Flipper's format.
