"""Builds levels 1 to 25 from Tools/levels_plan.json and remixes their complexity and landscape.

  python Tools/remix_levels.py build
  python Tools/remix_levels.py remix 07 --complexity 0.7 --landscape dusk --seed 9 [--out file]
  python Tools/remix_levels.py tune 07 +0.1
  python Tools/remix_levels.py check
  python Tools/remix_levels.py random --count 5 --seed 1 --out-dir some/folder
"""
import argparse, colorsys, json, math, pathlib, random, re, sys, zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
DATA = ROOT / "Content/Data"
PLAN_PATH = ROOT / "Tools/levels_plan.json"
MATERIAL = {"meadow": "wood", "frost": "ice", "foundry": "metal", "cosmos": "marble"}
PIPE_TOP, PILLAR_HALF = 2400, 75
CONTRAST_FLOOR = 0.12
TEXT = re.compile(r"[A-Za-z0-9 !?'+]+")

# name: hue, saturation, sky, mid, ground, air, glow, dust, shade, rays
# The paintings carry the colour. A look only leans it, so hues stay within 30 degrees and the light and shade stay true.
_L = {
    "morning":   (0, 1.00, "FFFFFF", "FFFFFF", "FFFFFF", "petals", "FFF0A8", "FFFFFF", "04241F", .16),
    "dawn":      (-8, 1.03, "FFDCE4", "F6D0DC", "F0E0D8", "petals", "FFC8B0", "FFE4EC", "2A1030", .18),
    "noon":      (3, 1.12, "F0FFFF", "E8FFF0", "FAFFE8", "petals", "FFFFD0", "FFFFFF", "033028", .22),
    "golden":    (-4, 1.06, "FFF0C0", "FFE4A8", "FFECC0", "petals", "FFD060", "FFE8B0", "301800", .26),
    "dusk":      (14, 0.97, "E8C8F0", "D0B0E8", "E0C8D8", "stars", "FFA0C0", "D8C0F0", "1A0830", .12),
    "night":     (8, 0.88, "98A8E0", "90A0D8", "A0B0D0", "stars", "B0C8FF", "A8B8F0", "02041A", .05),
    "storm":     (2, 0.73, "B0BCC8", "A0ACBC", "B0B8C0", "snow", "D0E0FF", "C0C8D8", "0A1018", .03),
    "aurora":    (-20, 1.12, "C8FFE8", "B0F0E8", "D0F0FF", "stars", "70FFC0", "C0FFF0", "042030", .14),
    "blizzard":  (0, 0.76, "F8FBFF", "E8F0FF", "F0F8FF", "snow", "E8F8FF", "FFFFFF", "203050", .08),
    "toxic":     (-26, 1.09, "E0FFB0", "D0F8A0", "D8F0B0", "embers", "B0FF40", "D0FF90", "102000", .10),
    "inferno":   (6, 1.15, "FFC0A0", "F8A890", "F0B8A8", "embers", "FF6020", "FFB080", "200400", .11),
    "nebula":    (18, 1.18, "F0C0FF", "D8B0FF", "D0C0FF", "stars", "FF80FF", "E0B0FF", "10002A", .13),
    "eclipse":   (18, 1.15, "FFD8E0", "F0C8E0", "F0D0E0", "embers", "FF5030", "B090A0", "0C0008", .20),
    "glacier":   (-12, 1.06, "D0F8FF", "C0ECFF", "E0FAFF", "snow", "90F0FF", "E0FFFF", "04283A", .15),
    "orchid":    (24, 1.03, "FFD8F8", "F0C8F0", "F8E0F0", "petals", "FFB0F0", "FFE0F8", "280828", .17),
    "lagoon":    (-23, 1.00, "C0F8F0", "A8E8E0", "C8F0E0", "petals", "80FFE0", "D0FFF0", "002828", .19),
    "copper":    (-14, 0.94, "FFD8B8", "F0C8A8", "F0D0B8", "embers", "FFB060", "F0C8A0", "281004", .09),
    "midnight":  (-8, 1.00, "90A0C8", "9098C0", "9CA8C8", "snow", "80A0FF", "98A8E0", "000210", .04),
    "rosefire":  (-17, 1.12, "FFC0D8", "F0B0D0", "F8C8D8", "embers", "FF60A0", "FFB8D0", "240018", .12),
    "starlit":   (0, 1.00, "FFFFFF", "FFFFFF", "FFFFFF", "stars", "8BF5D0", "8C8AD8", "04061A", .06),
    "verdigris": (-28, 0.91, "C8F0D8", "B8E0C8", "C8E8D0", "embers", "60E0B0", "A0D8C0", "041C14", .07),
    "bloodmoon": (27, 0.94, "D09898", "C09098", "C8A0A0", "stars", "FF3030", "C89090", "180000", .21),
    "void":      (24, 1.15, "F0D8FF", "E8D0FF", "E0D0F0", "stars", "C0A0FF", "9890C0", "000008", .02),
    "solstice":  (21, 1.09, "FFF8C8", "F0E8B8", "F8F0D0", "snow", "FFF080", "FFF8D0", "241C00", .28),
    "corona":    (29, 1.12, "F0E8FF", "E8E0FF", "E8E0F0", "embers", "FFD040", "D0B0E0", "080018", .24),
}
_KEYS = ("hue", "saturation", "skyTint", "midTint", "groundTint", "air", "glow", "dust", "shade", "rayStrength")
LANDSCAPES = {name: dict(zip(_KEYS, v)) for name, v in _L.items()}


