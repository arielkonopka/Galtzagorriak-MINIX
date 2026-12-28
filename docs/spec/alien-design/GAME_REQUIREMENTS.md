# Game requirements

## Scope and locations

- Implement the NPCs, artifacts, stories, and graphs in this directory as a design batch only.
- Most locations are TBD. Do not invent map-area changes for this spec.
- George's secret underground base is beneath his house, must be walkable, and must have a
  lock-puzzle minigame as its protection.
- The Crashed Space Saucer is in the sewers. Its exact map placement is a later decision.
- The Alien Remote is required to unlock the saucer. There is no alternate entrance in this design.

## NPC requirements

- Every NPC needs a story, a want, a gift or effect, and a host test.
- Skills granted by NPCs are inventory items. At most five skills may be active at once.
- The saucer occupant is an encounter inside the saucer. Its detailed dialogue and reward remain
  TBD until the interior is designed.
- NPC names and repository text must remain English-only.

## Artifact mechanics

- **Umbrella of Maybe:** shows a possible future and can alter weather or time effects.
- **Zogg Crystal:** grown on Trapist 54, the largest known crystal, and an infinite energy source.
  It is required to lure Mad Scientist George out of his base.
- **Funky Blaster:** found in George's Secret Lab. It makes enemies and friends go funky and dance
  away. Using it can change quest outcomes even when it avoids a fight.
- **Doomsday Device:** George's first device can be found in the Secret Lab. Collection is safe.
  Activation must require explicit confirmation, show an irreversible warning, and end the game.
- **Alien Time Ring:** while charged, time stops for everyone except the wearer. It drains its inner
  battery; when empty, the effect ends. A rare Alien Battery recharges it and is consumed.
- **Alien Humanoid Robot:** ancient and broken. Installing the Hyper-Photonic-Hybrid Brain grants
  exactly one wish.
- **Hyper-Photonic-Hybrid Brain:** hidden behind steel bars. The Acetylene Torch is required to cut
  through them before the brain can be collected.
- **Alien Remote:** unlocks the Crashed Space Saucer and permits entrance.

## Dependencies and branches

- Giving the Magic Comb to Bald Zbyszek provides the Acetylene Torch used for the robot-brain path.
  Keeping the Magic Comb follows the earlier magic path instead.
- The Zogg Crystal chain leads to George, the lock puzzle, the Secret Lab, the Funky Blaster, and
  the optional Doomsday Device.
- The Time Ring and robot wish are optional alien-artifact paths with separate resource and balance
  requirements.

## Implementation constraints

- Do not modify the PINNED or SIRENS dictionaries in `flipper/tools/mkpieces.py`; they control
  existing pin and POI mappings.
- A piece must be self-contained and use `PieceEnv`. Use `e->roll(s, sides)`, never `cc_roll()`.
- Piece state must use the piece's own bytes, not `s->list`.
- Dialogue must fit says.txt: at most 84 total characters, at most two `|` separators, and at most
  30 characters per row.
- Piece names and enum labels must be ASCII and match exactly.
- Use appropriate event masks; an enter-only mask does not receive later question answers.
- Run `make -C flipper/tests/galtzcity test` before implementation is pushed.
