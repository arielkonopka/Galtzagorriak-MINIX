# Games

The launcher's **Games/** folder holds [Harriak](#harriak), [Leizea](#leizea), [Kaosa](#kaosa), [Hegan](#hegan), [Meatzari](#meatzari), [Biltegia](#biltegia), [Muinoa](#muinoa), [Espaziontzia](#espaziontzia), [Xake](#xake) and [Snake](#snake), and
[Galtzagorriak](#galtzagorriak) once you install its package. They are
apps loaded from the card into RAM only while they run: they take no flash, keep no files and
write nothing, except Xake, which keeps its game in `/home/flipper/.xake`.

## Leizea

**Leizea** (Basque for "the cave") is a small roguelike, in the `Games/` folder. You are a
hooded figure in a cave of **seven levels**; every run builds new ones (rooms joined by corridors,
never the same twice). Find the stairs on each level and go down; on the seventh there are no
stairs, but the **amulet** lies in the last room, and taking it wins. One death ends the run:
there is no saving and no high-score file, so nothing is written.

| Button | Does |
|---|---|
| Arrows | step; into a beast it is a blow (holding repeats) |
| OK | go down when you stand on the stairs, else rest one turn |
| Back | leave the game |

The screen is the black title bar (`HP 9/14 D3 $27`: hit points, depth, gold), a window of 16 x 6
tiles of 8 x 8 pixels onto the cave, and at the bottom the last thing that happened (a blow, a
bite, `+7 gold`, `Stairs: OK goes down`), or the keys. You see five tiles around you, not through
walls; what you have seen stays on the map, the beasts only while you see them. A turn passes
when you move, strike or rest; the beasts that have noticed you move after it.

What is in the cave:

| Sprite | Is | Does |
|---|---|---|
| gem | gold | `+n` gold and score (more the deeper you are) |
| flask | potion | heals up to 6 hit points; at full health it raises your maximum by 1 |
| sword | blade | +1 to every blow, up to three of them |
| steps | stairs | **OK** to go down: +2 maximum hit points, +4 healed, a new cave |
| **Arratoi** | rat | 3 hp, bites for 1-2 |
| **Saguzar** | bat | 3 hp, bites for 1-2, but flutters about half the time |
| **Otso** | wolf | 6 hp, bites for 1-3 |
| **Mamu** | ghost | 8 hp, 1-4, **walks through rock** |
| **Herensuge** | dragon | 14 hp, 1-5; only deep down |

Your blow is 1 to 3 plus the blades. A beast bites when it stands right next to you (up and down,
left and right, not across a corner) and misses one time in four. You mend one hit point every ten
turns, so resting with **OK** between fights works, slowly. The score is the gold, 5 per beast level
killed, 25 a level and 500 for the amulet. At the end the box says **HIL ZARA!** ("you are dead")
or **IRABAZI!** ("you won"); **OK** starts a new run.

Example: you step into a room and an **Otso** is two tiles away. Step back into the corridor, so it
can only come at you from one side, strike it when it arrives (**Right** into it), and rest on the
stairs with **OK** before you go down.

Leizea needs about 0.5 KB of state plus the 1 KB frame buffer, and a few KB of program on the card
(not measured yet); the cave is a 2-bit map of 40 x 24 tiles and what you have seen 1 bit a tile.
The rules are a small library (`src/lib/leizea`) with host unit tests (`flipper/tests/leizea`: every
generated level is connected, checked over 300 seeds), the pictures are 8 x 8 sprites drawn with the
shared sprite library below, and the app (`leizeaui`) only draws and reads the buttons.

## Kaosa

**Kaosa** (Basque for "chaos") is six toys of nonlinear mathematics in one program, in the `Games/`
folder. Its menu lists them (**Up/Down**, **OK** opens, **Back** goes back to the menu, and out of the
menu). Nothing is saved; they share about 0.7 KB of memory besides the 1 KB frame buffer, and run one
at a time. The menu's last row, **Dither**, is not a toy: OK switches the Mandelbrot and Julia
pictures between `Bayer`, `Floyd-Steinberg` and `Hilbert` (below), to compare; the choice lasts
until Kaosa ends.

**Lorenz attractor.** A weather model of three equations whose orbit never repeats and never leaves a
butterfly-shaped region. The picture is the orbit seen from the side (x across, height up) as a worm
of its last few seconds. The title bar shows **rho**, the heating of the model. **Up/Down** change it
by one half, and the orbit follows at once: below 1 it falls to the origin, up to about 24.7 it
settles on one of two points (try 10: it spirals in), above that it flies between the wings forever.
At 28, the classic value, two starts a ten-thousandth apart are far apart a minute later (the
butterfly effect). **OK** starts again from the same point.

**Logistic map.** The population rule `x -> r x (1 - x)`, shown as a **bifurcation diagram**: r runs
along the picture from 2.5 to 4, and for each r the heights the population keeps visiting are
dotted. At first one dot (a steady population), then two, four, eight (period doubling), a chaos of
dots, and gaps inside it where order returns: the widest is the period-3 window near r = 3.83. The
picture is drawn column by column in about a second. The little triangle under it is the cursor, and
the bottom line shows its `r`. **Left/Right** move the cursor (at the edge of a zoomed picture they
slide the window), **Up** zooms in on the cursor by two, **Down** zooms out, **OK** shows it all
again; the title bar shows the zoom (`x8`). Zoom in on the tip of a branch and the same shape appears
again, smaller.

**Game of life.** A 64 x 24 world that wraps around its edges; a cell lives if it has two or three
live neighbours, and is born from exactly three. **Left** gives a new start, in turn: a random soup,
the r-pentomino (five cells that grow for over a thousand generations), the acorn, and two gliders on
a collision course. **OK** pauses and runs, **Up/Down** change the speed (about 2 to 50
generations a second), **Right** takes a single step while paused. The title bar counts the
generation and the population.

**Mandelbrot / Julia.** Two fractals side by side, each 64 x 48 pixels. On the left the **Mandelbrot
map**: every point is a number `c`, and it is black if the rule `z -> z*z + c`, started from 0, never
runs away; the grey edge is how long the others take to escape. The little plus is your cursor
(**Arrows** move it, hold to run). On the right the **Julia set** of the `c` under the cursor, redrawn
while you move: when the cursor is inside the black body the Julia set is one connected piece, outside
it falls into dust, and on the edge it is the most beautiful (try `-0.40+0.60i`, where it starts, then
`-0.12+0.74i`, the rabbit). The title bar shows `c`. **OK** zooms the map in on the
cursor by four (`x4`, `x16`, ... up to `x16384`; one more OK shows the whole map again), and **holding OK** (about
half a second) zooms back out one step, around the cursor; a cursor moved past the edge of the whole
map comes back to that edge at the next zoom. The screen has
only black and white, so the grey levels are ordered dithering (a 4 x 4 Bayer pattern): more black
dots the longer a point took to escape. The pictures are drawn a few columns at a time, so the keys
answer at once. With **Dither: Floyd-Steinberg** each pixel's error (how far its black or white is
from its grey) is spread to its neighbours not yet drawn, 7/16 to the next one and the rest to the
next column: smooth, but with the typical worm-like rows. With **Dither: Hilbert** the same grey levels are dithered along a **Hilbert
curve** instead (Riemersma's method): each picture is drawn as one winding line that fills it, and
the error of every pixel (how far its black or white is from its grey) is carried on to the next ones
along the line, so the grain is organic, without the regular grid of the Bayer pattern. Zoom, the
cursor and the keys work the same. Numbers are fixed point (Q4.28), no floating point; at the deepest
zooms its rounding shows as a little noise on the edge (about 1 % of the grey levels, a few dots).

**IFS** (an *iterated function system*). A few maps of the plane, each one shrinking it, turning it
and moving it; the picture is the one shape that is made of those shrunk copies of itself. It is
drawn by the *chaos game*: a point jumps again and again by a map chosen at random, and every place
it lands is a dot. It starts as **Sierpinski's triangle** (three maps of half size: one copy on top,
two under it); **OK** brings the next preset: the **Koch curve** (four maps of a third, the middle two
turned by 60 degrees: the same curve as the snowflake's side, drawn the IFS way) and **Heighway's
dragon** (two maps). The right side lists what you can change: **Up/Down** choose a row, **Left/
Right** change it, and the picture starts again at once. `Maps` is how many (1 to 4; a new one is
half size), `Map` which one the rows below show, then that map's `Scale` (in sixtieths, so a third is
exact), `Sqz` (squeeze: its height over its width), `Shear`, `Turn` (15 degree steps), `Mirror` and
`X`/`Y` (where its copy goes). The title shows the preset and `*` once you changed it. The picture
always fits: the first few hundred jumps only measure where the shape lies. A map that grows instead
of shrinking makes the point run away; it then starts again from the middle.

**Koch snowflake.** The same curve the other way, by substitution: start with a triangle and replace
every segment by four (forward, a bump out of 60 degrees, forward), level after level. **OK** or
**Right** goes one level up (0 to 5, then back to the triangle), **Left** one down; the title shows the
level and how many segments it has (3, 12, 48 ... 3072). The length grows by 4/3 at every level and
the area by less and less: an endless edge around a finite area.

Example: open the logistic map, press **Right** until the bottom line shows `r=3.8300`, then **Up**
three times: the period-3 window opens out, with the whole picture in miniature inside it.

The maths is a library (`src/lib/chaos`: whole numbers only, no floating point) with host unit tests
(`flipper/tests/chaos`): the Lorenz orbit falls and settles where the theory says and stays on the
butterfly, the logistic map has period 1, 2, 4 and 3 at the known values of r, and life, computed
a whole row at a time on 64-bit words, equals a plain neighbour count for 60 generations of every
start. The app (`kaosui`) only draws it and reads the buttons.

## Hegan

**Hegan** (Basque for "in flight") is a cave flyer, in the `Games/` folder. A small jet sits at the
left of the screen and the cave scrolls past it. Gravity pulls the ship down; **hold Up or OK** to
fire the engine and climb. Touch a wall and the flight is over (**ERORI DA!**, "it fell"); **OK**
flies again, **Back** leaves.

| Button | Does |
|---|---|
| Up or OK (held) | the engine: a push up, and a pixel of flame behind the ship |
| Back | leave the game |

The screen is the black title bar (the name and your score), the cave as two thick lines, and the
bottom line with the keys and the **fuel gauge**. The engine burns fuel while it fires and the tank
lasts about 12 seconds of full thrust, so let the ship fall and glide when you can. Rings lie in the
cave: fly through one and the tank gains a third. The cave leans and bends, and the farther you fly
the narrower it gets (from 34 rows down to 17) and the faster it goes (a tick of 50 ms down to
28 ms). The score is the distance (one point for each 8 ticks) and 10 for every ring.

Example: the cave ahead dips and a ring hangs low in it. Let go of **Up**, let the ship sink along
the slope, take the ring, and press **Up** again before the floor rises.

Hegan is about 2 KB of program on the card (loaded into RAM only while it runs) and 2 KB of RAM
with the frame buffer; the cave is 384 bytes. Nothing is saved: no files, no flash writes, no
high-score list. The rules are a small library (`src/lib/hegan`) with host unit tests
(`flipper/tests/hegan`, among them an autopilot that has to fly 12000 ticks through 300 different
caves, so none of them is too narrow to fly), and the app (`heganui`) only draws and reads the
buttons.

## Meatzari

**Meatzari** (Basque for "the miner") is a digging game, in the `Games/` folder. You are a miner in
an underground map of 32 x 20 tiles; the screen shows a window of 16 x 6 that follows you. Dig
through the earth by walking into it, take **every gem** (the number after the star in the title
bar), then walk into the exit (the shaft with a square in it). The exit stays shut until the last
gem is in your pocket.

| Button | Does |
|---|---|
| arrows | step: dig earth, take a gem or key, push a rock sideways, open a door |
| OK | wait a moment (rocks and moles move); after a run, go on |
| Back | leave the game |

The mine does not wait for you: when no button is pressed for 0.6 s, one turn passes by itself, so rocks fall and moles walk while you think.

Rocks hang in the earth. Dig out what holds one and it **falls**, and a rock that is falling when
it lands on you ends the run (**HIL ZARA!**, "you died"). A rock that already rests on you is
harmless, and you can push a rock to the side (not up or down, and not into another rock). A rock
also rolls off a rock. A **key** opens a **door** (the key is used up): behind it a small vault holds
gems. **Teleporters** come in pairs: step on one and you come out of the other. **Moles** (from
level 2) walk the open tunnels, following the wall, and kill on touch; drop a rock on one and it turns
into a gem. A gem is 10 points, a door 5 and the exit 50; every level has more gems, more rocks
and more moles. After a death **OK** plays the same level again.

Levels are made from a seed: each game gets a new seed, and a level is only accepted when you can
reach every gem, key and the exit by digging. Example: a rock sits above a gem. Dig a tunnel beside
it, step out of the way, and take the gem when the rock has dropped past it; do not stand under it
while it is falling.

Meatzari is about 4.6 KB of program on the card (loaded into RAM only while it runs) and 2.5 KB of
RAM with the frame buffer; the mine is 0.7 KB. Nothing is saved: no files, no flash writes. The rules
and the level generator are a small library (`src/lib/meatzari`) with host unit tests
(`flipper/tests/meatzari`: 2100 levels from 300 seeds are checked for solvability, plus the rock,
mole, key and teleporter rules), and the app (`meatzariui`) only draws and reads the buttons.

## Biltegia

**Biltegia** (Basque for "the warehouse") is a crate-pushing puzzle, in the `Games/` folder. The
whole warehouse (16 x 6 tiles) is on the screen. Push every **crate** (a box with a cross) onto a
**spot** (a small diamond on the floor); a crate sitting on a spot is drawn filled in. When the last
one is home the level is won (**ONDO!**, "well done") and **OK** goes on to the next.

