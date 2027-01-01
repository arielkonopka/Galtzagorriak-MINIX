# Relation Graphs — Item/Power Flow Between NPCs

> Each graph shows: NPC A gives item/power → NPC B uses it → changes flow.
> Player decisions branch the game. Replayability through different paths.

---

## Graph 1: Magic Comb → Two Paths

```
                    ┌─────────────┐
                    │ Magic Comb  │ (found somewhere)
                    └──────┬──────┘
                           │
              ┌────────────┴────────────┐
              │                         │
              ▼                         ▼
       ┌──────────┐              ┌──────────┐
       │  KEEP    │              │  GIVE    │
       │  comb    │              │  to      │
       │          │              │ Zbyszek  │
       └────┬─────┘              └────┬─────┘
            │                         │
            ▼                         ▼
     ┌──────────┐              ┌────────────────┐
     │ Player   │              │ Bald Zbyszek   │
     │ keeps    │              │ gives:         │
     │ Magic    │              │ Acetylene      │
     │ comb     │              │ torch          │
     └────┬─────┘              └───────┬────────┘
          │                            │
          ▼                            ▼
   Magic comb passes                   Torch melts
   through walls                       metal bars
   (secret areas)                      (new areas)
```

**Branch point**: Keep comb = magic path. Give comb = torch path. Mutually exclusive.

---

## Graph 2: Passport → Praga Access

```
                    ┌──────────────┐
                    │ Border Guard │ (joke: wants "Prague passport")
                    └──────┬───────┘
                           │
              ┌────────────┴────────────┐
              │                         │
              ▼                         ▼
       ┌──────────┐              ┌──────────────────┐
       │  NO     │              │  YES             │
       │passport │              │ passport         │
       └────┬─────┘              └────────┬─────────┘
            │                             │
            ▼                             ▼
     ┌──────────┐                  ┌──────────────┐
     │ Cannot   │                  │ Can enter    │
     │ enter    │                  │ Praga        │
     │ Praga    │                  │ (right bank) │
     └──────────┘                  └──────────────┘
```

**Passport acquisition chain**:
```
  Bean → Tolek Banan → Coin → Flower Seller → Flower → King Ubu → Royal Seal → Passport Office → Passport
  (alternative) Rope + Planks → Bridge Builder → River crossing (no passport needed)
```

---

## Graph 3: Nostalgia Skill → Ghost Areas

```
  Coin ──→ Mermaid ──→ Nostalgia skill ──→ Loti slowed (1 step = 2)
                                                   │
                                                   ▼
                                           Hostiles avoid Loti
                                                   │
                                                   ▼
                                           Ghost areas passable
                                                   │
                                                   ▼
                                           Ghost Library / Court of Ghosts
```

---

## Graph 4: Shadow Chain → Twardowski → Magic

```
  Shadow Garden ──→ Shadow Collector ──→ Captured Shadow ──→ Twardowski
                                                                │
                                                                ▼
                                                          Magic refill
                                                                │
                                                                ▼
                                                          More magic spells
```

---

## Graph 5: Animal Communication → Animal Parliament

```
  Fish ──→ Fox ──→ Animal talk (brief) ──→ Animal Parliament (Place 5)
                                                │
                                                ▼
                                        Animals understand Loti
                                                │
                                                ▼
                                        Wise Owl gives map hints
                                                │
                                                ▼
                                        Reading Fish reveals secrets
```

---

## Graph 6: Work → Money → Trades

```
  Work at place ──→ Earn coins ──→ Buy items from traders
                                        │
                                        ▼
                                  Trade items to NPCs
                                        │
                                        ▼
                                  Get skills/powers
                                        │
                                        ▼
                                  Access new areas
```

Work places: Workshop, Shoemaker, Blacksmith, Bakery, Tailor.

---

## Graph 7: Flower → King Ubu → No Tax

```
  Coin ──→ Flower Seller ──→ Flower ──→ King Ubu
                                           │
                                           ▼
                                     King forgets tax
                                           │
                                           ▼
                                     Royal permission granted
                                           │
                                           ▼
                                     Access to palace/restricted areas
```

**Alternative**: Pay 1 coin directly to King Ubu (simpler, costs money).

---

## Graph 8: Joy / Attendance → Fleet Admiral