def read_json(path):
    return json.loads(pathlib.Path(path).read_text(encoding="utf-8-sig"))


def write_json(path, data):
    pathlib.Path(path).write_text(json.dumps(data, indent="\t") + "\n", encoding="utf-8", newline="\n")


def number_of(file):
    """The level number a file name starts with: 7 for 07-balloon-hollow.json, 100 for 100-the-last-sunrise.json."""
    return int(file.split("-")[0])


def file_of(number, name):
    return f"{number:02}-{re.sub('[^a-z0-9]+', '-', name.lower()).strip('-')}.json"


def rng_for(*parts):
    return random.Random(zlib.crc32("|".join(map(str, parts)).encode()))


def _palette_tools():
    """Loads palette.py's colour maths without running its main()."""
    source = (ROOT / "Tools/palette.py").read_text(encoding="utf-8").rstrip()
    space = {"__file__": str(ROOT / "Tools/palette.py")}
    exec(source[: source.rindex("main()")], space)
    return space


PAL = _palette_tools()


def linear(rgb):
    return [c / 12.92 if c <= .04045 else ((c + .055) / 1.055) ** 2.4 for c in rgb]


def unhex(text):
    return [int(text[i:i + 2], 16) / 255 for i in (0, 2, 4)]


def repaint(colour, look, tint):
    """Approximates the game: YIQ hue turn keeping luma, then saturation, then the tint."""
    y, i, q = colorsys.rgb_to_yiq(*unhex(colour))
    a, s = math.radians(look["hue"]), look["saturation"]
    i, q = (i * math.cos(a) - q * math.sin(a)) * s, (i * math.sin(a) + q * math.cos(a)) * s
    return [min(max(c, 0), 1) * t for c, t in zip(colorsys.yiq_to_rgb(y, i, q), unhex(tint))]


def contrast(world, look):
    """Smallest OKLab distance from bird or villain to a background layer, over all kinds of vision."""
    palettes = read_json(DATA / "Palettes.json")
    layers = [repaint(palettes[world][k], look, look[t]) for k, t in (("sky", "skyTint"), ("far", "skyTint"), ("mid", "midTint"))]
    worst = 9.0
    for matrix in PAL["CVD"].values():
        seen = lambda rgb: PAL["to_lab"](PAL["mul"](matrix, linear(rgb)))
        for role in ("bird", "target"):
            actor = seen(unhex(palettes["shared"][role]))
            worst = min(worst, *(math.dist(actor, seen(layer)) for layer in layers))
    return worst


