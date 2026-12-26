"""Designs new versions of levels that tuning could not bring into their win band, plays them in the real game, and ships the best.

python Tools/redesign_levels.py 51 57 61 --seeds 7101 7102 7103 --game Play
The level that ships now is kept when no new version comes closer to its band.
"""
import argparse, json, pathlib, sys, tempfile
from concurrent.futures import ProcessPoolExecutor

import finish_levels as fl
import game_master as gm
import playtest
import remix_levels as rl


def draft(job):
    slot, seed, brief, catalog, drafts = job
    try:
        return slot["slot"], seed, gm.design_ladder(job)
    except (Exception, SystemExit) as e:  # one bad draft must not stop the others
        print(f"slot {slot['slot']}, seed {seed}: {e or type(e).__name__}", flush=True)
        return slot["slot"], seed, None


def play(folder, slots, attempts, game):
    out = pathlib.Path(folder) / "results.json"
    playtest.main([*map(str, slots), "--drafts", str(folder), "--attempts", str(attempts), "--limit", "240", "--game", game, "--out", str(out)])
    return {int(k): r["plain"] for k, r in json.loads(out.read_text(encoding="utf8")).items() if "plain" in r}


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("slots", nargs="+", type=int)
    p.add_argument("--seeds", nargs="+", type=int, required=True)
    p.add_argument("--rounds", type=int, default=3)
    p.add_argument("--attempts", type=int, default=48)
    p.add_argument("--jobs", type=int, default=8)
    p.add_argument("--game", default=str(playtest.GAME))
    a = p.parse_args(argv)
    if min(a.slots) < fl.FIRST:
        raise SystemExit(f"levels below {fl.FIRST} are finished and stay as they are")
    brief, catalog = rl.read_json(gm.BRIEF_PATH), rl.read_json(rl.DATA / "Catalog.json")
    plan = {s["slot"]: s for s in gm.ladder_slots()}
    known = gm.load(gm.DRAFTS)
    best = {s: (fl.outside(known[str(s)], known[str(s)]["measured"] / 100, brief), None, None) for s in a.slots}
    with ProcessPoolExecutor(a.jobs) as pool:
        made = list(pool.map(draft, [(plan[s], seed, brief, catalog, 6) for seed in a.seeds for s in a.slots]))
    for seed in a.seeds:
        ready = {s: d for s, n, d in made if n == seed and d and best[s][0]}
        if not ready:
            continue
        with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp, tempfile.TemporaryDirectory() as ship:
            gm.save(tmp, {str(s): r for s, (r, _) in ready.items()}, {r["file"]: level for r, level in ready.values()})
            left = fl.tune(list(ready), lambda w: play(tmp, w, a.attempts, a.game), tmp, ship, brief, catalog, a.rounds)
            tuned = gm.load(tmp)
            for s, miss in left.items():
                if miss is not None and miss < best[s][0]:
                    best[s] = (miss, tuned[str(s)], rl.read_json(pathlib.Path(ship) / tuned[str(s)]["file"]))
    new = {s: b for s, b in best.items() if b[1]}
    gm.save(gm.DRAFTS, {**gm.load(gm.DRAFTS), **{str(s): r for s, (_, r, _) in new.items()}}, {r["file"]: level for _, r, level in new.values()})
    for _, recipe, level in new.values():
        rl.write_json(gm.SHIPPED / recipe["file"], level)
    print("New versions shipped: " + ", ".join(f"{s} ({b[1]['measured']}%)" for s, b in new.items()))
    print("Still outside: " + (", ".join(f"{s} by {b[0]}" for s, b in best.items() if b[0]) or "none"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