```
  Joy Ride minigame ──→ High score ──→ Joy skill ──→ Fleet Admiral ──→ Passage
  OR
  Caretaker attendance list signed ──→ Fleet Admiral ──→ Passage
```

---

## Graph 9: Ghost Hunt → Sparks → Magic Upgrade

```
  Ghost Hunt minigame ──→ Find ghosts ──→ Sparks collected
                                                │
                                                ▼
                                          cc_sparks() increases max magic
                                                │
                                                ▼
                                          Stronger magic attacks
```

---

## Graph 10: Mirror Labyrinth → Reflection → Secret Path

```
  Mirror Labyrinth (Place 6) ──→ Loti's reflection detaches
                                        │
                                        ▼
                                  Reflection explores alone
                                        │
                                        ▼
                                  Finds hidden exit
                                        │
                                        ▼
                                  Secret path to Absurd Museum
```

---

## Graph 11: Time Bakery → Relive Moment → Skill

```
  Time Bakery (Place 7) ──→ Buy cake (slice of hour)
                                  │
                                  ▼
                            Relive past moment
                                  │
                                  ▼
                            Learn skill from past
                                  │
                                  ▼
                            New ability unlocked
```

---

## Graph 12: Edge of Map → New Adventure

```
  Edge of the Map (Place 20) ──→ Walk off map
                                        │
                                        ▼
                                  Blank space
                                        │
                                        ▼
                                  New procedurally generated area
                                        │
                                        ▼
                                  The Last Character encounter
```

---

## Graph 13: Baldy the Pit Pony → Tunnel Travel

```
  Bread/Apple ──→ Baldy the Pit Pony ──→ Tunnel ride
                                              │
                                              ▼
                                        Fast travel underground
                                              │
                                              ▼
                                        Access to sewer/tunnel places
```

---

## Graph 14: Mr. Wes Golden Hands → Repair

```
  Broken item ──→ Mr. Wes Golden Hands ──→ Repaired item
                                              │
                                              ▼
                                        Item works again
                                              │
                                              ▼
                                        New capability
```

---

## Graph 15: Bohdan Boneh → Ghost Removal

```
  Ghost encounter ──→ Bohdan Boneh (tenement gate) ──→ Ghost scared away
                                                                  │
                                                                  ▼
                                                            Safe passage
```

---

## Graph 16: Master Bartosh → Calm Sentence → Peace

```
  Rooftop/bench ──→ Master Bartosh ──→ Absurd calm sentence
                                              │
                                              ▼
                                        Random wisdom
                                              │
                                              ▼
                                        Small stat boost or hint
```

---

## Graph 17: Trader Network (Business Exchange)

```
  Business Exchange (Place 9)
         │
         ├── Barter Queen ──→ Trade items directly
         ├── Auctioneer ──→ Bid on items (coins)
         ├── Loan Shark ──→ Borrow coins (debt)
         └── Wallet Thief ──→ Steal items (risky)
```

---

## Graph 18: Court of Ghosts → Community Service

```
  Court of Ghosts (Place 10)
         │
         ├── Ghost misdeed read aloud
         ├── Judge sentences
         └── Ghost does community service
                │
                ▼
          Ghost removed from haunting
                │
                ▼
          Area becomes safe
```

---

## Graph 19: Dream Courthouse → Argue in Dreams

```
  Law Courthouse (Place 15)
         │
         ├── Case argued in dreams
         ├── Detective hypnotizes witness
         └── Loti enters dream to argue
                │
                ▼
          Verdict in dream
                │
                ▼
          Effect in waking world
```

---

## Graph 20: Invisible by Lying → Absurd Museum

```
  Absurd Museum (Place 19)
         │
         ├── Tell a lie ──→ Become invisible
         ├── Tell truth ──→ Become visible
         └── Invisible Man sells visibility
                │
                ▼
          Access restricted exhibits
```

---

## Summary: Major Branch Points

| Decision | Path A | Path B |
|----------|--------|--------|
| Magic Comb | Keep → magic wall-pass | Give to Zbyszek → torch melts bars |
| River crossing | Get passport → official | Bridge Builder → rope bridge |
| King Ubu tax | Pay 1 coin | Give flower → free |
| Fleet Admiral | Joy skill | Attendance list |
| Ghost areas | Nostalgia skill (slow) | Bohdan Boneh (scare ghosts) |
| Hidden places | Treasure map (Skarbnik) | Map Maker (pencil+paper) |
