"""Designs new versions of levels that tuning could not bring into their win band, with the real game as the judge.

python Tools/redesign_levels.py 51 57 61 --drafts 10 --game Play
Every draft is played. The two closest to the band are tuned, and played again without the level's technique, which has to be harder.
The level that ships now is kept when no new version comes closer.
"""
import argparse, pathlib, random, re, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

import finish_levels as fl
import game_master as gm
import playtest
import remix_levels as rl
import techniques as tq


def rates(named, attempts, a):
    """Plays {name: (slot, level)} and returns {name: (win rate, shots of its best win)}."""
    exe = pathlib.Path(a.game) / "FlapSmash/Binaries/Win64/FlapSmash.exe"
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        jobs, names = [], []
        for i, (name, (slot, level)) in enumerate(named.items()):
            folder = pathlib.Path(tmp).resolve() / str(i)
            folder.mkdir()
            rl.write_json(folder / "level.json", level)
            for seed in range(1, playtest.SEEDS + 1):
                jobs.append((slot, "plain", *playtest.command(exe, slot, folder / "level.json", -(-attempts // playtest.SEEDS), seed, "plain", folder), 240))
                names.append(name)
        total = {}
        with ThreadPoolExecutor(a.jobs) as pool:
            for name, job, (_, _, wins, tries) in zip(names, jobs, pool.map(playtest.play, jobs)):
                w, t, won = total.get(name, (0, 0, []))
                text = job[2].read_text(encoding="utf8", errors="ignore") if job[2].exists() else ""
                won = won + [(-int(score), plan) for score, plan in re.findall(r"Attempt L\d+ WIN .*?score=(\d+) plan=(\S+)", text)]
                total[name] = (w + wins, t + tries, won)
    return {n: (w / t, [[float(x) if "." in x else int(x) for x in shot.split(",")[:4]] for shot in min(won)[1].strip(";").split(";")] if won else [])
            for n, (w, t, won) in total.items() if t}


def pick_egg(level, dice):
    """A free spot beside the way in, where birds pass but do not have to."""
    good = [(x, z) for gate in level["gates"] if gate["gapZ"] < 1300 for x in range(gate["x"] + 100, gate["x"] + 301, 50)
            for z in range(300, 1101, 50) if x > 900 and 80 <= abs(z - gate["gapZ"]) <= 260 and rl.egg_free(x, z, level)]
    return dict(zip("xz", dice.choice(sorted(good)))) if good else rl.place_egg(level, dice)[0]  # after a portal there is no such spot


def drafts(slot, seed, count, brief, catalog):
    found = []
    for n in range(count * 8):
        try:
            recipe = gm.ladder_recipe(slot, seed * 1000 + n, brief)
            egg = pick_egg(gm.build_level(recipe), random.Random(slot["slot"]))
            recipe = {**recipe, "egg": egg}
            level = gm.build_level(recipe)
        except ValueError:
            continue
        if not gm.problems(level, catalog):
            found.append((recipe, level))
        if len(found) == count:
            break
    return found


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("slots", nargs="+", type=int)
    p.add_argument("--seed", type=int, default=7101)
    p.add_argument("--drafts", type=int, default=10)
    p.add_argument("--rounds", type=int, default=4)
    p.add_argument("--attempts", type=int, default=48)
    p.add_argument("--jobs", type=int, default=14)
    p.add_argument("--game", default=str(playtest.GAME))
    a = p.parse_args(argv)
    if min(a.slots) < fl.FIRST:
        raise SystemExit(f"levels below {fl.FIRST} are finished and stay as they are")
    brief, catalog, plan, known = rl.read_json(gm.BRIEF_PATH), rl.read_json(rl.DATA / "Catalog.json"), gm.ladder_slots(), gm.load(gm.DRAFTS)
    made = {(s, i): d for s in a.slots for i, d in enumerate(drafts(plan[s], a.seed, a.drafts, brief, catalog))}
    print(f"{len(made)} drafts", flush=True)
    first = rates({k: (k[0], level) for k, (_, level) in made.items()}, 24, a)

    def middle(k):
        low, high = brief["steps"][made[k][0]["step"]]["winRate"]
        return abs(first[k][0] * 100 - (low + high) / 2)
    todo = {}
    for s in a.slots:
        for k in sorted((k for k in first if k[0] == s), key=middle)[:2]:
            todo[k] = made[k]
    best = {}
    for _ in range(a.rounds):
        played, again = rates({k: (k[0], level) for k, (_, level) in todo.items()}, a.attempts, a), {}
        for k, (rate, proof) in played.items():
            recipe, level = todo[k]
            miss = fl.outside(recipe, rate, brief)
            if k not in best or miss < best[k][0]:
                best[k] = (miss, {**recipe, "measured": round(rate * 100), "estimate": {"wins": round(rate * 100), "without": {}, "proof": proof}}, level)
            seen, turned, sentence = gm.judge_one(recipe, rate, brief, catalog)
            print(f"draft {k[1]}: {sentence}", flush=True)
            if turned:
                again[k] = (seen, turned)
        todo = again
        if not todo:
            break
    needs = {(k, t): (k[0], other) for k, (_, r, level) in best.items() for t in r["techniques"] for other in [tq.without(level, t)] if other}
    spare = rates(needs, a.attempts, a)  # these numbers come from the real game too, unlike the first designs
    new = {}
    for s in a.slots:
        old = fl.outside(known[str(s)], known[str(s)]["measured"] / 100, brief)
        mine = []
        for k, (miss, recipe, level) in best.items():
            if k[0] != s:
                continue
            without = {t: round(r * 100) for (key, t), (r, _) in spare.items() if key == k}
            recipe = {**recipe, "estimate": {**recipe["estimate"], "without": without}}
            skipped = max(without.values(), default=-1)
            print(f"level {s}: {recipe['measured']}%, {miss} outside, without its techniques {without} (now {known[str(s)]['measured']}%, {old} outside)")
            if skipped < recipe["measured"] and recipe["estimate"]["proof"]:
                mine.append((miss, skipped, k[1], recipe, level))
        if mine and min(mine, key=lambda b: b[:3])[0] < old:
            miss, _, _, recipe, level = min(mine, key=lambda b: b[:3])
            new[s] = (miss, recipe, level)
    gm.save(gm.DRAFTS, {**gm.load(gm.DRAFTS), **{str(s): r for s, (_, r, _) in new.items()}}, {r["file"]: level for _, r, level in new.values()})
    for _, recipe, level in new.values():
        rl.write_json(gm.SHIPPED / recipe["file"], level)
    print("New versions shipped: " + (", ".join(f"{s} ({n[1]['measured']}%)" for s, n in new.items()) or "none"))
    print("Kept as they were: " + (", ".join(str(s) for s in a.slots if s not in new) or "none"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
