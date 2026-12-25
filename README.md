# Slappy Bird

A 2D slingshot, flap and smash game in Unreal Engine 5.9. 25 levels in five chapters, 25 rewards, 25 hidden golden eggs and five kings.

## Controls

| Action | Control |
|---|---|
| Aim and launch | Drag the bird back with the left mouse button, then release |
| Flap | Click or Space while flying. Every flap you save makes the hit harder |
| Use your power | Right click or E while flying. Ember Comet flies at the mouse pointer |
| Change power | 1 to 4, or click its icon (only powers you have won) |
| Retry | R |
| Pause, music, sound, full screen | Esc |

Winning a level opens the next one and gives its reward. Hats, trails, bird colours and powers are worn from the Locker on the map. Perks always work once won.

## The chapters

| Chapter | Levels | New ideas |
|---|---|---|
| Skyreach | 1 to 5 | Gates, hoops that give flaps back, bounce pads |
| Frostfall | 6 to 10 | Rising wind, villains hanging from balloons |
| Foundry | 11 to 15 | Moving pistons, exploding barrels, armoured villains |
| Starfall | 16 to 20 | Low gravity, portals |
| Eclipse | 21 to 25 | Everything together, in all four worlds |

Levels 5, 10, 15, 20 and 25 are king fights. He jumps away each time he is hit.

## Making and remixing levels

The 25 levels are made ahead of time by `Tools/remix_levels.py` from the recipes in `Tools/levels_plan.json`. The same recipe always gives the same file. Levels 1, 6, 11 and 20 are built by hand, so only their landscape can be remixed.

```
python Tools/remix_levels.py build                                     # write all 25
python Tools/remix_levels.py check                                     # check every rule and print a table
python Tools/remix_levels.py remix 07 --complexity 0.7 --landscape dusk --seed 9
python Tools/remix_levels.py tune 07 +0.1                              # a little harder
python Tools/remix_levels.py random --count 5 --seed 1 --out-dir extra # new remixes, not shipped
python -m unittest discover -s Tools -p "test_*.py"
```

- **Complexity** (0 to 1) narrows gaps, speeds up pistons, weakens wind, and adds storeys and tougher villains. The recipe also sets birds, flaps, structures and ideas.
- **Landscape** turns the painting's colours, tints each layer, mirrors, slides and scales it, and changes the light, weather and scenery. The bird and villains are checked to stay clear of the background, also for colour-blind players.

## Changing things without code

Distances are centimetres, the ground is Z = 0, and block positions are their centres.

- **Materials, rewards and worlds:** `Content/Data/Catalog.json`.
- **Colours:** `Content/Data/Palettes.json`.
- **Game feel** (launch speed, flap strength, slow motion): `Source/FlapSmash/FlapRules.h`.

## Art and sound

Original paintings and recordings are in `Art/raw`. `Tools/build_art.py <folder>` prepares them, and `Tools/import_assets.py <folder>`, run in Unreal, turns them into assets.

## Checking levels

Run the game with `-AutoPlay`. A bot plays, logs each result and quits. It never touches your save.

- `-Level=0` to `24` picks the level.
- `-Random=40 -Seed=1` plays 40 attempts like a sloppy player and logs how many it wins.
- `-MaxFlaps=0` checks that a level cannot be won without flapping.
- `-Equip=ember-comet` (or any reward id in the catalog) gives it a reward.
- `-ShowScreen=map` (or `locker`, `pause`) with `-Page=0` takes a picture of a menu.
- `-nullrhi -benchmark -fps=60` runs it fast with no window.

Unit tests are in the editor under Session Frontend, Automation, `FlapSmash`.