def soften(look):
    """One step back towards the plain painting."""
    tints = {k: "".join("%02X" % round(255 - (255 - int(look[k][i:i + 2], 16)) * .75) for i in (0, 2, 4))
             for k in ("skyTint", "midTint", "groundTint")}
    return {**look, **tints, "hue": round(look["hue"] * .75), "saturation": round(1 + (look["saturation"] - 1) * .75, 3)}


def make_look(landscape, world, seed):
    rng = rng_for("look", landscape, seed)
    look = {**LANDSCAPES[landscape], "bFlip": rng.random() < .5, "skyShift": rng.randrange(-900, 901, 50),
            "midShift": rng.randrange(-900, 901, 50), "midLift": rng.randrange(-150, 251, 25),
            "midScale": round(rng.uniform(.85, 1.35), 2)}
    for _ in range(16):
        if contrast(world, look) >= CONTRAST_FLOOR:
            break
        look = soften(look)
    return look


def make_decos(world, seed):
    rng = rng_for("deco", world, seed)

    def deco(kind, x, z, height, layer):
        spin = rng.choice((-14, -9, 9, 14)) if world == "foundry" and kind == 1 else 0
        return {"sprite": f"deco{kind}_{world}", "x": x, "z": z, "height": height, "layer": layer, "spin": spin}

    behind = [deco(rng.choice((1, 2)), x + rng.randrange(-90, 91), 0, rng.randrange(190, 470, 10), 0)
              for x in (-500, 450, 900, 1350, 1800, 2400, 2950) if rng.random() < .85]
    front = [deco(rng.choice((1, 2)), x + rng.randrange(-60, 61), -40, rng.randrange(110, 176, 5), 1) for x in (-560, 620, 1660)
             if rng.random() < .7]
    near = [deco(rng.choice((1, 2)), rng.randrange(-960, -819, 20), -430, rng.randrange(800, 1001, 50), 2)]
    return behind + front + near


# ---- structures: each returns (blocks, width) with its left edge at x ----

def block(material, x, bottom, width, height, float_=0):
    out = {"material": material, "x": round(x), "z": bottom + height / 2, "width": width, "height": height}
    return {**out, "float": float_} if float_ else out


def villain(x, bottom, material="target"):
    return block(material, x, bottom, 146, 146)


def barrel(x, bottom):
    return block("barrel", x, bottom, 116, 132)


def frame(material, cx, base, spread, post_height, beam):
    return [block(material, cx - spread, base, 50, post_height), block(material, cx + spread, base, 50, post_height),
            block(material, cx, base + post_height, beam, 50)]


def hut(x, mat, o, storeys=1, inner="target"):
    cx = x + 187
    blocks = frame(mat, cx, 0, 150, 226, 374) + [villain(cx, 0, inner)]
    if storeys == 1:
        return blocks + [villain(cx, 276)], 374
    blocks += frame(mat, cx, 276, 130, 216, 334) + [barrel(cx, 276) if o["barrels"] else villain(cx, 276)]
    return blocks + [villain(cx, 542)], 374


def tower(x, mat, o):
    cx, count = x + 73, 1 + round(o["c"] * 2)
    return [block(mat, cx, 130 * i, 130, 130) for i in range(count)] + [villain(cx, 130 * count)], 146


def pyramid(x, mat, o):
    cx = x + 150
    return [block(mat, cx - 71, 0, 140, 140), block(mat, cx + 71, 0, 140, 140), block(mat, cx, 140, 300, 50),
            villain(cx, 190)], 300


