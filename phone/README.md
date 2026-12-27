# Galtzagorriak on the phone

The same game as on the Flipper, built from the same sources, with the street in
the colours of an 8-bit Atari.

- `engine/`: the game's C sources compiled with `phone.h` in front. The screen
  goes out on stdout, the buttons come in on stdin, and a scene becomes the next
  one by running the program again, as on the Flipper.
- `tools/mkcolour.py`: the colour tiles and sprites, shaded along the same
  Hilbert curve as the Flipper's.
- `src/`: the Android app. It draws the frames, two measuring cylinders for life
  and magic, and the six buttons.

`make test` builds the engine for the computer and plays a little. `./build.sh`
builds the APK (Android SDK and NDK; arm64, Android 13 or newer).

Not there yet: sending the saved game to the Flipper and back over Bluetooth.
The saved game is in the app's own folder, in the Flipper's format.
