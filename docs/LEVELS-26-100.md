# Levels 26 to 100: how they were tested

These 75 levels were designed without Unreal, with a stand-in test player (`Tools/standin.py`). On 26 December 2026 they were compiled, played and tuned in the real game:

- The test player played each level 96 times. All 75 are inside their difficulty's win band. Levels 57, 58 and 98 were designed again and 51 was eased to get there.
- Levels 1 to 25 are unchanged. Each was played 48 times and won, from 94% on level 1 to 12% on level 25.
- `check_view.py` found no hidden or covered enemy in 7,766 aims over all 100 levels and the Wild Runs.

The steps below repeat this after a change.

## What changed

- 75 level files, 75 rewards, and the tools that make them (see "The technique ladder" in the README).
- The level map has a row of act tabs (1 to 25, 26 to 50 and so on) above the five chapter tabs. The locker has pages.
- New reward kind `smash`: the colour of the burst when a block breaks. New two-colour trails for kings.
- Falling wind is drawn streaming down in violet.
- Wild Run still has 10 levels, now picked from the whole game.
- No new art or sound, so there is nothing to import.

## Steps

1. Back up the player's save. Old saves stay valid: levels 1 to 25 keep their numbers and rewards.
2. Compile: `Tools/build_pc.sh`. The changed files are `LevelData`, `FlapGameMode`, `Stage`, `FlapRun`, `FlapHUD`, `FlapHUDMenus`, `AutoPlayer` and `FlapTests`.
3. Package with `Tools/package.sh Win64`, so that `Play` holds the new data files.
4. Run the `FlapSmash` automation tests and `python -m unittest discover -s Tools -p "test_*.py"`.
5. Play and tune the levels in parts:

   ```
   python Tools/finish_levels.py 26-50
   python Tools/finish_levels.py 51-75
   python Tools/finish_levels.py 76-100
   ```

   Each part plays its levels, makes the ones outside their win band easier or harder, and plays those again, up to three rounds. It then copies the best version of each level into `Content/Data/Levels` and lists the levels still outside their band. Those need another run or a new design. Don't use it on levels 1 to 25, which stay as they are.
6. Check that every villain is in view while aiming:

   ```
   python Tools/view_from_data.py
   python Tools/check_view.py --game Play --levels 1 50
   python Tools/check_view.py --game Play --levels 51 100 --runs 0
   ```

   The first one reads the level files and takes a second. It passed for all 100 levels before this list was written, but tuning can move things. The other two play the real game, and also see villains that have moved. Run step 3 again first, so that `Play` holds the tuned levels.
7. Look at the menus: `-ShowScreen=map -Page=0` to `19`, and `-ShowScreen=locker` with `-Page=0`, `1` and so on. Look at levels 51, 59 and 94 for the falling wind, and 40, 60 and 80 for the king on low castles.

## What the numbers mean

`Tools/gm_drafts/recipes.json` has an `estimate` for each level: `wins` (win rate in 96 attempts), `without` (win rate with the technique's gadget removed) and `proof` (the shots of its best win). `measured` is the win rate in the real game.

On the first 25 levels the stand-in was 11 points off on average and 2 points too kind.

To replay a proof in the game, add a fifth number 0 to each shot (no bird power) and put `;` between shots:

```
Play/FlapSmash/Binaries/Win64/FlapSmash.exe -AutoPlay -Level=25 "-Plan=27,0.75,3,-5,0;38,0.95,2,-3,0"
```

`python Tools/draw_maps.py 26-100 --sheet 5` draws the maps with the real sprites. Run `python Tools/build_art.py` once before it.
