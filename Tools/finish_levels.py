"""Plays levels in the real game, turns the ones outside their win band, plays those again, and ships the best version of each.

python Tools/finish_levels.py 26-50                     # on the PC, once Play holds the new build
python Tools/finish_levels.py 26-100 --rounds 4 --attempts 48
It saves after every round, so it can be stopped and started again. Levels that never reach their band are listed at the end.
"""
import argparse, json, pathlib, sys, tempfile

import game_master as gm
import playtest
import remix_levels as rl

FIRST = 26  # the levels before this one were tuned long ago and are not to change


def outside(recipe, rate, brief):
    """How many points the rate is outside the level's band."""
    low, high = brief["steps"][recipe["step"]]["winRate"]
    percent = round(rate * 100)
    return max(low - percent, percent - high, 0)


def tune(slots, measure, out_dir, ship_dir, brief, catalog, rounds):
    """`measure` plays the drafts of these slots and returns {slot: win rate}. Returns {slot: points still outside the band}."""
    best, todo = {}, list(slots)
    for n in range(rounds):
        rates = measure(todo)
        recipes, again = gm.load(out_dir), {}
        for slot in todo:
            recipe = recipes[str(slot)]
            if slot not in rates:
                print(f"Slot {slot}: the game played no attempt, so it is unchanged.")
                continue
            miss = outside(recipe, rates[slot], brief)
            seen, turned, sentence = gm.judge_one(recipe, rates[slot], brief, catalog)
            print(sentence, flush=True)
            if slot not in best or miss < best[slot][0]:
                played = {**recipe, "measured": round(rates[slot] * 100)}
                best[slot] = (miss, played, gm.build_level(played))
            if turned:
                again[slot] = (seen, turned)
        keep = {**{s: b[1:] for s, b in best.items()}, **(again if n + 1 < rounds else {})}
        gm.save(out_dir, {**recipes, **{str(s): r for s, (r, _) in keep.items()}}, {r["file"]: level for r, level in keep.values()})
        todo = sorted(again)
        if not todo:
            break
    # The best version that was really played goes in the game.
    gm.save(out_dir, {**gm.load(out_dir), **{str(s): r for s, (_, r, _) in best.items()}}, {r["file"]: level for _, r, level in best.values()})
    for _, recipe, level in best.values():
        rl.write_json(pathlib.Path(ship_dir) / recipe["file"], level)
    return {s: best[s][0] if s in best else None for s in slots}


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("slots", nargs="+", help="numbers or ranges such as 26-50")
    p.add_argument("--rounds", type=int, default=3)
    p.add_argument("--attempts", type=int, default=48)
    p.add_argument("--limit", type=int, default=240, help="seconds before one run of the game is stopped")
    p.add_argument("--game", default=str(playtest.GAME))
    a = p.parse_args(argv)
    slots = [n for s in a.slots for n in playtest.numbers(s)]
    if min(slots) < FIRST:
        raise SystemExit(f"levels below {FIRST} are finished and stay as they are")
    known = gm.load(gm.DRAFTS)
    if any(str(n) not in known for n in slots):
        raise SystemExit(f"no Game Master draft for {[n for n in slots if str(n) not in known]}")

    def measure(wanted):
        with tempfile.TemporaryDirectory() as tmp:
            out = pathlib.Path(tmp) / "results.json"
            playtest.main([*map(str, wanted), "--attempts", str(a.attempts), "--limit", str(a.limit), "--game", a.game, "--out", str(out)])
            return {int(k): r["plain"] for k, r in json.loads(out.read_text(encoding="utf8")).items() if "plain" in r}

    left = tune(slots, measure, gm.DRAFTS, gm.SHIPPED, rl.read_json(gm.BRIEF_PATH), rl.read_json(rl.DATA / "Catalog.json"), a.rounds)
    unplayed, off = [s for s, m in left.items() if m is None], {s: m for s, m in left.items() if m}
    print(f"{len(left) - len(off) - len(unplayed)} of {len(left)} levels are in their band and shipped.")
    if off:
        print("Shipped in their best version, but still outside: " + ", ".join(f"level {s} by {m} points" for s, m in off.items()))
    if unplayed:
        print(f"Not played: {unplayed}")
    return int(bool(off or unplayed))


if __name__ == "__main__":
    sys.exit(main())
