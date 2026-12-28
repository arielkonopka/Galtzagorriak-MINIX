# Minigames Specification

> Each minigame is a self-contained piece. Rules, win/lose, rewards.
> Implementation must use piece's own `own[]` bytes, NOT `s->list`.

---

## 1. Ghost Hunt

- **Type**: Grid search
- **Grid**: 8x8 hidden ghost positions
- **Player action**: Probe a cell, get hot/cold hint
- **Win**: Find all ghosts within N probes
- **Lose**: Exceed probe limit
- **Reward**: Sparks (increase max magic)
- **State**: Use `own[0..7]` for found ghosts, `own[8]` for probe count

---

## 2. River Crossing

- **Type**: Stepping stone path
- **Path**: Series of stones across river
- **Player action**: Step on stones in correct order
- **Wrong stone**: Splash, lose health, restart
- **Win**: Reach other side
- **Lose**: Health reaches 0
- **Reward**: Passage to Praga (right bank)
- **Alternative**: Bridge Builder NPC can build bridge instead

---

## 3. Weather Control

- **Type**: Dial puzzle
- **Dials**: 3 dials (sun, cloud, rain)
- **Target**: Match pattern shown
- **Player action**: Rotate dials
- **Win**: Pattern matched
- **Lose**: Give up
- **Reward**: Clear weather (affects visibility / some NPCs appear)

---

## 4. Sewer Navigation

- **Type**: Maze
- **Maze**: Pipe network with valves
- **Player action**: Turn valves to direct flow
- **Win**: Reach exit
- **Lose**: Dead end / flood
- **Reward**: Access to tunnel/sewer places
- **NPC**: Baldy the Pit Pony can ride through instead

---

## 5. Creature Arena

- **Type**: Turn-based battle
- **Player**: 2 units
- **Enemy**: 3-5 units
- **Turn**: Our turn, then their turn
- **Actions**: Strike, spark, item, flee
- **Win**: Defeat all enemy units
- **Lose**: All our units defeated
- **Reward**: Tame a creature (ally)

---

## 6. Tour Game (Nerd NPC)

- **Type**: Grid tactical
- **Grid**: Battlefield with obstacles
- **Player**: 2 units
- **Enemy**: 3-5 units
- **Turn**: Our turn, their turn (alternating)
- **Actions**: Move, attack, defend
- **Win**: Defeat all enemy units
- **Lose**: All our units defeated
- **Reward**: Tour badge (achievement)
- **NPC**: Tour Game Nerd offers this minigame

---

## 7. Pinball (existing)

- **Type**: Pinball simulation
- **Existing**: Already implemented
- **Reward**: High score

---

## 8. Joy Ride (existing)

- **Type**: Ride sequence
- **Existing**: Already implemented
- **Reward**: Fun / joy points
- **NPC**: Merry Romek wants high score → gives Joy skill

---

## Minigame Access

| Minigame | Accessed via |
|----------|-------------|
| Ghost Hunt | Ghost Library or Court of Ghosts |
| River Crossing | Vistula riverbank |
| Weather Control | Stargazer NPC or rooftop |
| Sewer Navigation | Grate or Mole NPC |
| Creature Arena | Animal Parliament |
| Tour Game | Tour Game Nerd NPC |
| Pinball | Pinball Museum (existing) |
| Joy Ride | Circus/square (existing) |
