"""Plays story scenes without the game: contact sheets, single frames and videos with sound.

python Tools/build_art.py                                        # once: cuts sprites and sounds into Saved/GameArt
python Tools/preview_scene.py 1 --sheet out.jpg                  # one frame every 0.75 s, four across
python Tools/preview_scene.py 1 5 9-12 1-end --sheet DIR         # a sheet per scene: DIR/001.jpg, DIR/001-end.jpg ...
python Tools/preview_scene.py 1 --video out.mp4 --width 1920     # 30 fps H.264 with sound
python Tools/preview_scene.py 1 --frame 3.2 --width 1920 out.png

A port of ACutscene, the parts of AStage and AFx it uses, and FlapHUDStory.cpp. When those change, change this too.
Close to the game, not equal: no bloom, no blast light on the paintings, and the dice differ.
"""
import argparse, functools, io, math, multiprocessing, pathlib, random, subprocess, tempfile, wave, zlib
import cv2
import numpy as np

import remix_levels as rl

TEX, SFX = rl.ROOT / "Saved/GameArt/tex", rl.ROOT / "Saved/GameArt/sfx"
SPRITES = rl.read_json(rl.DATA / "Sprites.json")
GLYPHS = rl.read_json(rl.DATA / "Font.json")
CATALOG = rl.read_json(rl.DATA / "Catalog.json")
STEP, MIDDLE, SAME = 1 / 30, 1000.0, -99999.0
# Layer enum in Art.h
SKY, FAR, RAYS, HILLS, BEHIND, BLOCK, TARGET, BIRD, GROUND, SMOKE, GLOW, NEAR = 0, 3, 5, 10, 20, 40, 44, 50, 60, 80, 90, 100
PLUM, GOLD, QUIET, WHITE = (0.045, 0.012, 0.06), (1.0, 0.72, 0.16), (0.80, 0.70, 0.66), (1.0, 1.0, 1.0)
PAINTED_LEFT = ("grumblin", "king")


def clamp(v, low=0.0, high=1.0):
    return max(low, min(high, v))


def lerp(a, b, t):
    return a + (b - a) * t


def smooth(t):
    t = clamp(t)
    return t * t * (3 - 2 * t)


def hexlin(text, other=(1.0, 1.0, 1.0)):
    """FLinearColor(FColor::FromHex): the text is sRGB, the result is linear light."""
    return tuple((int(text[i:i + 2], 16) / 255) ** 2.2 for i in (0, 2, 4)) if text else other


def srgb(colour):
    return tuple(max(c, 0.0) ** (1 / 2.2) for c in colour[:3])


def turned(x, y, degrees):
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    return x * c - y * s, x * s + y * c


def aspect(name):
    return SPRITES[name]["w"] / SPRITES[name]["h"] if name in SPRITES else 1.0


class Spring:
    def __init__(self):
        self.value = self.speed = 0.0

    def step(self, dt, target, stiffness=260.0, damping=14.0):
        while dt > 1e-9:
            d = min(dt, 1 / 120)
            self.speed += ((target - self.value) * stiffness - self.speed * damping) * d
            self.value += self.speed * d
            dt -= d


class Glide:
    def __init__(self, value=0.0):
        self.set(value)

    def set(self, value):
        self.start = self.to = value
        self.age = self.secs = 0.0

    def go(self, value, secs):
        self.start, self.to, self.age, self.secs = self.now(), value, 0.0, secs

    def now(self):
        return self.to if self.secs <= 0 or self.age >= self.secs else lerp(self.start, self.to, smooth(self.age / self.secs))


class Particle:
    __slots__ = "x y vx vy colour alpha life s0 s1 angle spin gravity drag streak fadein aspect bounce age".split()

    def __init__(self, x=0.0, y=0.0, colour=WHITE, alpha=1.0, life=0.5, s0=40.0, s1=0.0, angle=0.0):
        self.x, self.y, self.colour, self.alpha, self.life, self.s0, self.s1, self.angle = x, y, colour, alpha, life, s0, s1, angle
        self.vx = self.vy = self.spin = self.gravity = self.drag = self.streak = self.fadein = self.age = 0.0
        self.aspect, self.bounce = 1.0, False


class Puppet:
    def __init__(self, d, number):
        self.d, self.id, self.look = d, d.get("id", ""), d.get("look", "")
        bird = self.look == "bird"
        usual = {"bird": 190, "grumblin": 230, "king": 400, "egg": 100, "slingshot": 420, "barrel": 150, "portal": 420}.get(self.look) or (
            150 if self.look.startswith("block_") else 45 if self.look.startswith("beam_") else 130 if self.look.startswith("hat_")
            else 120 if self.look.startswith("feather") else 260)
        self.high = d.get("high", 0) if d.get("high", 0) > 0 else usual
        self.depth, self.layer = d.get("depth", 0.0), d.get("layer", 0)
        self.spot = self.start = self.to = (d.get("x", 0.0), d.get("z", 0.0))
        self.middle = (d.get("x", 0.0), d.get("z", 0.0) + 100)
        self.pose, self.rhythm = d.get("pose", ""), number * 1.7
        self.way = -1 if d.get("face") == "left" else 1 if d.get("face") == "right" else -1 if self.look in PAINTED_LEFT else 1
        self.how, self.move_age, self.move_secs, self.up = "", 0.0, 0.0, 0.0
        self.gesture, self.gesture_age, self.gesture_secs, self.power = "", 0.0, 0.0, 1.0
        self.says, self.say_age, self.say_secs = "", 0.0, 0.0
        self.turn, self.size, self.fade = Glide(d.get("turn", 0.0)), Glide(1.0), Glide(0.0 if d.get("bHidden") else 1.0)
        self.squash, self.wing_angle, self.hat_lag = Spring(), Spring(), Spring()
        self.glow, self.glow_colour, self.trail, self.trail_colour, self.trail_due = 0.0, WHITE, "", WHITE, 0.0
        self.holder, self.grip = None, (0.0, 0.0)
        self.order = (BEHIND + self.layer if self.depth > 0 else NEAR + self.layer if self.depth < 0 else GROUND + 7 + self.layer if bird
                      else GROUND + 4 + self.layer if self.look == "king" else GROUND + 3 + self.layer if self.look == "grumblin" else BLOCK + self.layer)
        self.body_wide = None  # set from the first picture, as USprite keeps its size
        self.hat, self.draws = d.get("hat", ""), []

    def moving(self):
        return self.move_age < self.move_secs

    def acts(self):
        return self.look in ("bird", "grumblin", "king")


