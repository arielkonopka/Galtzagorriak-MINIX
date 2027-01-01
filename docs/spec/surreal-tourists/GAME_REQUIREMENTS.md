# Game requirements

## Scope

- This is a design batch only. Do not change code, map data, or existing pin generation.
- Exact locations are TBD except for the explicit building and entrance requirements below.
- Every implemented NPC needs a story, a want, a gift or effect, and a host test. Where the design
  does not specify a gift, leave it TBD rather than inventing one.

## Sindbad and the ship

- Sindbad gives **Sindbad's Card**, which allows entry to his ship.
- The ship waits by a riverbank and is fabulous but not shown in detail.
- Entry follows this sequence: card accepted, brief darkness, Loti comes out, and Loti says only
  **“It was fabulous.”**
- No additional interior dialogue is required by this design.

## Ernest and the Cactus

- Ernest is building a huge Cactus masterpiece in the middle of a street crossing.
- His dialogue concerns welding steel pieces together and light coming through glass.
- The design must preserve the ambiguity: it is unknown whether light froze and became something
  different.
- His reward or gift is TBD.

## Palace and King Kong

- The Palace of Culture and Science must be an explorable building with multiple floors.
- An elevator must lead to the last floor.
- King Kong is on the last floor, protecting Maryna from small planes.
- The plane-dropping minigame places the player as King Kong and uses plane dropping similar to the
  described egg game.
- Winning grants **Super Strength**.
- Super Strength doubles attack damage and reduces walking steps. The exact step-accounting rule
  must be specified before implementation.
- Maryna is the character from *The Peasants* being protected by King Kong.

## New characters

- Johnny the Brave is not afraid of anything. His gift and location are TBD.
- Andrew the Manager asks which tools are used to measure the KPIs of your people. If the discussion
  continues, use the abstract Roman civilization/transistor/roads statement from the text bank.
- Railroad Transformer / Train Bot is a transformer-like robot made from a subway train. It protects
  the rails from the Mad Moose.
- The Mad Moose lurks in the bushes and misuses or threatens the rails. Its gift and detailed reward
  behavior are TBD.

## Skills and dialogue

- Super Strength is a skill item and follows the inventory rule of at most five active skills.
- Repository text and names must remain English-only.
- Dialogue must fit says.txt: at most 84 total characters, at most two `|` separators, and at most
  30 characters per row. Long abstract statements may be split across dialogue pages.

## Implementation constraints

- Do not modify PINNED or SIRENS in `flipper/tools/mkpieces.py`.
- Pieces must be self-contained and use `PieceEnv`; use `e->roll(s, sides)`, never `cc_roll()`.
- Piece state must use its own bytes, not `s->list`.
- Piece names and enum labels must be ASCII and match exactly.
- Use event masks that actually receive the events a piece needs.
- Run `make -C flipper/tests/galtzcity test` before implementation is pushed.
