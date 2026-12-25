"""The game master: designs level drafts by difficulty step and tunes them from test-player win rates.

  python Tools/game_master.py design all
  python Tools/game_master.py design 12 --step hard --seed 3
  python Tools/game_master.py judge results.json
  python Tools/game_master.py report
Drafts go to Tools/gm_drafts. Only --ship writes into Content/Data/Levels.
"""
import argparse, pathlib, sys

import remix_levels as rl
import structures as st

BRIEF_PATH = rl.ROOT / "Tools/game_master_brief.json"
DRAFTS = rl.ROOT / "Tools/gm_drafts"
SHIPPED = rl.DATA / "Levels"
CANDIDATES = 12
# Which chapter introduces what; a step may add ideas up to its count from those already taught.
TAUGHT = {"Skyreach": ["rings", "pads"], "Frostfall": ["rings", "pads", "wind", "balloons"]}
ALL_IDEAS = ["rings", "pads", "wind", "balloons", "pistons", "barrels", "armored"]
BARREL_CHAPTERS = ("Foundry", "Starfall", "Eclipse")


def ideas_for(slot, rule, rng):
    ideas = list(slot.get("ideas", []))
    pool = [i for i in TAUGHT.get(slot["chapter"], ALL_IDEAS) if i not in ideas and i != "balloons"]
    wanted = rule["ideas"] - len([i for i in ideas if i not in ("king", "lowgravity")])
    return ideas + rng.sample(pool, min(max(wanted, 0), len(pool)))


def recipe_for(slot, number, step, seed, brief):
    """The stored knobs: everything needed to rebuild the level. Pure."""
    rule = brief["steps"][step]
    rng = rl.rng_for("gm", number, step, seed)
    ideas = ideas_for(slot, rule, rng)
    if "king" in ideas:
        names = ["throne"]
    else:
        budget = {"blocks": rule["blocks"], "buildings": rule["buildings"],
                  "need": ["balloons"] if "balloons" in ideas else []}
        names = st.compose(step, slot["world"], rng, budget)
    knobs = {"birds": max(rule["birds"], 5) if "king" in ideas else rule["birds"], "flaps": rule["flaps"],
             "gap": rule["gap"], "gates": rule["gates"], "piston": rule["piston"], "seconds": rule["pistonSeconds"], "armour": rule["armour"],
             "shelter": 0, "maxVillains": rule["villains"][1]}
    keep = {k: slot[k] for k in ("file", "name", "chapter", "world", "hint", "rewardId", "landscape")}
    return {**keep, "slot": number, "slotSeed": slot["seed"], "seed": seed, "step": step, "ideas": ideas,
            "archetypes": names, "knobs": knobs, "rounds": 0, "measured": None}


def arm(blocks, share):
    spots = [i for i, b in enumerate(blocks) if st.is_villain(b) and not b.get("float")]
    hard = set(spots[:round(share * len(spots))])
    return [{**b, "material": "armored" if i in hard else "target"} if i in spots else b for i, b in enumerate(blocks)]


def trim(blocks, limit, prefer_open):
    """Drops villains that carry nothing until at most `limit` remain. Balloon villains stay."""
    out = list(blocks)
    while sum(map(st.is_villain, out)) > limit:
        spare = [b for b in out if st.is_villain(b) and not b.get("float") and st.removable(out, b)]
        if not spare:
            break
        victim = max(spare, key=lambda b: ((st.shelter(out, b) == "open") == prefer_open, b["x"], b["z"]))
        out = [b for b in out if b is not victim]
    return out


def blocks_for(recipe):
    knobs = recipe["knobs"]
    rng = rl.rng_for("gm-build", recipe["slot"], recipe["step"], recipe["seed"])
    blocks, right = st.build(recipe["archetypes"], recipe["world"], recipe["step"], rng, knobs["shelter"] > 0)
    if right > st.SPAN.get(recipe["world"], st.DEFAULT_SPAN)[1] and "throne" not in recipe["archetypes"]:
        raise ValueError("buildings do not fit")
    if recipe["chapter"] not in BARREL_CHAPTERS:  # not taught yet: same shape, plain material
        blocks = [{**b, "material": rl.MATERIAL[recipe["world"]]} if b["material"] == "barrel" else b for b in blocks]
    limit = knobs["maxVillains"]
    if knobs["shelter"] < 0:
        limit = max(1, min(limit, sum(map(st.is_villain, blocks))) - 1)
    taught = "armored" in recipe["ideas"] or recipe["chapter"] in ("Starfall", "Eclipse")
    return arm(trim(blocks, limit, knobs["shelter"] >= 0), knobs["armour"] if taught else 0)


def course_for(recipe, rng):
    knobs = recipe["knobs"]
    out = rl.course({"ideas": recipe["ideas"], "gates": knobs["gates"]}, .5, rng)
    travel = knobs["piston"] if "pistons" in recipe["ideas"] else 0
    gates = [{**g, "gapSize": knobs["gap"] + (150 if i else 0), "travel": travel,
              "seconds": round(knobs["seconds"] + i, 1) if travel else 0} for i, g in enumerate(out["gates"])]
    return {**out, "gates": gates}


