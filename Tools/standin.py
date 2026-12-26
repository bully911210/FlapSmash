"""A stand-in for the real game: plays level files with a small 2D physics engine, so maps can be checked where Unreal is not installed.

  pip install pymunk
  python Tools/standin.py calibrate                      # stand-in win rates beside the ones measured in the real game
  python Tools/standin.py play 26 31 --attempts 48       # win rate of the test player
  python Tools/standin.py play all --out results.json    # the file `game_master.py judge` reads

It copies the rules in Source/FlapSmash (launch, flaps, gadgets, damage, blasts, the king) and the sloppy test player in
AutoPlayer.cpp. The physics engine is not Unreal's, so a number from here is an estimate. Only playtest.py measures the game.
"""
import argparse, json, math, multiprocessing, pathlib, random, sys

import pymunk

import remix_levels as rl

DT = 1 / 120
RADIUS, MASS, MAX_PULL, MAX_SPEED = 45, 20, 300, 1500
FLAP_UP, FLAP_KEEP = 620, .84
EDGE, ESCAPE, LEFT = 230, 450, -430
RING, PAD, PORTAL, EGG, REST = 125, 130, 130, 120, .35
BLAST_RADIUS, BLAST_DAMAGE, BLAST_SPEED = 380, 26, 900
BIRD, BLOCK, SOLID = 1, 2, 3
CATALOG = rl.read_json(rl.DATA / "Catalog.json")
MATERIALS = {m["id"]: m for m in CATALOG["materials"]}
GRAVITY = {w["id"]: -980 * w["gravity"] for w in CATALOG["worlds"]}


def is_villain(material):
    return material in ("target", "king") or MATERIALS[material].get("kind") == "target"


class Piece:
    """One block, villain, barrel or king."""

    def __init__(self, space, b, rhythm):
        self.material, self.size = b["material"], (b["width"], b["height"])
        self.health = MATERIALS[self.material]["health"]
        self.villain, self.king = is_villain(self.material), self.material == "king"
        self.mass = b["width"] * b["height"] * MATERIALS[self.material]["massPerArea"]
        self.home, self.bob, self.floating, self.clock = (b["x"], b["z"]), b.get("float", 0), bool(b.get("float")), rhythm
        self.body = pymunk.Body(self.mass, pymunk.moment_for_box(self.mass, self.size),
                                pymunk.Body.KINEMATIC if self.floating else pymunk.Body.DYNAMIC)
        self.body.position = self.home
        self.shape = pymunk.Poly.create_box(self.body, self.size)
        self.shape.friction, self.shape.elasticity, self.shape.collision_type = .84, .3, BLOCK
        self.shape.piece = self
        self.grace, self.alive = 0, True
        space.add(self.body, self.shape)

    def drop(self):
        if self.floating:
            self.floating = False
            self.body.body_type = pymunk.Body.DYNAMIC
            self.body.mass, self.body.moment = self.mass, pymunk.moment_for_box(self.mass, self.size)


