# Galtzagorriak — Game Requirements Specification

> Design doc for implementation agent. All texts, names, and mechanics described here.
> Constraints from says.txt / pieces.c / mkpieces.py are noted where relevant.

---

## 1. Core Stats (bottom status line)

| Stat | Display | Range | Notes |
|------|---------|-------|-------|
| Health | `Life X/Y` | 1–12 | Starts 12/12 |
| Magic | `Magic X/Y` | 0–12 | Starts 10/10 |
| Money | `G N` | 0–999 | Starts 0. Earned by working, spent on trades. |

Status line format: `Life %d/%d Magic %d/%d G %d`
Must fit 128px screen (GUI_COLS=32, 4x6 font). Verify on host screenshots.

---

## 2. Inventory & Skills

- Skills are items in the inventory (same pack as objects).
- Max **5 skills active at once**. Player toggles which are active.
- Skills have passive effects when active (e.g. Nostalgia slows steps).

---

## 3. Time / Steps System

- Each move = 1 step. Some skills/modifiers change step cost.
- **Nostalgia skill**: one step counts as two (slows Loti). Hostile NPCs/animals avoid Loti unless bothered.
- Places can manipulate time: skip steps, repeat steps, freeze time.

---

## 4. Fight / Flee System

- Hostile NPCs and animals may approach Loti before fighting (gives player chance to flee).
- Fight is turn-based: strike / spark (magic) / best (item) / flee.
- Flee always possible; success chance depends on stats/skills.

---

## 5. Trade / Deal System

- NPCs want specific items and give specific items in return.
- Trades can be one-way (gift) or two-way (swap).
- Some trades are `once` only; some can be repeated.
- Money can be used as a trade currency.

---

## 6. Minigames

Each minigame is a self-contained piece with its own rules, win/lose conditions, and rewards.

| Minigame | Players | Rules | Reward |
|----------|---------|-------|--------|
| Ghost Hunt | 1 | Find hidden ghosts in a grid using hints | Sparks / magic |
| River Crossing | 1 | Guide Loti across stepping stones; wrong stone = splash | Passage to Praga |
| Weather Control | 1 | Set dials to match a pattern | Clear weather / sun |
| Sewer Navigation | 1 | Navigate pipe maze; valves control flow | Access to tunnels |
| Creature Arena | 2 | Turn-based: our turn, their turn. 2 units vs 3-5 enemy units. | Taming / ally |
| Tour Game (Nerd) | 2 | Grid-based; enemy has 3-5 units, we have 2. Turn-based tactical. | Tour badge |
| Pinball | 1 | Existing. Score points. | High score |
| Joy Ride | 1 | Existing. Ride sequence. | Fun |

---

## 7. Work Places

Loti can work at these places to earn money. Each work place has a mini-task.

| Place | Job | Reward |
|-------|-----|--------|
| Workshop | Repair gadgets | Coins per repair |
| Shoemaker | Fix shoes | Coins per pair |
| Blacksmith | Forge items | Coins per item |
| Bakery | Bake bread | Bread + coins |
| Tailor | Sew clothes | Coins per garment |

---

## 8. Border Control / Passport

- Border between Paga (left bank) and Praga (right bank) is guarded.
- Guard is a joke: he asks for "Prague passport" (Prague = Praga in Polish, pronounce same).
- Player must obtain a real passport to pass.
- Passport obtained through quest chain (see relation graphs).

---

## 9. Map Constraints

- Left bank (Paga): existing map, no changes to map data.
- Right bank (Praga): already added to main. Characters on right bank use existing Praga places.
- DO NOT modify map area or map data in NPC/place PRs.
- New "unique places" are POI points on existing map locations, not new map areas.

---

## 10. Piece System Constraints (for implementation agent)

From `src/lib/galtzcity/piece.h` and `flipper/tools/mkpieces.py`:

- A piece is ONE function, self-contained.
- May only touch data through `PieceEnv` (`e->`).
- May call `e->roll(s, sides)` but NEVER `cc_roll()` directly.
- State must use the piece's own `own[]` bytes, NOT `s->list` (caretaker attendance list).
- says.txt limits: total text ≤ 84 chars, max 2 `|` separators (3 rows), each row ≤ 30 chars.
- pieces.txt names must be ASCII.
- Enum names in pieces.c must match case labels and pieces.txt names exactly (case-sensitive).
- Event masks: `e` = enter only. Use `ex` if the piece needs PW_ASK answers (like Trader).

---

## 11. PINNED / SIRENS Dictionaries — DO NOT TOUCH

`flipper/tools/mkpieces.py` contains `PINNED` and `SIRENS` dictionaries that control
pin generation and POI-to-piece mapping. Modifying them breaks:
- Pin sequence (saved games break)
- Test at line 379 (pin mapping verification)

**These dictionaries are frozen. New NPCs/places must be added via POI constants
in citycore.h and world placement, not via PINNED/SIRENS.**