def bridge(x, mat, o):
    cx = x + 250
    under = [villain(cx - 90, 0, o["tough"]), villain(cx + 90, 0)] if o["c"] > .5 else [villain(cx, 0, o["tough"])]
    top = [barrel(cx, 276)] if o["barrels"] else [villain(cx, 276)]
    return frame(mat, cx, 0, 225, 226, 500) + under + top, 500


def shed(x, mat, o):
    cx = x + 187
    return frame(mat, cx, 0, 150, 226, 374) + [villain(cx, 0, o["tough"]), barrel(cx, 276)], 374


def solo(x, mat, o):
    return [villain(x + 73, 0, o["tough"])], 146


def balloons(x, mat, o):
    low = 320 + o["rng"].randrange(0, 101, 20)
    float_ = 30 + round(o["c"] * 30)
    return [block("target", x + 100, low, 146, 146, float_), villain(x + 100, 0)], 200


STRUCTURES = {
    "hut": hut, "tall": lambda x, m, o: hut(x, m, o, 2), "fort": lambda x, m, o: hut(x, m, o, 2, o["tough"]),
    "tower": tower, "pyramid": pyramid, "bridge": bridge, "shed": shed, "solo": solo, "balloons": balloons,
}


def build_structures(names, world, c, ideas, rng):
    o = {"c": c, "rng": rng, "barrels": "barrels" in ideas, "tough": "armored" if "armored" in ideas else "target"}
    x, blocks = (2200 if world == "cosmos" else 1850), []  # birds carry further in low gravity
    for name in names:
        added, width = STRUCTURES[name](x, MATERIAL[world], o)
        blocks += added
        x += width + 30
    return blocks, []


def king_arena(world, c, ideas, guards=2):
    mat = MATERIAL[world]
    guard = "armored" if "armored" in ideas or c > .7 else "target"
    left = frame(mat, 2060, 0, 165, 220, 404) + [block("king", 2060, 270, 250, 250), villain(2060, 0, guard)]
    if not guards:
        left = left[:-1]  # nobody hides under the king
    right = frame(mat, 2500, 0, 150, 220, 374) + ([villain(2500, 0)] if guards > 1 else [])
    if c < .7:  # the smaller arena: one storey on the right, and the king can jump onto it
        top = 396
    else:
        extra = barrel(2500, 270) if "barrels" in ideas else villain(2500, 270)
        right, top = right + frame(mat, 2500, 270, 140, 200, 334) + [extra], 645
    spots = [{"x": 2500, "z": top}, {"x": 2850, "z": 126}, {"x": 2060, "z": 396}]
    return left + right, spots


# ---- course: gates and the things that help through them ----

def course(recipe, c, rng):
    ideas, count = recipe["ideas"], recipe.get("gates", 2)
    jitter = lambda: rng.randrange(-30, 31, 10)
    travel = round(40 + 80 * c) if "pistons" in ideas else 0
    xs, zs, base = ((1280,), (840,), 660) if count == 1 else ((820, 1420), (540, 900), 540)
    gates = []
    for i, (x, z) in enumerate(zip(xs, zs)):
        size = round(base + (150 if i else 0) - 240 * c)
        gates.append({"x": x + jitter(), "gapZ": z + jitter(), "gapSize": size, "travel": travel,
                      "seconds": round(5.0 - 1.8 * c + i, 1) if travel else 0})
    ring = {"x": 1120, "z": 700 + jitter()} if count == 2 else {"x": 850, "z": 640 + jitter()}
    out = {"gates": gates, "rings": [ring]}
    if "wind" in ideas:
        out["winds"] = [{"x": 1100 if count == 2 else 900, "width": 300, "height": 1150, "lift": round(1.9 - .4 * c, 2)}]
    if "pads" in ideas:
        out["pads"] = [{"x": 600 + jitter(), "z": 0, "speed": 1100 + rng.randrange(-100, 101, 50)}]
    if "portals" in ideas:
        out["portals"] = [{"x": 1120, "z": 330, "toX": 1680, "toZ": 980 + jitter()}]
    return out