class Scene:
    """ACutscene plus what it needs from AStage and AFx. step() is one tick; draws holds the puppet sprites of this tick."""

    def __init__(self, scene, level, seed=1, air=True):
        self.secs, self.cues = scene["secs"], sorted(scene.get("cues", []), key=lambda c: c.get("at", 0.0))
        look = level["look"]
        world = dict(next(w for w in CATALOG["worlds"] if w["id"] == level["world"]))
        self.paint_shade = hexlin(world["shade"])  # Cutscene::Begin gets the look's own weather, as Dress has it
        for key in ("air", "glow", "dust", "shade"):
            world[key] = look.get(key) or world[key]
        if look.get("rayStrength", -1) >= 0:
            world["rayStrength"] = look["rayStrength"]
        self.world, self.level, self.has_air = world, level, air
        self.rng, self.air_rng = random.Random(seed), random.Random(seed + 7)
        self.cam_x, self.cam_z, self.cam_wide, self.veil_strength = Glide(0.0), Glide(350.0), Glide(1600.0), Glide(0.0)
        self.veil_colour, self.title, self.subtitle, self.title_age, self.title_secs = (0.0, 0.0, 0.0), "", "", 0.0, 0.0
        self.flash, self.followed, self.next_cue, self.clock = 0.0, None, 0, 0.0
        self.live, self.once, self.sounds = {}, [], []
        self.spoken_until = 0.0
        self.centre, self.width = (MIDDLE, 700.0), 1600.0
        self.trauma, self.shock_at, self.shock_age, self.shock_strength = 0.0, (0.0, 0.0), 10.0, 0.0
        self.air_due, self.last_boom = 0.0, -1.0
        self.haze = hexlin(world["dust"])
        self.puppets = [Puppet(d, i + 1) for i, d in enumerate(scene.get("actors", []))]
        self.step(0.0)

    def find(self, name):
        return next((p for p in self.puppets if p.id == name), None)

    def speak(self, name):
        self.sounds.append((self.clock, name, 1.0, 1.0, 0))
        file = SFX / f"{name}_0.wav"
        if file.exists():
            with wave.open(str(file)) as w:
                self.spoken_until = self.clock + w.getnframes() / w.getframerate()

    def play_sound(self, name, volume=1.0, pitch=1.0):
        volume *= 0.25 if self.clock < self.spoken_until else 1.0
        self.sounds.append((self.clock, name, volume, pitch * self.rng.uniform(0.94, 1.06), self.rng.randrange(1 << 16)))

    def shake(self, amount):
        self.trauma = min(1.0, self.trauma + amount)

    def shock(self, at, strength):
        if self.shock_age > 0.55 * 0.5 or strength > self.shock_strength:
            self.shock_at, self.shock_strength, self.shock_age = at, strength, 0.0

    def view(self):
        """Centre and width of the wanted picture, as AStage::Frame clamps it."""
        return self.centre, self.width

    def speeches(self):
        return [(p.says, (p.middle[0] + MIDDLE, p.middle[1] + p.high * 0.5 * p.size.now()), p.say_age, p.say_secs - p.say_age)
                for p in self.puppets if p.say_age < p.say_secs]

    # ------------------------------------------------------------ cues
    def play(self, cue):
        act, who = cue.get("act", ""), self.find(cue.get("who", ""))
        x, z, secs, power = cue.get("x", SAME), cue.get("z", SAME), cue.get("secs", 0.0), cue.get("power", 1.0)
        if act == "cam":
            old = self.followed.middle if self.followed else (0, 0)
            self.followed = who
            new = who.middle if who else (0, 0)
            to_x = x if x != SAME else 0.0 if who else self.cam_x.now() + old[0]
            to_z = z if z != SAME else 0.0 if who else self.cam_z.now() + old[1]
            self.cam_x.set(self.cam_x.now() + old[0] - new[0])
            self.cam_z.set(self.cam_z.now() + old[1] - new[1])
            self.cam_x.go(to_x, secs)
            self.cam_z.go(to_z, secs)
            self.cam_wide.go(cue["wide"] if cue.get("wide", SAME) != SAME else self.cam_wide.now(), secs)
        elif act == "shake":
            self.shake(power)
        elif act == "flash":
            self.flash = power
        elif act == "veil":
            self.veil_colour = hexlin(cue.get("color", ""), self.veil_colour)
            self.veil_strength.go(power, secs)
        elif act == "title":
            self.title, self.subtitle, self.title_age, self.title_secs = cue.get("text", ""), cue.get("to", ""), 0.0, secs if secs > 0 else 2.5
            if cue.get("voice"):
                self.speak(cue["voice"])
        elif act == "sound":
            self.play_sound(cue.get("how", ""), power, cue.get("pitch", 1.0))
        elif act == "fx":
            at = who.middle if who else (0.0, 0.0)
            self.play_fx(cue, (at[0] + (x if x != SAME else 0) + MIDDLE, at[1] + (z if z != SAME else 0)))
        elif who:
            self.direct(who, cue)

    def direct(self, p, cue):
        act, how = cue.get("act", ""), cue.get("how", "")
        x, z, secs, power = cue.get("x", SAME), cue.get("z", SAME), cue.get("secs", 0.0), cue.get("power", 1.0)
        if act == "go":
            p.holder, p.start = None, p.spot
            p.to = (x if x != SAME else p.spot[0], z if z != SAME else p.spot[1])
            p.how, p.up, p.move_age, p.move_secs = how, cue.get("up", 0.0), 0.0, max(secs, 0.01)
            across = p.to[0] - p.start[0]
            if p.acts() and abs(across) > 20 and how not in ("back", "throw", "fall", "slide"):
                p.way = 1 if across > 0 else -1
            if p.acts() and how in ("hop", "fly"):
                p.squash.speed = -7.0
                self.play_sound("flap", 0.5 if p.look == "bird" else 0.3, 1.0 if p.look == "bird" else 0.6)
        elif act == "pose":
            p.pose = how
            p.squash.speed += 2.5
        elif act == "say":
            p.says, p.say_age, p.say_cue = cue.get("text", ""), 0.0, cue
            p.say_secs = secs if secs > 0 else 1.2 + len(p.says) * 0.05
            if cue.get("voice"):
                self.speak(cue["voice"])
                return
            bird, king = p.look == "bird", p.look == "king"
            self.play_sound("cry" if bird else "roar" if king else "yelp", (0.35 if king else 0.45) * power,
                            cue.get("pitch", 1.0) * (1.15 if bird else 1.0 if king else 0.9))
        elif act == "do":
            p.gesture, p.gesture_age, p.gesture_secs, p.power = how, 0.0, secs if secs > 0 else 1.0, power
        elif act == "face":
            other = self.find(cue.get("to", ""))
            p.way = -1 if how == "left" else 1 if how == "right" else -1 if other and other.spot[0] < p.spot[0] else 1
            p.squash.speed += 2.0
        elif act in ("turn", "size", "fade"):
            getattr(p, act).go(power, secs)
        elif act == "hat":
            p.hat = how
            p.squash.speed -= 4.0
        elif act == "glow":
            p.glow, p.glow_colour = power, hexlin(cue.get("color", ""), (1.0, 0.75, 0.3))
        elif act == "trail":
            p.trail, p.trail_colour = how, hexlin(cue.get("color", ""), (1.0, 0.9, 0.6))
        elif act == "squash":
            p.squash.speed -= 8.0 * power
        elif act == "give":
            p.holder = self.find(cue.get("to", ""))
            p.grip = (x if x != SAME else 0.0, z if z != SAME else 0.0)
            p.move_secs = 0.0

    # ------------------------------------------------------------ particles (Fx.cpp)
    def emit(self, kind, p):
        live = self.live.setdefault(kind, [])
        if len(live) < 700:
            live.append(p)

    def draw(self, kind, x, y, size, colour, alpha, angle=0.0, asp=1.0):
        p = Particle(x, y, colour, alpha, s0=size, s1=size, angle=angle)
        p.aspect = asp
        self.once.append((kind, p))

    def around(self, speed):
        a = self.rng.uniform(0, math.tau)
        return math.cos(a) * speed, math.sin(a) * speed

    def vary(self, value, by=0.4):
        return value * self.rng.uniform(1 - by, 1 + by)

    def puff(self, at, colour, alpha, count, speed, size):
        for _ in range(count):
            p = Particle(colour=tuple(c * h for c, h in zip(colour, self.haze)), alpha=alpha * 0.75)
            p.vx, p.vy = self.around(self.vary(speed, 0.7))
            p.vy += speed * 0.3
            p.x, p.y = at[0] + p.vx * 0.04, at[1] + p.vy * 0.04
            p.life, p.s0, p.s1 = self.vary(0.75), self.vary(size * 0.6), self.vary(size * 1.5)
            p.angle, p.spin, p.drag = self.rng.uniform(0, 360), self.rng.uniform(-70, 70), 3.0
            self.emit("smoke", p)

    def sparkle(self, at, colour, count, speed):
        for _ in range(count):
            p = Particle(*at, tuple(c * 2.4 for c in colour))
            p.vx, p.vy = self.around(self.vary(speed, 0.6))
            p.life, p.s0, p.angle, p.drag = self.vary(0.8), self.vary(110), self.rng.uniform(-20, 20), 2.5
            self.emit("star", p)

    def feathers(self, at, count, speed):
        for _ in range(count):
            p = Particle(*at)
            p.vx, p.vy = self.around(self.vary(speed, 0.6))
            p.vy += 120
            p.life, p.s0 = self.vary(1.3), self.vary(42)
            p.s1, p.angle, p.spin = p.s0 * 0.7, self.rng.uniform(0, 360), self.rng.uniform(-300, 300)
            p.drag, p.gravity = 2.6, 260
            self.emit("feather", p)

    def sparks(self, at, colour, count, speed, spread, start, direction=(0, 0), **more):
        for _ in range(count):
            p = Particle(*at, colour)
            if start:
                ox, oy = self.around(self.rng.uniform(0, start))
                p.x, p.y = p.x + ox, p.y + oy
            vx, vy = self.around(self.vary(speed, spread))
            p.vx, p.vy = vx - direction[0] * 260, vy - direction[1] * 260
            p.s1 = 0.0
            for key, value in more.items():
                setattr(p, key, self.vary(value) if key in ("life", "s0") else value)
            self.emit("spark", p)

    def impact(self, at, colour, power):
        self.emit("glow", Particle(*at, (0.7, 0.5, 0.28), 0.4, 0.16, 200 * power, 340 * power))
        tone = tuple(lerp(c, w, 0.55) * 0.8 for c, w in zip(colour, (1, 0.7, 0.3)))
        self.emit("burst", Particle(*at, tone, 0.4, 0.22, 110 * power, 330 * power, self.rng.uniform(0, 90)))
        self.emit("ring", Particle(*at, (1.4, 1.3, 1.1), 0.65, 0.34, 60, 420 * power))
        self.sparks(at, tuple(lerp(c, w, 0.6) * 2.6 for c, w in zip(colour, (1, 0.85, 0.5))), int(16 * power), 780 * power, 0.7, 0,
                    life=0.38, s0=30, streak=0.005, drag=3.5, gravity=700)
        self.puff(at, WHITE, 0.35, int(5 * power), 220, 110)

    def shatter(self, at, side, colour):
        for _ in range(int(clamp(side * side / 700, 12, 34))):
            p = Particle(at[0] + self.rng.uniform(-0.5, 0.5) * side, at[1] + self.rng.uniform(-0.5, 0.5) * side)
            p.vx, p.vy = self.around(self.vary(330, 0.8))
            p.vy += 260
            p.life, p.s0 = self.vary(1.15), self.rng.uniform(18, 58)
            p.s1, p.angle, p.spin = p.s0 * 0.5, self.rng.uniform(0, 360), self.rng.uniform(-620, 620)
            p.gravity, p.bounce, p.aspect = 1250, True, self.rng.uniform(0.6, 1.5)
            shade = self.rng.uniform(0.55, 1.35)
            p.colour = tuple(c * shade for c in colour)
            self.emit("shard", p)
        self.puff(at, tuple(c * 0.5 + 0.4 for c in colour), 0.45, 7, 240, side)

    def explosion(self, at, radius, colour):
        dim = 0.3 if self.clock - self.last_boom < 0.3 else 1.0
        self.last_boom = self.clock
        pale, full = 0.75 * min(colour), max(colour)
        deep = tuple((c - pale) * full / max(full - pale, 0.01) for c in colour)
        turn = self.rng.uniform(0, 360)
        for i in range(4):
            way = math.radians(turn + i * 120)
            cos, sin = math.cos(way), math.sin(way)
            p = Particle(at[0] + cos * radius * 0.62 * bool(i), at[1] + sin * radius * 0.62 * bool(i), deep)
            p.vx, p.vy = (cos * radius * 0.9, sin * radius * 0.9 + radius * 0.3) if i else (0.0, radius * 0.25)
            p.drag, p.age, p.life = 2.5, -0.05 * i, self.vary(0.55, 0.15) if i else 0.8
            p.s0, p.s1 = radius * (0.7 if i else 1.7), radius * (self.vary(1.5, 0.2) if i else 3.1)
            p.angle, p.spin = turn + i * 77, self.rng.uniform(-22, 22)
            self.emit("boom", p)
        tone = tuple(lerp(c, w, 0.5) * 0.8 * dim for c, w in zip(colour, (1, 0.75, 0.35)))
        self.emit("burst", Particle(*at, tone, 1.0, 0.2, radius * 1.6, radius * 3.9, turn))
        core = tuple(lerp(w, c, 0.45) for c, w in zip(colour, (0.8, 0.62, 0.4)))
        self.emit("glow", Particle(*at, core, 0.25 * dim, 0.3, radius * 1.2, radius * 2.4))
        self.emit("glow", Particle(*at, tuple(c * 0.25 * dim for c in colour), 1.0, 0.55, radius * 1.2, radius * 2.4))
        for life in (0.35, 0.55):
            self.emit("ring", Particle(*at, tuple(c * 1.1 for c in colour), 0.7 * dim, life, radius * 0.3, radius * 2.4))
        self.sparks(at, tuple(lerp(c, w, 0.5) * 3 for c, w in zip(colour, (1, 0.9, 0.6))), 26, radius * 4, 0.6, radius * 0.3,
                    life=0.6, s0=34, streak=0.004, drag=4.0, gravity=900)
        self.puff(at, (0.55, 0.48, 0.52), 0.45, 8, radius * 1.5, radius * 0.85)

    def play_fx(self, cue, at):
        how, power, text = cue.get("how", ""), cue.get("power", 1.0), cue.get("color", "")
        colour = hexlin(text, (1.0, 0.72, 0.16))
        if how == "boom":
            self.explosion(at, 200 * power, hexlin(text, (1.0, 0.36, 0.07)))
            self.shake(0.5 * power)
            self.shock(at, power)
            self.play_sound("boom", min(0.8 * power, 1.0))
        elif how == "puff":
            self.puff(at, hexlin(text), 0.65, int(9 * power), 260 * power, 130 * power)
        elif how == "sparkle":
            self.sparkle(at, colour, int(14 * power), 420 * power)
        elif how == "feathers":
            self.feathers(at, int(10 * power), 420)
        elif how == "impact":
            self.impact(at, colour, power)
        elif how == "shatter":
            self.shatter(at, 150 * power, colour)
        elif how == "ring":
            self.shock(at, power)
            self.emit("ring", Particle(*at, colour, 1.0, 0.6, 80, 700 * power))
        elif how == "confetti":
            for _ in range(int(40 * power)):
                p = Particle(*at)
                p.vx, p.vy = self.rng.uniform(-520, 520), self.rng.uniform(250, 1050)
                p.life, p.s0 = self.rng.uniform(1.4, 2.6), self.rng.uniform(22, 40)
                p.s1, p.angle, p.spin, p.drag, p.gravity = p.s0 * 0.8, self.rng.uniform(0, 360), self.rng.uniform(-500, 500), 1.2, 620
                h = self.rng.randrange(256) / 256 * 6
                p.colour = tuple(1 - 190 / 255 * clamp(min(k, 4 - k), 0, 1) for k in ((n + h) % 6 for n in (5, 3, 1)))
                self.emit("shard", p)

    # ------------------------------------------------------------ acting
    def picture(self, p):
        if not p.acts():
            return p.pose or p.look
        bird, pose = p.look == "bird", p.pose
        if not pose and p.moving() and p.how in ("fly", "hop", "fall", "throw"):
            pose = ({"fly": "fly", "hop": ""}.get(p.how, "hurt") if bird else "leap" if p.look == "king" else "fall")
        asleep = p.gesture == "sleep" and p.gesture_age < p.gesture_secs
        if not pose and p.look != "king" and (asleep or math.fmod(self.clock + p.rhythm, 3.4) < 0.13):
            pose = "blink"
        return "bird_" + (pose or "body") if bird else p.look + ("_" + pose if pose else "")

    def land(self, p, fell):
        heavy = p.look == "king"
        p.squash.speed += 9 if fell else 5
        weight = 1.0 if heavy else 0.4 if p.acts() else 0.5
        self.puff((p.spot[0] + MIDDLE, p.spot[1]), WHITE, 0.5, 12 if heavy else 5, 200 + 160 * weight, 70 + 90 * weight)
        self.shake(weight * (0.55 if fell else 0.35))
        self.play_sound("stone" if heavy else "wood", 0.25 + 0.35 * weight, 0.7 if heavy else 1.2)

    def step_puppet(self, p, dt):
        bird, acts, high = p.look == "bird", p.acts(), p.high
        ox = oy = squeeze = 0.0
        lean, flip, beating = p.turn.now(), 1.0, False
        if p.moving():
            before = clamp(p.move_age / p.move_secs)
            p.move_age += dt
            t = clamp(p.move_age / p.move_secs)
            walk, arc = p.how in ("walk", "run", "back"), p.how in ("hop", "throw", "fly")
            share = t if walk or p.how in ("hop", "throw", "fall") else smooth(t)
            top = p.up if p.up != 0 or p.how == "fly" else high * 0.8
            z = lerp(p.start[1], p.to[1], t * t) if p.how == "fall" else lerp(p.start[1], p.to[1], share) + (top * 4 * share * (1 - share) if arc else 0)
            was, p.spot = p.spot, (lerp(p.start[0], p.to[0], share), z)
            if walk:
                run = p.how == "run"
                pace = p.move_age * (15 if run else 9.5)
                oy += abs(math.sin(pace)) * high * (0.12 if run else 0.07)
                lean += math.sin(pace) * (7 if run else 5) - (6 if run else 0)
                squeeze -= abs(math.sin(pace)) * 0.05
            elif p.how == "fly" and acts:
                sx, sz = p.spot[0] - was[0], p.spot[1] - was[1]
                beating = True
                if sx * sx + sz * sz > 0.01:
                    lean += clamp(math.degrees(math.atan2(sz, abs(sx) + 0.01)), -50, 50)
                squeeze += 0.06
            elif p.how == "hop":
                beating = bird
                squeeze -= math.sin(t * math.pi) * 0.1
            elif p.how == "throw":
                lean -= 360 * t * (-p.way if p.to[0] < p.start[0] else p.way)
            if before < 1 and t >= 1:
                p.spot = p.to
                fell = p.how in ("fall", "throw")
                if fell or p.how == "hop":
                    self.land(p, fell)
        if p.gesture_age < p.gesture_secs:
            p.gesture_age += dt
            a, g = p.gesture_age, p.gesture
            much = p.power * clamp(min(a, p.gesture_secs - a) * 6)
            wave_ = lambda v: abs(math.sin(v))
            if g == "jump":
                oy += wave_(a * 7) * high * 0.28 * much
                squeeze -= (wave_(a * 7) - 0.5) * 0.16 * much
                beating = bird
            elif g == "nod":
                lean -= wave_(a * 8) * 12 * much
            elif g == "shake":
                ox += math.sin(a * 22) * 7 * much
                lean += math.sin(a * 22) * 5 * much
            elif g == "shiver":
                ox += math.sin(a * 61) * 4 * much
                squeeze += math.sin(a * 47) * 0.03 * much
            elif g == "laugh":
                oy += wave_(a * 10) * high * 0.06 * much
                squeeze += math.sin(a * 20) * 0.05 * much
                lean += 5 * much
            elif g == "sleep":
                squeeze += (0.10 + math.sin(a * 1.8) * 0.06) * much
                lean -= 7 * much
            elif g == "sad":
                squeeze += 0.13 * much
                lean -= 9 * much
            elif g == "puff":
                squeeze -= 0.1 * much
                lean += 9 * much
            elif g == "spin":
                flip = math.cos(a * 13)
            elif g == "look":
                flip = 1 if math.sin(a * 5) > 0 else -1
            elif g == "flap":
                beating = True
                oy += math.sin(a * 5) * 9 * much
            elif g == "float":
                oy += math.sin(a * 2.2) * 16 * much
                lean += math.sin(a * 1.6) * 5 * much
            elif g == "roll":
                lean -= a * 400 * p.power
            elif g == "stomp":
                beat = a * 1.9
                oy += math.sin((beat % 1) * math.pi) * high * 0.16 * much
                if math.floor(beat) != math.floor(beat - dt * 1.9):
                    self.land(p, False)
        if p.say_age < p.say_secs:
            p.say_age += dt
            squeeze += math.sin(p.say_age * 19) * 0.035 * clamp((p.say_secs * 0.7 - p.say_age) * 5)
        for g in (p.turn, p.size, p.fade):
            g.age += dt
        p.squash.step(dt, 0.0)
        if acts:
            squeeze += math.sin((self.clock + p.rhythm) * 2.6) * 0.02
        soft = clamp(1 + squeeze + p.squash.value * (0.3 if acts else 0.18), 0.55, 1.6)
        size = max(p.size.now(), 0.01)
        kx, ky = soft * size, size / soft
        if p.holder:
            h = p.holder
            p.spot = (h.middle[0] + p.grip[0] * h.way, h.middle[1] + p.grip[1] - high * 0.5)
        from_feet = high * (0.5 - {"bird": 0.067, "grumblin": 0.048, "king": 0.038}.get(p.look, 0.0))
        p.middle = (p.spot[0] + ox, p.spot[1] + oy + from_feet * ky)
        seen, degrees = p.fade.now(), lean * p.way
        mirror = p.way * (-1 if p.look in PAINTED_LEFT else 1) * (0.05 if abs(flip) < 0.05 else flip)
        sx, sy = kx * mirror, ky
        at = (p.middle[0] + MIDDLE, p.middle[1])
        name = self.picture(p)
        if p.body_wide is None:
            p.body_wide = high * aspect(name)
        hue = p.d.get("hue", 0.0)
        tint = self.paint_shade if p.depth < 0 else (0.78, 0.81, 0.88) if p.depth > 0 else WHITE
        distance = p.depth  # further from the camera when above 0
        p.draws = [dict(order=p.order, name=name, x=at[0], z=at[1], w=p.body_wide * sx, h=high * sy, turn=degrees, hue=hue,
                        tint=srgb(tint), alpha=seen, glow=p.glow * 0.6, depth=distance)]
        if bird:
            raised = p.pose in ("win", "hurt")
            p.wing_angle.step(dt, 10 + 58 * math.sin(self.clock * 21) if beating else 34 + 22 * math.sin(self.clock * 13) if raised else 0, 420, 22)
            up = p.wing_angle.value
            folded = not beating and not raised and up < 12
            wing = "wing_fold" if folded else "wing_up" if up > 25 else "wing_down" if up < -15 else "wing_out"
            swing = -clamp(up - (0 if folded else 42 if up > 25 else -38 if up < -15 else 8), -30, 30)
            side = -1 if sx < 0 else 1
            wide = high * 1.02
            tall = wide  # USprite::Add is given both sides
            reach = turned(-0.3556 * wide, 0.0, swing)
            px, py = (-0.086 * high + reach[0]) * sx, (-0.032 * high + reach[1]) * sy
            px, py = turned(px, py, degrees)
            p.draws.append(dict(order=p.order + 1, name=wing, x=at[0] + px, z=at[1] + py, w=wide * sx, h=tall * sy,
                                turn=degrees + swing * side, hue=hue, alpha=seen, depth=distance))
        if p.hat:
            p.hat_lag.step(dt, p.squash.value, 190, 9)
            lag = clamp(p.hat_lag.value - p.squash.value, -0.4, 0.4)
            head = (0.02, 0.43) if bird else (0.0, 0.41) if p.look == "king" else (-0.02, 0.4)
            wide = high * (0.62 if bird else 0.36 if p.look == "king" else 0.5)
            px, py = turned(head[0] * high * sx, head[1] * high * sy + lag * high * 0.35, degrees)
            p.draws.append(dict(order=p.order + (2 if bird else 1), name=p.hat, x=at[0] + px, z=at[1] + py, w=wide * sx,
                                h=wide / aspect(p.hat) * sy, turn=degrees + lag * 22, alpha=seen, depth=distance))
        if p.depth != 0 or seen < 0.05:
            return
        low = p.spot[1] + oy
        close = 1 - clamp(low / 280)
        across = p.body_wide * (0.62 if acts else 0.9) * p.size.now()
        self.draw("shade", at[0], at[1], high * 1.5 * p.size.now(), self.paint_shade, 0.3 * seen, 0, clamp(across / high, 0.6, 3))
        if close > 0:
            self.draw("contact", at[0], -5, 30, tuple(c * 0.4 for c in self.paint_shade), 0.75 * close * seen, 0, across * (1.9 - 0.5 * close) / 30)
        if p.glow > 0:
            pulse = p.glow * seen * (0.9 + 0.1 * math.sin(self.clock * 3))
            self.draw("glow", *at, high * 3.2 * p.size.now(), p.glow_colour, 0.35 * pulse)
        if p.trail:
            self.draw_trail(p, dt)

    def draw_trail(self, p, dt):
        kind = p.trail if p.trail in ("star", "glow", "feather", "smoke", "shard", "flame") else "dot"
        p.trail_due += dt
        r = self.rng
        while p.trail_due > 0.02:
            p.trail_due -= 0.02
            bit = Particle(p.middle[0] + MIDDLE + r.uniform(-0.2, 0.2) * p.high, p.middle[1] + r.uniform(-0.2, 0.2) * p.high,
                           p.trail_colour, 0.4 if kind == "smoke" else 0.75)
            bit.vx, bit.vy, bit.life = r.uniform(-40, 40), r.uniform(-50, 30), r.uniform(0.4, 0.9)
            bit.s0, bit.s1, bit.spin = r.uniform(0.2, 0.45) * p.high, 6, r.uniform(-200, 200)
            self.emit(kind, bit)

    def draw_air(self, dt):
        """AStage::DrawAir: light rays and whatever drifts in this world."""
        w, r = self.world, self.air_rng
        glow = hexlin(w["glow"])
        (cx, cz), width = self.view()
        for i in range(4 if w["rayStrength"] > 0 else 0):
            pulse = 0.65 + 0.35 * math.sin(self.clock * 0.45 + i * 1.9)
            self.draw("ray", cx * 0.35 + 100 + i * 760, 1150, 2500, glow, w["rayStrength"] * pulse, -26 + i * 2, 0.2 + 0.05 * (i % 3))
        air = w["air"]
        every = 0.022 if air == "snow" else 0.11 if air == "petals" else 0.05
        self.air_due += dt
        while self.air_due > every:
            self.air_due -= every
            half = width * 0.6
            p = Particle(cx + r.uniform(-half, half), cz + r.uniform(-half, half) * 0.55, glow)
            p.fadein, p.life = 0.25, r.uniform(3, 6)
            if air == "snow":
                p.y += half * 0.35
                p.vx, p.vy = r.uniform(-120, -30), r.uniform(-190, -80)
                p.s0 = p.s1 = r.random() ** 3 * 26 + 6
                p.colour, p.alpha = WHITE, 0.85
                self.emit("dot", p)
            elif air == "petals":
                p.vx, p.vy = r.uniform(60, 170), r.uniform(-60, 10)
                p.s0 = p.s1 = r.uniform(12, 26)
                p.spin, p.angle, p.alpha = r.uniform(-160, 160), r.uniform(0, 360), 0.9
                self.emit("shard", p)
                q = Particle(p.x, p.y, (1.6, 1.5, 1.0), 0.55, p.life)
                q.vx, q.vy, q.fadein, q.spin, q.angle = p.vx, p.vy, p.fadein, p.spin, p.angle
                q.s0 = q.s1 = r.uniform(10, 24)
                self.emit("glow", q)
            else:
                embers = air == "embers"
                p.vx, p.vy = (r.uniform(-40, 90), r.uniform(70, 230)) if embers else (r.uniform(-14, 14), r.uniform(4, 26))
                p.s0 = r.uniform(12, 34 if embers else 80)
                p.s1 = 2 if embers else p.s0
                p.colour, p.alpha = tuple(c * 2 for c in glow), 0.8
                self.emit("glow" if embers else "star", p)

    def step(self, dt=STEP):
        self.once = []
        self.clock += dt
        self.title_age += dt
        self.flash = max(0.0, self.flash - dt * 2.5)
        while self.next_cue < len(self.cues) and self.cues[self.next_cue].get("at", 0.0) <= self.clock + 1e-6:
            self.play(self.cues[self.next_cue])
            self.next_cue += 1
        for p in self.puppets:
            self.step_puppet(p, dt)
        for g in (self.cam_x, self.cam_z, self.cam_wide, self.veil_strength):
            g.age += dt
        with_ = self.followed.middle if self.followed else (0, 0)
        width = self.cam_wide.now()
        cx = with_[0] + math.sin(self.clock * 0.7) * 5 + self.cam_x.now() + MIDDLE
        cz = with_[1] + math.sin(self.clock * 0.9) * 4 + self.cam_z.now()
        self.centre, self.width = (cx, max(cz, width * 9 / 32 - 250)), width
        self.trauma = max(0.0, self.trauma - dt * 1.7)
        self.shock_age += dt
        if self.has_air:
            self.draw_air(dt)
        for kind, live in self.live.items():
            for p in live:
                p.age += dt
                slow = math.exp(-p.drag * dt)
                p.vx *= slow
                p.vy = p.vy * slow - p.gravity * dt
                p.x += p.vx * dt
                p.y += p.vy * dt
                p.angle += p.spin * dt
                if p.bounce and p.y < p.s0 * 0.3 and p.vy < 0:
                    p.y, p.vx, p.vy, p.spin = p.s0 * 0.3, p.vx * 0.6, p.vy * -0.42, p.spin * 0.5
            self.live[kind] = [p for p in live if p.age < p.life]