class Game:
    def __init__(self, level, seed=1):
        self.level, self.dice = level, random.Random(seed)
        self.space = space = pymunk.Space()
        space.gravity = (0, GRAVITY[level["world"]])
        space.iterations, space.sleep_time_threshold, space.collision_slop = 20, .3, .5
        ground = pymunk.Poly(space.static_body, [(-11000, 0), (13000, 0), (13000, -1000), (-11000, -1000)])
        ground.friction, ground.elasticity, ground.collision_type = .84, .3, SOLID
        space.add(ground)
        self.gates = []
        for g in level.get("gates", []):
            half, body = g["gapSize"] / 2, pymunk.Body(body_type=pymunk.Body.KINEMATIC)
            body.position = (g["x"], 0)
            space.add(body)
            for low, high in ((-abs(g.get("travel", 0)) - 60, g["gapZ"] - half), (g["gapZ"] + half, rl.PIPE_TOP)):
                s = pymunk.Poly(body, [(-75, low), (75, low), (75, high), (-75, high)])
                s.friction, s.elasticity, s.collision_type = .84, .3, SOLID
                space.add(s)
            self.gates.append((g, body))
        self.pieces = [Piece(space, b, self.dice.uniform(0, 10)) for b in level["blocks"]]
        self.right = max([1500] + [b["x"] + b["width"] / 2 + EDGE for b in level["blocks"]]
                         + [s["x"] + 125 + EDGE for s in level.get("kingSpots", [])])
        self.tick = 0
        self.time, self.live, self.bird, self.flaps = 0.0, False, None, 0
        self.king_spot, self.blasts, self.dead, self.hits, self.king_moves = 0, [], [], [], []
        self.eggs, self.rings = list(level.get("eggs", [])), list(level.get("rings", []))
        self.used, self.path, self.first_hit = set(), None, None
        space.on_collision(BIRD, BLOCK, post_solve=self._bird_hit)
        space.on_collision(BLOCK, BLOCK, post_solve=self._block_hit)
        space.on_collision(BLOCK, SOLID, post_solve=self._ground_hit)
        self.run(.5)
        self.time = 0.0  # The test player launches as soon as a level opens, so the pistons start from rest.

    # ---- damage ----
    def _damage(self, arb, saved):
        base = arb.total_impulse.length / 1000
        return 0 if base < 2.5 else base * (1 + .12 * saved)

    def _bird_hit(self, arb, space, data):
        piece = next(s.piece for s in arb.shapes if s.collision_type == BLOCK)
        self.first_hit = self.first_hit or tuple(self.bird.position if self.bird else (0, 0))
        d = self._damage(arb, self.flaps)
        if d:
            self.hits.append((piece, d, True))

    def _block_hit(self, arb, space, data):
        d = self._damage(arb, 0)
        if d:
            self.hits += [(s.piece, d, False) for s in arb.shapes]

    def _ground_hit(self, arb, space, data):
        d = self._damage(arb, 0)
        if d:
            self.hits.append((next(s.piece for s in arb.shapes if s.collision_type == BLOCK), d, False))

    def _hurt(self, p, damage, by_bird):
        p.drop()
        if not self.live or not p.alive:
            return
        if p.king:
            if by_bird and damage >= 6 and self.time >= p.grace:
                p.grace, p.health = self.time + .9, p.health - 1
                if p.health > 0:
                    self._move_king(p)
                    return
                self._break(p)
            return
        p.health -= damage
        if p.health <= 0:
            self._break(p)

    def _move_king(self, p):
        spots = self.level.get("kingSpots", [])
        if spots:
            s = spots[self.king_spot % len(spots)]
            self.king_spot += 1
            p.body.position, p.body.angle = (s["x"], max(s["z"], p.size[1] / 2 + 6)), 0
            p.body.velocity, p.body.angular_velocity = (0, 0), 0
            self.space.reindex_shapes_for_body(p.body)
            p.body.activate()

    def _break(self, p):
        p.alive = False
        at = tuple(p.body.position)
        for s in (p.shape, p.body):
            self.space.remove(s)
        self.pieces.remove(p)
        if p.material == "barrel":
            self.blasts.append((self.time + .10, at))

    def _blast(self, at):
        for p in list(self.pieces):
            x, z = p.body.position
            gap = math.hypot(max(abs(x - at[0]) - p.size[0] / 2, 0), max(abs(z - at[1]) - p.size[1] / 2, 0))
            power = min(max(1.2 * (1 - gap / BLAST_RADIUS), 0), 1)
            if power:
                p.drop()
                far = math.hypot(x - at[0], z - at[1]) or 1
                p.body.activate()
                p.body.velocity += ((x - at[0]) / far * power * BLAST_SPEED, ((z - at[1]) / far + .35) * power * BLAST_SPEED)
                self._hurt(p, power * BLAST_DAMAGE, True)

    # ---- time ----
    def step(self):
        self.time += DT
        for g, body in self.gates:
            if g.get("travel") and g.get("seconds"):
                body.position = (g["x"], math.sin(self.time / g["seconds"] * math.tau) * g["travel"])
                self.space.reindex_shapes_for_body(body)
        for p in self.pieces:
            if p.floating:
                p.clock += DT
                p.body.velocity = ((p.home[0] - p.body.position.x) * 4, (p.home[1] + math.sin(p.clock * 1.6) * p.bob - p.body.position.y) * 4)
        self.space.step(DT)
        hits, self.hits = self.hits, []
        for p, d, by_bird in hits:
            self._hurt(p, d, by_bird)
        due = [b for b in self.blasts if b[0] <= self.time]
        self.blasts = [b for b in self.blasts if b[0] > self.time]
        for _, at in due:
            self._blast(at)
        self.tick += 1
        for p in list(self.pieces) if self.tick % 4 == 0 else ():
            if p.villain and not p.body.is_sleeping:
                v, (x, _) = p.body.velocity, p.body.position
                if v.length > 1500:
                    p.body.velocity = v * (1500 / v.length)
                if self.live and (x > self.right + ESCAPE or x < (900 if p.king else 0)):
                    if p.king:
                        self._move_king(p)
                    else:
                        self._break(p)

    def run(self, seconds):
        for _ in range(round(seconds / DT)):
            self.step()

    def villains(self):
        return [p for p in self.pieces if p.villain]

    def won(self):
        return not any(p.villain for p in self.pieces)

    # ---- one bird ----
    def launch(self, angle, power):
        a, pull = math.radians(angle), power * MAX_PULL
        self.bird = body = pymunk.Body(MASS, .4 * MASS * RADIUS ** 2)
        body.position = (self.level["slingX"] - math.cos(a) * pull, self.level["slingZ"] - math.sin(a) * pull)
        body.velocity = (math.cos(a) * power * MAX_SPEED, math.sin(a) * power * MAX_SPEED)
        shape = pymunk.Circle(body, RADIUS)
        shape.friction, shape.elasticity, shape.collision_type = .84, 1, BIRD
        self.space.add(body, shape)
        self.bird_shape, self.flaps, self.live, self.first_hit = shape, self.level["flaps"], True, None

    def flap(self):
        if self.flaps <= 0:
            return False
        self.flaps -= 1
        self.bird.velocity = (self.bird.velocity.x * FLAP_KEEP, FLAP_UP)
        return True

    def _gadgets(self, rest):
        """Hoops, eggs, pads and portals. Returns when the next pad or portal may work."""
        b = self.bird
        x, z = b.position
        for r in list(self.rings):
            if math.hypot(x - r["x"], z - r["z"]) < RING:
                self.rings.remove(r)
                self.used.add("rings")
                self.flaps += 1
                b.velocity *= 1.08
        for e in list(self.eggs):
            if math.hypot(x - e["x"], z - e["z"]) < EGG:
                self.eggs.remove(e)
                self.used.add("egg")
        if self.time < rest:
            return rest
        for p in self.level.get("pads", []):
            above = z - p["z"]
            if b.velocity.y < 200 and abs(x - p["x"]) < PAD and -20 < above < PAD + RADIUS:
                b.velocity = (max(b.velocity.x, 420), p.get("speed", 1100))
                self.used.add("pads")
                return self.time + REST
        for p in self.level.get("portals", []):
            if math.hypot(x - p["x"], z - p["z"]) < PORTAL:
                b.position = (p["toX"], p["toZ"])
                self.space.reindex_shapes_for_body(b)
                self.used.add("portals")
                return self.time + REST
        return rest

    def fly(self, shot):
        """Launches one bird and lets everything settle. `shot`: (angle, power, flaps, rule); see `should_flap`."""
        angle, power, most, rule = shot
        self.launch(angle, power)
        start, still, last_flap, used, rest = self.time, 0, -9, 0, 0
        while True:
            for w in self.level.get("winds", []):
                if abs(self.bird.position.x - w["x"]) < w["width"] / 2 and self.bird.position.y < w["height"]:
                    self.bird.velocity += (0, 980 * w["lift"] * DT)
                    self.used.add("winds")
            self.bird.angular_velocity *= 1 - 3 * DT
            self.step()
            rest = self._gadgets(rest)
            x, z = self.bird.position
            if self.path is not None:
                self.path.append((round(x), round(z)))
            still = still + DT if self.bird.velocity.length < 150 else 0
            if x < LEFT - 300 or x > self.right + 900 or still > .45 or self.time - start > 7 or self.won():
                break
            if used < most and self.should_flap(rule, last_flap):
                if self.flap():
                    last_flap = self.time
                used += 1
        self.space.remove(self.bird_shape, self.bird)
        self.bird = None
        left = 1.4
        while not self.won() and (left > 0 or self.blasts):
            self.step()
            left -= DT

    def should_flap(self, rule, last_flap):
        """AutoPlayer::ShouldFlap. A rule of 0 or more is a height to flap below; a negative one is how sloppy the player is."""
        (x, z), v = self.bird.position, self.bird.velocity
        if rule >= 0:
            return v.y < 0 and z < rule
        if self.time - last_flap < .25 or v.x < 100:
            return False
        ahead = [(g["x"], g["gapZ"] + body.position.y) for g, body in self.gates if g["x"] + 90 > x]
        goal = min(ahead, default=None)
        for p in self.level.get("portals", []):
            if p["x"] > x and (goal is None or p["x"] < goal[0]):
                goal = (p["x"], p["z"])
        if goal is None:
            spots = [tuple(p.body.position) for p in self.villains() if p.body.position.x > x]
            if not spots:
                return False
            goal = spots[int(-rule) % len(spots)]
        t = (goal[0] - x) / v.x
        arrive = z + v.y * t + .5 * GRAVITY[self.level["world"]] * t * t
        if t > .62 and z > 260:
            return False
        return arrive < goal[1] - 40 + rule * 8