# ---- geometry checks ----

def box(b, grow=0):
    return (b["x"] - b["width"] / 2, b["x"] + b["width"] / 2,
            b["z"] - b["height"] / 2 - grow, b["z"] + b["height"] / 2 + grow)


def overlaps(a, b):
    return min(a[1], b[1]) - max(a[0], b[0]) > 1 and min(a[3], b[3]) - max(a[2], b[2]) > 1


def distance(x, z, rect):
    return math.hypot(max(rect[0] - x, 0, x - rect[1]), max(rect[2] - z, 0, z - rect[3]))


def pillars(level):
    out = []
    for g in level.get("gates", []):
        half, travel = g["gapSize"] / 2, abs(g.get("travel", 0))
        left, right = g["x"] - PILLAR_HALF, g["x"] + PILLAR_HALF
        out += [(left, right, 0, g["gapZ"] - half + travel), (left, right, g["gapZ"] + half - travel, PIPE_TOP)]
    return out


def support_errors(blocks):
    errors = []
    for i, b in enumerate(blocks):
        rect = box(b)
        for other in blocks[i + 1:]:
            if overlaps(box(b, b.get("float", 0)), box(other, other.get("float", 0))):
                errors.append(f"blocks overlap near x={b['x']} z={b['z']}")
        if rect[2] < -1:
            errors.append(f"block under the ground at x={b['x']}")
        if b.get("float", 0) or rect[2] <= 1:
            continue
        under = [box(s) for s in blocks if s is not b and not s.get("float", 0) and abs(box(s)[3] - rect[2]) <= 1
                 and min(box(s)[1], rect[1]) - max(box(s)[0], rect[0]) > 1]
        slack = b["width"] * .25
        if not under or min(u[0] for u in under) > rect[0] + slack or max(u[1] for u in under) < rect[1] - slack:
            errors.append(f"unsupported block at x={b['x']} z={b['z']}")
    return errors


def egg_ceiling(x, level):
    """One flap above the top of the last gate the bird has passed."""
    passed = [g for g in level.get("gates", []) if g["x"] < x]
    if not passed:
        return 1100
    gate = max(passed, key=lambda g: g["x"])
    return gate["gapZ"] + gate["gapSize"] / 2 - abs(gate.get("travel", 0)) + 200


def egg_free(x, z, level):
    solids = [box(b, b.get("float", 0)) for b in level["blocks"]] + pillars(level)
    solids += [(k["x"] - 125, k["x"] + 125, k["z"] - 125, k["z"] + 125) for k in level.get("kingSpots", [])]
    return 200 <= x <= 3450 and 80 <= z <= egg_ceiling(x, level) and all(distance(x, z, r) >= 150 for r in solids)


def place_egg(level, rng):
    right = max(box(b)[1] for b in level["blocks"])
    tops = [g["gapZ"] + g["gapSize"] / 2 - g["travel"] for g in level["gates"]]
    spots = [(round(right) + 200, rng.randrange(350, 601, 50)), (1130, round(tops[0]) + rng.randrange(100, 181, 20)),
             (round(level["gates"][-1]["x"]) + 230, round(tops[-1]) + rng.randrange(50, 141, 10))]
    rng.shuffle(spots)
    for x, z in spots + [(3350, 500), (3300, 750), (1750, 700)]:
        if egg_free(x, z, level):
            return [{"x": x, "z": z}]
    raise ValueError(f"no room for the egg in {level['name']}")


# ---- levels ----

