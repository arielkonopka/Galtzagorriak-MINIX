# The Flipper as a MIDI device

Start **Tools > MIDI**, plug the Flipper into a computer or a phone, and it is a USB-MIDI
controller. Synthesizers and music programs take it with their own driver: there is nothing to
install. It comes with the package `usbrem` (version 1.5), the one with Teklatua:

    pkg install /lib/pkg/usbrem_1.5.tar

It needs a kernel with MIDI (a new `minix-base.bin`). Tested on the PC and in QEMU, **not yet on
a Flipper** or against a real computer.

While the app is open the Flipper is a MIDI device **and nothing else** (`0483:5743`): the USB
console, the keyboard and USB files are gone until you leave with **Back**.

No computer is needed to play with it: with **Piezo** on, the Flipper plays the same notes itself.

## The window

| Row | What it does |
|---|---|
| Start / Stop | the generator |
| Play | what generates the notes: **Logistic**, **Rule** or **Euclid** |
| r x100, Rule or Kicks | the parameter of the generator |
| Tempo | beats a minute; a step is a sixteenth note |
| Channel | the MIDI channel (Euclid always uses channel 10, the drums) |
| Piezo | the notes, also those the computer sends, sound on the Flipper |
| Play keys | a pad: Left C, Down D, Up E, OK G, Right A; Back leaves |
| Watch | the last four messages, out and in, in hexadecimal |

## The generators

**Logistic** plays the logistic map `x -> r x (1 - x)`: every step, the next `x` picks one of 15
notes of a pentatonic scale. Turn `r` up and listen to the road into chaos:

| r x100 | What you hear |
|---|---|
| 250 to 299 | it settles on one note |
| 300 to 344 | two notes, back and forth |
| 345 to 356 | four, then eight: period doubling |
| 357 and above | chaos, never the same tune |
| 383 | a window of order inside the chaos: three notes |
| 400 | full chaos |

**Rule** is an elementary cellular automaton (Wolfram's numbering, 0 to 255) on a ring of 16
cells. One row is one bar: a living cell sounds, a dead one is a rest, and the neighbours to
its right choose the pitch. After 16 steps comes the next generation. Try 90 (Sierpinski), 30
and 110. A row with no living cell starts again from one.

**Euclid** spreads the kicks as evenly as they go over 16 steps, with a hi-hat on the off beats:
3 gives a tresillo-like figure, 4 four on the floor, 5 and 7 lopsided Balkan-sounding beats.

## Watching a device

**Watch** shows what the other side sends, for example to see what a device asks for when it
finds a MIDI controller. Only the last four messages are kept, and they are not saved.

A computer that has no program listening takes nothing: notes are then dropped, not queued.