# ---------------------------------------------------------------- pictures

@functools.lru_cache(None)
def mips(name):
    """Premultiplied RGBA copies, halved down to 8 pixels."""
    img = cv2.imread(str(TEX / f"{name}.png"), cv2.IMREAD_UNCHANGED)
    if img is None:
        print(f"Missing picture '{name}'")
        img = np.zeros((8, 8, 4), np.uint8)
    img = cv2.cvtColor(img, cv2.COLOR_BGR2RGBA if img.shape[2] == 3 else cv2.COLOR_BGRA2RGBA)
    img[..., :3] = cv2.multiply(img[..., :3], cv2.merge([img[..., 3]] * 3), scale=1 / 255)
    out = [img]
    while min(img.shape[:2]) >= 16:
        img = cv2.resize(img, (img.shape[1] // 2, img.shape[0] // 2), interpolation=cv2.INTER_AREA)
        out.append(img)
    return out


def level_for(name, wide, high):
    chain = mips(name)
    for i in range(len(chain) - 1, -1, -1):
        if chain[i].shape[1] >= wide * 0.85 and chain[i].shape[0] >= high * 0.85:
            return i
    return 0


@functools.lru_cache(maxsize=256)
def recoloured(name, level, hue, sat, tint):
    """The colour part of M_Sprite: hue turns in YIQ on screen values, then the tint is laid over."""
    img = mips(name)[level]
    if not hue and sat == 1 and tint == (1, 1, 1):
        return img
    a = img.astype(np.float32)
    if hue or sat != 1:
        to_yiq = np.array([[.299, .587, .114], [.596, -.274, -.322], [.211, -.523, .312]], np.float32)
        c, s = math.cos(math.radians(hue)) * sat, math.sin(math.radians(hue)) * sat
        rot = np.array([[1, 0, 0], [0, c, -s], [0, s, c]], np.float32)
        back = np.array([[1, .956, .621], [1, -.272, -.647], [1, -1.106, 1.703]], np.float32)
        a[..., :3] = np.clip(a[..., :3] @ (back @ rot @ to_yiq).T, 0, a[..., 3:])
    a[..., :3] *= np.array(tint, np.float32)
    return np.clip(a, 0, 255).astype(np.uint8)


@functools.lru_cache(None)
def light_mips(name, level):
    """For additive particles: linear light times opacity."""
    img = mips(name)[level].astype(np.float32) / 255
    a = img[..., 3:]
    return (np.clip(img[..., :3] / np.maximum(a, 1e-3), 0, 1) ** 2.2 * a).astype(np.float32)


def warp(src, cx, cy, wide, high, turn, size):
    """src stretched to wide x high pixels (negative mirrors), turned anticlockwise, clipped to the frame. None if off it."""
    th, tw = src.shape[:2]
    c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
    kx, ky = wide / tw, high / th
    a, b, d, e = c * kx, s * ky, -s * kx, c * ky
    hx, hy = (abs(a) * tw + abs(b) * th) / 2, (abs(d) * tw + abs(e) * th) / 2
    x0, y0 = max(0, math.floor(cx - hx)), max(0, math.floor(cy - hy))
    x1, y1 = min(size[0], math.ceil(cx + hx)), min(size[1], math.ceil(cy + hy))
    if x1 <= x0 or y1 <= y0:
        return None
    m = np.array([[a, b, cx - x0 - a * (tw - 1) / 2 - b * (th - 1) / 2], [d, e, cy - y0 - d * (tw - 1) / 2 - e * (th - 1) / 2]], np.float32)
    return cv2.warpAffine(src, m, (x1 - x0, y1 - y0), flags=cv2.INTER_LINEAR), x0, y0


def over(frame, patch, x, y):
    """Premultiplied patch over the frame."""
    h, w = patch.shape[:2]
    region = frame[y:y + h, x:x + w]
    keep = cv2.merge([255 - patch[..., 3]] * 3)
    cv2.multiply(region, keep, dst=region, scale=1 / 255)
    cv2.add(region, cv2.cvtColor(patch, cv2.COLOR_RGBA2RGB), dst=region)


TO_LINEAR = ((np.arange(256) / 255.0) ** 2.2).astype(np.float32)
# picture, frames across and down, sort order, additive
KINDS = {"glow": ("fx_glow", 1, 1, GLOW, True), "spark": ("fx_spark", 1, 1, GLOW, True), "ring": ("fx_ring", 1, 1, GLOW + 2, True),
         "star": ("fx_star", 1, 1, GLOW, True), "ray": ("fx_ray", 1, 1, GLOW, True), "burst": ("fx_burst", 1, 1, GLOW, True),
         "flame": ("fx_flame", 1, 1, GLOW, True), "smoke": ("fx_smoke", 2, 2, SMOKE, False), "shard": ("fx_shard", 1, 1, SMOKE + 1, False),
         "dot": ("fx_dot", 1, 1, BIRD - 1, False), "feather": ("feather", 1, 1, SMOKE + 1, False), "shade": ("fx_glow", 1, 1, BEHIND + 5, False),
         "contact": ("fx_glow", 1, 1, GROUND + 1, False), "boom": ("fx_boom", 4, 2, SMOKE + 2, False)}


@functools.lru_cache(maxsize=512)
def cell(name, level, across, down, i, additive):
    img = light_mips(name, level) if additive else mips(name)[level]
    h, w = img.shape[0] // down, img.shape[1] // across
    return img[i // across * h:(i // across + 1) * h, i % across * w:(i % across + 1) * w]


class Renderer:
    def __init__(self, scene, width):
        self.scene, self.width, self.height = scene, width, round(width * 9 / 16)
        self.size = (self.width, self.height)
        self.set = self.dress(scene.level, scene.world)
        v, u = np.mgrid[0:self.height, 0:width].astype(np.float32)
        u, v = u / width, v / self.height
        edge = np.clip((np.hypot((u - .5) * 1.25, (v - .5) * 1.1) * 1.25 - .35) / .65, 0, 1)
        self.vignette = (edge * edge * (3 - 2 * edge) * 0.26).astype(np.float32)
        self.u, self.v = u, v

    def dress(self, level, world):
        """AStage::Dress without pieces. Each entry: order, name, x, z, width, height, depth, mirror, turn, hue, sat, tint, alpha, drift."""
        look, name = level["look"], level["world"]
        out = []

        def add(order, pic, x, z, w, h, depth, mirror=1, turn=0, tint=(1, 1, 1), alpha=1.0, drift=0, recolour=True):
            out.append((order, pic, x, z, w, h, depth, mirror, turn, look.get("hue", 0) if recolour else 0,
                        look.get("saturation", 1) if recolour else 1, tint, alpha, drift))

        def tint(key):
            t = look.get(key) or "FFFFFF"
            return tuple(int(t[i:i + 2], 16) / 255 for i in (0, 2, 4))

        def slide(shift, paint, depth):
            right = max(0, (-430 - depth * 0.268) - (MIDDLE - paint / 2))
            left = max(0, (MIDDLE + paint / 2) - (1500 + depth * 0.268))
            return clamp(shift, -left, right)

        def wide(order, pic, x, z, w, h, depth, mirror, key):
            for side in (-1, 0, 1):
                add(order, pic, x + w * side, z, w, h, depth, -mirror if side else mirror, tint=tint(key))

        flip = -1 if look.get("bFlip") else 1
        shift = look.get("skyShift", 0)
        wide(SKY, f"bg_{name}", MIDDLE + slide(shift, 11200, 6000), 640, 11200, 4800, 6000, flip, "skyTint")
        if f"far_{name}" in SPRITES:
            wide(FAR, f"far_{name}", MIDDLE + slide(shift * 0.8, 9900, 4000), 760, 9900, 3300, 4000, flip, "skyTint")
        dust = tuple(a * b for a, b in zip(srgb(hexlin(world["dust"])), tint("skyTint")))
        for depth, z, alpha, drift, w, h, order in ((3000, 330, 0.42, 420, 11000, 1500, RAYS + 2), (1100, 170, 0.20, -300, 8200, 760, HILLS + 2)):
            add(order, "fx_mist", MIDDLE, z, w, h, depth, tint=dust, alpha=alpha, drift=drift, recolour=False)
        taller = 1 + max(look.get("midLift", 0), 0) / 2600
        size = max(look.get("midScale", 1), 0.5) * taller
        mw, mh = 7800 * size, 2600 * size
        wide(HILLS, f"mid_{name}", MIDDLE + slide(look.get("midShift", 0), mw, 2200),
             860 + (mh - 2600) * 0.5 + min(look.get("midLift", 0), 0), mw, mh, 2200, flip, "midTint")
        ground = f"ground_{name}"
        deep, core = 2800 / aspect(ground), SPRITES[ground]["core"][1]
        for i in range(-2, 4):
            add(GROUND, ground, 2800 * i, -(0.5 - core) * deep, 2806, deep, 0, -1 if i % 2 else 1, tint=tint("groundTint"))
            add(GROUND - 1, ground, 2800 * i, -(1.5 - core) * deep + 4, 2806, deep, 0, 1 if i % 2 else -1, 180, tint("groundTint"))
        return out

    def place(self, x, z, depth):
        """Where a spot lands and how many pixels a centimetre is there: the camera of Stage.cpp."""
        distance = self.scene.width * 1.8660254
        near = self.width / self.scene.width * distance / max(distance + depth, 1.0)
        return self.width / 2 + (x - self.eye[0]) * near, self.height / 2 - (z - self.eye[1]) * near, near

    def sprite(self, frame, name, x, z, w, h, depth=0, turn=0, hue=0, sat=1, tint=(1, 1, 1), alpha=1.0, glow=0.0, mirror=1):
        px, py, near = self.place(x, z, depth)
        wide, high = w * near * mirror, h * near
        if alpha <= 0.004 or name not in SPRITES:
            return
        src = recoloured(name, level_for(name, abs(wide), abs(high)), hue, sat, tint)
        got = warp(src, px, py, wide, high, turn, self.size)
        if not got:
            return
        patch, x0, y0 = got
        if glow > 0:
            light = patch[..., :3].astype(np.float32) @ np.array([.3, .6, .1], np.float32) / 255
            boost = (1 + glow * np.clip((light - .53) / .42, 0, 1)) ** (1 / 2.2)
            patch[..., :3] = np.minimum(patch[..., :3] * boost[..., None], 255).astype(np.uint8)
        if alpha < 1:
            patch = cv2.multiply(patch, (alpha,) * 4)
        over(frame, patch, x0, y0)

    def particle(self, frame, light, kind, p, once):
        pic, across, down, _, additive = KINDS[kind]
        t = clamp(p.age / p.life)
        cm = lerp(p.s0, p.s1, 1 - (1 - t) ** 2)
        fade = (min(t / p.fadein, 1) if p.fadein > 0 else 1) * min((1 - t) * 2.5, 1)
        alpha = p.alpha * (fade if once or p.age > 0 else 0)
        if alpha <= 0.004 or cm <= 0.5:
            return
        px, py, near = self.place(p.x, p.y, -5)
        length = 1 + math.hypot(p.vx, p.vy) * p.streak if p.streak > 0 else p.aspect
        angle = math.degrees(math.atan2(p.vy, p.vx)) if p.streak > 0 else p.angle
        wide, high = cm * length * near, cm * near
        if px + wide + high < 0 or px - wide - high > self.width or py + wide + high < 0 or py - wide - high > self.height:
            return
        level = level_for(pic, min(wide, 4000) * across, min(high, 4000) * down)
        number = t * (across * down - 1)
        src = cell(pic, level, across, down, int(number), additive)
        if number % 1 > 0.02:
            after = cell(pic, level, across, down, min(int(number) + 1, across * down - 1), additive)
            src = cv2.addWeighted(src, 1 - number % 1, after, number % 1, 0)
        got = warp(src, px, py, wide, high, angle, self.size)
        if not got:
            return
        patch, x0, y0 = got
        h, w = patch.shape[:2]
        if additive:
            region = light[y0:y0 + h, x0:x0 + w]
            cv2.add(region, cv2.multiply(patch, (p.colour[0] * alpha, p.colour[1] * alpha, p.colour[2] * alpha, 0)), dst=region)
            self.dirty = [min(self.dirty[0], x0), min(self.dirty[1], y0), max(self.dirty[2], x0 + w), max(self.dirty[3], y0 + h)]
            return
        if kind == "boom":
            patch = self.fire(patch, p.colour, min(alpha, 1))
        else:
            r, g, b = (min(c, 4) for c in srgb(p.colour))
            patch = cv2.multiply(patch, (r * alpha, g * alpha, b * alpha, min(alpha, 1)))
        over(frame, patch, x0, y0)

    def fire(self, patch, colour, alpha):
        """M_Book with Fire on: the painted blast keeps its paint or takes the blast's colour."""
        a = patch[..., 3:].astype(np.float32) / 255
        t = TO_LINEAR[np.clip(patch[..., :3] / np.maximum(a, 1e-3), 0, 255).astype(np.uint8)]
        c = np.array(colour, np.float32)
        heat = t.max(axis=2, keepdims=True)
        glow = np.clip((t[..., :1] - t[..., 2:]) * 1.6, 0, 1)
        own = t * (1 + 2.2 * glow * heat)
        dyed = t + (c * heat * 1.5 + heat ** 7 * .4 - t) * glow
        unit = (c + .001) / np.linalg.norm(c + .001)
        other = clamp((.94 - float(unit @ (np.array([1, .42, .1]) / np.linalg.norm([1, .42, .1])))) * 9)
        rgb = np.clip(own + (dyed - own) * other, 0, 1) ** (1 / 2.2)
        a = a * alpha
        return (np.dstack([rgb * a, a]) * 255).astype(np.uint8)

    def flush(self, frame, light):
        x0, y0, x1, y1 = self.dirty
        if x1 > x0:
            region, add = frame[y0:y1, x0:x1], light[y0:y1, x0:x1]
            total = cv2.add(TO_LINEAR[region], add)
            np.minimum(total, 1, out=total)
            region[:] = (cv2.pow(total, 1 / 2.2) * 255 + 0.5).astype(np.uint8)
            add[:] = 0
        self.dirty = [self.width, self.height, 0, 0]

    def world(self):
        s = self.scene
        (cx, cz), width = s.view()
        force, t = s.trauma ** 2, s.clock * 23
        noise = lambda v: (math.sin(v * 2.1) + math.sin(v * 3.7 + 1.3) + math.sin(v * 5.9 + 4.1)) / 3
        self.eye = (cx + noise(t) * force * width * 0.045, cz + noise(t + 71.3) * force * width * 0.045)
        frame = np.zeros((self.height, self.width, 3), np.uint8)
        light = np.zeros((self.height, self.width, 3), np.float32)
        self.dirty = [self.width, self.height, 0, 0]
        items = []  # (order, -depth, sequence, is light, draw)
        for order, pic, x, z, w, h, depth, mirror, turn, hue, sat, tint, alpha, drift in self.set:
            if drift:
                x, z = x + math.sin(s.clock * 0.05) * drift, z + math.sin(s.clock * 0.13) * 30
            items.append((order, -depth, len(items), False, functools.partial(
                self.sprite, frame, pic, x, z, w, h, depth, turn, hue, sat, tint, alpha, 0.0, mirror)))
        for p in s.puppets:
            for d in p.draws:
                args = {k: v for k, v in d.items() if k != "order"}
                items.append((d["order"], -d["depth"], len(items), False, functools.partial(self.sprite, frame, **args)))
        for kind, p, once in [(k, p, False) for k, live in s.live.items() for p in live] + [(k, p, True) for k, p in s.once]:
            items.append((KINDS[kind][3], 0, len(items), KINDS[kind][4], functools.partial(self.particle, frame, light, kind, p, once)))
        items.sort(key=lambda i: i[:3])
        for *_, additive, draw in items:
            if not additive:
                self.flush(frame, light)
            draw()
        self.flush(frame, light)
        if force > 0.001:
            roll = noise(t + 139.7) * force * 3.2
            m = cv2.getRotationMatrix2D((self.width / 2, self.height / 2), roll, 1.0)
            frame = cv2.warpAffine(frame, m, self.size, borderMode=cv2.BORDER_REFLECT)
        phase = clamp(s.shock_age / 0.55)
        fade = (1 - phase) ** 2 * s.shock_strength
        if fade > 0.004:
            frame = self.ripple(frame, phase, fade)
        shade = np.array(srgb(hexlin(s.world["shade"])), np.float32) * 255
        keep = 1 - self.vignette
        frame = cv2.blendLinear(frame, np.full_like(frame, shade.astype(np.uint8)), keep, self.vignette)
        return frame

    def ripple(self, frame, phase, fade):
        """M_Lens: the ring of a blast bends the picture."""
        (cx, cz), width = self.scene.view()
        wx = 0.5 + (self.scene.shock_at[0] - cx) / width
        wy = 0.5 - (self.scene.shock_at[1] - cz) / (width * 9 / 16)
        dx, dy = (self.u - wx) * 1.7778, self.v - wy
        r = np.hypot(dx, dy) + 1e-4
        band = np.exp(-((r - 0.05 - phase * 0.75) * 16) ** 2) * fade * 0.05
        mx = ((self.u - dx / r * band * 0.5625) * self.width).astype(np.float32)
        my = ((self.v - dy / r * band) * self.height).astype(np.float32)
        return cv2.remap(frame, mx, my, cv2.INTER_LINEAR, borderMode=cv2.BORDER_REFLECT)

    # ------------------------------------------------------------ HUD (FlapHUDStory.cpp), in a 1080-high space
    def image(self, frame, name, x, y, w, h, colour=WHITE, alpha=1.0):
        k = self.height / 1080
        got = warp(mips(name)[level_for(name, w * k, h * k)], x * k, y * k, w * k, h * k, 0, self.size)
        if got:
            r, g, b = srgb(colour)
            over(frame, cv2.multiply(got[0], (r * alpha, g * alpha, b * alpha, alpha)), got[1], got[2])

    def paste(self, frame, patch, x, y):
        x0, y0 = max(0, -x), max(0, -y)
        x1, y1 = min(patch.shape[1], self.width - x), min(patch.shape[0], self.height - y)
        if x1 > x0 and y1 > y0:
            over(frame, patch[y0:y1, x0:x1], x + x0, y + y0)

    def panel(self, frame, cx, cy, w, h):
        k = self.height / 1080
        corner = min(76, min(w, h) * 0.4)
        tex = mips("panel")[level_for("panel", corner / 0.22 * k, corner / 0.22 * k)]
        xs = [round((cx - w / 2 + v) * k) for v in (0, corner, w - corner, w)]
        ys = [round((cy - h / 2 + v) * k) for v in (0, corner, h - corner, h)]
        us = [round(v * tex.shape[1]) for v in (0, .22, .78, 1)]
        vs = [round(v * tex.shape[0]) for v in (0, .22, .78, 1)]
        for j in range(3):
            for i in range(3):
                size = (xs[i + 1] - xs[i], ys[j + 1] - ys[j])
                if size[0] > 0 and size[1] > 0:
                    self.paste(frame, cv2.resize(tex[vs[j]:vs[j + 1], us[i]:us[i + 1]], size, interpolation=cv2.INTER_LINEAR), xs[i], ys[j])

    def words(self, frame, text, cx, cy, height, colour=WHITE, align=0.5, waving=0.0, alpha=1.0):
        text, k = text.upper(), self.height / 1080
        long = words_width(text, height)
        if height < 1 or not text:
            return
        atlas = mips("font")[level_for("font", height / 0.175 * 2 * k, height / 0.175 * k)]
        th, tw = atlas.shape[:2]
        x, index = cx - long * align, 0
        r, g, b = srgb(colour)
        for letter in text:
            glyph = GLYPHS.get(letter)
            if not glyph:
                x += 0.34 * height
                continue
            u, v, uw, vh, asp = glyph
            lift = waving * math.sin(self.scene.clock * 5 - index * 0.5)
            size = (max(1, round(asp * height * k)), max(1, round(height * k)))
            tile = cv2.resize(atlas[round(v * th):round((v + vh) * th), round(u * tw):round((u + uw) * tw)], size, interpolation=cv2.INTER_AREA)
            self.paste(frame, cv2.multiply(tile, (r * alpha, g * alpha, b * alpha, alpha)), round(x * k), round((cy - height / 2 + lift) * k))
            x += (asp - 0.045) * height
            index += 1

    def cover(self, frame, colour, alpha):
        if alpha > 0:
            alpha = min(alpha, 1)
            flat = np.full_like(frame, [round(c * 255) for c in srgb(tuple(min(c, 1) for c in colour))])
            cv2.addWeighted(flat, alpha, frame, 1 - alpha, 0, dst=frame)

    def hud(self, frame):
        s = self.scene
        bar_high, letters, line_high, room, corners, wide = 88, 46, 60, 640, 84, 1920
        clock, left = s.clock, s.secs - s.clock
        self.cover(frame, s.veil_colour, s.veil_strength.now())
        self.cover(frame, (1, 0.97, 0.9), s.flash)
        for text, head, age, remain in s.speeches():
            lines = wrap(text, letters, room)
            widest = max((words_width(line, letters) for line in lines), default=0)
            pop = bounce(age / 0.28) * clamp(remain / 0.12)
            if pop < 0.05:
                continue
            w, h = widest + corners * 1.25, len(lines) * line_high + corners * 0.75
            hx, hy, _ = self.place(head[0], head[1], 0)
            hx, hy = hx * 1920 / self.width, hy * 1080 / self.height
            side, top = w * 0.5 + 24, bar_high + h * 0.5 + 12
            ax = clamp(hx, side, max(side, wide - side))
            ay = clamp(hy - h * 0.5 - 46, top, 1080 - top)
            fx, fy = clamp(hx, ax - w * 0.35, ax + w * 0.35), ay + h * 0.5
            for i in range(2 if hy > fy + 20 else 0):
                dot = (17 if i else 27) * pop
                x, y = lerp(fx, hx, i * 0.6), lerp(fy + 10, hy, i * 0.6)
                self.image(frame, "fx_dot", x, y, dot + 9, dot + 9, GOLD)
                self.image(frame, "fx_dot", x, y, dot, dot, PLUM)
            self.panel(frame, ax, ay, w * pop, h * pop)
            for i, line in enumerate(lines):
                self.words(frame, line, ax, ay + (i - (len(lines) - 1) * 0.5) * line_high * pop, letters * pop)
        if s.title_age < s.title_secs and s.title:
            pop = bounce(s.title_age / 0.5) * ease((s.title_secs - s.title_age) / 0.3)
            self.image(frame, "fx_glow", wide / 2, 330, 1700, 620, PLUM, 0.75 * clamp(pop))
            fit = lambda t, h: min(h, h * (wide - 160) / max(1, words_width(t.upper(), h)))
            self.words(frame, s.title, wide / 2, 300, fit(s.title, 130) * pop, GOLD, 0.5, 5)
            self.words(frame, s.subtitle, wide / 2, 415, fit(s.subtitle, 52) * pop)
        bar = round(bar_high * ease(clock / 0.5) * self.height / 1080)
        if bar > 0:
            frame[:bar] = 0
            frame[-bar:] = 0
        self.cover(frame, PLUM, max(1 - clock / 0.35, 1 - left / 0.35))

    def frame(self):
        picture = self.world()
        self.hud(picture)
        return picture


def ease(t):
    return 1 - (1 - clamp(t)) ** 3


def bounce(t):
    t = clamp(t)
    return 1 + 3.2 * (t - 1) ** 3 + 2.2 * (t - 1) ** 2


def words_width(text, height):
    return sum((GLYPHS[c][4] - 0.045 if c in GLYPHS else 0.34) * height for c in text)


def wrap(text, height, room):
    lines = []
    for word in text.upper().split():
        if not lines or words_width(lines[-1] + " " + word, height) > room:
            lines.append(word)
        else:
            lines[-1] += " " + word
    return lines


# ---------------------------------------------------------------- files

def level_of(number):
    files = {rl.number_of(f.name): f for f in (rl.DATA / "Levels").glob("[0-9]*.json")}
    return rl.read_json(files[number])


def load(name, folder, air=True):
    """The simulation of scene "7" or "7-end"."""
    number = int(name.split("-")[0])
    return Scene(rl.read_json(pathlib.Path(folder) / f"{name}.json"), level_of(number), zlib.crc32(name.encode()), air)


def frames(sim, times):
    """Steps the scene and yields it at each wanted tick."""
    done = 0
    for tick in times:
        while done < tick:
            sim.step()
            done += 1
        yield tick * STEP


def save(path, picture):
    cv2.imwrite(str(path), cv2.cvtColor(picture, cv2.COLOR_RGB2BGR), [cv2.IMWRITE_JPEG_QUALITY, 90] if str(path).lower().endswith(".jpg") else [])


def sheet(name, folder, out):
    sim = load(name, folder)
    renderer = Renderer(sim, 640)
    ticks = [round(i * 0.75 / STEP) for i in range(int((sim.secs - 0.02) / 0.75) + 1)]
    page = np.zeros((-(-len(ticks) // 4) * 360, 4 * 640, 3), np.uint8)
    for i, time in enumerate(frames(sim, ticks)):
        picture = renderer.frame()
        for colour, thick in (((0, 0, 0), 4), ((255, 255, 255), 1)):
            cv2.putText(picture, f"{name}  {time:.2f}s", (8, 22), cv2.FONT_HERSHEY_SIMPLEX, 0.6, colour, thick, cv2.LINE_AA)
        x, y = i % 4 * 640, i // 4 * 360
        page[y:y + 360, x:x + 640] = picture
        page[y:y + 360, x] = 0
        page[y, x:x + 640] = 0
    save(out, page)
    return out


def soundtrack(sim, path):
    """The world's music at 0.4 with every sound the scene asked for on top."""
    rate = 48000
    total = round(sim.secs * rate)

    def read(file):
        with wave.open(str(file)) as w:
            data = np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(np.float32) / 32768
            data = data.reshape(-1, w.getnchannels())
            return data if data.shape[1] == 2 else np.repeat(data, 2, axis=1), w.getframerate()

    mix = np.zeros((total, 2), np.float32)
    music = SFX / f"music_{sim.world['id']}.wav"
    if music.exists():
        data, _ = read(music)
        mix += np.tile(data, (total // len(data) + 1, 1))[:total] * 0.4 * np.minimum(np.arange(total) / (0.8 * rate), 1)[:, None]
    for time, name, volume, pitch, take in sim.sounds:
        takes = [f for f in (SFX / f"{name}_{i}.wav" for i in range(4)) if f.exists()]
        if not takes:
            print(f"Missing sound '{name}'")
            continue
        data, source = read(takes[take % len(takes)])
        at = np.arange(0, len(data) - 1, pitch * source / rate)
        played = np.stack([np.interp(at, np.arange(len(data)), data[:, c]) for c in (0, 1)], axis=1)
        start = round(time * rate)
        length = min(len(played), total - start)
        if length > 0:
            mix[start:start + length] += played[:length] * volume
    with wave.open(str(path), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes((np.clip(mix, -1, 1) * 32767).astype(np.int16).tobytes())


def video(name, folder, out, width):
    width += width % 2
    silent = load(name, folder)
    count = round(silent.secs / STEP)
    for _ in frames(silent, [count]):
        pass  # A first pass only to hear the scene. The same seed gives the same sounds.
    with tempfile.TemporaryDirectory() as temp:
        sounds = pathlib.Path(temp) / "sound.wav"
        soundtrack(silent, sounds)
        sim = load(name, folder)
        renderer = Renderer(sim, width)
        command = ["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{width}x{renderer.height}",
                   "-r", "30", "-i", "-", "-i", str(sounds), "-c:v", "libx264", "-crf", "18", "-preset", "medium",
                   "-vf", "pad=ceil(iw/2)*2:ceil(ih/2)*2", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "192k", "-shortest", str(out)]
        with subprocess.Popen(command, stdin=subprocess.PIPE) as ffmpeg:
            for _ in frames(sim, range(count)):
                ffmpeg.stdin.write(renderer.frame().tobytes())
        if ffmpeg.returncode:
            raise SystemExit("ffmpeg failed")


def scene_names(words, folder):
    """"7", "7-end", "9-12" or "all". A number means the scene before the level."""
    out = []
    for word in words:
        first, _, last = word.partition("-")
        if word == "all":
            out += sorted((f.stem for f in pathlib.Path(folder).glob("[0-9]*.json")), key=lambda n: (int(n.split("-")[0]), n))
        elif last == "end":
            out.append(word)
        else:
            out += [str(n) for n in range(int(first), int(last or first) + 1) if (pathlib.Path(folder) / f"{n}.json").exists()]
    return out


def job(args):
    name, folder, out = args
    cv2.setNumThreads(1)
    number, dash, end = name.partition("-")
    return sheet(name, folder, pathlib.Path(out) / f"{int(number):03d}{dash}{end}.jpg")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("words", nargs="+", help="scene numbers, ranges, 7-end or all; with --frame the last word is the picture to write")
    p.add_argument("--sheet", help="a .jpg for one scene, or a folder")
    p.add_argument("--video", help="an .mp4 to write")
    p.add_argument("--frame", type=float, help="the time of one frame")
    p.add_argument("--width", type=int, default=960)
    p.add_argument("--scenes", default=str(rl.DATA / "Scenes"), help="folder with the scene files")
    a = p.parse_intermixed_args()
    out = a.words.pop() if a.frame is not None else None
    names = scene_names(a.words, a.scenes)
    if not names:
        raise SystemExit("No such scene")
    if a.frame is not None:
        sim = load(names[0], a.scenes)
        for _ in frames(sim, [round(a.frame / STEP)]):
            save(out, Renderer(sim, a.width).frame())
    elif a.video:
        video(names[0], a.scenes, a.video, a.width)
    elif a.sheet:
        if len(names) == 1 and a.sheet.lower().endswith((".jpg", ".png")):
            sheet(names[0], a.scenes, a.sheet)
        else:
            pathlib.Path(a.sheet).mkdir(parents=True, exist_ok=True)
            with multiprocessing.Pool() as pool:
                for done in pool.imap_unordered(job, [(n, a.scenes, a.sheet) for n in names]):
                    print(done)
    else:
        p.error("give --sheet, --video or --frame")


if __name__ == "__main__":
    main()