| Button | Does |
|---|---|
| arrows | step; walking into a crate pushes it one tile (holding repeats) |
| OK | take the last move back; hold it to rewind; a tap with nothing left to take back plays the level again |
| Back | leave the game |

You can only **push**, never pull, and only one crate at a time: a crate cannot go into a wall,
the edge or another crate. So a crate shoved into a corner is lost: take the moves back with OK.
The title bar shows the level, crates home out of all crates (`1/3`) and your moves (`m25`); the bottom
line says what just happened. Example: a crate with a wall right behind it on the spot's row can only
be pushed along the wall, so push it from the other side first.

Levels are made when you start: each game gets a new seed. A level is built from the finished picture
(every crate on its spot) by playing real pushes backwards from random places, so **every level can be
solved** by construction. Level 1 has one crate and each level adds more, up to seven, with more
walls. There is no score and nothing is saved.

Biltegia is about 3.7 KB of program on the card (loaded into RAM only while it runs) and 2.8 KB of RAM
with the frame buffer; the warehouse and the undo list are 0.4 KB. No files, no flash writes. The rules
and the level generator are a small library (`src/lib/biltegia`) with host unit tests
(`flipper/tests/biltegia`: 3000 levels from 300 seeds are checked for soundness and the first 500 are
solved by a search), and the app (`biltegiaui`) only draws and reads the buttons.

## Muinoa

**Muinoa** (Basque for "the hill") is an artillery duel, in the `Games/` folder: two self-propelled
howitzers, one on each side of a hill, take turns shelling each other over it. Every battle has a new
hill, and the ground you hit stays hit: craters open, and a gun drops with the ground under it.

The menu chooses the other side: **the computer** (it starts with wide shots and ranges in, turn by
turn), **a sharp computer** (ranges in faster and ends up exact), or **two players, one Flipper**,
who pass it to each other (good on a train).

| Button | Does |
|---|---|
| Up / Down | raise / lower the barrel, 15 to 85 degrees (holding repeats) |
| Left / Right | less / more powder, 20 to 100 % |
| OK | fire |
| Back | the menu: resume, **drive**, new hill, leave |

The title bar shows the **wind** (`>>` blows to the right, up to three arrows), which pushes the shell
all through its flight and shifts a little every turn. Under it are both sides' hit points (100 each)
and your elevation and charge; the small triangle marks whose turn it is. A shell that leaves the
top of the screen is marked at the edge until it comes back.

A direct hit takes about 60 points, a near burst less, and it counts for your own gun too. **Drive**
(Left/Right, OK when done) moves your howitzer: 16 pixels of fuel for the whole battle, no climbing
steeper than 2 pixels a step. Driving costs no turn, so shoot-and-scoot works. At the end the box says
**IRABAZI!** (you won), **GALDU!** (you lost) or **BERDINKETA!** (a draw); **OK** starts a new hill.

Example: at 45 degrees your shell lands just short of the enemy and the wind is `<<`. Press **Right**
three times for more powder and fire again; if the hill is in the way, press **Up** to about 65
degrees first and lob it over.

