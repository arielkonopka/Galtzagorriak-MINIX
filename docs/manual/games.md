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
A stone falls into a pit 12 cells wide and 7 high; you slide and turn it so that it lands without
gaps, and every **full row disappears** while the rows above fall down. The pit fills up,
and the game is over when the next stone has no room at the top.

The stones are not the usual four-cell set: there are seven of them, from one to five cells —
a **dot** (`+`), a **domino**, a **bar** of three, a **corner**, a **diagonal pair**, a **cross** and a
**bowl** (a five-cell U). Small stones come often, the cross and the bowl seldom, so there is
always some luck in the draw, and a diagonal pair is a good way to learn to leave holes honestly.

| Button | Does |
|---|---|
| Left / Right | move the stone one cell (holding repeats) |
| Up | turn it a quarter clockwise (near a wall it slides one cell if that helps) |
| Down | let it fall one row (holding it is the soft drop) |
| OK | drop it all the way down |
| Back | leave the game |

The screen is the pit (`+` the falling stone, `#` the settled cells), a `|` wall and a side strip
with the **next stone** and the level (`L0`...). The last line shows the score: one point a cell
when a stone lands (plus one for a hard drop) and `10 x n x n` for `n` rows cleared at once, so
two rows are worth four times one. Every four cleared rows the level goes up and the stones
fall faster: 600 ms a row at level 0, down to 150 ms. After **Amaiera!** (the end), **OK** starts
a new game; there is no high score kept, because nothing is written.

Example: a bar lies flat on the floor and a corner is falling. Turn it with **Up** until its
long side is down, **Left** twice, **OK**: if the row is full, `Score` jumps by 10 and the
stones above come down a row.

Harriak is about 2.8 KB of program and, while it runs, about 3 KB of RAM (CHMEM; the pit is a 14-byte
bitmap); the rules are a small library (`src/lib/harriak`) with host unit tests
(`flipper/tests/harriak`) and the app (`harriakui`) only draws it and reads the keys.

On a card made before the Games folder existed, installing the base package (`pkg install`, or
`flsend`) adds it at the end of `/etc/apps`, with Snake and Harriak, and takes Snake's old line out
of its folder. It does that once: when `/etc/apps` already has a `[Games` line it is left as it is.
