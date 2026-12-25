"""Stable buildings for Flap Smash, easy to adept. Every `def name(x, mat, step, rng) -> (blocks, width)`.

x/z are block centres, ground is 0, x is the building's left edge. All functions are pure.
"""
from remix_levels import MATERIAL, block, box, villain, barrel

STEPS = ("easy", "steady", "tricky", "hard", "adept")
SPAN = {"cosmos": (2200, 3300)}
DEFAULT_SPAN = (1850, 3300)
ACCENT = {"meadow": "marble", "frost": "marble", "foundry": "wood", "cosmos": "ice"}
HEALTH = {"wood": 8, "ice": 6, "metal": 20, "marble": 9, "barrel": 3, "target": 5, "armored": 14, "king": 3}
GAP = 30


def level_of(step):
    return STEPS.index(step)


def post(mat, x, bottom, height=226):
    return block(mat, x, bottom, 50, height)


def beam(mat, x, bottom, width):
    return block(mat, x, bottom, width, 50)


def cube(mat, x, bottom, size=140):
    return block(mat, x, bottom, size, size)


def wall(mat, x, bottom=0, height=300):
    return block(mat, x, bottom, 60, height)


def frame(mat, cx, base, spread, height, width):
    return [post(mat, cx - spread, base, height), post(mat, cx + spread, base, height),
            beam(mat, cx, base + height, width)]


def hut(x, mat, step, rng):
    s, cx = level_of(step), x + 187
    blocks = frame(mat, cx, 0, 150, 226, 374) + [villain(cx, 0)]
    if s < 2:
        return blocks + [villain(cx, 276)], 374
    blocks += frame(mat, cx, 276, 130, 216, 334)
    inner = barrel(cx, 276) if s >= 3 else villain(cx, 276)
    return blocks + [inner, villain(cx, 542)], 374


def gatehouse(x, mat, step, rng):
    s = level_of(step)
    high = 2 if s < 3 else 3
    blocks = [cube(mat, x + side, 130 * i, 130) for side in (65, 345) for i in range(high)]
    blocks += [beam(mat, x + 205, 130 * high, 410), villain(x + 205, 0)]
    top = 130 * high + 50
    if s >= 3:
        return blocks + [barrel(x + 110, top), villain(x + 300, top)], 410
    return blocks + [villain(x + 205, top)], 410


def pyramid(x, mat, step, rng):
    s = level_of(step)
    n = 2 if s < 2 else 3
    cx, blocks, base = x + n * 71, [], 0
    for row in range(n, 1 if s >= 3 else n - 1, -1):
        blocks += [cube(mat, cx + round((i - (row - 1) / 2) * 142), base) for i in range(row)]
        blocks.append(beam(mat, cx, base + 140, row * 142))
        base += 190
    if s >= 4:
        return blocks + [villain(cx - 74, base), barrel(cx + 62, base)], n * 142
    return blocks + [villain(cx, base)], n * 142