def make_level(recipe):
    """A recipe from the plan becomes a level file's contents. Pure: same recipe, same level."""
    world, seed, c = recipe["world"], recipe["seed"], recipe.get("complexity", .5)
    look = make_look(recipe["landscape"], world, seed)
    head = {"name": recipe["name"], "world": world, "hint": recipe["hint"], "chapter": recipe["chapter"], "look": look}
    rng = rng_for("level", recipe["name"], seed)
    if "base" in recipe:
        level = {**head, **{k: v for k, v in recipe["base"].items() if k not in head}}
        if recipe.get("newDecos"):
            level = {**level, "decos": make_decos(world, seed)}
        return {**level, "eggs": recipe["eggs"]}
    ideas = recipe["ideas"]
    king = "king" in ideas
    blocks, spots = king_arena(world, c, ideas, recipe.get("guards", 2)) if king else build_structures(recipe["structures"], world, c, ideas, rng)
    level = {**head, "birds": recipe.get("birds", 3), "flaps": recipe.get("flaps", 3), "rewardId": recipe["rewardId"],
             "slingX": 0, "slingZ": 310, **course(recipe, c, rng), "blocks": blocks, "decos": make_decos(world, seed)}
    if king:
        level = {**level, "kingSpots": spots}
    return {**level, "eggs": place_egg(level, rng)}


def validate_level(level, catalog, original=False):
    """Mirrors LevelData::ParseLevel, then adds the design rules. Returns a list of problems."""
    materials = {m["id"]: m for m in catalog["materials"]}
    errors = []
    if not level.get("name") or level.get("flaps", -1) < 0 or level.get("birds", 3) < 1 or level.get("slingZ", 0) <= 0:
        errors.append("needs a name, flaps, a bird and a slingZ")
    if level.get("rewardId") and level["rewardId"] not in {r["id"] for r in catalog["rewards"]}:
        errors.append("unknown reward")
    if level.get("world") not in {w["id"] for w in catalog["worlds"]}:
        return errors + ["unknown world"]
    for key in ("name", "hint"):
        if not TEXT.fullmatch(level.get(key, "")):
            errors.append(f"{key} has characters the font lacks")
    if len(level.get("hint", "")) >= 40:
        errors.append("hint too long")
    for g in level.get("gates", []):
        half, reach = g["gapSize"] / 2, g["gapSize"] / 2 + abs(g.get("travel", 0))
        if half <= 0 or g["gapZ"] - reach <= 0 or g["gapZ"] + reach >= PIPE_TOP or g["gapSize"] < 260:
            errors.append("bad gate gap")
    for p in level.get("portals", []):
        if p["z"] <= 0 or p["toZ"] <= 0 or math.dist((p["x"], p["z"]), (p["toX"], p["toZ"])) < 300:
            errors.append("bad portal")
        if any(distance(x, z, r) < 45 for x, z in ((p["x"], p["z"]), (p["toX"], p["toZ"])) for r in pillars(level)):
            errors.append("portal inside a pillar")
    for p in level.get("pads", []):
        if p.get("speed", 1100) <= 0 or p["z"] < 0:
            errors.append("bad pad")
        if any(distance(p["x"], p["z"], r) < 45 for r in pillars(level)):
            errors.append("pad inside a pillar")
    blocks = level.get("blocks", [])
    for b in blocks:
        if b["material"] not in materials or b["width"] <= 0 or b["height"] <= 0:
            return errors + ["unknown material or empty block"]
        if b.get("float", 0) and b["material"] not in ("target", "barrel"):
            errors.append("only villains and barrels may float")
    villains = [b for b in blocks if b["material"] in ("target", "king") or materials[b["material"]].get("kind") == "target"]
    if not villains:
        return errors + ["no target"]
    errors += support_errors(blocks)
    eggs = level.get("eggs", [])
    if len(eggs) != 1 or not egg_free(eggs[0]["x"], eggs[0]["z"], level):
        errors.append("egg missing or out of reach")
    if any(b["material"] == "king" for b in blocks) and not level.get("kingSpots"):
        errors.append("king without spots")
    if not original:
        for s in level.get("kingSpots", []):
            spot = (s["x"] - 125, s["x"] + 125, s["z"] - 125, s["z"] + 125)
            others = [box(b) for b in blocks if b["material"] != "king"]
            held = spot[2] <= 2 or any(abs(o[3] - spot[2]) <= 2 and o[0] < s["x"] < o[1] for o in others)
            if not held or any(overlaps(spot, o) for o in others):
                errors.append(f"king spot {s['x']},{s['z']} blocked or unsupported")
        if any(d["layer"] == 1 and d["height"] > 180 for d in level.get("decos", [])):
            errors.append("tall deco in front of play")
    look = level.get("look")
    if look and contrast(level["world"], look) < CONTRAST_FLOOR:
        errors.append("bird or villain blends into the background")
    return errors