def attempt(level, shots, seed=1):
    """Plays the shots until the level is won or they run out. Returns (birds used or 0, Game)."""
    game = Game(level, seed)
    for i, shot in enumerate(shots):
        game.fly(shot)
        if game.won():
            return i + 1, game
    return 0, game


def sloppy_shots(level, dice):
    """What the real test player does: AutoPlayer::AddRandomShot."""
    return [(dice.randint(18, 42), dice.randint(15, 20) * .05, 3, -dice.randint(1, 9)) for _ in range(level.get("birds", 3))]


def rate_job(job):
    """(level, seed, attempts) to (wins, the shots of the win with the fewest birds or None)."""
    level, seed, count = job
    dice, wins, best = random.Random(seed), 0, None
    for n in range(count):
        shots = sloppy_shots(level, dice)
        used = attempt(level, shots, seed * 1000 + n)[0]
        wins += used > 0
        if used and (best is None or used < len(best)):
            best = [[a, round(p, 2), f, r] for a, p, f, r in shots[:used]]
    return wins, best


def win_rate(level, attempts, pool):
    chunk = 6
    jobs = [(level, s, chunk) for s in range(-(-attempts // chunk))]
    return sum(wins for wins, _ in pool.map(rate_job, jobs)) / (len(jobs) * chunk)


def level_files():
    return {rl.number_of(f.name): f for f in (rl.DATA / "Levels").glob("*.json")}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="cmd", required=True)
    sub.add_parser("calibrate").add_argument("--attempts", type=int, default=96)
    play = sub.add_parser("play")
    play.add_argument("slots", nargs="+")
    play.add_argument("--attempts", type=int, default=48)
    play.add_argument("--out")
    args = parser.parse_args(argv)
    files = level_files()
    measured = {int(k): r["measured"] for k, r in rl.read_json(rl.ROOT / "Tools/gm_drafts/recipes.json")["recipes"].items()}
    with multiprocessing.Pool() as pool:
        if args.cmd == "calibrate":
            rows = [(n, measured[n], round(100 * win_rate(rl.read_json(files[n]), args.attempts, pool)))
                    for n in sorted(files) if n <= 25 and measured.get(n) is not None]
            for n, real, ours in rows:
                print(f"level {n:>2}: real game {real}%, stand-in {ours}%")
            print(f"average gap {sum(abs(a - b) for _, a, b in rows) / len(rows):.0f} points, "
                  f"average lean {sum(b - a for _, a, b in rows) / len(rows):+.0f} points")
            return 0
        wanted = sorted(files) if args.slots == ["all"] else [int(s) for s in args.slots]
        out = {}
        for n in wanted:
            rate = win_rate(rl.read_json(files[n]), args.attempts, pool)
            out[str(n)] = {"plain": round(rate, 3)}
            print(f"level {n:>3}: {rate:.0%}", flush=True)
        if args.out:
            pathlib.Path(args.out).write_text(json.dumps(out, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