Muinoa keeps no files and writes nothing; it needs about 0.2 KB of state and the 1 KB frame buffer.
The rules are integer only (`src/lib/muinoa`), with host tests (`flipper/tests/muinoa`: 500 generated
hills, flight, wind, craters, driving, and the computer's best shot hitting on 100 of 100 hills).

## Espaziontzia

**Espaziontzia** (Basque for "the spaceship") is an isometric wireframe adventure in the `Games/` folder.
After a failure the ship's AI restarted and put its **safety protocols** on: bulkheads sealed, power
cut, lockers locked. You are the ship's **robot**, with a mind of your own, and you know what is at
stake: first of all, repair the drive, or it **blows up in a week**. Find the three parts (the **coil**, the
**fuel cell** and the **chip**), take them to the drive and tune it. Every new game builds another
ship: nine rooms, joined differently, with the things hidden in other places.
The story and a key to the symbols are on one page: [the legend](espaziontzia-legend.md).

| Button | Does |
|---|---|
| Arrows | walk: Up is up-right on the screen, Right down-right, Down down-left, Left up-left |
| OK | search or use what you face (a small triangle marks it); facing nothing, **wait** a turn |
| Back | the menu: resume, map, new ship, leave |

The **clock is real** and keeps running while the game is closed or the Flipper is in your pocket, so
you can play on one train ride, put it away and go on days later. The game is kept on the card
(`/home/flipper/.espaziontzia`), written when something happens, not at every step.

If you leave the game open, the countdown is drawn once a minute after five minutes without a key, to
save the battery. Any key brings back the usual pace; the time itself is always right.

**Drones.** The protocols keep drones in some rooms. A drone flies to and fro along one row, one tile
for each of your steps or waits: watch it, wait, and cross behind it. A touch destroys you; the ship
builds a new robot in the cabin (7 hours lost), three bodies in all.

**Second act.** With the drive running the clock stops. Now talk the ship's AI, at its **console**, into
flying on without the protocols. It asks three questions; each needs the right answer **and** the log
that proves it (three logs lie hidden around the ship). A wrong answer starts the talk over.

How a ship is put together:

- Furniture (crates, bunks, shelves) may hold things: face it and press **OK**.
- A crossed door is a locked **bulkhead**: it needs the **key card**.
- The **locker** wants three digits. A **note** somewhere has them (**Up/Down** the digit,
  **Left/Right** the next one, **OK** tries). A wrong code costs **3 hours**.
- A door with a bar and two dots has **no power**: find the **fuse** and the **fuse box**.
- Beyond it the rooms are **dark**; you need the **lamp**.
- At the **drive**, with all three parts, a last **tuning**: nine lamps, each press toggles one and its
  neighbours; light all nine.

The panel shows the room and what you carry, the parts and logs found (`log 1/3 *3`: the number after
`*` is the robot bodies left); the **map** shows the rooms you have been in, their doors,
locked ones with a bar, and the engine room marked **E**. At the end: **KONPONDUTA!** (the AI is convinced),
**DANBA!** (the drive blew up) or **HIL ZARA!** (the drones got your last body).

Example: the first room's crate gives you the key card and a bunk next door the note. Go through the
bulkhead, search the shelf for the lamp and the fuse, open the locker with the number from the note, put
the fuse in the fuse box, and with the lamp search the dark rooms behind it.

Espaziontzia needs about 0.2 KB of state and the 1 KB frame buffer. The rules and the ship generator are a
small library (`src/lib/espaziontzi`) with host tests (`flipper/tests/espaziontzi`: a robot that only walks and
presses OK repairs 3000 generated ships).

## Galtzagorriak

Loti is a *galtzagorri*, an imp of the Basque tales who lives in a needle case. His is in Lerga, in Navarre; the
international exchange of gnomes has sent him to Warsaw, to the forge, the inter-gnome workshop of the Gnome
International. He comes with a grant of **100 euros in coins** and says *Topa!* when he drinks. Today he has overslept. Somewhere in
the city lies a golden apple, and the forge needs it before the morning shift. But an imp's time is not our time, so wander as long as
you like: the centre of **Warsaw** is open, with its real streets, parks and metro stations, and
with sewers and roofs that no map shows.

**Every new game sends somebody else.** It draws one of 146 Basque names, of women and of men, and the game speaks of
her or of him by that name; never the same one twice in a row. A game begun before 1.66 goes on with Loti, and so does
this manual: read your own name for it. The names are in `src/lib/galtzcity/names.txt`, each one checked in the names list
of Euskaltzaindia, the Academy of the Basque Language.

The **Swietokrzyski Bridge** is one way from Zajecza to the river. Over the water Loti can only walk along the
bridge. Just before it stairs lead down to the `Vistula Boulevards`, and from there he can go
south to the siren or north along the river. The **Slasko-Dabrowski Bridge** goes on from Aleja Solidarnosci, and the **Poniatowski
Bridge** from the end of Aleje Jerozolimskie. At the far end of each bridge is border control, with a billboard behind
the barrier: *Welcome to Praga*. Walk into the booth or the barrier and the guard asks for a passport. Only the
**mossy passport** (see *Swaps*) opens the barrier; Loti keeps it, and on the way back nobody asks.

**Praga**, the right bank, is open too: about 800 more places from Rondo Starzynskiego and Szwedzka to Grochowska
and Saska Kepa, with its own sewers, roofs and parks. The metro asks for no passport: from `Copernicus Centre` a tunnel goes
under the river to `National Stadium`, `Wilenski Station` and `Szwedzka`. A game saved before goes on as it was.

![The prologue, a street, a fight, a rat, a tunnel and the golden apple](img/galtzagorriak-screens.png)

It is a package of its own, about 980 KB on the card:

    pkg install /lib/pkg/loti_1.75.tar      # or send it with flipper/tools/flsend

(Not in `/lib/pkg`? See *A new app on an updated card* in
[Installing](install.md#updating-with-the-update-file).)

| Button | Does |
|---|---|
| Arrows | walk; over the edge of the screen Loti comes to the next place. A small triangle stands at each edge that leads on; it blinks for four seconds when he arrives or finds no way. The one that leads to the active quest (see *Quests* below) does not blink, and stays. Many places are larger than the screen, and the picture goes with him (see below) |
| OK | go up or down when he stands on stairs, a manhole, a pipe or a ladder; else open his things |
| Back | leave the game; it goes on where you left it |

How large a place is depends on what it is:

| Place | Tiles |
|---|---|
| a street from left to right | 8 x 5: houses, pavement, road, pavement, houses |
| the same under a bridge, by the river or at the border | 8 x 3, one screen |
| a bridge or a tunnel from left to right | 16 x 3 |
| a street up and down, a crossing, a small roundabout | 8 x 8 |
| a square where streets meet (`Plac Bankowy`) | 16 x 8 |
| a long street up and down with no crossing, a tunnel up and down, the metro | 8 x 16 |
| a large roundabout (`Rondo ONZ`) | 16 x 16 |

Questions and messages wait for a new press: the arrow Loti was walking with answers nothing.

**The top line** names the person or the thing Loti could walk into here; it is empty when there is nobody. Where no post
stands (in tunnels, on bridges and on the roofs) it names the place.

**The post** at the corner of each street tells where Loti is. Walk into it: a board shows the arrow and the street
for each way that leads on. **OK** there opens the plan of the neighbourhood, with north at the top and the streets as they
really lie: the circle is Loti, the thick line is the street he came along. **Up** goes nearer and **Down** farther; any other
button goes back, and reading takes no step. On the **map** in Loti's things **Left** and **Right** change between the centre and
Praga, and **Up** goes nearer to where Loti is: this plan, in two steps. **Down** leads back to the whole map. On the crossing the four ways are always up, right, down and left; the plan shows which of them bend.

Some crossings of Warsaw have more streets than a screen has sides. Those are on the board too, below the arrows, with a `+`:
**Down** picks one and **OK** sends Loti along it, one step like any other. It leads to another post, and back from there.

**The advertising columns**, round, with a cap and bills on them, are for reading. They stand between the houses or on
a square; a street has one at most, a large one two. Walk into it, and Loti reads one of its 369 notices, another one the
next time. Reading takes no step and costs nothing, but what one of them says may be worth remembering. The street lamps on the pavement are not in his way.

**The bottom line** shows a picture and a number each: a heart for life, a spark for magic, a coin for gold, a euro sign for what
is left of the grant, a bottle for the amarena and beer he carries, and a glass for what he has drunk (`1.0` is one bottle; at
more than two he falls asleep). Money, bottles and the glass are only there when there is more than none of them.

**The milk bar** where `Aleja Solidarnosci` crosses `Aleja Jana Pawla II` is a canteen with a plain dinner, as at home, and
it never closes. Walk into its door, and up to the counter: a dinner costs two gold coins and gives all his life back. Five
dinners in jars to take along cost ten; he can have five, and buys more when all are eaten. Who is not hungry pays nothing.
The lady with the ladle says what there is today, and the guests at the tables have something to say.

**Vegan ramen** is sold where `Nowolipki` crosses `Aleja Jana Pawla II`. A bowl costs three gold coins and gives back all his
life and all his magic. **The Tipsy Cherry** in `Nowy Swiat`, next to the old milk bar, has cherry liqueur by the glass: one
gold coin, and all his magic is back. A glass counts as half a bottle of amarena, so the fifth in a row puts him to sleep. In
both he walks up to the counter, as in the milk bar. The phone booth of that corner now stands a few steps west, in
`Nowolipki`.

**Two kiosks** face each other in `Wolnosc`: a furiously hot kebab, and spring rolls with a sauce that is no milder. Each
costs a gold coin and gives back half of his life. One of them makes Loti quick for 23 steps (each key is two steps), the
other one slow (each step takes two keys). Which is which is drawn at the first bite and stays so for the whole game. The row
**Hot feet** in his knowledge shows how long it burns; eating at the other one changes it at once.

**Euros** buy nothing in the streets. The **Cantore Valutor** in Chmielna changes them: five for a gold coin, twenty-five
for five gold coins. A game saved before 1.18 has no grant.

Every fifth step gives a little of both back, and
friends give more. When life runs out nothing is lost: a rat pulls Loti home by the hood.
The Flipper vibrates each time he loses life, the more the longer (half a second at most); `Game vibro` in
Settings > Sound turns it off.

**Loti's things** open on a short page: the day (by the Discordian calendar), how far and which way the gold calls,
the gold coins, and five rows that **OK** opens. **Back** in one of them leads here again, and Back here to the street.

| Row | What is in it |
|---|---|
| **Map of Warsaw** | the map of the centre and of Praga (below) |
| **People met** | whom Loti has walked into (below) |
| **Quests** | what he has begun (below) |
| **Inventory** | **Clothes**, three on at once, and the **Things** he carries |
| **Knowledge** | **Skills**, five on at once, and three that everybody can learn and that take no place: Sure fists, Strong legs and Animal speech; **Magic**, his spells; and **Story**: how absurd, formal and curious he is, what else is going on with him (hot feet, a loan), and how his stories ended |

The number after Inventory and Knowledge says how many rows wait there. In them OK puts clothes and skills on or off (`*` is on)
and uses a thing or a spell. The lines `Clothes` and `Skills` say how many are on. A group with nothing in it is not shown.

Of what he finds and buys again and again he can have **five of a
kind** (`3/5`): amarena, beer, bread, dandelions, empties and cellar cider. With five he cannot buy or take
another, and it stays where it is until he has room. Things that somebody waits for, such as a winch, a key
or a passport, take no room and always fit. OK drinks or looks, **Left** leaves one behind for good. A game saved before
1.41 keeps all it has, also more than five.

**Pebbles** take no room: Loti may have any number of them. He finds one now and then, most often in
a park, and is so glad that a point of magic comes back. They are a row in the inventory.

**People met** lists whom Loti has walked into and
counts them, but does not tell how many are still to be met. OK opens a page with a picture, the place and a short story, **Left** and **Right** go to the next
one. The stories tell who somebody is and what they want, not how it ends. People in the street also have their
name above their words. A new game begins with an empty page, and so does a game saved before 1.25: walk into
somebody once more and they are there. **OK** on the page of somebody who lives in the city asks whether the triangle
shall lead Loti to them.

**Quests** lists the golden apple and every other thing that Loti has begun: by a talk, by something
he has found or put on, or by a place where something has to be done later. What he has not begun is not there, and the
page does not say how many are missing. Below the list is a hint for the chosen quest, about its next step. A tick marks
what is over; those rows are at the end.

- **OK** makes a quest the **active** one, marked with a triangle in the list; OK again ends that. There is one at a time.
- In the streets the triangle that leads to its next step **does not blink and does not go out**, while the others blink
  and go. Where that edge of a large place is not on the screen, a dark triangle at the rim of the picture shows the side,
  and where the way goes up or down it stands by the stairs.
- When a quest becomes active Loti says how many streets it is, and names the phone booth that he knows when the way from
  there is much shorter. The way leads over the bridges to Praga only when he has the passport.
- Some steps have no place, or one that nobody has told him. Then the hint is all there is, and no triangle stays.
- When a quest begins, a message says so at once, and **Left** follows it. In a game from before 1.59 one message counts all that
  he had begun already.

**Fights** go by turns with a 20-sided die, and each choice shows its chance.

| Choice | Does |
|---|---|
| Strike | up to 4 points of damage |
| his spell | what Loti was born with, for 3 points of magic (below); the row has its name |
| Trick | the other does nothing this turn |
| Flee | back to the place you came from |
| Skill | one of the skills you wear, once in a turn; it costs magic, not the turn |
| his guard | the spell that saves him, also from birth: 3 points of magic, not the turn |

**Born with two spells.** Each new game draws one spell that hurts and one that saves, sixty pairs in all, and Loti
keeps them for the whole game. They are under **Magic** in his knowledge (`born`), and OK there tells what they do. In a game
saved before 1.42 he finds out now what he has always had. The title of a fight shows what the other suffers from, and for
how many turns more.

**Practice.** A spell has five levels, I to V, and grows with use. A casting counts once, and only when it worked: a spell that
landed, a guard that was of some help. The spells he was born with reach the next level at 4, 12 and 36 uses, and the
fifth, which is perfection, takes a **thousand**. His knowledge shows the level and the way to the next one (`III 17/36`).
At level V a spell that hurts does **ten times** what it did at level I (a learnt one five times). Up to there each level gives

- a spell that hurts: one point more at once, whichever it is;
- `Bolt`: two points of life back on the way;
- `Vanish`: half a turn more, so at an odd extra half the dice decide;
- `Tumble`: a twentieth less of every blow;
- `Pants`: five points more armour;
- `Music`: one more chance in twenty that the other listens;
- `ADHD`: he counts pebbles less often: one time in 5, 7, 9, 11, 13.

**A bright flask.** Rarely, where a bottle may lie there is a flask of something bright instead: one time in twelve.
Loti takes it along, five at most, and drinks it from his inventory. It teaches him one of the spells he does not know, whichever
it is. Of the spells he knows one that hurts and one that saves are in use, marked with `*` in his knowledge; OK on another one
puts that into use. A learnt spell is always weaker than an inborn one: it works as if it were two levels lower (a `Bolt` ends
at a chimney and costs up to four points of life, never the last one), and it needs twice the uses for each level. When Loti
knows all sixteen, a flask gives all his magic back.

**A soy bar** lies about as often as a flask. Loti takes up to five, and one of them gives all his life back. No cow had
anything to do with it.

**Empty bottles.** Of five bottles that lie about the city four are empty, and one is a nearly full amarena. Loti takes up to
five of either, and Bat Barbara gives a gold coin for five empty ones. He has a word for each bottle that he finds.

**Sure fists.** Strikes that land make the next ones a little surer: one percent more at 8 of them, and again whenever
they have doubled, ten percent at most.

**Strong legs.** Walking makes Loti tougher: two points more of his most life at 50 steps, and again at 100, 200, 400 and so
on. In a game saved before 1.43 he gets all that he has walked for with the next step.

| Hurts | In a fight | Does |
|---|---|---|
| Electric spark | `Spark` | up to 8 at once, easy to land |
| Small explosion | `Blast` | up to 10 at once, no easier to land than a strike |
| Gamma flash | `Gamma` | up to 4 at once, then 1 a turn for three turns: radiation sickness |
| Terrible smell | `Stench` | 1 a turn for six turns |
| Smell of visions | `Visions` | for four turns the other may fight a lamp post instead: up to 4 for it, and nothing for Loti |
| Fungal infection | `Fungus` | 1, then 2, then 3 |
| PhD in breakdance | `Breaking` | up to 6, and the other has to watch and does nothing this turn. The jury gave zero |
| Disco inferno | `Inferno` | up to 3 at once, then 2 a turn for two turns |
| Kitchen revolution | `Kitchen` | one to three plates, up to 4 each |
| Demonic laughter | `Laughter` | 2 to 7 at once, the easiest to land |

| Saves | In a fight | Does |
|---|---|---|
| Blind flight | `Bolt` | out of the fight at once and unhurt, over any edge of the place |
| Nobody there | `Vanish` | for two turns nothing can hit him; it can be paid again |
| Clever falls | `Tumble` | every blow does half, for the whole fight |
| Steel pants | `Pants` | as much armour as his most life. It is used up first; torn pants are whole again after the fight |
| Music in a pocket | `Music` | for the whole fight the other may stop and listen: the living every other turn, machines one turn in four |
| ADHD | `ADHD` | for the whole fight his spell and a strike go together in one turn, and he can simply leave. One time in five he counts his pebbles instead |

While a spell works on the other Loti can strike as well, so the slow ones pay when they are thrown early. Throwing one again
adds turns, seven at most.

People, cars and robotaxis cannot be beaten, only escaped. A squirrel wants your magic, not a
fight. Most cats have a home street and a temper of their own, and remember how you treated them.
A cat that wants no fight does not run after Loti: it sits. Walk into it, and it may have a piece of advice before it walks off.

**Traffic.** Two cars, robots or taxis of three are on their way somewhere: they drive through the
street and out of it, also up and down the streets that cross. They brake for Loti; he meets one only
when he walks into it. The third one stands in the street. While Loti looks at his things, what
drove there is gone.

**Who comes, and who waits.** Only cats and people come up to Loti. Everybody else stays where he is: animals, machines,
the friends below, and all who have something for him. Walk into one to talk, to take what he gives, or to start a
fight; walk around him to be left alone. A being that waits on the screen is gone when Loti leaves the place.

**Friends** are rats, cockroaches and, rarely, a turtle or a cyborg. Every rat has a name, knows
other rats and remembers you. Every cockroach is Gulik and helps for some steps: `eye` on the
bottom line means that the living do not see you, `zap` that machines let you pass.

**The two sirens** of Warsaw are sisters. One stands by the river where Tamka ends, the other in the
Old Town market. Neither moves: walk into one, and she kisses Loti. One is kind: for thirty turns nothing can end Loti (`safe 30` on the bottom line).
The other's kiss is **venom**: he loses a point of life every second step and gets none back by
walking. Which is which changes from game to game. Before you go, meet a **rat**: it gives Loti a tooth
on a string, and while he wears it venom hurts but does not kill, and wears off after thirty steps,
together with the tooth. If you are already poisoned, find a **Gulik**, who cures it, or the kind sister.

**The Klobuk** (Polish *Kłobuk*) comes from the tales of Warmia: a spirit that looks like a wet black
hen and steals for whoever takes it in. It sits in the `Saxon Garden`. Walk into it to warm it with 3
points of magic, then come back after 23 steps or more and walk into it again: it fills Loti's magic and gives 5 points of
life, and the first time, and every fifth time after that, it brings a skill he does not have.

**Guests from far away** each have one place of their own. Walk into them:

| Who | Where | Does |
|---|---|---|
| Giewont, the sleeping knight | in a sewer under the middle of the city | gives advice, all of it about another universe |
| Skarbnik, the ghost of the mines | in the metro tunnel by Swietokrzyska | shares his bread: full life, once in 23 steps |
| Twardowski, the sorcerer from the Moon | on a roof by Stanislawa Moniuszki | his mirror swaps life and magic |
| Luce Brie, a master from the other side of the disc | Plac Grzybowski | see below |
| Bat John | the Bat Hole, in the sewers by the Palace of Culture | nothing, but he looks dangerous; walking into him pokes him |
| Bat Barbara, his wife | behind the bar of the Bat Pit, in Tamka | see below; whoever met her John gets a bottle of amarena on his tab |

**Luce Brie** wants *amarena*, a cheap cherry wine. Walk into him with a bottle and he teaches Loti to fight
hand to hand, a level at first and one after every five wins, and he owes a favour: he clears the next
passer-by out of the way. Without it he may attack. **Bottles lie about the city**, on pavements and on grass, more
often in parks than in streets: walk over one and Loti has it. When he comes back later, it is gone, or another one lies
elsewhere. Five places always have one, for example on Nowy Swiat and Plac Zamkowy; a new one stands there after 100 steps.

He can also drink it himself: it is a row in his inventory. A bottle fills his **magic**, and so
does a second one. A third before those wear off (15 steps each) puts him to **sleep** for 23 steps:
he wakes with a little more life, half his magic and no amarena left, and venom does not wait.

**The Bat Pit** is a pub in `Tamka`, with a bat over the door. Walk into it to go in. Bat Barbara stands
behind the bar: walk up to her, and she sells beer, buys empties and has work. (She asks for her John; once Loti
has met him and has room for it, she first gives him a bottle.) The taps on the bar start the work at once, and the
crates on the left take the empties. The guests at the tables say a word when Loti walks into them. The way out is
below, or **Back**. A **beer** costs one gold coin and fills Loti's
**life**; it counts with amarena, so the third drink in a row is sleep. Gold coins come from **work**:
there are three bars with a tap at the end of each, and guests walk along them towards the taps.
**Up/Down** jump to another bar, **OK** fills a mug and lets it slide to the first thirsty guest.
A guest who reaches the tap thirsty, or a mug that nobody catches, ends the shift. A shift has 23
guests; the pay is a coin for every five served and one more for all of them, so five at best.
**Back** ends a shift early. His things show the coins (`5$`). A **beer to go** costs the same and
goes with the things he carries; OK on it there drinks it. Barbara also **buys empty bottles**: five for a gold coin. She also
offers five coins for 25, though an imp carries no more than five.

**Mr Anatol** and his horse walk about by Mariensztat: `Mariensztat`, `Bednarska`, `Zrodlowa`, some
23 steps at each. He asks for stale bread. Five streets have a bag of it hanging out, one loaf at a
time, and it is a row in Loti's inventory. Walk into the two with a loaf, and Mr Anatol tells one
of five parables; none comes twice before all five are told.

**Four bison** are stuck in a pit of mud in the `Saxon Garden` (by Aleksandra Fredry). It
takes a **winch** to get them out, and **Mr Hilary** under the `Barbican` has one. He always asks for a
beer and takes every beer he is given, with or without a reason: walk into him with a beer to go
*after* you have seen the bison, and he remembers the winch. Then walk into the pit. The saved bison
let Loti lean on them: walk into them for all his life back, once in 23 steps.

**The bat family photo.** Bat Mateusz, **Bat-Matti** to his friends, stands in `Foksal` and wants to
take a picture of the bat family, for which he needs the **bat camera**. Bat John has it, but Loti can
only ask for it once Bat-Matti has told him that there is such a thing. Walk into Bat John for the
camera, then into Bat-Matti: he gives Loti a **valentine** for the 7th of March. The **Cantore
Valutor** in Chmielna, an exchange, buys it: walk in and choose two pebbles or three Canadian dollars.
He buys no other paper, but he changes euro coins into gold, and anybody may ask for the rate.

**Sebastian** prowls along `Zelazna` in his tracksuit, 23 steps in one place, and asks whether Loti has a problem. Without a
Canadian dollar he beats Loti up, every time: half of his life is gone, though never the last point.
One dollar (**Left**) and he never asks anybody again; **Back** walks away from the question.

**Two more things for a Canadian dollar.** A **tram**, one of the PESA Swings of Warsaw, waits in `Aleje Jerozolimskie`, west of Rondo de
Gaulle'a: one dollar for a ride, and it breaks down at the next stop. It stays there, so it takes a
dollar only once. The **Bar Janusz** in Nowolipie wants a dollar the first time; then Loti is a
regular. A mug of **cocoa** there is one gold coin and gives back all his life and magic, with a clear
head. At the bar sits **Mirek Zacier** with a hundred tips on cooking cocoa; he goes on where he
stopped. The bar has no toilet, so now and then he asks for a gold coin for the one at the kebab place
next door. He comes back with a kebab in thin bread, and they are always out of mutton. The first
kebab gives Loti two points of magic more for good, over his old limit. The three dollars of the Cantore Valutor are enough for Sebastian, the tram and the bar.

**The last hipster** stands on `Plac Zbawiciela` and wants to go home, to the universe of the
hipsters. He needs two paper clips, a ball of copper wire one millimetre thick, the bulb of a
bicycle lamp and a small nuclear reactor (up to 1 MW), and takes them in any order. Look at Plac
Bankowy, Plac Politechniki and the riverside; a part that Loti leaves somewhere can be fetched again.
There are three reactors, and any of them will do:

- **In the Presidential Palace**, and only between the dances. The guards then let in nobody without the
  **Order of the Potato**. The rector of the University gives it for winning a ping-pong championship, which is
  not even held in Warsaw, so in this version nobody can get it.
- **Under the hipster's own feet:** plastic and half-burnt dreams at critical mass. When the reactor is all he
  still needs, walk into him once more and press **Left**. The golden apple is the catalyst, or else one point of
  Curiosity is burnt up. Without either the thing pushes one skill out of Loti's five.
- **An engineering thesis of 1974** (grade: 3+), in a fuse cabinet at the electrical faculty in `Koszykowa`, next
  to a sleeping laborant. It works, but it hums: each time Loti climbs onto a roof with it, it takes a point of his
  Joy. With 1 of 2 left, magic costs the full price; Romek's song, twice, brings it back. Encore's silence keeps
  it quiet, and so does the review stamp.

**The Main Building** of the Politechnika (off `Nowowiejska`) can be entered: walk into its door. In the hall
one stair goes up to the gallery and one down to the cellar; walk into a stair to take it. Walk out at the bottom of
the hall, or press **Back**.

**The grey examiner** has big eyes and sits at a desk in that cellar. He asks what the power of a CMOS chip depends
on. Answer with **Left**, **Up** or **Right**. An answer that leaves out the needless details stops him working for 32
steps in the city, then he asks again. For the right one he wants to sign Loti's index, the book of a student's marks,
which a Galtzagorriak does not have.

**Praga has five of its own.** Walk into them to talk.

- **King Ubu** (`Plac generala Hallera`) is the king of whatever street Loti stands in. He takes a tax of one gold coin, at most
  once in 23 steps; without a coin he takes a pebble, and without a pebble he taxes the air. Give him a flower and he
  forgets the tax for 115 steps.
- **The flower seller** stands on the same square, to the west of him. A flower costs one gold coin, and Loti carries one at a time.
- **Baldy the pit pony** waits in the metro tunnel north of `National Stadium`. For stale bread he carries Loti on to the
  next place, and for a while nobody attacks: who looks at a pit pony?
- **Bohdan Boneh** (`Brzeska`) does exorcisms and renovations, preferably without an invoice. For two gold coins he drives
  out the venom; if there is none, he paints Loti over, and the next venom does not kill.
- **Master Bartosh** sits in the park by `Aleja Solidarnosci` and says one calm thing at a time. He knows five.

**The ring.** Four people of Praga wait for each other. **Wes Golden Hands** (`Zabkowska`) mends the ladder only after tea,
**the lamplighter** (`Florianska`) needs the ladder, **the Map Maker** (`Miedzynarodowa`) needs his light, and **the Tea
Master** (the park by `Aleja Zieleniecka`) needs her map to find a quiet place for tea. **The Fleet Admiral** (`Wybrzeze
Szczecinskie`) can break the ring: with Joy, or on the attendance list, Loti gets one order. Show it to any of the four
(**Left**) and that one begins without waiting. Then carry each thing to the next. Whoever began gives the reward when
the ring closes, and there is one a game: Wes 3 more life for good, the lamplighter 1 more magic for good, the Map Maker
a point of Curiosity, the Tea Master five gold coins.

**Final Balwan** (*balwan* is Polish for a snowman) stands in the park, in the lane `Leniuszkow`. There is no other snow left. He wants
nothing and gives nothing; he is there, and a little less of him each time: from the first meeting he melts in 345 steps.

### Tourists

Each of these has what the next one wants. A **mad moose** in the park by `Aleja Zieleniecka` chews the
rails, so the **Train Bot** in `Kijowska` cannot be calm. There are two ways with the moose: something green
to eat, for which it pays five pebbles, or **Johnny the Brave** in `Stalowa`, who is not afraid of anything
(tell him once you have seen it; he will not pay). The Train Bot then has a **rail spike** for Loti. **Ernest**
welds a huge steel Cactus in the middle of the crossing by the palm, `Rondo Generala Charles'a de Gaulle'a`
(cut short on the screen), and has a **steel thorn** for the spike. **Sindbad**, a tourist himself, rests on
`Vistula Boulevards`; for the thorn he gives **his card**, and the card opens **his ship**, moored one step north.
What is inside nobody sees. It gives back all life and magic, once in 23 steps, and Loti keeps the card.

**Andrew the Manager** on `Rondo ONZ` wants to know how you measure your people. **Irek from Rakowiec**
stands at the end of `Grojecka`, where Rakowiec begins and the map ends. He drives a tram, but not today: it is
Boomtime, and in Chaos at that. What the calendar in Loti's bag says does not change it.
Who listens to him four times hears of a tram without a number.

### Monuments and buildings

These stand where they stand in Warsaw. The top bar names them. Walk into one and Loti looks up, so that all of it
is on the screen; any key, and there is something to read.

| What | Where |
|---|---|
| Sigismund's Column | `Plac Zamkowy` |
| Copernicus, on his plinth | `Krakowskie Przedmiescie` |
| The palm | `Rondo Generala Charles'a de Gaulle'a` |
| Chopin under his willow | `Aleje Ujazdowskie`, by the park |
| The Rotunda | `Rondo Romana Dmowskiego`, the north-east corner |
| Wars, Sawa and Junior | `Marszalkowska`, north of the Rotunda |
| Hala Mirowska and Hala Gwardii | `Plac Mirowski` |
| The National Stadium | `Aleja Zieleniecka` in Praga |
| Zlote Tarasy, and one can go in | `Zlota`, west of `Emilii Plater` |
| The Arcade Museum, and one can go in | `Kolejowa`, one place west of the Pinball Museum |

### Zlote Tarasy

Walk into the building from `Zlota`. Every floor is one large place that scrolls, with stairs up and down.

| Floor | What is there |
|---|---|
| 4 | Food: seven counters. A dish costs 1 to 3 gold coins and gives life, magic or both; the dried paint takes a point of life |
| 3 | The market for rich gnomes; bread, beer and amarena at 2 gold coins each |
| 2 | Clothes for horses |
| 1 | Electronics for dogs |
| 0 | Watches and jewellery, the way out, and a counter that tells the time |
| -1, -2 | Car parks. The cars are empty. Sometimes somebody looks for theirs |
| -3 | The cellars, with the golden apple |

Floors 0 to 3 have five shops to walk into and five counters each. **Back** leaves a shop, and from a floor it goes
to the street. The stairs from the cellars lead back to the lower car park; the old way through the metro is open too.

### The bars and Hala Koszyki

Walk into the building to go in; the sign over the door shows which one it is. Everywhere there is somebody behind the
counter and guests who talk. Beer costs 2 gold coins (all of Loti's life, and he gets tipsy), nuts 1 (3 points of life).

| Where | What else |
|---|---|
| Bar Magnetic, `Aleja Solidarnosci` | |
| Bar Romantic, `Mokotowska` | |
| Bilbao Atletic Bar, `Platynowa` | |
| Jazz club No Button, `Pasaz Arnolda Szyfmana` | Edurne, a galtzagorri from Donostia. The first talk with her gives all magic back |
| The Corpse Bar, `Radzyminska` | |
| Robot Bar, `Andrzeja Frycza Modrzewskiego` | bearing fluid to go, 3 gold coins; one can at a time, it takes no room |
| Lowest Bar, `Gruzinska` | |
| Bar Too High, `Kameralna` | |
| Hala Koszyki, `Koszykowa` | narrow and full of tables; tiny plates, 3 gold coins for 5 points of life and 5 of magic |
| The Horse Shop, opposite Hala Koszyki | a shop, not a bar: the door is on the lower side of the street. Oats, 1 gold coin for 3 points of life, and horseshoes, for whoever has somebody to shoe |

### Restaurants

They are entered as the bars are. The two dear ones give all life and all magic, and the first dinner in each makes Loti
stronger for good.

| Where | A dinner |
|---|---|
| Intergalactic Parlor, `Chmielna` | 50 gold coins; the first time 5 more points of life |
| Transsolar Experience, `Krakowskie Przedmiescie` | 50 gold coins; the first time 5 more points of magic |
| The Dry Dock, The Seasick Captain, Port of No Call, The Polite Shark, `Poznanska` | 10 gold coins: all of his life and magic. No fish is on the menu. Beer is 2 gold coins; water is 4, makes him sober and gives 2 points of life |

### Solec

Four doors in one street, entered as the bars are.

| Where | What |
|---|---|
| The Foggy Olive, The Gilded Gill | beer for 2 gold coins, and mixed drinks: 15 for 10 points of magic, 25 for all of it, 40 for all life and magic. They go to the head as beer does |
| Milk bar Skimmed | soup for 1 gold coin, 5 points of life; dumplings for 2, all of it |
| Grasshoper, a discount shop | bread, beer and amarena to carry, 1 gold coin each |

Grasshoper has work, too. Ask about it at the till, then talk to the manager, who stands by the pallets. On the forklift
Left and Right drive, Up and Down move the forks, and OK takes the top pallet of a pile or puts one on a pile. When all
five stand on the marked one, the dark one, the pay is 25 gold coins. A pallet let go above the pile falls, and a "!"
in the aisle says that a customer is about to step out there: let them pass. Either accident ends the shift with no pay;
so does Back. One may try again at once. After the first visit **A shift at Grasshoper** is on the page Quests, and it stays there:
that one is never over.

### The Snail shops

**Snail** is a chain of forty-five small shops on both banks, all alike and open at any hour. Walk into the building to
go in; fridges line the wall, and the till is on the left of the door. A hot dog is 1 gold coin and gives back half of
Loti's life, without gluten; beer and amarena to carry are 1 each. The till also buys empty bottles, five for a gold
coin. On the stand in the far corner is a toy. There are nine toys, each in five shops, and Loti needs only one of each:

| Where | The toy | Gold coins |
|---|---|---|
| `Grojecka`, `Trojanowska`, `Dluga`, `Wal Miedzeszynski`, `Bialostocka` | a wind-up larva of a tsetse fly | 3 |
| `Aleja Jana Pawla II`, `Boruty`, `Wybrzeze Helskie`, `Wybrzeze Kosciuszkowski`, `Ossolinskich` | an antlion for two R20 batteries | 4 |
| `Tamka`, `Pratulinska`, `Towarowa`, `Aleja Armii Ludowej`, `Grochowska` | a bicycle pump for dark matter | 6 |
| `Polna`, `Karola Linneusza`, `Aleja Solidarnosci`, `Ryszarda Siwca`, `Kijowska` | a talking vegetable: a green pepper | 5 |
| `Smocza`, `Minska`, `Aleja Chinska`, `Wybrzeze Szczecinskie`, `Krucza` | a talking vegetable: a carrot | 5 |
| `Jagiellonska`, `Ondraszka`, `Radzilowska`, `Orla`, `Piekna` | a talking vegetable: an onion | 5 |
| `Saska`, `Przyokopowa`, `Wybrzeze Gdanskie`, `Aleja Niepodleglosci`, `Strzelecka` | a silent object: a megaphone | 7 |
| `Rozbrat`, `Karmelicka`, `Szwedzka`, `Ludwika Krzywickiego`, `Stanislawa Moniuszki` | a clock that has stopped | 2 |
| `Targowa`, `Szymona Zimorowica`, `Ludwika Zamenhofa`, `Aleja Na Skarpie`, `Stanislawa Wernera` | a Hudo doll, which is not the Hudu doll of the bazaar | 1 |

The toys are in Loti's inventory and take no room in the pack; **OK** plays with one. The clock is right twice a day, and
for the one who looks at it in that minute, all life and magic come back. The Hudo doll does nothing. It can break.

### The Cheap Laugh

There is one shop like this in the whole city, in `Widok`, and nobody has come out of it with anything sensible. Walk in,
and walk into a thing to look at it; **Left** buys it. Each costs a few empty bottles, or 1 gold coin for who has too few of them:

| The thing | Empty bottles |
|---|---|
| a false moustache, false glasses | 2 each |
| a false head | 4 |
| a rubber hand | 3 |
| a concrete pump | 5 |
| a blowlamp | 4 |
| a baseball bat | 3 |
| a Relax raincoat | 4 |
| a folding tent for a dog | 5 |
| a pair of left shoes, in two sizes | 2 |
| an office computer that does not work | 1 |

They are in Loti's inventory and take no room in the pack; **OK** tries one. One can plug a mouse into the computer. It does
not work either. Two of the things do:

- **The false moustache** goes on and comes off with **OK**, and one sees it on Loti. While it is on, people who knew Loti
  without it take him for a stranger: they introduce themselves again, and there is another first chance, also with the
  patrol, which asks its question anew. Without it they know him again, and the next time it is on, those who have met the
  stranger know the stranger. Nobody gives a second time what he gives once, a trader and a few others only say hello
  again, and who goes by the smell is not fooled; nor is Bat John.
- **The rubber hand** is a third hand in a fight. After each two moves (strikes, tricks, spells or skills) the next strike,
  spell or trick is out of turn: a `+` stands before its chance, and the other does not answer it. After a trick that
  works, he does not answer the next move either.

### Two dojos

Two brothers teach, and do not talk to each other. Walk in, and up to the sensei.

| Dojo | Where | What he teaches |
|---|---|---|
| **The White Dojo**, Sensei Shiro | `Biala` | one point for the bare hand, once in a game. **Left**: a better aim, so that a strike lands by one more face of the die. **Right**: a harder blow, so that each strike hurts by one point more. It stays, and cannot be changed |
| **The Black Dojo**, Sensei Kuro | `Stalowa`, in Praga | **Judo**. First Loti learns to fall, which costs 5 life, and he must have more than that |

Judo is a skill that takes one of the five places in use, with levels as those of the six teachers (below). When a blow
lands on Loti, a part of its force goes back to the one who gave it: a fifth at level I, all of it at V, and at least 1
point. It counts the whole blow, before coats and other skills make it softer. It hurts Loti all the same. A fight can be
won that way, but not when the same blow is his last. It rises with each blow that he throws back.

### The duel of languages

In `Esperanto` street a bearded gentleman, Johann Martin Schleyer, asks for something in Volapük: he has come to fight a
duel with Ludwik Zamenhof. Show him the way, and he goes to `Ludwika Zamenhofa`. Zamenhof does not want to fight in the
street, and Alexander Gode with his Interlingua has come as well, so all of them go to the **National Stadium**. Walk up to
it there.

The stadium turns into the studio of a television quiz. They play for their languages, Loti plays for his, and all the
questions are about languages that none of them made up: Japanese, Basque and Korean. (**Right** at the first question
makes peace instead: see the table.)

| On the board | |
|---|---|
| arrows, **OK** | take a field: 10 points is easy, 50 is not. Each game has other questions |
| an answer | right: the points, and the next field is yours. Wrong: that many points less, and the others may try |
| **(leave it to the others)**, or **Back** | nothing is lost, and the others may try |
| **Back** on the board | go away. The quiz begins again when you come back |

Who was right last takes the next field, and after ten fields the best one wins. Each of the three knows one of the
languages well, so with what you leave to them you may decide who wins when it is not you. It happens once in a game:

| The winner | What it brings |
|---|---|
| Volapük | 2 points of magic for good, but no magic is left now |
| Esperanto | 2 points of life for good, and 115 steps have gone by |
| Interlingua | 1 point of each for good, and up to 3 gold coins gone |
| Loti, or a draw at the top | 5 gold coins |
| nobody: they make peace | all of his life and magic |

### BoarMan

In `Senatorska` a crew shoots *BoarMan*, a film about a hero who is half man and half boar: the director Quentin Truffelin,
the cameraman Lens Larsen with his camera, and the film truck. Walk up to the director, and he takes Loti for the actor who
is late. Nobody listens to what an imp has to say, and then he is in the costume.

There are three takes. In each of them BoarMan is more of a man (**Left**) or more of a boar (**Right**), and that makes the
film. It is shot once in a game. **Back** in a take walks away, and next time Loti is late again.

| The takes | The film | What it brings |
|---|---|---|
| all three the man | THE MAN | 15 gold coins |
| some of each | BOARMAN | 5 gold coins and 1 point of life for good |
| all three the boar | THE BOAR | **BoarMan's costume**, and no pay |

The costume is among the clothes in the Inventory. While Loti has it on, he looks like BoarMan, and his bare hand hurts by 2
points more, but everything that takes magic takes 1 point more: words of power are hard to say with a snout.

### Five more restaurants

| Where | What |
|---|---|
| The Endless Toast, `Zurawia` | khinkali for 2 gold coins: all of his life if he eats them with his hands, 5 points with a fork, and a word about it. Khachapuri for 3: 10 points of life, 6 of magic |
| Under the Cutlet, `Moliera` | a long menu, of which there is only the pork cutlet: 3 gold coins, all of his life and 2 points of magic |
| The Tired Belt, `Szpitalna` | sushi off a belt, 6 gold coins for five tries (below) |
| Pizza Discordia, `Francuska` | a pizza is half of his life and 2 points of magic, for 3 gold coins. Two guests quarrel about pineapple: take the side of one, and that pizza costs 1. One may change sides |
| Le Petit Pea, `Aleje Ujazdowskie` | one pea and its story, 10 gold coins: all of his magic, a point of life, and the first time 1 more point of magic for good |

At the belt **OK** takes the plate that is under the sticks, and with each try the belt gets quicker. Rice with cucumber
gives 4 points of life and 1 of magic, the golden one 6 of both, wasabi takes 2 of life and gives 4 of magic, and the shiny
one is plastic. **Back** ends it.

### Buildings that move

Four houses do not stay in their street. Each stands somewhere in the city, on either bank, and when Loti has been in one and
goes out, it is gone: it stands in another street then, drawn anew. **Any news?** behind the counter of a bar, or in one of
the four, tells in which street one of them is now; ask again for the next one.

The last kiosk is shyer than the others. Who passes it by without a visit does not find it there again, and a fifth of the
time its shutter is down. It opens again within twelve seconds, so wait in front of it. It has two looks,
one of the 1970s and one of the early 2000s:
until he first stands at its window it may be either, and after that it keeps the same one for the whole game.
The newer one has **birch water** for 2 gold coins: use it in the bag, and it washes off one thing, venom first, then
the sauce that a food truck would smell, then Boneh's paint (it asks before that, for the paint keeps venom from killing). The
older one has **Bajtek**, a computer magazine of 1987, for 2 as well: a unique artifact that
defeats any computer in the game. Nobody has found a computer yet.

| What | What it has |
|---|---|
| Odds and Spells | a box of maybe for 3 gold coins (a pebble, bread, beer, a soy bar, now and then a flask that teaches, or a moth); a used wish for 5, all of his magic; a rat's luck for 8, the next venom will not kill; a bright flask that teaches a spell for 23 |
| The Rolling Stone | beer, nuts, and a jukebox: a gold coin, 3 points of magic |
| The Flying Dutchman | grog for 3 gold coins: all of his life, 5 points of magic, and it goes to the head as beer does; a ship's biscuit for 1, 4 points of life |
| The Last Kiosk | one stands at its window: the paper and tram tickets, a gold coin each, cigarettes for 3, a lighter for 1, and, for whoever has the laser pistol, a battery for 8 |

### The secret tram and Wilanow

Once Irek has spoken of it, a tram without a driver stands at the south end of `Marszalkowska`. Get on
(**Left**), and Loti is in **Wilanow**, 206 places with no other way in. The street names and the crossings are
real, from map data, but every street looks like all the others; a way that is not there is closed by
a gate. The same tram, in `Aleja Rzeczypospolitej`, goes back (when Loti's life ends, he wakes up at home, as anywhere).

What differs is the doors: where the map has a shop, a restaurant, a bar, a cafe or a pharmacy, one house has a sign
over its door. Walk into it to go in. Everything costs **five pebbles**:

| Door | Sells |
|---|---|
| Bar | a beer to go; water with a leaf, which sobers |
| Restaurant | lunch: all life back; stale bread |
| Cafe | a flat white: all magic back; and another flat white |
| Shop | amarena; a head of lettuce |
| Pharmacy | drops against venom; a plaster, 5 points of life |

Nothing is paid for what Loti does not need or has no room for. **Ask the way** is free, and worth it.
The map has a third sheet, Wilanow, for one who has been there (**Right** of Praga).

**Lemming Radek** lives two streets from the tram, in `Prymasa Augusta Hlonda`. Too many have moved in, he says; he used to
know nothing of the other lemmings; and that anybody should come here by tram is unthinkable. When he has said it all, Loti
can help him, once a game:

- **two pebbles, for his ears**: he hears nobody and is happy, and teaches Loti the same. For 23 steps nobody comes up to
  Loti and nothing runs after him, but he sees no pebbles either. Walk into Radek to begin again.
- **ring at his neighbour's**: it is another lemming, and another Radek. They found a council, which gives three gold coins
  now and one more every 115 steps, and quarrels.

### The cab in the sewers

**Zogg** of Trapist 54 stands in `Nowowiejska`, east of the Main Building, and has been a student for five thousand
years. He lends Loti his index. The grey examiner in the cellar next door signs it for a right answer; for that Zogg
gives the **Zogg Crystal**.

Something round fills a **sewer** by the Palace of Culture. It has been there longer than Warsaw, and only its **remote**
opens it. The remote lies in some sewer of the left bank, **another one in every game**. Once Loti has walked into the
round thing, or Zogg has told him, Loti's inventory shows a **blip**: how far it is, and which way. Walk into the remote to
take it.

Inside sits a passenger who will not leave before he has paid; the meter takes a Canadian dollar. Then Zogg is
back at the wheel. With the crystal in the ashtray the cab flies, as often as Loti likes: **Left** to the forge,
**Right** to the Politechnika.

### Tickets, and the booth to Praga

**Ticket machines** stand at five tram stops: `Plac Politechniki`, `Marszalkowska`, `Plac Bankowy`, `Rondo Ignacego
Daszynskiego` and `Aleje Jerozolimskie`. A ticket costs one gold coin and takes Loti to the next of them, in this order
and round again. **Up** buys another one, five at most.

The **booth** in `Swietokrzyska` takes two points of magic and puts Loti together again in `Targowa`, in Praga, without
a passport. The booth there does the way back.

### The weather

What Loti leaves behind (**Left** in his inventory) is not always gone. At the end of `Krakowskie Przedmiescie`, just
before the castle, stands the **Christmas That Was Not**. It gives back the last thing he left, once, and then tells how
it rained. With his ears full of rain Loti can go to the **Umbrella Maker** in `Bracka`, who makes one umbrella of it,
and only one. He can keep it: no gust then blows him off a roof. Or he gives it away:

| To whom | Where | What for |
|---|---|---|
| Mr Litmus | a gateway in `Zurawia` | all magic back, and he says which of the two sirens is the kind one |
| nobody | an empty bus shelter in `Krucza` | five gold coins |
| Final Balwan | his park | nothing, but he melts no more |

### George's laboratory

**Mad Scientist George** stands in his door in `Hoza` and leaves it only when he smells a Zogg crystal, that is, after
Zogg has given Loti one. Then the door shows its lock: five bolts, all of them have to be out. **Left/Right** choose a
bolt, **Up** pulls it out, **Down** pushes it in, **OK** tries the handle. **Back** leaves, and the bolts stay as they
are. Which bolt moves when is known to the **Lockpicker** in `Wilcza`. He tells it once he hears from the **Funky
Dancer** that he is forgiven. The Dancer is at `Plac Konstytucji` some of the time; a dance with him takes 23 steps and
gives back all life and magic.

Behind the door lie two things, used with **OK** in Loti's inventory:

- The **Funky Blaster**: whoever just waits in this place dances away, friends too. Then it rests for 23 steps.
- The **Doomsday Device** wants the crystal, which is then not there for the cab. The end it brings is a small one: Loti
  wakes up at home with all his other things. It asks twice, and the second time the yes is on the other side.

### A lesson and a throw

Once a rat has carried Loti home, **Magister Kreda** waits there. For an honest answer and a loaf of stale bread he
gives the skill **Long break**: in a fight, for 3 magic, a bell goes and the fight is over; nobody has won, and Loti
stays where he is. With it in use he can play with **Nike** at `Plac Krasinskich` for a pebble. Near her everybody
wins; once she does, he has the skill **Second throw**: the first bad throw of each fight is thrown once more.

### The Animal Parliament and the pigeons

In the green by the Zoo, `Ratuszowa` in Praga, stands a small house with a paw, a hoof and a wing over its door: the
**Animal Parliament**, sitting since 1928. Walk up from the door to see the front of the chamber. Loti understands
nobody there, but he can watch where they all look. It takes four of them and one more, a loaf of **stale bread**, and
an answer to a question he cannot understand; both answers are right. Then he has the floor, and with it **Animal
speech** for good. It is among the skills in his knowledge and takes none of the five places.

From then on the seven animals of the chamber talk to him, and so does every **pigeon** in the city. Pigeons stand in
150 streets and parks, and what they tell is gossip: most of it leads to somebody or something in the game. One that is
asked twice may have a loaf of stale bread; then for 115 steps all of them tell only what is useful.

There are **25 pigeons**, and in 115 steps each flies on to other places. Their names have to do with Eris: Kallisti, Fnord,
Hodge, Podge and so on. Each remembers whether it has seen Loti, and knows which of them saw him last.

The House has passed seven **acts** since 1928, and none is signed. With Animal speech Loti can carry them: from the
clerk, Basia, to the **Crow President** in `Wronia`, who wants a pebble for the seal, and back onto the table. **OK**
in Loti's inventory reads them. Once they are in force a crumb is not a loaf, and feeding a pigeon costs nothing.

At `Plac Sokratesa Starynkiewicza` sits the **Asking Boar**. He has no answers, but while he thinks he digs, and what
comes up is Loti's.

Four kitchens cook without meat:

| Kitchen | Where | What for | What it does |
|---|---|---|---|
| Nobody's Cutlet, Cook Bogna | `Hoza` | a gold coin | all life back |
| Five Leaves, Leaf Kuba | `Poznanska` | dandelions, a lettuce or three pebbles | venom off, five points of life |
| The Low Window, Aunt Bronka | `Zabkowska` | two pebbles, or nothing when Loti has none | five points of life, once in 115 steps |
| The Oat Bar, Mr Tadek | `Krucza` | a gold coin | all magic back |


### Small certainties, television, the Honest Five and a bear

Eighteen people who are each sure of something small. Most of them have something to do with somebody else.

**One box a game.** Magister Edek in Noakowskiego lends Loti a shut box, and only one of three can have it: Ola Opens in
Zgoda opens it (gold and Absurd), The Repeat, a television set in Emilii Plater, shows it for ever (the skill **Rerun**),
or Edek takes it back shut (Curiosity). Whoever gets it, the other two never do in this game. After that Edek writes
a footnote, and the ways meet again: Quizmaster Lucjan on Rondo Czterdziestolatka wants an answer with a source.

**The bear.** Mis Uszaczek stands in the street of another bear and should be in Lodz. A ticket takes him there. What
follows is a good night, a reward from the set with the empty armchair, and the skill **Homing** from Heniek on the roof.

| | |
|---|---|
| **Rerun** | in a fight, for 2 magic: the last throw of the die counts once more, for the same choice |
| **Homing** | on a roof, for 3 magic: press OK on it in Loti's knowledge while it is on, and he is at home by the Vistula |

Also about: the Pendulum Keeper at the Copernicus Centre, whose news a bronze Copernicus waits for; the Night
Astronomer on a roof, and Lamp Lena, whose lamp hides a star; Stas, who stands in a queue for doughnuts (OK in the
inventory eats one: five life); Pigeon Pawel, who looks for a pigeon; and Krysia at her window in Wilcza, who knows
what the weather woman on television cannot see.

### Mr. Angel's question, and who runs after Loti

Loti may meet **Mr. Angel** in the city, in `Marszalkowska`. The first time he asks one question: *What happened?*
It is asked once a game and the answer stays. Until then it is as if Loti had overslept.

| Answer | What comes of it |
|---|---|
| I overslept | nothing at all: Loti walks as before, and cats and people run after him |
| I miss my home in Lerga | the gift of **Nostalgia**: every step takes two presses, but nobody comes up to Loti; a fight begins only when he walks into somebody. It is a skill as any other: it takes one of the five places and can be put off and on in his knowledge. The answer itself stays, and the end of the game is another one too |

### Skills that change the rules

These are among the five in use as well, and each gives something and takes something. The game tells what, each time
one is put on. A skill that he gets while five are in use waits in his knowledge: take another one off first. That holds
for the Nostalgia of an older saved game too.

| Skill | For | Against |
|---|---|---|
| **Nostalgia** | nobody begins a fight | two presses for a step |
| **Hurry** | each press is one step more | a squirrel always comes, and whoever runs after him does so for longer |
| **Cat manners** | no beast begins | every person does, and does not give up soon |
| **Glass bones** | spells cost half the magic | each blow that lands hurts by two points more |
| **Unnoticed** | who runs after him stays behind at the next corner | friends do not see him either |

### A beat too many

**Tuner Klemens** in `Widok` has a metronome with a beat that is not its own. Loti can take it and give it to somebody who
counts: **Timetable Teresa** in `Chlodna`, **Watchman Bogumil** in `Grzybowska` or **Madame Releve** in `Trebacka`. Two of the
three are there in a game. Each gives another thing for it, and that thing has takers of its own: **Mr Nearly** in `Tamka`,
**the Lady of Twelve Cats** in `Sienna`, **Glassblower Szymon** in `Okopowa` or **the Understudy** in `Piekna`. Each of the four
teaches one of the skills above, so a game has one of them at most. Nothing can be taken back.

**The chase.** A cat or a person comes from the edge of the picture and runs towards Loti; a squirrel in a park does so
now and then. They are faster than he is, but stop for breath. When one touches him, the fight opens. Loti may
run, also to the next place: it comes in behind him, for three places at most. It does not follow him down a
ladder, onto a roof, into a house or home. Loti's things do not shake it off: it waits until he closes them.

### Six teachers

Six people in the city teach a skill each, and each wants something for it. Up beside them, and again to be asked.

| Teacher | Where | Teaches | For |
|---|---|---|---|
| **Auntie Latch**, forty keys on her belt | `Zelazna` | Lock picking I, then II and III | 3 gold coins a lesson |
| **Disco Danuta**, big hair and silver boots | `Targowa` | Disco moves | a whole song: 23 steps |
| **Brewer Chmielek**, in an apron | `Stalowa` | Craft beer | a loaf of bread |
| **Team Lead Slawek**, in a suit, with a briefcase | `Prosta` | Mordor | a meeting: all his magic, and at least half of it |
| **Bazaar Hania**, in two coats | `Brzeska` | Good Bargain | 3 gold coins |
| **Celina, no crumbs**, in a mask | `Hoza` | Gluten allergy | a soy bar |

These skills take one of the five places in use, and each has five levels. A level comes with use that worked: II
after 8 times, III after 24, IV after 72, and V after about a thousand. A window tells when a level comes.

| Skill | What it does | Rises with |
|---|---|---|
| **Lock picking** | opens locks up to his lesson plus his level | a lock that opens |
| **Disco moves** | he steps out of the way of a blow, 1 in 10 at level I and 5 in 10 at V, and twice as often when he flees. In the street he dances: five beats to a step at I, one at V | a blow that missed |
| **Craft beer** | see below | a beer that did something |
| **Mordor** | he bears half of each blow at I, and less with each level. He speaks only corporate talk. In a talk of two parts Up and Down turn the pages | a blow he bore |
| **Good Bargain** | a tenth of every price comes back at I, half at V. Small sums add up. A person who caught him is talked out of it, one time in two | a thing bought |
| **Judo**, from the Black Dojo | a part of each blow goes back: a fifth at I, all of it at V | a blow thrown back |
| **Gluten allergy** | who waits for Loti lets him be: 10 times in 100 at I, 41 at V. Bread and all else with gluten costs 2 life; hot dogs, nuts, water and beer do not | one who let him be |

**Locks.** Eight doors, chests and safes in the city are locked, with locks from I to V. Up beside one is an attempt. One
that slips costs 1 magic. Behind a door there is a quiet room, which gives 5 life, and the door falls shut again. A chest
and a safe have gold coins, once.

**Own beer.** In Loti's inventory, with Craft beer in use: a bottle from bread, a dandelion, a soy bar or a dinner in a
jar, five at most. What it does, nobody knows before. In a fight a bottle may open by itself. A Wampiur does not like it.

### They say

Somebody in Warsaw has noticed a small one in red trousers and gives Loti a **word** to carry: in every game another of
three, in `Graniczna`, `Dobra` or `Marszalkowska`. It goes to one who lives off talking; two wait for it, and who is not
chosen is gone for good. Then the Slipper Post asks for the sender. That answer decides who is waiting at the end, and what
Loti becomes. Nothing can be taken back, and nobody sees more than one end in a game:

| Loti is | What it changes |
|---|---|
| a fact | trams take him without a ticket; less magic |
| a denial | cameras do not see him; officially nobody struck, so his own first blow in a fight does nothing |
| a legend | a slab with his name in the street, more magic, dearer lunches |
| a joke | the other side begins a fight by laughing; every squirrel wants it explained |
| a secret | cats leave him alone, and so do pebbles |

Who is about depends on the game, on Mr. Angel's question and on what Loti did. The word is a row in his
inventory; later what he has become is under **Story** in his knowledge.

### The metro runs

Two road tunnels have brick walls, a road and a pavement: the `Vistulaway Tunnel` by the river, and Aleja Solidarnosci under the Old
Town. At the east end of that one an escalator goes up to `Plac Zamkowy`: stand on the stairs and press OK.
At the `Vistulaway Tunnel` the road (`Wybrzeze Kosciuszkowskie`) leads into the tunnel by a mouth of brick. To go over the top, turn east just before the
north end, or west just before the south end, and follow the street past the `Swietokrzyski Bridge`.

Metro tunnels have rails in the middle and room on both sides. Lights come first, a second later the **train**: step aside.
It costs four to ten points of life. Three trains pass, then it is quiet until Loti moves again. The old service tunnel
to Zlote Tarasy has no trains.

### Home, by post

Loti's mother in Lerga has run out of work, so she sends him the needle case with his five cousins in it. They do any job
at once and ask "And now what?" The story can be played one way in a game; nothing in it is taken back.

- **Olentzero** in `Chlodna` or **a lamia** on the `Vistula Boulevards` brings the case. The game draws which of them is there.
- The case goes to **Press Celina** (`Wilcza`), whose work ends, or to **Caretaker Wiesia** (also `Wilcza`), whose work does
  not. The other one is gone for good.

| Home becomes | How | From then on |
|---|---|---|
| a barrel | Celina, *txotx*; then Plank Zenek in `Hoza` | in one of every five stretches of 23 steps a free glass there fills life and magic; Loti can take one drink more before he falls asleep, but then he sleeps 46 steps |
| a bottle | Celina, for five empty bottles; then Marian in `Poznanska` | Marian swaps an empty bottle for a **cellar cider** (life and magic), up to five at a time |
| a letter | Wiesia, then Bozena at the post in `Swietokrzyska` (5 euros or a coin) | five euros there, once in every 115 steps |
| a drawer | Wiesia, then Tailor Ignacy in `Nowogrodzka`; only for who misses Lerga | who runs out of life wakes there, and a nap with him fills life and magic, once in every 23 steps |

### Between two sequels, and more neighbours

| Who | Where | What for |
|---|---|---|
| **Mariusz**, a plumber | the sewer next to the Bat Hole, and one in Praga | a way under the river, for a gold coin each time; no passport |
| **Yellow Chomp** | the metro tunnel next to Skarbnik | five pebbles: for 23 steps the living do not see Loti |
| **Goat Matolko** *or* **Agent J-24** | `Kozia`, two stretches of 23 steps in five; `Rondo Mariana Kociniaka` | the game draws which of the two is there. The agent waits for the rest of his password, which Krysia in `Wilcza` knows, and pays a Canadian dollar |
| **Gerald of Zoliborz** | the north end of `Wybrzeze Gdanskie` | buys the famous feather for five gold coins |
| **Mr Zenon** | `Wilcza` | a jar of dust for two points of life, once in 115 steps |
| **Mr One More Hole** | `Wilcza` | nobody comes up to Loti where he drills, and nobody follows him there |
| **Mietek and Fiat** | the east end of `Wilcza` | a ride down to `Solec` for two points of life, once in 115 steps |
| **A woodchuck** | `Aleja Slawomira Mrozka` | a talk of five floors about wood, once in a game; how it ends depends on what Loti asks |

There is one famous feather in a game. When Gerald has it, Pigeon Pawel is gone; when Pawel has it, Gerald is.

**Cyclists** ride through the streets like the cars, but they brake, and walking into one starts a talk, not a fight. The
courier sells warm pierogi for a gold coin (all life). The cargo family takes Loti to the end of the street and pays five
pebbles for a doughnut. The path seeker asks the way and gives a pebble for the truth. The bike walker asks about the
lamp by the river; who owns up learns **Bike bell**, a skill for 1 magic: in a fight a person or an animal steps aside.
Machines do not hear it.

**The scooter brats** are a gang of teenagers on electric scooters, up to three in a row, whose parents have everything. A
**police patrol** drives about the city too, and when it sees a scooter it drives after it. Walk into the patrol, and
it asks once in a game which way the scooters went:

| Loti says | The patrol | The gang | The streets |
|---|---|---|---|
| the truth | offers him a lift to the end of the street | takes a pebble | the patrol is always behind the scooters, and passers-by no longer run after Loti |
| the other way | takes a gold coin | offers him the lift | no patrol follows the scooters |

There is also **a policeman**. He walks, and he is.

**Two food trucks** drive slowly through the city, and now and then one of them stands in a street. Walk into it. **Frank**
sells hot dogs: one gold coin, and half of Loti's life is back. **Alfie** sells falafel: one gold coin, and half of his magic
is back. Each complains about the other, and each can smell it when Loti has just eaten at the other one.

### The crowd and the silence

Around **Plac Mirowski**, from the market halls to Elektoralna, the city is crowded: at most corners three people stand who
know each other. Walk into any of them and the next thing in their talk is said; walk again and it goes on. It is mostly
quite ordinary talk. They do not stand there for ever: after a while each three moves to another corner, and in the next
game they begin somewhere else.

One turn off Elektoralna the crowd ends, all at once. In six places nobody comes, nothing drives, and whoever ran after
Loti stops at the corner. At the end stands a bench, and there he chooses, once a game:

- **sit down and keep it**: all his life and magic are back, and the bench does the same each time he returns;
- **shout, just to see**: five gold coins fall out of the echo, and the crowd comes in. The silence is over for this game.

### The letter boxes

Twenty-five red **letter boxes** stand where the city is empty, so that a long walk has an aim: fifteen on the left bank,
ten in Praga. No place is now more than eight steps from somebody or from a thing to walk into.

Each box has one letter for another box on its own side of the river; the game draws which. **Left** takes the letter,
and the **map** then shows a small envelope where it goes (when it is on the other sheet, Left or Right turns the page).
Loti carries one letter at a time. A letter delivered pays five pebbles, and the box he brought it to has the next one.

At the box he may put the letter in **sealed**, or **read it first**: a secret gives back all magic, but the box
notices. The fifth letter decides, once in a game:

| Loti | What follows |
|---|---|
| has never opened one | the tube post takes him too: an empty box, or one whose letter he leaves, sends him on to the next, for nothing and one way only |
| has opened at least one | he knows too much: every further letter also pays a gold coin, for his silence |

### The Sphinx

In `Krucza`, next to `Plac Pieciu Rogow`, there is a restaurant one can walk into, and a real Sphinx sits in it. She
knows twenty riddles and asks one of them, once in a game; the game draws which. **Up/Down** choose one of three answers,
**OK** says it, **Back** goes away to think: the riddle stays the same. There is no second try.

Who is right gets a warm **pita bread** (eaten from Loti's inventory it gives back all life) and the **crystal orange**: an
ordinary orange of rock crystal, rough and see-through. Neither takes room in the bag. What the orange is for, a later
version will tell.

### The haunted house

In `Ksiazeca`, by the stock exchange, stands an empty house one can walk into. The **Spirit of Enterprise** floats about in it
and speaks; its words stand on the bottom line, a row after the other. It does nothing else. When it has said all it draws a breath, and
any step of Loti's wakes it again. Walk into the furniture, too.

Under the bed lies Karl Marx's **Capital** (**Left** takes it). One page is folded: look at the book in Loti's inventory. The
number is that of the inner door of the safe under the Palace of Culture, behind the five coins; each game has its own.
**Left/Right** choose a wheel, **Up/Down** turn it, **OK** tries the door.

Behind the wheels is the last lock: one game of **FreeCell**. The number of the wheels is the number of the deal, dealt as
in the FreeCell of old Windows, so every game has its own; all thousand deals can be won. The 52 cards lie open in eight
columns. The four places at the top left hold one card each, the four at the top right take the suits (clubs, diamonds,
hearts, spades) from the ace up to the king. In the columns a card goes on one that is one higher and of the other colour;
clubs and spades are white on black here.

| Button | What it does |
|---|---|
| arrows | go to another column; **Up** from a column goes to the row above it |
| **OK** | take the card, and with it all below it that are in order; **OK** again puts them where the arrow is |
| **OK** twice | the card goes to its suit, or else to a free place |
| **Up** in a long column | look at the cards that do not fit (`+3`) |
| **Back** | put back what Loti holds; else take a move back, leave, or deal again |

An empty arrow or a dotted line says that the card may not go there. Several cards need as much room as they would one by one.
Cards that nobody needs any more go to their suit by themselves. Who leaves finds the cards as they were, and the wheels
open. On the phone a touch chooses a column, and a second one says where to.

In the safe lies a **laser pistol** with a dead battery. Two people have one that fits, and each gives it once; the last kiosk sells
them (see *Buildings that move*):

| Battery | Shots | What it costs |
|---|---|---|
| of Mr One More Hole's drill | 5 | he drills no more, and people come up to Loti in his street again |
| of one of the five clocks that vote | 3 | two to two: they never again say when the fifth stretch comes |
| from the last kiosk | 5 | eight gold coins, as often as he likes |

In a fight the pistol is the first row under **Skill**: a shot takes ten and never misses, one a turn. The drill's and the
clock's battery are to be had only when the pistol is empty, the kiosk's with one or two shots left too.

### The phone booths

Walk into a phone booth. The first one takes Loti up among the stars; it hangs there until **OK** brings him back. After that the booths are a net: from any booth
he can fly to every booth he has already been in, for **one point of magic**. `The stars, and back` stays free.

There are sixteen: `Plac Bankowy`; `Nowolipki` at `Jana Pawla II`; the north end of `Jana Pawla II`, towards `Rondo Radoslawa`;
`Rondo ONZ`; `Swietokrzyska` at `Marszalkowska`; `Chmielna` at `Nowy Swiat`; `Kolejowa`; `Waszyngtona` and `Bialostocka` in
Praga; Wilanow; the end of `Senatorska`; `Wybrzeze Gdanskie`; `Plac Starynkiewicza`; `Aleja Roz`; `Wawelska`; and
`Plac Zofii Woycickiej`.

The telephone beside the Arcade Museum, two places west of the booth in `Kolejowa`, is not one of them. It is an ordinary
one: it has a dial tone, and somebody at the other end who wants somebody else.

### The Hudu doll

A straw doll from a world that is no more. **Mrs. Pelagia** has it, at the last stall of the old bazaar in `Targowa`, Praga. She gives
it for listening to its story, which takes all of Loti's magic, or for five gold coins and no talk. The doll takes a place
among his clothes, and there are three. While he wears it he can hold ten points of magic more, and one point more comes back
every ten steps, also with venom in him.

### The court, the hour and a prescription

Three stories, each begun by one person who gives Loti one thing. He can give it away only once. Whoever does
not get it is gone from this game, so one game shows only a part of them. What he carries is in his
inventory, and later how each story ended is under **Story** in his knowledge.

**The court** has sat in a cellar in Kapitulna since 1931 and has nobody to accuse. The Late Judge gives Loti a
blank summons. A ghost who reads in Dobra may get it, or a sorry thief in Plac Pilsudskiego, or Loti signs it
himself in Podwale. Then there is evidence to hand over.

| End | What lasts |
|---|---|
| adjourned | a gold coin from Counsel Later every 115 steps |
| read aloud | all magic from the reader, in the fifth stretch |
| cell 5 | five gold coins, once |
| giving back | two pebbles from the thief, in the fifth stretch |
| case closed | greatest life one more; it costs up to five pebbles, and the court is gone |

**The hour.** Bong Bonifacy in Plac Trzech Krzyzy stood in for a bell, and now has the bell. It can hang on its
hook on the roofs near by, go to a beekeeper on a roof by the Ujazdowski park, or to the keeper of a quiet garden
in Jazdow. The last two give something for it, which again has more than one taker.

| End | What lasts |
|---|---|
| the bell | one magic every 115 steps, wherever Loti is |
| the bong | a gold coin from Bonifacy every 115 steps |
| a day star | all magic, and greatest magic two more |
| the flowers | all life at the gardener's in Agrykola, in the fifth stretch |
| the hush | a rest every 115 steps: all life, no venom, but no magic either |

**The prescription** of Doctor Maybe in Swietej Barbary cannot be read, so each reads in it what he sells. Of the
chemist, the baker and the soul tailor a game has two. The night nurse next door is always there.

| End | What lasts |
|---|---|
| drops | five gold coins from a robot in Praga |
| rolls | bread from Baker Bolek in Praga every 115 steps, if there is room in the bag |
| let out | greatest life two more |
| taken in | a first blow in every fight that is not answered |
| maybe | tea every 115 steps: all life |

The **fifth stretch** is 23 steps out of every 115. The Keeper of 5 Clocks in Plac Krasinskich says when it is.

Some stand alone. Mr One Plank takes Loti over the river for five pebbles and 46 steps, without a passport. The
Lost Shadow Office in the Saxon Garden pays once. In Brzeska a pike lends five pebbles, or in other games an
auctioneer in Stalowa sells a chair. Detective Junior in Stalowa has one case. The Last One sits where the map
ends in the west, and pays whoever has ended all three stories.

### Neighbours

In 46 streets and parks somebody from round here is about: a woman with a small dog, a man with two bags, a caretaker,
a child with a ball, a street seller. Every game puts other people in the same places. Walk into one again and again:
first comes a name, then small talk, once in 115 steps a small favour for a pebble, and then by turns a tip and more
small talk. The tips are true, and most lead to somebody in this book. The weather is only the weather.

### Who else is about

- **Pafnucy, Ex Angel**, stands in `Chmielna` or `Nowy Swiat` and wants beer and cigarettes. A coin (or a beer) sends him off to
  look for some, for a while. Who gives nothing is beaten: he cannot be hurt, only tricked or escaped. The last kiosk sells
  cigarettes: with a packet alone he goes to look for a light, and with a lighter too he is content, fills Loti's magic,
  and never hits him again.
- **Wampiurs** (*Wampiurius patologicus monopedes*, one leg each) come two or three at a time in the sewers, and one in a space
  suit on the roofs. Each has a shapeless blot for a face. Nobody beats them, and their bite is the end: run to the next place, and they are gone from there.
  They do not see who is invisible, cannot harm who is immortal, and forget everybody when there is a bottle of
  amarena for each of them. With Nostalgia in use they wait. They are a bow to Tadeusz Plata-Przechlewski and his Wampiurs.
- **Ryszard the clochard** sits in `Aleje Jerozolimskie` by the central station. Ask him for cigarettes: he has none,
  but he tells the legend of the last kiosk in Warsaw (see *Buildings that move*).
- **Wartosz Balaszek** in `Mokotowska` answers one of two questions, drawn from five. It makes no sense and earns nothing. He drinks as many beers as he is given, and nothing happens, but
  for the empty bottle. Loti's own carried beer leaves one too, as long as he has fewer than five.
- **Utopce** come out of the Vistula along the river and can be fought. Now and then one is met far from any water: he is
  lost, does no harm, and asks for the river.

### The Palace of Culture

Walk into the tower in the `Palace of Culture`, on the west side of the palace. In the hall one stair goes up, thirty
floors, with something to see on some of them. The **lift** in the middle goes there faster: **Up/Down** choose a
floor, **OK** gets out. Walk out at the bottom of the hall, or press **Back** anywhere.

The other stair goes **down**. The woman at the desk advises against it, for **Bierut's devil** lives there. He
comes nearer with every third step of Loti's, through pillars too, and whom he catches loses half his life and up to
five gold coins. At the far end of his cellar stands a safe with five gold coins, once a game, and a second door behind
them (see *The haunted house*).
He has one weakness: tell him (**Left**) that the May Day march has begun, and he runs out into the sun and is gone for good.

On the last floor **King Gong** protects **Jagna**, who has her own opinion about that, from small shining planes.
Walk into them to talk.

Say yes to Gong (**Left**), and Loti is his paws. The planes come down from four corners, five steps each: **Left/Right** and
**Up/Down** choose the corner where a paw waits. Catch 23 of them before three get through; they come faster and
more at a time. It costs nothing to lose, and **Back** gives up.

For the first win Gong gives **Super Strength**. It takes one of the five places for skills. In use, every blow does
double damage, and Loti crosses a street in half the steps (one press, two steps; on the phone only with the
stick, not where a finger sends him).

**Franciszek the tortoise** sits on `Plac Zamkowy` with a comb he has no use for. He gives it for
dandelion flowers, which grow in three parks (and grow back after 50 steps). In the bag, **Left**
combs Loti's hair and **OK** plays a tune on the comb. That needs paper: the diploma of the ballroom
dancing course, or the valentine. The tune gives back all the life he has lost, once in 23 steps.
The comb takes no room in the bag. A head of lettuce lies by the stalls of `Plac Mirowski`, but do not hope for much:
lettuce is unhealthy for tortoises, and Franciszek will say so.

**Bald Zbyszek** on `Plac Trzech Krzyzy` dreams of a magic comb that makes hair grow. The tortoise's is
the one: walk into him with it and press **Left** to give it away (**Right** keeps it, for the tunes
end with it, and the tortoise has no other). Zbyszek gives Loti a magic **acetylene torch**, which cuts
steel and never runs out. Five **steel grates** close niches in the sewers. Walk into one with the
torch: it falls for good, and behind each lies something else.

**Tolek Banan** stands in Andersa Street (`Generala Wladyslawa And` on the screen). He says that this is his name and that he is
probably from a different story. He wants nothing and gives nothing.

In `Ogrodowa`, about number 18, stands a **man of steel**, a sculpture made of triangles. Walk into
him to have a closer look. The torch does not cut art.

**The Czech mole** turns up in three parks, 23 steps in one of them: by `Aleja Jozefa Czapskiego`,
`Marszalkowska` and `Sasiadek`. He has to dig through to Buenos Aires today and has lost his
**spade**. It leans on a wall of the metro tunnel, just north of the
station Swietokrzyska. Walk into him with it, and
he leaves a **magic trumpet** and is gone. When a passer-by is in Loti's way, **Left** plays the
trumpet for 3 points of magic: the passer-by throws a gold coin and goes in peace. **Right** lets it
be. With less magic than that nobody asks.

**Merry Romek** stands in `Nowowiejska`, at the corner with Marszalkowska, plays the
ukulele and sings about his little house with power and gas. He is the one guest who does not wait: the first time he
sings his whole song at once. Walk into him and he sings it one more time. Hear the whole song twice and Loti has the **Joy**: everything he does with
magic costs half, rounded up (3 becomes 2). It shows in Loti's inventory.

**Swaps.** Nine guests and places take things from Loti and give others back, and the same thing leads
somewhere else with everybody who takes it. Walk into one: the game names a thing he would take, **Left**
gives it away, **Right** keeps it, and the next time he asks for the next thing.

| Who or what | Where | Takes |
|---|---|---|
| Docent Furmanek, who studies dust | `Chmielna` | bread, beer |
| the clerk Hochwonder | `Senatorska` | a form (only with an empty place among the five skills), dust, a megaphone |
| the tour guide | `Krakowskie Przedmiescie` | a key, a passport, beer |
| Chairman Rysiek | `Mokotowska` | a megaphone, a form, amarena |
| the famous chef Masda Gebbler | `Krucza` | dust, dandelions |
| a cabinet for files | `Wierzbowa` | a key |
| the reading room | `Koszykowa` | a form, a megaphone, a passport |
| the milk bar | `Nowy Swiat` | a key, a form, bread |
| the Pinball Museum | `Kolejowa` | a key, a megaphone, dust |

What comes out is for Loti to find: coins, a dollar, skills, a coat, life. Every thing can be had again,
so no swap spoils the game. These work in his bag:

- **Jar of dust:** OK, then choose an everyday thing and OK: it becomes a **form**.
- **Mossy passport:** OK on a roof turns it into **Straw Zeal**. From then on Loti can go in through a skylight from any
  roof, down to the street under it, for 2 points of magic. Two scenes later the straw has burnt out and
  one of the skills in use is off; put it on again in his knowledge.
- **Megaphone:** cracked. When Loti climbs onto a roof with it, it wastes the magic of one skill.
- **Golden pierog**, with kutia and cheese, from Masda Gebbler: it doubles Loti's life for good, once in a game.

Walk into **Mr. Angel** in `Marszalkowska` again, after his question, and he hands Loti an **attendance list**. Furmanek, the clerk, the guide and the
chairman sign it when they swap something; with three signatures it is worth **Mr. Angel's stamp**.
Used in a metro station, the stamp keeps walkers out of it and opens a service corridor, where Loti may leave
his Joy for all of his magic (Romek has more).

**The round of the joyful** starts with Romek's Joy and forks twice:

| Who | Where | Gives | For |
|---|---|---|---|
| Kory, who sang | `Piekna` | the skill **Encore's silence** | Joy, or a megaphone |
| Miron, a poet of small rubbish | `Poznanska` | an **orangeade cap** | Joy |
| Zofia, who writes down faces | the roof over `Marszalkowska`, up the pipe between Hoza and Wspolna | a **scratched mirror** | news of Kory or of Miron |
| Furmanek | `Chmielna` | a **review stamp** | the same, when he has no swap for Loti |
| the caretaker's ghost | the old service tunnel to Zlote Tarasy | the **key to the meters** | the mirror, the review stamp or Mr. Angel's stamp |

- **Encore's silence** takes one of the five places. While it is in use nobody meets Loti on the roofs, and a megaphone
  wakes nothing there.
- **Orangeade cap:** when a skill leaves the five, it clinks, and the next one in Loti's way goes after the sound. It
  needs 23 steps of rest after that.
- **Scratched mirror:** OK swaps Absurd and Formality, until Loti leaves the place.
- **Review stamp:** OK, then choose a thing and OK. It cannot be used until it, or another, is stamped, and a megaphone under review is
  quiet. Each new kind of thing adds to **Curiosity** (0 to 5): the more, the more pebbles Loti finds.
- **Key to the meters:** at a station, in the metro tunnel or above the stairs, OK turns it. The draft carries Loti to
  the next station for 2 points of magic; **Right** names the other way.

The ghost does not like Joy: he takes a bail first, he puts one skill in use off, and gives the key when asked
again. Each bail is a **spark**, and at the forge a spark makes room for one more point of magic, five in a game. Furmanek
also takes the orangeade cap, for nothing. It puts the mirror under a mock audit: in the place after the one where it
was turned, if that is a tunnel or a station, the golden apple passes for an old core and nobody stops Loti. Miron has more caps.

The other two scales go from 0 to 5 as well. **Absurd** makes others forget why they stopped Loti, one time in ten for each point. It comes from
odd swaps, and from a look at the golden apple with the passport in the bag. **Formality** makes falls softer by a point
each, but from 3 on the Joy does not work; a whole song of Romek's takes one away.

**The Pinball Museum** has a table to play on, for one gold coin. **Left** and **Right** are the flippers (hold them
to keep them up), **Up** nudges the table, three times a ball, **Back** walks off. There are three balls. Bumpers give 23 points, the letters
`E R I S !` 55 each, and all five of them 555 more. Every 2300 points earn a gold coin, five at most, and the best score is kept.
A **nerd** at a table of the Bat Pit has something to do with this table, and may have a fourth ball for Loti.

**The Arcade Museum** is one place west of it: leave the Pinball Museum's street by the left edge. It has a screen on its roof, with the
game that stands inside: **Pong**, as the board of 1972 played it. A game costs one gold coin. **Up** and **Down**
move the left paddle (hold them, and it goes faster), **Back** walks off, and who has 11 points first wins. Where the ball meets the
paddle decides its angle, and so does, a little, where the other paddle is: two wires on the real board were crossed. The ball is faster
after four hits and again after twelve, and no paddle reaches the top of the picture. The other side makes mistakes,
more of them when the ball is fast, so it can be beaten. The first win brings five gold coins.

**A side quest** begins in the `Royal Castle`. Walk into the gate: inside, the floor
is a chessboard and a **mad chess knight** leaps at Loti. It is played in turns: arrows step, OK waits a
turn, then he leaps to one of the small **frames**. Every fifth turn he leaps twice (`HE FOAMS`). A hoof
costs 4 points of life and starts the crossing again; the door is the gap on the right. Behind it is a
**diploma** in ballroom dancing. It opens the dance in the `Presidential
Palace` on Krakowskie Przedmiescie, where one of the five mannequins is worth walking into. What she gives you is for the
**fox** on `Plac Pieciu Rogow`. Loti's inventory shows what he carries. **Back** leaves a hall.

**The knight wants a horseshoe.** Whoever has the diploma is asked for one at the way out of the castle, also in a game where he has had it for long:
walk into the gate again. He gives five gold coins, the Horse Shop sells four horseshoes for four, and he has one foot.
The other three are Loti's, and the coin too. Each brings **5 % more luck in a fight**: strikes, spells, tricks and flights
all work more often. A horseshoe can be given away: OK on their row, in the place where somebody lives. The luck
goes with it, and Loti can hold one point of magic more.

**The map.** A new game shows once, on a schematic map of the centre, where Loti lives, where the gold
calls from and where the forge waits. Later the map is the first row of Loti's things (**OK** in the
street): he blinks on it, the big streets are dotted, and the ways he has walked are drawn in full. **Right** shows
the sheet of Praga, **Left** the centre again.

The **title screen** comes first: `Continue` goes on where Loti was left, `New game` begins again after
a question. The game keeps its files in `/home/flipper/.loti`; a new game puts the old ones away there
as `*.old`, in place of any put away before. To return to that game, rename all of them back. It runs
from RAM, one scene at a time, so do not install it with `--flash`: its skills would not run.

**From the phone.** A phone version of the game is being made. It sends its saved game as
`/home/flipper/.loti/inbox`, and the title screen takes it. When the game on the Flipper has moved on as well,
it asks which one is Loti's: **Left** the phone's, **Right** the one here, **Back** to decide later. The game
that gives way is kept as `*.old` (or the one from the phone as `inbox.old`). While the game runs it keeps
the file `.loti/lock`, so that the phone waits; a lock left by a crash goes when the game is next quit.

The phone version (`phone/`, Android 13 or newer, arm64) is the same game with the street in colour.
The two cylinders beside the picture show life and magic. **OK** and **Back** are buttons, and instead of the arrows there is
a **stick** that has no place of its own: put a finger down anywhere beside the two buttons, and that is its middle. Move the
finger without lifting it, and the stick leans that way; lift it, and the stick is let go. A short push is one step. In the
street Loti walks as long as the stick leans, also **on a slant**, and on into the next street; walls and people that
are in the way on one side he goes past. When somebody speaks to him or another picture comes, he stops until the
stick has been in the middle again; OK and Back stop him in the same way. In a menu a push goes one row up or
down, and holding it goes on. A question wants a long push, clearly to one side.
The pinball table needs two arrows at once, so there, and only there, the four arrows are on the screen.

A short touch on the picture, without moving the finger away, means what is there:

| Touch | Does |
|---|---|
| The ground | Loti walks there, step by step, around cars; the steps count as always |
| A triangle at the edge | he walks there and on to the next place |
| Somebody, or a car | he walks up to them and into them |
| Stairs, a manhole, a pipe, a ladder | he walks there and takes them |
| Loti | OK: his things, or down the stairs he stands on |
| The rim of the picture, where Loti covers a triangle | he goes out there: the outermost edge at the sides, the top line above, the bottom line below |
| A message | OK |
| An answer (`<` or `>`) | that answer |
| A row in a fight or a menu | the row lights up; the finger may slide to another one, and lifting it chooses. Slide off the list to choose nothing |
| A row of Loti's things | the first touch lights it, the second does what the bottom line says. Drag the list to scroll |
| `OK`, `<` or `Back` in the bottom line | that button |

A button, the stick or another touch stops the walk. On the rows of a list the finger moves the list, not the stick; beside
the list and below the picture it is a stick there too. Pouring beer, the halls and Pong need the stick. The app
keeps its own saved game; moving it to the Flipper over Bluetooth is not there yet.

The map is made from OpenStreetMap data, © OpenStreetMap contributors (the right bank by way of Overture Maps), under the
[ODbL](https://www.openstreetmap.org/copyright); the sewers and roofs are invented.

## Xake

**Xake** (Basque for "chess") is chess against a small engine, in the `Games/` folder. The board is on
the left: pieces are letters, **P N B R Q K** (pawn, knight, bishop, rook, queen, king); white pieces are
black letters on white, black pieces are white letters on black, and empty dark squares are dotted. A
frame marks the cursor. The panel on the right says which side you play, the level, the move number,
the last move (`You e2-e4`, `Xake g8-f6`), "Check!" and what is under the cursor (`e4 Pawn`). You play
white at the bottom by default; playing black turns the board round and the engine moves first.

| Button | Does |
|---|---|
| `^` `v` `<` `>` | move the cursor |
| OK | take the piece under the cursor (its legal targets show: a dot on an empty square, the corners of a square that holds a piece you can capture); OK on a target moves it |
| Back | drop the piece you took; with none taken, open the menu |

The menu has **Resume**, **New game**, **Level** (OK steps 1 to 4), **Play** (White or Black, which
starts a new game), **Take back** (your last move and the engine's answer) and **Quit**. The rules
are complete: castling, en passant, check, mate, stalemate, and a draw by the 50-move rule or by too
little material. A pawn that reaches the last rank becomes a queen. Threefold repetition is not
detected. When a game ends, OK starts a new one and Back opens the menu (**XAKE-MATE** and
**BERDINKETA**, "draw").

The engine thinks for the whole time its side is to move, and the Flipper's other programs keep
running. Level 1 looks 2 plies ahead and sometimes plays a weaker move on purpose, level 2 looks 3
ahead, level 3 four and level 4 up to six (it may take several seconds in a busy position). While it
thinks, **Back** stops it and it plays the best move it has found so far. It is a negamax search with
alpha-beta pruning, iterative deepening, a search of captures at the end of every line, and an
evaluation of material, pawn advance, centre control, king safety (and king activity in the end game),
the bishop pair and rooks on the seventh rank. Example: play **e2-e4**, and on level 3 Xake answers
with a developing move or a pawn in the centre; leave a queen hanging, and it takes it.

Xake is about 9 KB of program on the card (loaded into RAM only while it runs) and 5 KB of RAM with
the frame buffer; the game, the engine's work space and the 400 plies kept for Take back are 1.9 KB.
The game is kept on the card: after every move Xake writes the moves, the level and your side to
`/home/flipper/.xake` (under 1 KB) and reads it at the next start, so a game goes on after Quit or
a restart. A game longer than 400 plies (200 moves each) is no longer saved or taken back. The rules and the engine are
a small library (`src/lib/xake`) with host unit tests (`flipper/tests/xake`: the standard perft counts
of six positions, castling and en passant make/unmake, mate, stalemate, draws, finding a mate in one,
and games of the engine against itself), and the app (`xakeui`) only draws and reads the buttons.

## Sprites for game makers

Games share one tiny 1-bit sprite library (`src/lib/sprite`, host tests in `flipper/tests/sprite`).
A sprite is a width, a height (up to 16 x 16 are typical) and rows of bits, plus an optional mask for
the pixels it owns, so a round creature does not wipe the floor around it. Declared `const`, sprites
sit in the program image and need no RAM of their own. `spr_draw` copies with the mask, ORs (ink only),
erases or XORs, mirrors either way, and draws through a canvas of two functions (`gui_pixel` for the
screen), so the frame buffer is the game's 1 KB and no extra buffer is made. `spr_hit` tests two sprites
on their pixels (`spr_box` on their boxes first, as it is cheaper). XOR needs a pixel reader, which the
screen does not have yet, so the games use copy, OR and erase for now.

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
It is played **upright**: hold the Flipper on its side, **screen end to the right** (turned a quarter
clockwise), and the picture stands up, 64 pixels wide and 128 tall. A stone falls into a tall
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
| Up / Down | move the stone right / left (holding repeats) |
| Left | turn it a quarter clockwise (near a wall it slides one cell if that helps) |
| Right | let it fall one row (holding it is the soft drop) |
| OK | drop it all the way down |
| Back | leave the game |

The screen is the black title bar, the pit (a settled cell is a solid square, the falling stone a
ring, so you tell them apart without colour) and, beside it, the **next stone**, the level, the
rows cleared and the score. The bottom lines remind **OK** and **Back**. The score is one point a
cell when a stone lands (plus one for a hard drop) and `10 x n x n` for `n` rows cleared at once, so
two rows are worth four times one. Every four cleared rows the level goes up and the stones
fall faster: 450 ms a row at level 0, down to 100 ms. After **AMAIERA!** (the end), **OK** starts
a new game; there is no high score kept, because nothing is written.

Example: a bar lies flat on the floor and a corner is falling. Turn it with **Left** until its
long side is down, press **Down** twice to slide it left, **OK**: if the row is full, the score
jumps by 10 and the stones above come down a row.

Harriak is about 2.3 KB of program on the card (loaded into RAM only while it runs) and about
2 KB of RAM, plus the 1 KB frame buffer; the pit is a 48-byte bitmap. It is not a window app
(it draws pixels, turned a quarter), so it does not follow the window apps' list look; Snake
does. The rules are a small library (`src/lib/harriak`) with host unit tests
(`flipper/tests/harriak`) and the app (`harriakui`) only draws it and reads the buttons.

On a card made before the Games folder existed, installing the base package (`pkg install`, or
`flsend`) adds it at the end of `/etc/apps`, with Snake and Harriak, and takes Snake's old line out
of its folder. It does that once: when `/etc/apps` already has a `[Games` line it is left as it is.