def validate_all(levels, catalog, originals=()):
    errors = [f"{file}: {e}" for file, lv in levels for e in validate_level(lv, catalog, file in originals)]
    for key in ("name", "rewardId", "look"):
        if len({json.dumps(lv.get(key), sort_keys=True) for _, lv in levels}) != len(levels):
            errors.append(f"duplicate {key}")
    if len(levels) >= len(catalog["rewards"]) and {lv.get("rewardId") for _, lv in levels} != {r["id"] for r in catalog["rewards"]}:
        errors.append("not every reward is used once")
    return errors


# ---- commands ----

def find(plan, number):
    for i, r in enumerate(plan["levels"]):
        if number_of(r["file"]) == int(number):
            return i, r
    raise SystemExit(f"level {number} is not in the plan; levels 26 and up are made by game_master.py ladder")


def with_recipe(plan, index, recipe):
    return {**plan, "levels": plan["levels"][:index] + [recipe] + plan["levels"][index + 1:]}


def kept_recipes():
    path = pathlib.Path(__file__).parent / "gm_drafts/recipes.json"
    return list(read_json(path)["recipes"].values()) if path.exists() else []


def kept_levels():
    """Levels the Game Master designed. Building the plan must not write over them."""
    return {r["file"] for r in kept_recipes()}


