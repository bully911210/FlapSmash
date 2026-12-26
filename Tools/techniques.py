"""The technique ladder for levels 26 and up: what a level asks the player to do, built out of gates, gadgets and buildings.

Every technique is one of three kinds:
  flight   shapes the way in. It says how high the bird enters and leaves, and what it must use between two gates.
  target   shapes the castle, so there is one clever way to break it.
  limit    takes something away, such as flaps or birds.
All functions are pure. Tools/ladder.json lists the levels.
"""
import remix_levels as rl
import structures as st
from structures import barrel, beam, block, cube, frame, level_of, post, villain, wall

FLIGHT = ("bounce", "updraft", "switchback", "downdraft", "drop", "skystep", "tunnel", "relay")
TARGET = {"bombs": "bombnest", "topple": "dominoes", "fuse": "fuseline"}
LIMIT = ("counter", "feather", "marksman")
LOW, MIDDLE, HIGH = 380, 640, 1020
# What the view was tested with on every screen shape: nothing past these stays clear of the buttons.
RIGHT_LIMIT, TOP_LIMIT = 3300, 960
SOLID_GATE = {"gapZ": 2262, "gapSize": 270}  # A gate whose gap is above the picture is a wall.
STRETCH = {"cosmos": 1.08}  # Birds carry further in low gravity.
FIRST_GATE = 640


# ---- the way in ----

class Course:
    """Collects gates and gadgets from left to right. `height` is where the bird leaves the last gate."""

    def __init__(self, world, knobs, rng):
        self.scale, self.knobs, self.rng = STRETCH.get(world, 1), knobs, rng
        self.gravity = 980 * (.72 if world == "cosmos" else 1)
        self.x, self.height = FIRST_GATE + rng.randrange(-40, 41, 10), None
        self.gates, self.rings, self.pads, self.winds, self.portals = [], [], [], [], []

    exit = 1080  # how high the last portal lets the bird out
    tall = False  # the castle has to be hit high up, so the bird must not leave low
    climbs = False  # a pad or rising wind comes later, so the bird should come in low

    def go(self, distance):
        self.x = round(self.x + distance * self.scale)

    def gate(self, z, extra=0):
        size = self.knobs["gap"] + extra
        z = max(z, size / 2 + self.knobs["piston"] * self.knobs["moving"] + 30)
        self.gates.append({"x": self.x, "gapZ": round(z), "gapSize": size, "travel": 0, "seconds": 0})
        self.height = z

    def enter(self, z):
        """Makes sure the bird comes in at this height."""
        if self.height is None:
            if z > MIDDLE:  # A launch needs room to climb.
                self.go(280)
                z = min(z, 820)
            self.gate(z)
        elif abs(self.height - z) > 200:
            self.go(470)
            self.gate(z, 40)

    def solid(self):
        self.gates.append({"x": self.x, **SOLID_GATE, "travel": 0, "seconds": 0})


def bounce(c):
    c.enter(LOW if c.gravity == 980 else LOW + 80)
    c.go(250)
    top = HIGH + c.rng.randrange(-40, 61, 20) + (0 if c.gravity == 980 else 120)  # flaps alone reach further in low gravity
    c.pads.append({"x": c.x, "z": 0, "speed": round((2 * c.gravity * (top + 90)) ** .5)})
    c.go(330)
    c.gate(top, 60 if c.gravity == 980 else 120)


def updraft(c):
    later = c.height is not None  # the bird has saved its flaps so far, so ask for more height
    c.enter(LOW)
    c.go(270)
    c.winds.append({"x": c.x, "width": 340, "height": 900, "lift": round((4.4 - .1 * c.knobs["strict"]) * c.gravity / 980, 2)})
    c.go(290)
    c.gate(HIGH + (60 if later else -80) + c.rng.randrange(-40, 41, 20), 60)


