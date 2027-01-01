# NPC Descriptions

> Each NPC: name, place on map, wants, gives, dialogue hooks.
> Names are English-only (repo rule). Places refer to existing map POI or new POI constants.
> Dialogue must fit says.txt limits (≤84 chars total, ≤2 pipes, ≤30 chars/row).

---

## Existing NPCs (already in main — do not duplicate)

Sirens, Kłobuk, Giewont, Skarbnik, Twardowski, Luce Brie, Bottle, Bat John,
Bat Barbara, Mad Knight, Dance, Fox, Anatol I-III, Stale Bread, Bison, Hilary,
Bat Mateusz, Cantore Valutor, Sebastian I-III, Tram Stop, Broken Tram, Bar Janusz,
Last Hipster, Parts, Francis the Turtle, Dandelions, Bald Zbyszek, Grates,
Tolek Banan, Man of Steel, Mole I-III + Spade, Merry Romek, Traders,
Caretaker/Angel, Pinball Museum, Kory, Miron, Zofia, Caretaker's Ghost.

---

## New NPCs — Warsaw Folklore

### 1. The Mermaid (Syrenka)
- **Place**: Vistula riverbank, near Old Town
- **Wants**: A coin thrown in the water
- **Gives**: Nostalgia skill (slows steps, hostiles avoid)
- **Dialogue**: "Throw a coin, get a wish."
- **Graph**: Coin → Mermaid → Nostalgia skill → Loti can pass ghost areas

### 2. The Kłobuk (Hooded Figure)
- **Place**: Old Town alley
- **Wants**: Nothing (observes)
- **Gives**: Shadow-step ability (move between shadows)
- **Dialogue**: "I see everything. Say nothing."
- **Graph**: Kłobuk → Shadow-step → access to hidden places

### 3. Twardowski the Sorcerer
- **Place**: Tenement rooftop
- **Wants**: His lost shadow (in Shadow Garden)
- **Gives**: Magic refill
- **Dialogue**: "Give back my shadow, refill your magic."
- **Graph**: Shadow (from Shadow Collector) → Twardowski → Magic refill

### 4. Skarbnik the Treasurer
- **Place**: Royal Castle courtyard
- **Wants**: Gold coins (10+)
- **Gives**: Treasure map (reveals hidden places)
- **Dialogue**: "Ten coins for the map to hidden things."
- **Graph**: 10 coins → Skarbnik → Treasure map → hidden places revealed

### 5. Luce Brie (already exists — cheese magical girl)
- **Place**: Market square
- **Wants**: Bread
- **Gives**: Cheese (healing item)
- **Dialogue**: "Bread for cheese, friend."

### 6. Bat John / Bat Barbara / Bat Mateusz
- **Place**: Various rooftops and attics
- **Wants**: Shiny objects
- **Gives**: Secret passages
- **Dialogue**: "Bring shiny, show hidden way."

### 7. The Fox
- **Place**: Park edge
- **Wants**: Fish
- **Gives**: Animal communication (brief)
- **Dialogue**: "Fish for friend-tongue."
- **Graph**: Fish → Fox → Animal talk → Animal Parliament access

### 8. Francis the Turtle
- **Place**: Pond in Łazienki
- **Wants**: Lettuce
- **Gives**: Slow wisdom (reveals map hints)
- **Dialogue**: "Lettuce for slow truths."

### 9. Bald Zbyszek
- **Place**: Bar Janusz
- **Wants**: Beer
- **Gives**: Acetylene torch (or keeps Magic comb for player)
- **Dialogue**: "Beer for torch. Or keep the comb, your choice."
- **Graph**: Magic comb → Zbyszek → Acetylene torch OR keep comb → different paths

### 10. Merry Romek
- **Place**: Circus tent (if exists) or square
- **Wants**: Applause (minigame: Joy Ride high score)
- **Gives**: Joy skill (extra step)
- **Dialogue**: "Make me laugh, get joy."

### 11. Tolek Banan
- **Place**: Market
- **Wants**: Coins
- **Gives**: Banana (food, heals)
- **Dialogue**: "Coin for banana."

### 12. The Mole (Kret) I-III + Spade
- **Place**: Garden / park
- **Wants**: Nothing (digging)
- **Gives**: Underground access
- **Dialogue**: "We dig. You pass."
- **Graph**: Mole cooperation → sewer/tunnel access

### 13. The Man of Steel
- **Place**: Industrial area
- **Wants**: Scrap metal
- **Gives**: Strength upgrade (+max health)
- **Dialogue**: "Scrap for steel body."

### 14. The Grates (Kraty) I-V
- **Place**: Various street grates
- **Wants**: Nothing
- **Gives**: Sewer entrance
- **Dialogue**: "Down the grate, through the city."

### 15. The Dandelions
- **Place**: Any grassy area
- **Wants**: Nothing
- **Gives**: Wish (random small effect)
- **Dialogue**: "Blow, wish, receive."

---

## New NPCs — Reviewer-Requested replacements

