# Games

The launcher's **Games/** folder holds [Harriak](#harriak) and [Snake](#snake). Both are window
apps loaded from the card into RAM only while they run: they take no flash, keep no files and
write nothing.

## Snake

**Snake** on the launcher (`@game` icon) is a small game: a snake moves on a grid, eats the `*`
fruit, and grows by one each time. The arrows turn it; running into a wall or into its own body
ends the game. As in the original, there is one "last chance" tick against a wall — turn away and
you survive. After a game over, **OK** starts a new game and **Back** leaves.

The board is drawn as text in a window (one character a cell: `@` the head, `o` the body, `*`
the fruit), so it fits the desktop's window apps like the others. The game loop itself is a small
library (`src/lib/snake`) with host unit tests (`flipper/tests/snake`); the app (`snakeui`) only
draws it and reads the keys.

Snake keeps no files and writes no flash; its whole state is a few kilobytes of RAM while it
runs.

## Harriak

**Harriak** (Basque for "the stones") is an original falling-block puzzle, in the `Games/` folder.
It is played **upright**: hold the Flipper on its side, **screen end to the left** (turned a quarter
counter-clockwise), and the picture stands up, 64 pixels wide and 128 tall. A stone falls into a tall
pit, 10 cells wide and 24 high; you slide and turn it so that it lands without gaps, and every
**full row disappears** while the rows above fall down. The game is over when the next stone has no
room at the top.

The stones are not the usual four-cell set: there are seven of them, from one to five cells —
a **dot**, a **domino**, a **bar** of three, a **corner**, a **diagonal pair**, a **cross** and a
**bowl** (a five-cell U). Small stones come often, the cross and the bowl seldom, so there is
always some luck in the draw, and a diagonal pair is a good way to learn to leave holes honestly.

With the Flipper turned, the buttons turn with it, so they sit under the thumb where the move
happens:

| Button | Does |
|---|---|
| Up / Down | move the stone left / right (holding repeats) |
| Right | turn it a quarter clockwise (near a wall it slides one cell if that helps) |
| Left | let it fall one row (holding it is the soft drop) |
| OK | drop it all the way down |
| Back | leave the game |

The screen is the black title bar, the pit (a settled cell is a solid square, the falling stone a
ring, so you tell them apart without colour) and, beside it, the **next stone**, the level, the
rows cleared and the score. The bottom lines remind **OK** and **Back**. The score is one point a
cell when a stone lands (plus one for a hard drop) and `10 x n x n` for `n` rows cleared at once, so
two rows are worth four times one. Every four cleared rows the level goes up and the stones
fall faster: 450 ms a row at level 0, down to 100 ms. After **AMAIERA!** (the end), **OK** starts
a new game; there is no high score kept, because nothing is written.

Example: a bar lies flat on the floor and a corner is falling. Turn it with **Right** until its
long side is down, press **Up** twice to slide it left, **OK**: if the row is full, the score
jumps by 10 and the stones above come down a row.

Harriak is about 2.3 KB of program on the card (loaded into RAM only while it runs) and about
2 KB of RAM, plus the 1 KB frame buffer; the pit is a 48-byte bitmap. It is not a window app
(it draws pixels, turned a quarter), so it does not follow the window apps' list look; Snake
does. The rules are a small library (`src/lib/harriak`) with host unit tests
(`flipper/tests/harriak`) and the app (`harriakui`) only draws it and reads the buttons.

On a card made before the Games folder existed, installing the base package (`pkg install`, or
`flsend`) adds it at the end of `/etc/apps`, with Snake and Harriak, and takes Snake's old line out
of its folder. It does that once: when `/etc/apps` already has a `[Games` line it is left as it is.