def downdraft(c):
    climbing = bool(c.pads or c.winds)  # the bird is still on its way up, so the wind must push harder
    if not climbing:
        c.enter(700)
        c.gates[-1]["gapZ"] -= c.knobs.get("lower", 0)  # a gentler way in, for a level that comes out too hard
    c.go(260)
    c.winds.append({"x": c.x, "width": 350, "height": 1500, "lift": -3.6 if climbing else -.9 if c.tall else -1.2})
    c.go(290)
    c.gate(LOW + 170 if climbing else 540 if c.tall else 460, 230 if climbing or c.tall else 110)


def switchback(c):
    c.enter(LOW + 90)
    c.go(540)
    c.gate(LOW + 370, 60)
    c.go(590)
    c.gate(LOW + 130 + (70 if c.gravity < 980 else 0), 110)


def skystep(c):
    c.enter(LOW)
    c.go(230)
    c.pads.append({"x": c.x, "z": 0, "speed": round((2 * c.gravity * 860) ** .5)})
    c.go(430)
    c.pads.append({"x": c.x, "z": 470 + c.rng.randrange(0, 61, 20), "speed": round((2 * c.gravity * 640) ** .5)})
    c.go(330)
    c.gate(HIGH + 60, 90)


def tunnel(c):
    c.enter(LOW + 50 if c.climbs else MIDDLE - 40)
    for _ in range(2):
        c.go(210 / c.scale)
        c.gate(c.height)


def door(c, run_up, to_z):
    """A portal before a solid wall, coming out on the far side."""
    c.x += run_up
    into = {"x": c.x, "z": round(min(max(c.height, 360), 1120))}
    c.x += 200
    c.solid()
    c.x += 200
    c.portals.append({**into, "toX": c.x, "toZ": to_z})
    c.height = to_z


def drop(c):
    if c.height is None:
        c.gate(MIDDLE - 60)
    door(c, 270, c.exit + c.rng.randrange(0, 61, 20))


def relay(c):
    if c.height is None:
        c.gate(MIDDLE - 60)
    door(c, 260, 820 + c.rng.randrange(-60, 61, 20))
    c.height -= 40
    door(c, 330, c.exit + c.rng.randrange(0, 61, 20))


MAKERS = {f.__name__: f for f in (bounce, updraft, downdraft, switchback, skystep, tunnel, drop, relay)}
ORDER = ("tunnel", "skystep", "bounce", "updraft", "switchback", "downdraft", "drop", "relay")


def course(recipe, rng):
    """Returns (gates and gadgets, where the castle may start)."""
    techniques, knobs = recipe["techniques"], recipe["knobs"]
    moving = "counter" in techniques or "pistons" in recipe["ideas"]
    c = Course(recipe["world"], {**knobs, "moving": moving, "strict": st.level_of(recipe["step"])}, rng)
    flight = sorted((t for t in techniques if t in FLIGHT), key=ORDER.index)
    if flight == ["downdraft", "updraft"] or flight == ["updraft", "downdraft"]:
        flight = ["updraft", "downdraft"]
    c.climbs = bool({"bounce", "updraft", "skystep"} & set(flight))
    # A king or a wall has to be hit on the way out of the portal, so the bird comes out lower.
    # After a pad it is still rising, so it needs less height too.
    c.exit = 900 if "king" in techniques else 700 if "topple" in techniques else 820 if c.climbs else 1080
    c.tall = "topple" in techniques
    for name in flight:
        MAKERS[name](c)
    if not flight:  # a plain way in: the level is about its castle or its limit
        beat = "counter" in techniques  # gates in counterbeat stand closer to one height: the timing is the puzzle
        c.gate(MIDDLE - 80, 40 if beat else 0)
        c.go(560)
        c.gate(MIDDLE + (80 if beat else 100 if moving else 230), 150 if moving else 100)
    gates = [dict(g) for g in c.gates]
    if moving:
        turn, last = -1, None
        for g in gates:
            if g["gapZ"] < 2000:
                # The gates of a tunnel stand side by side and move as one.
                turn += last is None or g["x"] - last > 260
                last = g["x"]
                room = max(0, g["gapZ"] - g["gapSize"] / 2 - 20)
                travel = min(knobs["piston"], round(room))
                # Counterbeat: every gate runs against the one before it. Plain pistons share one beat.
                g["travel"] = -travel if "counter" in techniques and turn % 2 else travel
                g["seconds"] = knobs["seconds"] if "counter" in techniques else round(knobs["seconds"] + .6 * turn, 1)
    out = {"gates": gates, "rings": c.rings, "winds": c.winds, "pads": c.pads, "portals": c.portals}
    if "rings" in recipe["ideas"] or "feather" in techniques:
        a, b = (gates[-2], gates[-1]) if len(gates) > 1 else (gates[0], {"x": gates[0]["x"] + 500, "gapZ": MIDDLE})
        out["rings"] = [{"x": round((a["x"] + b["x"]) / 2) + 40, "z": round((a["gapZ"] + b["gapZ"]) / 2) + 40}]
    reach = c.portals[-1]["toX"] + (60 if "king" in techniques else 100 if "topple" in techniques else -100) if c.portals else gates[-1]["x"] + (60 if {"king", "feather"} <= set(techniques) else 240 if "king" in techniques else 330)
    return {k: v for k, v in out.items() if v}, reach