(Replacing historical figures and religious characters per reviewer feedback)

### 16. The Lamplighter
- **Place**: Old Town streets (gas lamps)
- **Wants**: Oil for the lamp
- **Gives**: Light in dark places (sewers, tunnels)
- **Dialogue**: "Oil for light, light for courage."
- **Replaces**: Kościuszko

### 17. The Bridge Builder
- **Place**: Vistula riverbank
- **Wants**: Rope and planks
- **Gives**: Bridge construction (cross river without passport)
- **Dialogue**: "Wood for bridge, bridge for crossing."
- **Replaces**: Sobieski
- **Graph**: Rope + Planks → Bridge Builder → River crossing (alternative to passport)

### 18. The Map Maker
- **Place**: Map shop / station
- **Wants**: Pencil and paper
- **Gives**: Updated map (reveals new places)
- **Dialogue**: "Paper for map, map for finding."
- **Replaces**: Jagiellon

### 19. The Gardener
- **Place**: Botanical garden
- **Wants**: Water
- **Gives**: Flower (gift item)
- **Dialogue**: "Water for flower, flower for love."
- **Replaces**: Priest

### 20. The Beekeeper
- **Place**: Apiary / garden
- **Wants**: Sugar
- **Gives**: Honey (healing item)
- **Dialogue**: "Sugar for honey, honey for health."
- **Replaces**: Nun

### 21. The Bell Ringer
- **Place**: Church tower (any church)
- **Wants**: Rope
- **Gives**: Bell sound (alerts/distracts enemies)
- **Dialogue**: "Rope for bell, bell for distraction."
- **Replaces**: Rabbi

### 22. The Stargazer
- **Place**: Hill with view
- **Wants**: Clear night
- **Gives**: Star chart (reveals magic locations)
- **Dialogue**: "Clear sky for stars, stars for magic."
- **Replaces**: Imam

### 23. The Tea Master
- **Place**: Tea shop / garden
- **Wants**: Leaf
- **Gives**: Tea (magic refill)
- **Dialogue**: "Leaf for tea, tea for calm."
- **Replaces**: Buddhist Monk

### 24. Doctor Maybe
- **Place**: Night Clinic
- **Wants**: Herbs
- **Gives**: Medicine (heal any ailment)
- **Dialogue**: "Herbs for medicine, medicine for maybe-well."
- **Replaces**: Doctor Who
- **Place rename**: CC_HEALING_TEMPLE → "Night Clinic"

### 25. The Quiet Garden Keeper
- **Place**: Quiet Garden (renamed from Religious Garden)
- **Wants**: Silence (no fighting in garden)
- **Gives**: Blessing (small permanent stat boost)
- **Dialogue**: "Peace in garden, peace in soul."
- **Replaces**: Religious Garden NPCs
- **Place rename**: CC_RELIGIOUS_GARDEN → CC_QUIET_GARDEN

---

## New NPCs — Reviewer "winks" (humor/character)

### 26. Baldy the Pit Pony
- **Place**: Metro tunnel entrance
- **Wants**: Bread or apple
- **Gives**: Tunnel ride (fast travel through underground)
- **Dialogue**: "Bread for ride, ride for underground."

### 27. Mr. Wes Golden Hands
- **Place**: Any repair shop / workshop
- **Wants**: Nothing (offers help)
- **Gives**: Repair service (fix broken items)
- **Motto**: "At home, do it as at home. At a stranger's, any old how."
- **Dialogue**: "Wes Golden Hands. We fix. Sometimes."

### 28. The Fleet Admiral
- **Place**: Plac Teatralny
- **Wants**: Joy or attendance list signed
- **Gives**: Passage / authority
- **Dialogue**: "Joy or list. Those are the only ways."
- **Graph**: Joy skill OR Caretaker attendance → Fleet Admiral → restricted area access

### 29. Bohdan Boneh
- **Place**: Tenement gate
- **Wants**: Nothing (amateur exorcist)
- **Gives**: Ghost scaring (removes ghost encounters)
- **Dialogue**: "I cast out ghosts. Amateur. But willing."

### 30. Master Bartosh
- **Place**: Rooftop or park bench
- **Wants**: Nothing
- **Gives**: One absurd calm sentence (random wisdom)
- **Dialogue**: "Sit. Breathe. This too shall pass. Probably."

### 31. King Ubu
- **Place**: Plac Zamkowy / palace yard
- **Wants**: 1-coin tax (or a pebble)
- **Gives**: Royal permission (access to restricted areas)
- **Dialogue**: "One coin tax. Or pebble. I am not picky."
- **Graph**: Coin/Pebble → King Ubu → Royal permission

### 32. The Flower Seller
- **Place**: Near King Ubu
- **Wants**: One coin
- **Gives**: Flower
- **Dialogue**: "Flower for coin. Fresh today."
- **Graph**: Coin → Flower Seller → Flower → King Ubu (flower makes him forget tax)
- **Graph**: Flower → King Ubu → No tax (alternative path)

---

## New NPCs — 20 Unique Places

