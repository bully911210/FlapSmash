# Slappy Bird

A 2D slingshot, flap and smash game in Unreal Engine 5.9. Four worlds, four powers, one angry king.

## Controls

| Action | Control |
|---|---|
| Aim and launch | Drag the bird back with the left mouse button, then release |
| Flap | Click or Space while flying. Every flap you save makes the hit harder |
| Use your power | Right click or E while flying. Ember Comet flies at the mouse pointer |
| Change power | 1 to 4, or click its icon (only powers you have won) |
| Retry / back | R / Esc |

## The levels

| World | New idea | Reward |
|---|---|---|
| Skyreach Meadows | Flap to thread the ruins | Ember Comet |
| Frostfall Caverns | Ride a column of rising wind | Frost Burst |
| Ember Foundry | Moving pistons and exploding barrels | Thunder Dive |
| Starfall Citadel | Low gravity and a king who jumps away when hit | Golden Phoenix |

## Changing things without code

Distances are centimetres, the ground is Z = 0, and block positions are their centres.

- **Levels:** `Content/Data/Levels`. They play in file name order.
- **Materials, rewards and worlds:** `Content/Data/Catalog.json`.
- **Colours:** `Content/Data/Palettes.json`.
- **Game feel** (launch speed, flap strength, slow motion): `Source/FlapSmash/FlapRules.h`.

## Art and sound

Original paintings and recordings are in `Art/raw`. `Tools/build_art.py <folder>` prepares them, and `Tools/import_assets.py <folder>`, run in Unreal, turns them into assets.

## Checking levels

Run the game with `-AutoPlay`. A bot plays, logs each result and quits. It never touches your save.

- `-Level=0` to `3` picks the level.
- `-Random=40 -Seed=1` plays 40 attempts like a slightly sloppy player and logs how many it wins.
- `-MaxFlaps=0` checks that a level cannot be won without flapping.
- `-Equip=ember-comet` (or `frost-burst`, `thunder-dive`, `golden-phoenix`) gives it a power.
- `-nullrhi -benchmark -fps=60` runs it fast with no window.

Unit tests are in the editor under Session Frontend, Automation, `FlapSmash`.