# ---- castles with one clever way in ----

def bombnest(x, mat, step, rng):
    """A low vault behind a double front, with helmets inside. A barrel hangs just over its roof from a balloon."""
    s, rooms = level_of(step), 1 if level_of(step) < 3 else 2
    room, width = 310, 460 + 310 * rooms - 160
    blocks = [cube(mat, x + 75, 0, 150)] + [cube(mat, x + 225 + room * i, 0, 150) for i in range(rooms + 1)]
    blocks += [villain(x + 380 + room * i, 0, "armored") for i in range(rooms)]
    blocks.append(beam(mat, x + 150 + (width - 150) // 2, 150, width - 150))
    if s >= 1:
        blocks.append(villain(x + 75, 150))
    bob = 16 + 3 * s
    blocks += [block("barrel", x + 380 + room * i, 215 + bob + rng.randrange(0, 21, 10), 116, 132, bob) for i in range(rooms)]
    return blocks, width


def dominoes(x, mat, step, rng):
    """Tall walls with heavy heads. Push the first and the last one lands on the villains behind."""
    s = level_of(step)
    walls, pitch = 2, 190  # a third wall never falls: the first two lean on it and stop
    tall = 300 + 20 * rng.randrange(0, 4) + 20 * s
    blocks = []
    for i in range(walls):
        at = x + 50 + pitch * i
        blocks += [wall(mat, at, 0, tall), cube(mat, at, tall, 100)]
    behind = x + 100 + pitch * (walls - 1) + 20 + 73
    blocks += [villain(behind, 0), villain(behind + 160, 0)]
    if s >= 2:
        blocks.append(villain(behind + 80, 146))
    return blocks, behind + 160 + 73 - x


def fuseline(x, mat, step, rng):
    """An open barrel, then sealed rooms with a barrel in each. Light the first and the rest follow."""
    s = level_of(step)
    rooms, width = 1 if s < 2 else 2, 420
    blocks, left = [barrel(x + 58, 0)], x + 136
    for i in range(rooms):
        inside = left + 78
        guard, keg = (inside + 73, inside + 146 + 60) if i == 0 else (inside + 116 + 75, inside + 58)
        blocks += [block(mat, left + 35, 0, 70, 160), block(mat, left + width - 35, 0, 70, 160),
                   villain(guard, 0), barrel(keg, 0), beam(mat, left + width // 2, 160, width)]
        if s >= 3 or i:
            blocks.append(villain(left + width // 2, 210))
        left += width
    return blocks, left - x


def spire(x, mat, step, rng):
    """Four thin storeys. Knock out a low one and the top comes down."""
    s, cx, blocks, base = level_of(step), x + 125, [], 0
    for storey in range(3 if s < 2 else 4):
        blocks += frame(mat, cx, base, 100, 160, 250)
        if storey % 2 == 0 and storey < s:
            blocks.append(villain(cx, base))
        base += 210
    return blocks + [villain(cx, base) if base + 146 < TOP_LIMIT - 100 else barrel(cx, base)], 250


def ziggurat(x, mat, step, rng):
    s, wide = level_of(step), 4 if level_of(step) >= 2 else 3
    width = 142 * wide
    cx = x + width // 2
    blocks = [cube(mat, x + 71 + 142 * i, 0) for i in range(wide)] + [beam(mat, cx, 140, width)]
    top = [cube(mat, cx - 65 + 130 * i, 190, 130) for i in range(2)] if wide == 4 else [cube(mat, cx, 190, 130)]
    blocks += top + [beam(mat, cx, 320, 260 if wide == 4 else 180), villain(cx, 370)]
    if wide == 4:
        blocks += [barrel(cx - 206, 190) if s >= 3 else villain(cx - 206, 190), villain(cx + 206, 190)]
    return blocks, width


def cathedral(x, mat, step, rng):
    """A tall nave with two low wings."""
    s, cx = level_of(step), x + 330
    blocks = frame(mat, cx, 0, 110, 240, 270) + [villain(cx, 0)] + frame(mat, cx, 290, 100, 200, 250) + [villain(cx, 540)]
    for side in (-1, 1):
        wing = cx + side * 240
        blocks += [post(mat, wing - 65 * side, 0, 170), post(mat, wing + 65 * side, 0, 170), beam(mat, wing, 170, 180)]
        if s >= 2 or side > 0:
            blocks.append(villain(wing, 220))
    if s >= 3:
        blocks.append(barrel(cx, 290))
    return blocks, 660


def viaduct(x, mat, step, rng):
    """Two rows of arches, one on top of the other."""
    s, pitch, arches = level_of(step), 200, 2
    xs = [x + 25 + pitch * i for i in range(arches + 1)]
    blocks, base = [], 0
    for row in range(2):
        blocks += [post(mat, px, base, 190) for px in xs] + [beam(mat, xs[1], base + 190, pitch * arches + 50)]
        blocks += [villain(xs[i] + pitch // 2, base) for i in range(arches) if (i + row) % 2 == 0 or s >= 4]
        if s >= 3 and row == 0:
            blocks += [barrel(xs[1] + pitch // 2, base)] if s < 4 else []
        base += 240
    return blocks + [villain(xs[1], base)], pitch * arches + 50


CASTLES = {**st.ARCHETYPES, **{f.__name__: f for f in (bombnest, dominoes, fuseline, spire, ziggurat, cathedral, viaduct)}}
PLAIN = [n for n in CASTLES if n not in ("bombnest", "dominoes", "fuseline", "balloons", "cascade")]


# ---- kings ----

def court(x, mat, step, rng, techniques):
    """A king and the platforms he jumps between. Returns (blocks, width, king spots)."""
    s = level_of(step)
    heights = {"steady": (1, 1), "tricky": (1, 2), "hard": rng.choice(((2, 1), (1, 2))), "adept": rng.choice(((2, 1), (1, 2), (2, 2)))}[step]
    if "feather" in techniques:  # one flap does not carry a bird to a high roof, so this castle is low
        heights = (1, 1)
    lead, blocks, tops = 0, [], []
    if "topple" in techniques:
        blocks.append(wall(mat, x + 30, 0, 440))
        lead = 200
    if "fuse" in techniques:
        blocks.append(barrel(x + 58, 0))
        lead = 140
    for i, storeys in enumerate(heights):
        cx, base = x + lead + 202 + 430 * i, 0
        for storey in range(storeys):
            wide = 404 - 40 * storey
            blocks += frame(mat, cx, base, 165 - 20 * storey, 220, wide)
            low = storey == 0
            if low and "fuse" in techniques:
                blocks += [barrel(cx - 75, base), villain(cx + 60, base)] if i or s >= 3 else [barrel(cx, base)]
            elif low and (i or s >= 1):
                blocks.append(villain(cx, base))
            elif not low and s >= 3:
                blocks.append(barrel(cx, base))
            base += 270
        tops.append((cx, base))
    blocks.append(block("king", tops[0][0], tops[0][1], 250, 250))
    if "bombs" in techniques:
        blocks.append(block("barrel", tops[0][0] + 215, max(t for _, t in tops) + 270, 116, 132, 20))
        if s >= 3:
            blocks.append(block("barrel", tops[1][0] + 230, tops[1][1] + 150, 116, 132, 26))
    right = tops[-1][0] + 202
    # He only hides behind the castle when he is chased from both roofs. A bird out of a portal comes from above,
    # so there the ground behind the castle is within reach and the ground below him is not.
    spots = [tops[1], (right + 140, 0), tops[0]] if {"drop", "relay"} & set(techniques) and "bombs" not in techniques else [tops[1], tops[0], (right + 140, 0)]
    return blocks, right + 265 - x, [{"x": a, "z": b + 126} for a, b in spots]


# ---- putting a level together ----

def compose(recipe, rng, start, budget):
    """Picks castles that fit between `start` and the right edge of the view. The technique's own castle always comes first."""
    need = [TARGET[t] for t in recipe["techniques"] if t in TARGET] + (["balloons"] if "balloons" in recipe["ideas"] else [])
    low, high = budget["blocks"]
    # Each level draws from another part of the list, so neighbours do not share a skyline.
    pool = [PLAIN[(recipe["slot"] * 5 + i) % len(PLAIN)] for i in range(6)]
    best = None
    busy = st.level_of(recipe["step"]) >= 3 and len(recipe["techniques"]) > 1  # a hard way in earns a compact castle
    for _ in range(60):
        spare = 1 if busy else max(0, rng.randint(*budget["buildings"]) - len([n for n in need if n != "balloons"]))
        names = need + rng.sample(pool, rng.randint(min(spare, 1), spare) if need else max(spare, 1))
        if need and rng.random() < .3:
            names = need
        blocks, right = lay(names, recipe["world"], recipe["step"], rng, start)
        if right > RIGHT_LIMIT:
            continue
        miss = max((low // 2 if busy else low) - len(blocks), 0, len(blocks) - high)
        if best is None or miss < best[0]:
            best = (miss, names)
        if miss == 0:
            break
    if best is None:
        raise ValueError("no castle fits")
    return best[1]


def lay(names, world, step, rng, start, wall_in_front=False):
    x, blocks = start, []
    if wall_in_front:
        blocks, x = [wall(rl.MATERIAL[world], x + 30)], x + 90
    for i, name in enumerate(names):
        mat = st.ACCENT[world] if i and rng.random() < .35 else rl.MATERIAL[world]
        added, width = CASTLES[name](x, mat, step, rng)
        blocks, x = blocks + added, x + width + st.GAP
    return blocks, x - st.GAP


def exit_errors(level):
    """A bird must not come out of a portal inside a castle."""
    spots = [(p["toX"], p["toZ"]) for p in level.get("portals", [])]
    boxes = [rl.box(b, b.get("float", 0)) for b in level["blocks"]] + rl.pillars(level)
    return ["a portal comes out inside something"] * any(rl.distance(x, z, r) < 60 for x, z in spots for r in boxes)


def castle_start(world, reach, portals=False):
    """Portals carry the bird themselves, so their castles need not wait for the long glide of low gravity."""
    return max(st.DEFAULT_SPAN[0], round(reach)) if portals else max(st.SPAN.get(world, st.DEFAULT_SPAN)[0], round(reach))


def without(level, technique):
    """The same level with the thing a technique leans on taken away. None when there is nothing to lean on:
    gates have to be flown, falling wind only gets in the way, and a limit is a limit."""
    if technique in ("bounce", "skystep"):
        return {**level, "pads": []}
    if technique == "updraft":
        return {**level, "winds": [w for w in level["winds"] if w["lift"] < 0]}
    if technique in ("drop", "relay"):
        return {**level, "portals": []}
    if technique in ("bombs", "fuse"):
        solid = rl.MATERIAL[level["world"]]
        kept = [b for b in level["blocks"] if not (b["material"] == "barrel" and b.get("float"))]
        return {**level, "blocks": [{**b, "material": solid} if b["material"] == "barrel" else b for b in kept]}
    return None
