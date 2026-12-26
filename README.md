# Beakwreck

Pull the slingshot, flap through the gates, then blow the whole tower apart.

A 2D PC game made in Unreal Engine 5.9: 100 levels, 20 kings, four bird powers, and a Wild Run mode where the powers stack.

![A bird uses all four powers at once in a Wild Run](docs/fusion.gif)

![The title screen](docs/title.jpg)

## Four powers

Right click while flying, and the bird goes where your mouse points.

| Ember Comet | Frost Flock |
|---|---|
| ![Ember Comet dives and explodes](docs/ember-comet.gif) | ![Frost Flock splits into five ice birds](docs/frost-flock.gif) |
| Dives at your pointer and explodes. | Splits into five ice birds that freeze and shatter. |

| Thunder Dash | Black Hole |
|---|---|
| ![Thunder Dash strikes and chains lightning](docs/thunder-dash.gif) | ![Black Hole pulls a tower in](docs/black-hole.gif) |
| Strikes three times, with lightning that jumps between enemies. | Drags the tower into the dark, then blows it apart. |

## Wild Run

Ten levels, three lives. Pick a power to start, then one of three upgrade cards after every level. There are 18 upgrades and most of them stack: more birds per launch, lightning on every flap, blocks that explode. Hold several powers and one right click fires them all.

![Choosing one of three upgrade cards](docs/cards.jpg)

## Four worlds, five kings

| Skyreach | Frostfall |
|---|---|
| ![Skyreach meadow](docs/world-meadow.jpg) | ![Frostfall ice mountains](docs/world-frost.jpg) |
| **Foundry** | **Starfall** |
| ![Foundry factory with the Furnace King](docs/world-foundry.jpg) | ![Starfall ruins in space](docs/world-cosmos.jpg) |

| Chapter | Levels | New ideas |
|---|---|---|
| Skyreach | 1 to 5 | Gates, hoops that give flaps back, bounce pads |
| Frostfall | 6 to 10 | Rising wind, villains hanging from balloons |
| Foundry | 11 to 15 | Moving pistons, exploding barrels, armoured villains |
| Starfall | 16 to 20 | Low gravity, portals |
| Eclipse | 21 to 25 | Everything together, in all four worlds |
| Springstep | 26 to 30 | Bouncing through a high gate |
| Skylift | 31 to 35 | Riding a rising wind |
| Bombardier | 36 to 40 | Dropping hanging barrels through a thick roof |
| Switchback | 41 to 45 | Three gates: up, down and up again |
| Timberfall | 46 to 50 | Tipping tall walls onto villains |
| Undertow | 51 to 55 | Falling wind that drags the bird down |
| Powderline | 56 to 60 | One barrel that lights a whole chain |
| Trapdoor | 61 to 65 | A walled off castle, entered by portal from above |
| Skystep | 66 to 70 | Climbing from pad to pad |
| Needle | 71 to 75 | A long narrow tunnel |
| Clockwork | 76 to 80 | Gates that move against each other |
| Relay | 81 to 85 | Two portals in a row |
| Featherfall | 86 to 90 | One flap for the whole flight |
| Marksman | 91 to 95 | Two birds only |
| Daybreak | 96 to 100 | Three or more techniques in every level |

The last level of each chapter is a king. He jumps away each time he is hit.

