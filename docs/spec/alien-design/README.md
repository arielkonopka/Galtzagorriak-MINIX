# Alien and surreal NPC design batch

Design-only specification for the implementation agent. This batch does not authorize code,
map-data, or saved-game changes.

## Scope

- NPC stories: Sai Baba, Nike, Guy on Acid, Ghost of Past Christmas, Mad Scientist George,
  Zogg, the Trapistian, the Umbrella Maker, the Lockpicker, the Funky Dancer, and the saucer
  occupant.
- Artifacts: the Umbrella of Maybe, Zogg Crystal, Funky Blaster, Doomsday Device, Alien Time
  Ring, Alien Battery, Alien Humanoid Robot, Hyper-Photonic-Hybrid Brain, Alien Remote, and
  the Crashed Space Saucer.
- Relation graphs and dialogue text are included for implementation planning.

## Location policy

Most locations remain **TBD**. Two requirements are fixed by the design:

- Mad Scientist George's secret underground base is beneath his house, must be walkable, and
  must be protected by a lock-puzzle minigame.
- The Crashed Space Saucer is in the sewers. Its exact map placement can be decided later.

## Safety and balance

- Collecting the Zogg Crystal or the Doomsday Device is safe.
- Activating the Doomsday Device is an explicit endgame choice. It must require confirmation,
  display an irreversible warning, and end the game without an accidental trigger.
- The alien robot's single wish is intentionally powerful and may bypass content. Treat it as
  a sequence-breaking reward for balance review.
- The Funky Blaster affects friends as well as enemies. Quest state and nonviolent outcomes
  must be considered when it is used.

## Documents

- `GAME_REQUIREMENTS.md`: implementation requirements and constraints.
- `NPC_DESCRIPTIONS.md`: stories, wants, gifts, and location requirements.
- `ARTIFACTS.md`: artifact stories, mechanics, acquisition, and risks.
- `RELATION_GRAPHS.md`: item and power flow between characters.
- `TEXT_BANK.md`: dialogue drafts within the says.txt limits.