def aqueduct(x, mat, step, rng):
    s = level_of(step)
    arches, pitch = 3, 210
    xs = [x + 25 + pitch * i for i in range(arches + 1)]
    blocks = [post(mat, px, 0, 200) for px in xs]
    blocks += [beam(mat, px + pitch // 2, 200, pitch) for px in xs[:-1]]
    under = (1,) if s < 2 else (0, 2) if s < 4 else (0, 1, 2)
    blocks += [villain(xs[i] + pitch // 2, 0) for i in under]
    over = (1,) if s < 3 else (0, 2)
    blocks += [villain(xs[i] + pitch // 2, 250) for i in over]
    if s >= 3:
        blocks.append(barrel(xs[1] + pitch // 2, 250))
    return blocks, arches * pitch + 50


def watchtower(x, mat, step, rng):
    s, cx, blocks, base = level_of(step), x + 125, [], 0
    inside = ((), (0,), (0,), (0, 1), (0, 1, 2))[s]
    for storey in range(3):
        blocks += frame(mat, cx, base, 100, 200, 250)
        if storey in inside:
            blocks.append(villain(cx, base))
        base += 250
    return blocks + [villain(cx, base)], 250


def keep(x, mat, step, rng):
    s, cx = level_of(step), x + 80 + 187
    blocks = [wall(mat, x + 30)] + frame(mat, cx, 0, 150, 226, 374) + [villain(cx, 0)]
    if s >= 2:
        blocks += frame(mat, cx, 276, 130, 216, 334) + [villain(cx, 276)]
        return blocks + ([barrel(cx, 542)] if s >= 3 else []), 454
    return blocks + [villain(cx, 276)], 454


def twins(x, mat, step, rng):
    s, blocks = level_of(step), []
    for i, cx in enumerate((x + 125, x + 535)):
        blocks += frame(mat, cx, 0, 100, 200, 250)
        blocks += frame(mat, cx, 250, 100, 200, 250) if s >= 2 else []
        blocks += [villain(cx, 500 if s >= 2 else 250)]
        blocks += [villain(cx, 0)] if s >= 3 + i else []
    return blocks + [barrel(x + 330, 0)], 660


def barrelfort(x, mat, step, rng):
    s, cx = level_of(step), x + 207
    blocks = frame(mat, cx, 0, 170, 226, 414) + [barrel(cx - 85, 0), villain(cx + 60, 0)]
    blocks += frame(mat, cx, 276, 140, 216, 334) + [villain(cx, 276)]
    if s >= 3:
        blocks += frame(mat, cx, 542, 100, 200, 250) + [villain(cx, 542), villain(cx, 792)]
    return blocks, 414


def temple(x, mat, step, rng):
    s = level_of(step)
    columns = 3 if s < 3 else 4
    width = 200 * (columns - 1) + 50
    blocks = [post(mat, x + 25 + 200 * i, 0, 220) for i in range(columns)]
    blocks.append(beam(mat, x + width // 2, 220, width))
    blocks += [villain(x + 125 + 200 * i, 0) for i in range(columns - 1) if i == 0 or s >= 2]
    cx = x + width // 2
    blocks += [cube(mat, cx - 90, 270, 130), cube(mat, cx + 90, 270, 130), beam(mat, cx, 400, 330)]
    blocks.append(villain(cx, 450))
    return blocks, width


def cascade(x, mat, step, rng):
    s = level_of(step)
    n = 2 if s < 2 else 3
    blocks = [wall(mat, x + 30 + 230 * i, 0, 300) for i in range(n)]
    blocks += [villain(x + 145 + 230 * i, 0) for i in range(n - 1)]
    if s >= 3:
        blocks.append(barrel(x + 145 + 230 * (n - 1), 0))
        return blocks, 230 * (n - 1) + 210
    return blocks + [villain(x + 145 + 230 * (n - 1), 0)], 230 * (n - 1) + 220


def balloons(x, mat, step, rng):
    s = level_of(step)
    low = 320 + rng.randrange(0, 101, 20)
    ground = barrel(x + 100, 0) if s >= 4 else villain(x + 100, 0)
    return [block("target", x + 100, low, 146, 146, 30 + 7 * s), ground], 200


def throne(x, mat, step, rng):
    s, cx = level_of(step), x + 202
    right = cx + 440
    blocks = frame(mat, cx, 0, 165, 220, 404) + [block("king", cx, 270, 250, 250)]
    blocks += [villain(cx, 0)] if s >= 1 else []
    blocks += frame(mat, right, 0, 150, 220, 374) + [villain(right, 0)]
    if s >= 2:
        blocks += frame(mat, right, 270, 140, 200, 334) + [barrel(right, 270) if s >= 3 else villain(right, 270)]
    if s >= 4:
        blocks += frame(mat, right, 520, 100, 200, 250) + [villain(right, 520)]
    return blocks, 829


def king_spots(blocks):
    """Where the king jumps: the far platform, open ground, then home. Pure."""
    king = next(b for b in blocks if b["material"] == "king")
    right = king["x"] + 440
    top = max(box(b)[3] for b in blocks if b["width"] >= 250 and abs(b["x"] - right) < 1)
    return [{"x": right, "z": round(top) + 126}, {"x": right + 345, "z": 126},
            {"x": king["x"], "z": round(box(king)[2]) + 126}]


ARCHETYPES = {f.__name__: f for f in (hut, gatehouse, pyramid, aqueduct, watchtower, keep, twins,
                                      barrelfort, temple, cascade, balloons)}


def build(names, world, step, rng, wall_in_front=False):
    """Lays the named buildings left to right in the world's span. Returns (blocks, right_edge)."""
    x, blocks = SPAN.get(world, DEFAULT_SPAN)[0], []
    if wall_in_front:
        blocks, x = [wall(MATERIAL[world], x + 30)], x + 90
    for i, name in enumerate(names):
        mat = ACCENT[world] if i and rng.random() < .3 else MATERIAL[world]
        added, width = (throne if name == "throne" else ARCHETYPES[name])(x, mat, step, rng)
        blocks, x = blocks + added, x + width + GAP
    return blocks, x - GAP


def compose(step, world, rng, budget):
    """Picks 1 to 3 different archetypes that fit the block budget and the world's width.

    budget: {"blocks": [low, high], "buildings": [low, high], "need": [names]}. Returns a list of names.
    """
    low, high = budget["blocks"]
    need = list(budget.get("need", []))
    span = SPAN.get(world, DEFAULT_SPAN)
    best, best_miss = need or ["hut"], 10 ** 6
    for _ in range(150):
        count = max(rng.randint(*budget["buildings"]), len(need))
        pool = [n for n in ARCHETYPES if n not in need and n != "balloons"]
        names = need + rng.sample(pool, count - len(need))
        rng.shuffle(names)
        blocks, right = build(names, world, step, rng)
        if right > span[1]:
            continue
        miss = max(low - len(blocks), 0, len(blocks) - high)
        if miss == 0:
            return names
        if miss < best_miss:
            best, best_miss = names, miss
    return best


# ---- reading a building ----

def is_villain(b):
    return b["material"] in ("target", "armored")


def rests_on(upper, lower):
    a, b = box(upper), box(lower)
    return not upper.get("float") and not lower.get("float") and abs(a[2] - b[3]) <= 1 and min(a[1], b[1]) - max(a[0], b[0]) > 1


def removable(blocks, b):
    return not any(rests_on(o, b) for o in blocks if o is not b)


def shelter(blocks, v):
    """'walled' (a tall wall just in front), 'roofed' or 'open'."""
    left, right, _, top = box(v)
    if any(o["width"] <= 60 and o["height"] >= 250 and 0 <= left - box(o)[1] <= 260 and box(o)[3] >= top for o in blocks):
        return "walled"
    roofed = any(not is_villain(o) and box(o)[2] >= top - 1 and min(box(o)[1], right) - max(box(o)[0], left) > 1
                 for o in blocks)
    return "roofed" if roofed else "open"


def storeys(blocks):
    heights = {}
    for b in sorted((b for b in blocks if not b.get("float")), key=lambda b: box(b)[2]):
        below = [heights[id(o)] for o in blocks if id(o) in heights and rests_on(b, o)]
        heights[id(b)] = 1 + max(below, default=0)
    return max(heights.values(), default=0)


def weaknesses(blocks):
    found = []
    if any(b["material"] == "barrel" for b in blocks):
        found.append("barrel")
    if any(b["width"] == 50 and b["height"] >= 200 for b in blocks):
        found.append("thin post")
    if any(b["width"] == 60 and b["height"] >= 300 for b in blocks):
        found.append("topple wall")
    return found


def complexity_score(blocks):
    villains = [b for b in blocks if is_villain(b)]
    sheltered = sum(shelter(blocks, v) != "open" for v in villains)
    armoured = sum(v["material"] == "armored" for v in villains)
    barrels = sum(b["material"] == "barrel" for b in blocks)
    tough = sum(HEALTH[b["material"]] for b in blocks) / max(len(blocks), 1)
    return round(len(blocks) + 3 * storeys(blocks) + 4 * sheltered + 4 * armoured + 2 * barrels + .2 * tough, 1)


def stability_errors(blocks):
    """Stricter than remix_levels.support_errors: resting height, both beam ends held, centre over support."""
    errors = []
    for i, b in enumerate(blocks):
        a = box(b, b.get("float", 0))
        for o in blocks[i + 1:]:
            c = box(o, o.get("float", 0))
            if min(a[1], c[1]) - max(a[0], c[0]) > .5 and min(a[3], c[3]) - max(a[2], c[2]) > .5:
                errors.append(f"overlap at {b['x']},{b['z']}")
        if b.get("float") or abs(box(b)[2]) <= 1:
            continue
        under = [box(o) for o in blocks if rests_on(b, o)]
        left, right = box(b)[0], box(b)[1]
        if not under or not min(u[0] for u in under) <= b["x"] <= max(u[1] for u in under):
            errors.append(f"nothing under the centre at {b['x']},{b['z']}")
        elif b["width"] > 200 and (min(u[0] for u in under) > left + b["width"] * .2
                                   or max(u[1] for u in under) < right - b["width"] * .2):
            errors.append(f"beam end unsupported at {b['x']},{b['z']}")
    return errors