def build_level(recipe):
    """Recipe to level file contents. Same recipe, same level. Raises ValueError when there is no room."""
    world, seed = recipe["world"], recipe["slotSeed"]
    rng = rl.rng_for("gm-course", recipe["slot"], recipe["seed"])
    blocks = blocks_for(recipe)
    level = {"name": recipe["name"], "world": world, "hint": recipe["hint"], "chapter": recipe["chapter"],
             "look": rl.make_look(recipe["landscape"], world, seed), "birds": recipe["knobs"]["birds"],
             "flaps": recipe["knobs"]["flaps"], "rewardId": recipe["rewardId"], "slingX": 0, "slingZ": 310,
             **course_for(recipe, rng), "blocks": blocks, "decos": rl.make_decos(world, seed)}
    if "throne" in recipe["archetypes"]:
        level = {**level, "kingSpots": st.king_spots(blocks)}
    return {**level, "eggs": rl.place_egg(level, rng)}


def problems(level, catalog):
    return rl.validate_level(level, catalog) + st.stability_errors(level["blocks"])


def taste(recipe, level, brief, neighbours):
    """Higher is better: fits the step, varied skyline, unlike its neighbours, has a weakness."""
    rule, blocks = brief["steps"][recipe["step"]], level["blocks"]
    low, high = rule["blocks"]
    villains = [b for b in blocks if st.is_villain(b)]
    covered = sum(st.shelter(blocks, v) != "open" for v in villains) / max(len(villains), 1)
    tops = [max(rl.box(b)[3] for b in blocks if abs(b["x"] - x) < 200) for x in {b["x"] for b in blocks}]
    score = -3 * max(low - len(blocks), 0, len(blocks) - high) - 20 * abs(covered - rule["shelter"])
    score -= 6 * max(rule["villains"][0] - len(villains), 0)
    score += (max(tops) - min(tops)) / 60
    score -= sum(8 * len(set(recipe["archetypes"]) & set(n["archetypes"])) for n in neighbours)
    if "barrels" in recipe["ideas"] and not any(b["material"] == "barrel" for b in blocks):
        score -= 100
    return score + (10 if st.weaknesses(blocks) else -50)


def design_slot(slot, number, step, seed, brief, catalog, neighbours=()):
    """The best of several valid candidates. Returns (recipe, level)."""
    found = []
    for n in range(CANDIDATES * 5):
        recipe = recipe_for(slot, number, step, seed * 1000 + n, brief)
        try:
            level = build_level(recipe)
        except ValueError:
            continue
        if not problems(level, catalog):
            found.append((taste(recipe, level, brief, neighbours), -n, recipe, level))
        if len(found) == CANDIDATES:
            break
    if not found:
        raise SystemExit(f"slot {number}: no valid {step} design; try another --seed")
    return max(found, key=lambda f: f[:2])[2:]


# ---- files ----

def load(out_dir):
    path = pathlib.Path(out_dir) / "recipes.json"
    return rl.read_json(path)["recipes"] if path.exists() else {}


def save(out_dir, recipes, levels):
    out = pathlib.Path(out_dir)
    out.mkdir(parents=True, exist_ok=True)
    for file, level in levels.items():
        rl.write_json(out / file, level)
    ordered = {k: recipes[k] for k in sorted(recipes, key=int)}
    rl.write_json(out / "recipes.json", {"recipes": ordered})


def design(args, plan, brief, catalog):
    slots = {int(r["file"][:2]): r for r in plan["levels"]}
    wanted = [n for n, r in slots.items() if "base" not in r] if args.slot == "all" else [int(args.slot)]
    recipes, levels = {} if args.slot == "all" else load(args.out_dir), {}
    for n in wanted:
        if n not in slots or "base" in slots[n]:
            raise SystemExit(f"slot {n} is hand made or missing; it stays")
        step = args.step or brief["slots"][str(n)]["step"]
        seed = args.seed if args.seed is not None else slots[n]["seed"]
        near = [recipes[str(m)] for m in (n - 3, n - 2, n - 1, n + 1) if str(m) in recipes]
        recipe, level = design_slot(slots[n], n, step, seed, brief, catalog, near)
        recipes, levels = {**recipes, str(n): recipe}, {**levels, recipe["file"]: level}
    save(args.out_dir, recipes, levels)
    if args.ship:
        for file, level in levels.items():
            rl.write_json(SHIPPED / file, level)
    print(f"designed {len(levels)} level(s) into {args.out_dir}" + (" and shipped them" if args.ship else ""))


# ---- judging ----

