"""The game master: designs level drafts by difficulty step and tunes them from test-player win rates.

  python Tools/game_master.py design all
  python Tools/game_master.py design 12 --step hard --seed 3
  python Tools/game_master.py judge results.json
  python Tools/game_master.py ladder all                 # levels 26 and up, from Tools/ladder.json (needs pymunk)
  python Tools/game_master.py ladder 41 --seed 3
  python Tools/game_master.py report
Drafts go to Tools/gm_drafts. Only --ship writes into Content/Data/Levels.
"""
import argparse, multiprocessing, pathlib, sys

import remix_levels as rl
import structures as st
import techniques as tq

BRIEF_PATH = rl.ROOT / "Tools/game_master_brief.json"
LADDER_PATH = rl.ROOT / "Tools/ladder.json"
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


def ladder_slots():
    """Every level of the technique ladder by number, each with its chapter."""
    chapters = rl.read_json(LADDER_PATH)["chapters"]
    return {lv["slot"]: {**lv, "chapter": c["name"], "file": rl.file_of(lv["slot"], lv["name"])} for c in chapters for lv in c["levels"]}


def ladder_recipe(slot, seed, brief):
    """The knobs of a technique level. A limit takes flaps or birds away. Pure."""
    rule, techniques, king = brief["steps"][slot["step"]], slot["techniques"], "king" in slot["techniques"]
    birds = (4 if king else 2) if "marksman" in techniques else (6 if "feather" in techniques else 5) if king else rule["birds"]
    flaps = 1 if "feather" in techniques else rule["flaps"] + (king or "downdraft" in techniques and not {"bounce", "fuse"} & set(techniques))
    crowd = len([t for t in techniques if t != "king"]) - 1 + 2 * ("marksman" in techniques)  # more to do on the way, fewer to beat
    # Drafts differ a little in strictness, so that one of them lands in the band.
    dice = rl.rng_for("ladder-knobs", slot["slot"], seed)
    birds = max(birds - dice.choice((0, 0, 1)), 4 if king else 2)
    knobs = {"birds": birds, "flaps": flaps, "gap": rule["gap"] + dice.choice((-60, -30, 0, 0, 30)) + 50 * king + 40 * (king and "feather" in techniques),
             "gates": rule["gates"], "piston": rule["piston"], "seconds": rule["pistonSeconds"],
             "armour": max(rule["armour"], .25) if "armored" in slot["ideas"] else 0, "shelter": 0,
             "maxVillains": max(3, rule["villains"][1] - crowd)}
    keep = {k: slot[k] for k in ("file", "name", "chapter", "world", "hint", "rewardId", "landscape", "slot", "step", "techniques", "ideas")}
    recipe = {**keep, "slotSeed": slot["seed"], "seed": seed, "knobs": knobs, "rounds": 0, "measured": None}
    if king:
        return {**recipe, "archetypes": ["court"]}
    rng = rl.rng_for("ladder", slot["slot"], seed)
    way_in, reach = tq.course(recipe, rl.rng_for("ladder-course", slot["slot"], seed))
    start = tq.castle_start(slot["world"], reach, "portals" in way_in)
    return {**recipe, "archetypes": tq.compose(recipe, rng, start, rule)}


def build_ladder_level(recipe):
    """Like build_level, for a level built around techniques. Same recipe, same level."""
    knobs, world, seed = recipe["knobs"], recipe["world"], recipe["slotSeed"]
    way_in, reach = tq.course(recipe, rl.rng_for("ladder-course", recipe["slot"], recipe["seed"]))
    rng, start = rl.rng_for("ladder-build", recipe["slot"], recipe["seed"]), tq.castle_start(world, reach, "portals" in way_in)
    spots = {}
    if "king" in recipe["techniques"]:
        blocks, width, places = tq.court(start, rl.MATERIAL[world], recipe["step"], rng, recipe["techniques"])
        right, spots = start + width, {"kingSpots": places}
    else:
        blocks, right = tq.lay(recipe["archetypes"], world, recipe["step"], rng, start, knobs["shelter"] > 0)
    if right > tq.RIGHT_LIMIT:
        raise ValueError("the castle does not fit")
    limit = knobs["maxVillains"]
    if knobs["shelter"] < 0:
        limit = max(1, min(limit, sum(map(st.is_villain, blocks))) - 1)
    own = [tq.TARGET[t] for t in recipe["techniques"] if t in tq.TARGET]
    if own and len(recipe["techniques"]) > 1 and st.level_of(recipe["step"]) >= 3 and "king" not in recipe["techniques"]:
        # The villains stand where the technique works. Anything past that castle is there to be wrecked.
        edge = tq.lay(own[:1], world, recipe["step"], rl.rng_for("ladder-build", recipe["slot"], recipe["seed"]), start)[1]
        blocks = [b for b in blocks if not (st.is_villain(b) and b["x"] > edge and st.removable(blocks, b))]
    blocks = arm(trim(blocks, limit, knobs["shelter"] >= 0), knobs["armour"])
    look = rl.make_look(recipe["landscape"], world, seed)
    if world == "meadow":  # its trees run out of the top of the painting, which the wide view of these levels would show
        look = {**look, "midScale": max(look["midScale"], 1.15), "midLift": max(look["midLift"], 0)}
    level = {"name": recipe["name"], "world": world, "hint": recipe["hint"], "chapter": recipe["chapter"],
             "look": look, "birds": knobs["birds"], "flaps": knobs["flaps"],
             "rewardId": recipe["rewardId"], "slingX": 0, "slingZ": 310, **way_in, "blocks": blocks,
             "decos": rl.make_decos(world, seed), **spots}
    return {**level, "eggs": [recipe["egg"]] if "egg" in recipe else rl.place_egg(level, rng)}