![Levels 26 to 100, drawn from the level files with the game's sprites](docs/levels-26-100.jpg)

![The Meadow Monarch loses his platform](docs/king.gif)

Every level gives a reward: powers, hats, trails, bird colours and perks. Each one also hides a golden egg.

![The chapter map](docs/map.jpg)

## Play

You need Windows and a graphics card that runs DirectX 12. The game fills your screen at its real resolution, including 1440p.

The packaged game is not stored in this repository. On the PC it was built on, open `Play/Beakwreck.exe`.

| Action | Control |
|---|---|
| Aim and launch | Drag the bird back with the left mouse button, then release |
| Flap | Click or Space while flying. Every flap you save makes the hit harder |
| Use your power | Right click or E while flying |
| Change power | 1 to 4, or click its icon (only powers you have won) |
| Retry | R |
| Pause, music, sound, full screen | Esc |

## Building it

The folders and code keep the working name, FlapSmash. The name players see is set in `Config/DefaultGame.ini`, `Art/masters/logo.webp` and this file.

Open `FlapSmash.uproject` in Unreal Engine 5.9 with the Visual Studio C++ tools installed. Art and sound are stored with Git LFS, so run `git lfs install` before cloning.

Everything on screen is spawned from C++ and data files. There are no Blueprints to edit.

## The Game Master

95 of the 100 levels were designed by the Game Master: a level designer persona in `.claude/agents/game-master.md` with Python tools. It works in five steps, easy, steady, tricky, hard and adept. Each step sets the size of the buildings, the armour, the gaps, and how often a test player should win. Levels 1, 6, 10, 11 and 20 are made from recipes in `Tools/levels_plan.json`.

```
python Tools/game_master.py design 12 --step hard --seed 3   # draft a level
python Tools/playtest.py 12 --attempts 48 --out results.json # let the bot play the draft
python Tools/game_master.py judge results.json               # make it easier or harder
```

Drafts go to `Tools/gm_drafts`. Copy one into `Content/Data/Levels` to ship it.

### The technique ladder

Levels 26 to 100 each ask for a technique. A chapter teaches one, mixes it with earlier ones, and ends with a king. `Tools/ladder.json` lists them and `Tools/techniques.py` builds them.

```
python Tools/game_master.py ladder 26,27 --seed 4    # draft these levels again
python Tools/game_master.py ladder all --ship        # draft all 75 and put them in the game
python Tools/standin.py play 26 27                   # estimate a win rate without Unreal (needs pymunk)
```

The stand-in (`Tools/standin.py`) copies the game's rules and its sloppy test player into a small Python physics engine. For each draft it estimates the win rate, and the win rate with the technique's pad, wind, portal or barrel taken away. On the first 25 levels its estimates were 11 points off on average, so the real test player has the last word. How the 75 levels were tested in the game is in `docs/LEVELS-26-100.md`.

`python Tools/draw_maps.py 26-50 --sheet 5` draws maps with the real sprites, without starting Unreal (run `Tools/build_art.py` once first).

## Remixing levels

```
python Tools/remix_levels.py check                                     # check every rule and print a table
python Tools/remix_levels.py remix 07 --complexity 0.7 --landscape dusk --seed 9
python Tools/remix_levels.py random --count 5 --seed 1 --out-dir extra # new remixes, not shipped
python Tools/remix_levels.py build                                     # rewrite the recipe levels, keeps the Game Master's
```

- **Complexity** (0 to 1) narrows gaps, speeds up pistons, weakens wind, and adds storeys and tougher villains.
- **Landscape** turns the painting's colours, tints each layer, mirrors, slides and scales it, and changes the light, weather and scenery. The bird and villains are checked to stay clear of the background, also for colour-blind players.

## Changing things without code

Distances are centimetres, the ground is Z = 0, and block positions are their centres.

- **Materials, rewards and worlds:** `Content/Data/Catalog.json`.
- **Colours:** the paintings carry them. `GRADE` in `Tools/build_art.py` moves a whole background, and the same script measures the result into `Content/Data/Palettes.json` for the contrast checks.
- **Game feel** (launch speed, flap strength, slow motion): `Source/FlapSmash/FlapRules.h`.

## Art and sound

The storybook paintings are in `Art/masters`. Recordings and older pictures are in `Art/raw`. `Tools/build_art.py <folder>` cuts, grades and measures them, and `Tools/import_assets.py <folder>`, run in Unreal, turns them into assets.

## Checking levels

These checks cover the game:

```
python -m unittest discover -s Tools -p "test_*.py"
python Tools/playtest.py all --out results.json            # win rate of every level
python Tools/finish_levels.py 26-50                        # play, tune, play again, ship the best version
python Tools/check_view.py --game Play                     # every living enemy stays on screen and uncovered
python Tools/view_from_data.py                             # the same check from the level files alone, in a second
```

`check_view.py` plays all 100 levels with each power, plus whole Wild Runs, and fails if an enemy was ever out of view, or behind a button, icon or word on a PC, phone or tablet screen.

To drive the bot yourself, run the game with `-AutoPlay`. It plays, logs each result and quits. It never touches your save.

- `-Level=0` to `99` picks the level.
- `-Random=40 -Seed=1` plays 40 attempts like a sloppy player and logs how many it wins.
- `-MaxFlaps=0` checks that a level cannot be won without flapping.
- `-Equip=ember-comet` (or any reward id in the catalog) gives it a reward.
- `-WildRun` plays a whole Wild Run.
- `-Stories=1-25` plays those cutscenes, and `-StoryCheck` proves the rules around them: skipping, seen once, replay and endings.
- `-ShowScreen=map` (or `locker`, `pause`) with `-Page=0` takes a picture of a menu.
- `-nullrhi -benchmark -fps=60` runs it fast with no window. Add `-nothreading -dpcvars=p.Chaos.Solver.Deterministic=1` to make every attempt repeat exactly.

Unit tests are in the editor under Session Frontend, Automation, `FlapSmash`.