Each place hosts 2-5 NPCs. Places are POI points on existing map locations.

### Place 1: Pigeon Square (plac Gołębi 1, Stare Miasto)
- Pigeon Whisperer, Dancing Pigeon, Talking Cat
- Feature: Pigeons dance polka at sunset. Time slows here.

### Place 2: Clockwork Tower (ul. Zegarowa 1, Stare Miasto)
- Clock Tower Keeper, Time Baker
- Feature: All clocks show different times. Skip/repeat steps.

### Place 3: Shadow Garden (ul. Cienia 12, Praga)
- Shadow Collector, Dancing Shadow, Mirror Trader
- Feature: Shadows act independently. Loti's shadow can detach.

### Place 4: Pierogi Kitchen (ul. Pierogowa 13, Wola)
- Pierogi Witch, Vodka Philosopher, Bread Baker
- Feature: Emotions smell like food. Eating changes emotional state.

### Place 5: Animal Parliament (ul. Zwierzęca 8, Łazienki)
- Talking Cat, Wise Owl, Philosophical Dog, Reading Fish
- Feature: Animals hold meetings. Humans cannot understand.
- Unique: Animals can understand Loti.

### Place 6: Mirror Labyrinth (ul. Lustra 5, Mokotów)
- Mirror Trader, Mirror Maze Guide, Poker Face
- Feature: Endless mirrors. Reflection can leave and explore alone.

### Place 7: Time Bakery (ul. Czasu 7, Wola)
- Time Baker, Ice Cream Time Traveler
- Feature: Cakes are slices of hours. Relive past moments.

### Place 8: Ghost Library (ul. Biblioteka 1, Śródmieście)
- Library Ghost, Ghost Writer, Novelist's Shadow
- Feature: Books write themselves. Read thoughts of the dead.

### Place 9: Business Exchange (ul. Wymiana 3, Stare Miasto)
- Barter Queen, Auctioneer, Loan Shark, Wallet Thief
- Feature: Everything for sale, including time and secrets.
- Unique: Trade steps for items.

### Place 10: Court of Ghosts (ul. Sąd 3, Stare Miasto)
- Judge, Lawyer, Prison Guard (all ghosts)
- Feature: Ghosts hear their misdeeds read aloud.
- Unique: Sentence ghosts to community service.

### Place 11: Invention Workshop (ul. Wynalazek 3, Śródmieście)
- Inventor, Engineer, Robot, Chemist
- Feature: Broken gadgets everywhere. Robot dreams aloud.
- Unique: Repair or further break gadgets.

### Place 12: Soul Tailor Shop (ul. Krawiec 3, Stare Miasto)
- Tailor, Hairdresser, Shoe Maker, Perfumer, Makeup Artist
- Feature: Clothes fit souls. Mirrors show true emotions.
- Unique: Wearing clothes changes personality traits.

### Place 13: Transport Hub (ul. Tramwaj 8, Stare Miasto)
- Tram Conductor, Taxi Philosopher, Train Whistler, Bicycle Thief, Boat Ferryman
- Feature: Trams arrive before depart. Taxis drive in circles.
- Unique: Travel through time by taking the "right" tram.

### Place 14: Night Clinic (ul. Lekarz 3, Śródmieście) [renamed]
- Doctor Maybe, Nurse Vampire, Physiotherapist, Dentist, Massage Witch
- Feature: Healing herbs grow unusually. Bell rings for emotions.
- Unique: Heal emotional and physical wounds.

### Place 15: Law Courthouse (ul. Adwokat 7, Praga)
- Lawyer, Detective, Policeman
- Feature: Cases argued in dreams. Detective hypnotizes witnesses.
- Unique: Enter dreams to argue cases.

### Place 16: Quiet Garden (ul. Klasztor 7, Praga) [renamed]
- Gardener, Beekeeper, Bell Ringer, Stargazer, Tea Master
- Feature: Symbols blend peacefully. Flowers bloom on forgiveness.
- Unique: Receive blessings from any faith.

### Place 17: Science Laboratory (ul. Chemia 5, Mokotów)
- Mathematician, Chemist, Inventor, Robot
- Feature: Equations dance on blackboards. Potions change color with mood.
- Unique: Learn by dancing mathematical concepts.

### Place 18: Fashion Atelier (ul. Makijaż 9, Ochota)
- Tailor, Hairdresser, Perfumer, Makeup Artist
- Feature: Dresses fit souls. Hair cuts bad habits. Perfumes bottle memories.
- Unique: Appearance reflects emotional state.

### Place 19: Absurd Museum (ul. Niewidzialny 7, Praga)
- Invisible Man, Time Traveler, Shadow Seller, Mirror Maze Guide
- Feature: Exhibits are things that don't exist. Time loops.
- Unique: Become invisible by lying, visible by telling truth.

### Place 20: Edge of the Map (ul. Koniec 1, Warsaw)
- The Last Character + all previous NPCs as ghosts
- Feature: Map ends here. Beyond is blank space.
- Unique: Walk off the map into new adventures.