def changes(knobs, easier):
    """Candidate knob turns, in the order they are tried. Yields (knob, new value, words)."""
    sign = 1 if easier else -1
    turns = [("shelter", max(-1, min(1, knobs["shelter"] - sign)), "less sheltered villains" if easier else "more sheltered villains"),
             ("gap", max(270, min(600, knobs["gap"] + 40 * sign)), "a wider gap" if easier else "a tighter gap"),
             ("birds", max(2, min(6, knobs["birds"] + sign)), "one more bird" if easier else "one bird fewer"),
             ("armour", round(max(0, min(1, knobs["armour"] - .25 * sign)), 2), "less armour" if easier else "more armour")]
    return [t for t in turns if t[1] != knobs[t[0]]]


def judge_one(recipe, rate, brief, catalog):
    """Returns (new recipe, new level or None, one plain sentence). Pure."""
    low, high = brief["steps"][recipe["step"]]["winRate"]
    percent = round(rate * 100)
    seen = {**recipe, "measured": percent}
    head = f"Slot {recipe['slot']}: {percent}% against {low}-{high}%"
    if low <= percent <= high:
        return seen, None, head + " is in band, so nothing changed."
    easier = percent < low
    wanted = 2 if max(low - percent, percent - high) > 15 else 1
    turns = changes(recipe["knobs"], easier)
    start = recipe["rounds"] % max(len(turns), 1)
    current, level, done = seen, build_level(seen), []
    for knob, value, words in turns[start:] + turns[:start]:
        trial = {**current, "knobs": {**current["knobs"], knob: value}}
        try:
            built = build_level(trial)
        except ValueError:
            continue
        if built == level or problems(built, catalog):
            continue
        current, level, done = trial, built, done + [words]
        if len(done) == wanted:
            break
    if not done:
        return seen, None, head + ", but no knob can move further; redesign with another --seed."
    why = "too hard" if easier else "too easy"
    return {**current, "rounds": recipe["rounds"] + 1}, level, f"{head} is {why}, so it now has {' and '.join(done)}."


def judge(args, brief, catalog):
    results, recipes, levels = rl.read_json(args.results), load(args.out_dir), {}
    for key in sorted(results, key=int):
        rate = results[key].get(brief["judgeOn"])
        if key not in recipes:
            print(f"Slot {key}: no draft here, so it was skipped.")
            continue
        if not isinstance(rate, (int, float)) or not 0 <= rate <= 1:
            raise SystemExit(f"slot {key}: '{brief['judgeOn']}' must be a win rate from 0 to 1")
        recipe, level, sentence = judge_one(recipes[key], rate, brief, catalog)
        recipes = {**recipes, key: recipe}
        if level:
            levels = {**levels, recipe["file"]: level}
        print(sentence)
    save(args.out_dir, recipes, levels)


def report(args, plan, brief):
    recipes = load(args.out_dir)
    print(f"{'#':3}{'name':22}{'step':8}{'archetypes':32}{'blocks':7}{'score':7}{'villains':9}{'birds':6}{'band':8}last")
    for slot in plan["levels"]:
        n = int(slot["file"][:2])
        recipe = recipes.get(str(n))
        if recipe:
            level = rl.read_json(pathlib.Path(args.out_dir) / recipe["file"])
            step, names = recipe["step"], "+".join(recipe["archetypes"])
        else:
            level = rl.read_json(SHIPPED / slot["file"])
            step, names = brief["slots"][str(n)]["step"], "hand made" if "base" in slot else "not designed"
        blocks = level["blocks"]
        villains = sum(st.is_villain(b) or b["material"] == "king" for b in blocks)
        band = "-".join(map(str, brief["steps"][step]["winRate"]))
        last = f"{recipe['measured']}%" if recipe and recipe["measured"] is not None else "-"
        print(f"{n:<3}{slot['name']:22}{step:8}{names:32}{len(blocks):<7}{st.complexity_score(blocks):<7}"
              f"{villains:<9}{level.get('birds', 3):<6}{band:8}{last}")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    common = argparse.ArgumentParser(add_help=False)
    common.add_argument("--out-dir", default=str(DRAFTS))
    sub = parser.add_subparsers(dest="cmd", required=True)
    make = sub.add_parser("design", parents=[common])
    make.add_argument("slot")
    make.add_argument("--step", choices=st.STEPS)
    make.add_argument("--seed", type=int)
    make.add_argument("--ship", action="store_true")
    sub.add_parser("judge", parents=[common]).add_argument("results")
    sub.add_parser("report", parents=[common])
    args = parser.parse_args(argv)
    if pathlib.Path(args.out_dir).resolve() == SHIPPED.resolve():
        raise SystemExit("drafts must not go in the shipped folder; use --ship")
    plan, brief = rl.read_json(rl.PLAN_PATH), rl.read_json(BRIEF_PATH)
    catalog = rl.read_json(rl.DATA / "Catalog.json")
    if args.cmd == "design":
        design(args, plan, brief, catalog)
    elif args.cmd == "judge":
        judge(args, brief, catalog)
    else:
        report(args, plan, brief)
    return 0


if __name__ == "__main__":
    sys.exit(main())
