# Four voices on the piezo (`synth`)

`synth` plays a song with up to four voices at once, each a mix of saw, sine, square and noise.
The ordinary beeps and alarm tunes are unchanged: only what is played with `synth` sounds this way.

```
synth bolero                  # a song of /usr/share/synth
synth -v 50 /home/le.syn      # any file, at volume 50
synth -n bolero               # without the vibration motor
```

Long Back (or `^C` on a console) stops it. The piezo has no deep bass and is quieter here than
with `beep`, so an instrument can also pulse the vibration motor at each of its notes.

**To be heard:** the piezo is loudest at 2-4 kHz and gives almost nothing below 300 Hz. Take `saw`
and `square` (a `sine` is about 15 dB quieter), write the melody in octaves 5 and 6 and the bass not
below octave 3, and set `gain 400`: what is too loud is bent, not cut.

## The song file

Plain text, at most 12 KB; `#` starts a comment.

```
tempo 120                     # quarter notes a minute, 20-400
gain 100                      # the whole mix, 1-400 %

inst violin saw 80 sine 20 env 60 80 80 120 vib 25 55
inst kick   sine 100       env 1 120 0 20  drop 24 80  buzz 40
inst snare  noise 100      env 1 90 0 10

1: @violin v80 c5/8 d#5 eb5 r/4 e5/4. f5/8t g5/4+8
2: @kick c3/4 c3 c3 c3
3: @snare r/8 c4 r c4
1: c5/1                       # voice 1 goes on
```

**Instruments** (`inst NAME`, up to 12, names up to 11 letters), in any order:

| Word | Meaning |
|---|---|
| `saw N`, `sine N`, `square N`, `noise N` | the share of each wave, 0-100; at least one |
| `env A D S R` | attack ms, decay ms, sustain level 0-100, release ms (default `5 0 100 20`) |
| `vib CENTS RATE` | vibrato: its depth and its speed in 0.1 Hz (`55` is 5.5 Hz) |
| `drop SEMITONES MS` | the pitch falls that far in that time (drums) |
| `detune CENTS` | a second oscillator that far above, for a fuller sound |
| `buzz MS` | the vibration motor at each note, 1-999 ms (bass, drums) |

**Voices** are the lines `1:` to `4:`. Lines of one voice follow each other; the voices start
together. On a voice line:

- `@NAME` chooses the instrument (the first one defined until then), `v0` to `v100` the loudness.
- A note is a letter `a` to `g`, then `#` or `b`, then the octave `0` to `8` (kept from the note
  before; 4 at the start). `c4` is middle C, `a4` 440 Hz. `r` is a rest.
- `/1 /2 /4 /8 /16 /32` is the length, with `.` for dotted or `t` for a triplet, and `+` to tie
  more (`/4+8`). A note without one is as long as the one before (a quarter at the start).
- `|` is ignored, so bars can be marked.

A mistake is reported with its line number and nothing is played. There is one tempo for a song.

## Limits

- Volume: two voices at full level fill the range at `gain 100`; louder ones sound harder.
- A very busy system may make the sound stutter.
- On a PC, `make -C flipper/tests/synth render` builds `render SONG OUT.wav`, which writes what the
  Flipper would play (without the piezo's own colour).
