# Levels 26 to 100: what is left to do on the PC

These 75 levels were designed without Unreal. A stand-in test player (`Tools/standin.py`) won every one of them, but **nobody has compiled this code or played these levels in the real game yet**.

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
5. Play the levels in parts:

   ```
   python Tools/playtest.py 26-50 --attempts 48 --out results-26.json
   python Tools/game_master.py judge results-26.json
   ```

   `judge` makes a level easier or harder in `Tools/gm_drafts`. Repeat for the levels it changed, then copy those files into `Content/Data/Levels`.
6. `python Tools/check_view.py --game Play`: every living enemy must be on screen while aiming. The castles stop at x 3300 and the villains at z 960, the limits the first 25 levels were tested with.
7. Look at the menus: `-ShowScreen=map -Page=0` to `19`, and `-ShowScreen=locker` with each page. Look at levels 51, 59 and 94 for the falling wind, and 40, 60 and 80 for the king on low castles.

## What the numbers mean

`Tools/gm_drafts/recipes.json` has an `estimate` for each level: `wins` (win rate in 96 attempts), `without` (win rate with the technique's gadget removed) and `proof` (the shots of its best win). `measured` is empty until the real game has played the level.

On the first 25 levels the stand-in was 11 points off on average and 2 points too kind.

To replay a proof in the game, add a fifth number 0 to each shot (no bird power) and put `;` between shots:

```
Play/FlapSmash/Binaries/Win64/FlapSmash.exe -AutoPlay -Level=25 "-Plan=27,0.75,3,-5,0;38,0.95,2,-3,0"
```

`python Tools/draw_maps.py 26-100 --sheet 5` draws the maps with the real sprites. Run `python Tools/build_art.py` once before it.