def build(plan, out_dir):
    out_dir = pathlib.Path(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    levels = [(r["file"], make_level(r)) for r in plan["levels"]]
    kept = kept_levels() if out_dir.resolve() == (DATA / "Levels").resolve() else set()
    for file, level in levels:
        if file not in kept:
            write_json(out_dir / file, level)
    wanted = {file for file, _ in levels} | kept
    for old in out_dir.glob("[0-9]*-*.json"):
        if old.name not in wanted:
            old.unlink()
    return levels


def override(recipe, complexity=None, landscape=None, seed=None):
    if complexity is not None and "base" in recipe:
        raise SystemExit("the four hand-tuned levels keep their gameplay; only --landscape and --seed apply")
    if complexity is not None and not 0 <= complexity <= 1:
        raise SystemExit("complexity must be from 0 to 1")
    if landscape is not None and landscape not in LANDSCAPES:
        raise SystemExit("landscapes: " + ", ".join(LANDSCAPES))
    changes = {k: v for k, v in (("complexity", complexity), ("landscape", landscape), ("seed", seed)) if v is not None}
    if "base" in recipe and changes:
        changes["newDecos"] = True
    return {**recipe, **changes}


def check(plan, level_dir):
    catalog = read_json(DATA / "Catalog.json")
    files = sorted(pathlib.Path(level_dir).glob("*.json"), key=lambda f: number_of(f.name))
    levels = [(f.name, read_json(f)) for f in files]
    recipes = {r["file"]: r for r in plan["levels"]}
    errors = validate_all(levels, catalog, {f for f, r in recipes.items() if "base" in r})
    shipped = pathlib.Path(level_dir).resolve() == (DATA / "Levels").resolve()
    climbed = {r["file"]: r for r in kept_recipes() if "techniques" in r} if shipped else {}
    if {**recipes, **climbed}.keys() != {f for f, _ in levels}:
        errors.append("level folder does not match the plan; run build")
    print(f"{'#':4}{'name':25}{'world':9}{'c':8}{'birds':6}{'contrast':9}{'landscape':11}{'egg':11}ideas")
    for file, lv in levels:
        r = recipes.get(file) or climbed.get(file, {})
        c = r["step"] if "techniques" in r else "orig" if "base" in r else f"{r.get('complexity', 0):.2f}"
        print(f"{number_of(file):<4}{lv['name']:25}{lv['world']:9}{c:8}{lv.get('birds', 3):<6}"
              f"{contrast(lv['world'], lv['look']) if 'look' in lv else 0:<9.2f}{r.get('landscape', '?'):11}{','.join(str(v) for e in lv.get('eggs', []) for v in e.values()):11}{'+'.join(r.get('techniques', []) + r.get('ideas', []))}")
    for e in errors:
        print("ERROR", e)
    print("PASS" if not errors else "FAIL")
    return not errors


def random_recipes(plan, count, seed):
    rng = rng_for("random", seed)
    pool = [r for r in plan["levels"] if "base" not in r]
    return [{**rng.choice(pool), "file": f"random-{seed}-{i + 1:02}.json", "name": f"Remix {seed} {i + 1}",
             "complexity": round(rng.random(), 2), "landscape": rng.choice(list(LANDSCAPES)), "seed": rng.randrange(1, 10**6)}
            for i in range(count)]


def main(argv=None, plan_path=PLAN_PATH, level_dir=DATA / "Levels"):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="cmd", required=True)
    sub.add_parser("build")
    sub.add_parser("check")
    remix = sub.add_parser("remix")
    remix.add_argument("level", type=int)
    remix.add_argument("--complexity", type=float)
    remix.add_argument("--landscape")
    remix.add_argument("--seed", type=int)
    remix.add_argument("--out")
    tune = sub.add_parser("tune")
    tune.add_argument("level", type=int)
    tune.add_argument("delta", type=float)
    extra = sub.add_parser("random")
    extra.add_argument("--count", type=int, default=5)
    extra.add_argument("--seed", type=int, default=1)
    extra.add_argument("--out-dir", required=True)
    args = parser.parse_args(argv)
    plan = read_json(plan_path)
    if args.cmd == "build":
        print(f"wrote {len(build(plan, level_dir))} levels")
    elif args.cmd == "check":
        return 0 if check(plan, level_dir) else 1
    elif args.cmd == "random":
        out = pathlib.Path(args.out_dir)
        if out.resolve() == pathlib.Path(level_dir).resolve():
            raise SystemExit("unshipped remixes must not go in the shipped level folder")
        out.mkdir(parents=True, exist_ok=True)
        for r in random_recipes(plan, args.count, args.seed):
            level = make_level(r)
            problems = validate_level(level, read_json(DATA / "Catalog.json"))
            if problems:
                raise SystemExit(f"{r['file']}: " + "; ".join(problems))
            write_json(out / r["file"], level)
            print(out / r["file"])
    else:
        index, recipe = find(plan, args.level)
        if args.cmd == "tune":
            value = round(min(max(recipe.get("complexity", 0) + args.delta, 0), 1), 3)
            changed = override(recipe, complexity=value)
        else:
            changed = override(recipe, args.complexity, args.landscape, args.seed)
        level = make_level(changed)
        problems = validate_level(level, read_json(DATA / "Catalog.json"), "base" in changed)
        if problems:
            raise SystemExit("not written: " + "; ".join(problems))
        if getattr(args, "out", None):
            write_json(args.out, level)
        else:
            write_json(plan_path, with_recipe(plan, index, changed))
            write_json(pathlib.Path(level_dir) / changed["file"], level)
        print(f"{changed['file']}: complexity {changed.get('complexity', 'original')}, landscape {changed['landscape']}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