def arm(blocks, share):
    spots = [i for i, b in enumerate(blocks) if st.is_villain(b) and not b.get("float")]
    hard = set(spots[:round(share * len(spots))])
    return [{**b, "material": "armored" if i in hard or b["material"] == "armored" else "target"} if i in spots else b for i, b in enumerate(blocks)]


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
    if "techniques" in recipe:
        return build_ladder_level(recipe)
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
    return rl.validate_level(level, catalog) + st.stability_errors(level["blocks"]) + view_errors(level) + tq.exit_errors(level)


def view_errors(level):
    """Villains must stand where the view was tested to keep them clear of every button."""
    seen = [b for b in level["blocks"] if st.is_villain(b) or b["material"] == "king"]
    high = any(rl.box(b, b.get("float", 0))[3] > tq.TOP_LIMIT for b in seen)
    wide = any(rl.box(b)[1] > tq.RIGHT_LIMIT for b in level["blocks"])
    return ["a villain stands too high for the view"] * high + ["the castle runs out of the view"] * wide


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


# ---- the ladder ----

QUICK, TUNE, SURE = 24, 48, 96  # attempts by the stand-in test player: to pick a design, to tune it, and to report on it


def pick_egg(level, dice):
    """A spot some birds really fly through, but most do not, clear of everything solid."""
    import standin
    flown = {}
    for n in range(40):
        game = standin.Game(level, n)
        game.path = []
        game.fly(standin.sloppy_shots(level, dice)[0])
        seen = {(x // 100 * 100 + 50, z // 100 * 100 + 50) for x, z in game.path if 900 < x < 3200 and 250 < z < 1150}
        for spot in seen:
            flown[spot] = flown.get(spot, 0) + 1
    good = [s for s, times in flown.items() if 3 <= times <= 12 and rl.egg_free(*s, level)]
    return dict(zip("xz", dice.choice(sorted(good)))) if good else None


def design_ladder(job):
    """Designs one technique level: many drafts, each played by the stand-in, then knob turns until it is in its band."""
    import random, standin
    slot, seed, brief, catalog, drafts = job
    rule = brief["steps"][slot["step"]]
    low, high = rule["winRate"]
    aim, found = (low + high) / 200, []
    for n in range(drafts * 6):
        try:
            recipe = ladder_recipe(slot, seed * 1000 + n, brief)
            level = build_level(recipe)
        except ValueError:
            continue
        if problems(level, catalog):
            continue
        rate = standin.rate_job((level, 1, QUICK))[0] / QUICK
        close = abs(rate - aim) < .3  # only then is it worth asking whether the technique is needed
        needs = [standin.rate_job((other, 1, QUICK))[0] / QUICK for t in slot["techniques"] * close for other in [tq.without(level, t)] if other]
        spare = sum(max(0, r - rate * .5) for r in needs)  # how well a player does who skips the technique
        found.append((-abs(rate - aim) * 100 - 60 * spare + taste(recipe, level, brief, ()) / 8, -n, recipe, level))
        if len(found) == drafts:
            break
    if not found:
        raise ValueError(f"no valid design; try another --seed")
    best = None
    for *_, recipe, level in sorted(found, key=lambda f: f[:2], reverse=True)[:4]:
        for _ in range(7):
            rate = round(100 * standin.rate_job((level, 2, TUNE))[0] / TUNE)
            miss = max(low + 3 - rate, 0, rate - high + 3)  # a little inside the band, as every rate is a sample
            if best is None or miss < best[0]:
                best = (miss, recipe, level)
            turned, changed, _ = judge_one({**recipe, "measured": None}, rate / 100, brief, catalog) if miss else (None, None, "")
            if changed is None:
                break
            recipe, level = {**turned, "measured": None}, changed
        if best[0] == 0:
            break
    _, recipe, level = best
    dice = random.Random(slot["slot"])
    egg = pick_egg(level, dice)
    if egg:
        recipe = {**recipe, "egg": egg}
        level = build_level(recipe)
    return prove(recipe, level)


def prove(recipe, level):
    """Plays the finished level and notes what happened: how often the stand-in wins, the best win, and the rate without each technique."""
    import standin
    wins, best = standin.rate_job((level, 3, SURE))
    skipped = {}
    for t in recipe["techniques"]:
        other = tq.without(level, t)
        if other:
            skipped[t] = round(100 * standin.rate_job((other, 3, TUNE))[0] / TUNE)
    estimate = {"wins": round(100 * wins / SURE), "without": skipped, "proof": best}
    return {**recipe, "estimate": estimate}, level


def try_ladder(job):
    try:
        return design_ladder(job)
    except (Exception, SystemExit) as e:  # one bad level must not stop the others
        return f"slot {job[0]['slot']}: {e or type(e).__name__}", None


def ladder(args, brief, catalog):
    slots = ladder_slots()
    wanted = sorted(slots) if args.slot == "all" else [int(n) for n in args.slot.split(",")]
    if any(n not in slots for n in wanted):
        raise SystemExit(f"the ladder has levels {min(slots)} to {max(slots)}")
    jobs = [(slots[n], args.seed if args.seed is not None else slots[n]["seed"], brief, catalog, args.drafts) for n in wanted]
    recipes, levels = load(args.out_dir), {}
    with multiprocessing.Pool() as pool:
        for recipe, level in pool.imap_unordered(try_ladder, jobs, chunksize=1):
            if level is None:
                print(recipe, flush=True)
                continue
            recipes, levels = {**recipes, str(recipe["slot"]): recipe}, {**levels, recipe["file"]: level}
            save(args.out_dir, recipes, {recipe["file"]: level})
            print(ladder_line(recipe, level, brief), flush=True)
    if args.ship:
        for file, level in levels.items():
            rl.write_json(SHIPPED / file, level)


def ladder_line(recipe, level, brief):
    low, high = brief["steps"][recipe["step"]]["winRate"]
    e = recipe["estimate"]
    mark = " " if low <= e["wins"] <= high else "*"
    skipped = " ".join(f"{k}:{v}%" for k, v in e["without"].items())
    return (f"{recipe['slot']:<4}{recipe['name']:24}{recipe['step']:8}{low}-{high}%{mark}{e['wins']:>4}%  "
            f"{'+'.join(recipe['techniques']):40}{'+'.join(recipe['archetypes']):34}{len(level['blocks']):<4}without {skipped}")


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
    slots = {rl.number_of(r["file"]): r for r in plan["levels"]}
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
    if "marksman" in recipe.get("techniques", ()):  # the number of birds is the point of these levels
        turns = [t for t in turns if t[0] != "birds"]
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
    print(f"{'#':4}{'name':25}{'step':8}{'archetypes':32}{'blocks':7}{'score':7}{'villains':9}{'birds':6}{'band':8}last")
    for slot in plan["levels"] + list(ladder_slots().values()):
        n = rl.number_of(slot["file"])
        recipe = recipes.get(str(n))
        if recipe:
            level = rl.read_json(pathlib.Path(args.out_dir) / recipe["file"])
            step, names = recipe["step"], "+".join(recipe["archetypes"])
        elif "techniques" in slot:
            print(f"{n:<4}{slot['name']:25}{slot['step']:8}not designed")
            continue
        else:
            level = rl.read_json(SHIPPED / slot["file"])
            step, names = brief["slots"][str(n)]["step"], "hand made" if "base" in slot else "not designed"
        blocks = level["blocks"]
        villains = sum(st.is_villain(b) or b["material"] == "king" for b in blocks)
        band = "-".join(map(str, brief["steps"][step]["winRate"]))
        last = "-" if not recipe else f"{recipe['measured']}%" if recipe["measured"] is not None else f"~{recipe['estimate']['wins']}% (stand-in)" if "estimate" in recipe else "-"
        print(f"{n:<4}{slot['name']:25}{step:8}{names:32}{len(blocks):<7}{st.complexity_score(blocks):<7}"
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
    climb = sub.add_parser("ladder", parents=[common])
    climb.add_argument("slot", help="a number, several split by commas, or all")
    climb.add_argument("--seed", type=int)
    climb.add_argument("--drafts", type=int, default=8)
    climb.add_argument("--ship", action="store_true")
    sub.add_parser("judge", parents=[common]).add_argument("results")
    sub.add_parser("report", parents=[common])
    args = parser.parse_args(argv)
    if pathlib.Path(args.out_dir).resolve() == SHIPPED.resolve():
        raise SystemExit("drafts must not go in the shipped folder; use --ship")
    plan, brief = rl.read_json(rl.PLAN_PATH), rl.read_json(BRIEF_PATH)
    catalog = rl.read_json(rl.DATA / "Catalog.json")
    if args.cmd == "design":
        design(args, plan, brief, catalog)
    elif args.cmd == "ladder":
        ladder(args, brief, catalog)
    elif args.cmd == "judge":
        judge(args, brief, catalog)
    else:
        report(args, plan, brief)
    return 0


if __name__ == "__main__":
    sys.exit(main())
