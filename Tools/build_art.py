"""Turns the raw paintings and sounds in Art/raw into game-ready files (default folder Saved/GameArt).

Cuts sheets into sprites, cleans edges, draws the effect textures, builds the font, and
loops and levels the audio. Writes Content/Data/Sprites.json: per sprite its size and its
"core" (the solid part, as fractions of the image) so art lines up with collision.
Run: python Tools/build_art.py [output folder]   then import with Tools/import_assets.py
"""
import json, math, subprocess, sys, wave
from concurrent.futures import ThreadPoolExecutor
from functools import partial
from pathlib import Path
import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
RAW = ROOT / "Art/raw"
OUT = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "Saved/GameArt"
TEX, SFX = OUT / "tex", OUT / "sfx"
WORLDS = ("meadow", "frost", "foundry", "cosmos")
GLYPHS = ["ABCDEFGH", "IJKLMNOP", "QRSTUVWX", "YZ012345", "6789!?+'"]
RATE = 48000
PLANTS = 150                                 # rows kept above the ground's edge, for its flowers

# Pose sheets, 3 across and 2 down. The first pose sets the scale: it stands this tall in the frame.
# "feet" stands every pose on one line; "middle" is for poses in the air.
BIRD = dict(names=("bird_body", "bird_blink", "bird_pulled", "bird_fly", "bird_hurt", "bird_win"),
            middle=("bird_pulled", "bird_fly", "bird_hurt", "bird_win"), frame=(1024, 1024), tall=876, feet=955, size=512)
GREMLIN = dict(names=("grumblin", "grumblin_blink", "grumblin_laugh", "grumblin_scared", "grumblin_hurt", "grumblin_fall"),
               middle=("grumblin_fall",), frame=(1280, 1024), tall=905, feet=975, size=512)
KING = dict(names=("king", "king_laugh", "king_roar", "king_hurt", "king_scared", "king_leap"),
            middle=("king_leap",), frame=(1360, 1024), tall=900, feet=985, size=1024)
WINGS = ("wing_up", "wing_out", "wing_down", "wing_fold")
WING_FRAME, WING_SHOULDER = (900, 900), (770, 450)   # the shoulder sits on this spot in every wing picture


def raw(name):
    """The storybook master when there is one, else the older picture."""
    master = ROOT / f"Art/masters/{name}.webp"
    return Image.open(master if master.exists() else RAW / f"{name}.png")


def pot(n, cap):
    return min(cap, 2 ** math.ceil(math.log2(max(n, 8))))


# Each layer is moved in OKLab: lightness, green to red, blue to yellow. It keeps every background lighter or darker than
# the bird and the gremlins, and cooler, for every kind of vision. The master paintings stay as they were painted.
GRADE = {
    "bg_meadow": (.05, -.005, -.02), "far_meadow": (.13, -.005, -.025), "mid_meadow": (-.02, -.01, -.02),
    "bg_frost": (.02, 0, -.01), "far_frost": (.04, 0, -.015), "mid_frost": (-.05, 0, -.02),
    "bg_foundry": (-.05, -.015, -.03), "far_foundry": (-.08, -.015, -.035), "mid_foundry": (-.03, -.01, -.025),
    "bg_cosmos": (.02, 0, -.02), "far_cosmos": (-.08, -.005, -.03), "mid_cosmos": (-.02, 0, -.02),
}
TO_LMS = np.array([[.4122214708, .5363325363, .0514459929], [.2119034982, .6806995451, .1073969566], [.0883024619, .2817188376, .6299787005]], np.float32)
TO_LAB = np.array([[.2104542553, .7936177850, -.0040720468], [1.9779984951, -2.4285922050, .4505937099], [.0259040371, .7827717662, -.8086757660]], np.float32)


def grade(img, shift):
    """Moves a painting in OKLab. Highlights and deep shadows move less, so nothing clips."""
    a = np.asarray(img).astype(np.float32) / 255
    lin = np.where(a[..., :3] <= .04045, a[..., :3] / 12.92, ((a[..., :3] + .055) / 1.055) ** 2.4)
    lab = np.cbrt(lin @ TO_LMS.T) @ TO_LAB.T
    room = (4 * lab[..., :1] * (1 - lab[..., :1])).clip(.15, 1)
    lab = lab + np.array(shift, np.float32) * room
    lin = ((lab @ np.linalg.inv(TO_LAB).T) ** 3 @ np.linalg.inv(TO_LMS).T).clip(0, 1)
    rgb = np.where(lin <= .0031308, 12.92 * lin, 1.055 * lin ** (1 / 2.4) - .055)
    return Image.fromarray((np.concatenate([rgb, a[..., 3:]], -1) * 255 + .5).clip(0, 255).astype(np.uint8), img.mode)


def average(name, top, bottom):
    """The mean colour of a band of a finished picture, mixed as light."""
    img = Image.open(TEX / f"{name}.png").convert("RGBA")
    a = np.asarray(img.crop((0, int(top * img.height), img.width, int(bottom * img.height))).resize((512, 256))).astype(np.float64) / 255
    seen = a[a[..., 3] > .6][:, :3]
    lin = np.where(seen <= .04045, seen / 12.92, ((seen + .055) / 1.055) ** 2.4).mean(0)
    return "".join("%02X" % round(255 * c) for c in np.where(lin <= .0031308, 12.92 * lin, 1.055 * lin ** (1 / 2.4) - .055))


def palettes():
    """Palettes.json holds what the paintings really look like, so the level checks judge the real thing."""
    path = ROOT / "Content/Data/Palettes.json"
    old = json.loads(path.read_text(encoding="utf8"))
    bands = {"sky": ("bg", 0, .75), "far": ("far", .2, .8), "mid": ("mid", .3, .9), "play": ("ground", .1, .6)}
    out = {w: {**old[w], **{k: average(f"{f}_{w}", *band) for k, (f, *band) in bands.items()}} for w in WORLDS}
    out["shared"] = {"bird": average("bird_body", 0, 1), "target": average("grumblin", 0, 1)}
    path.write_text(json.dumps(out, indent="\t") + "\n", encoding="utf8", newline="\n")


def deepen(img):
    """A deeper orange, so cream words on a button have a contrast of at least 4.5 to 1. Highlights stay."""
    a = np.asarray(img).astype(np.float32)
    rich = np.clip((a[..., :3].max(-1) - a[..., :3].min(-1)) / 160, 0, 1)[..., None]
    a[..., :3] *= 1 - rich * (1 - np.array([0.79, 0.45, 0.6], np.float32))
    return Image.fromarray(a.astype(np.uint8), "RGBA")


def bleed(img):
    """Spread edge colour into transparent pixels so filtering never shows a pale or dark fringe."""
    a = np.asarray(img).astype(np.float32) / 255
    fill, weight = a[..., :3] * a[..., 3:], a[..., 3:].copy()
    for k in (4, 16, 64):
        def blur(x):
            small = (max(img.width // k, 1), max(img.height // k, 1))
            return np.stack([np.asarray(Image.fromarray(x[..., i]).resize(small, Image.BOX).resize(img.size, Image.BILINEAR))
                             for i in range(x.shape[-1])], -1)
        c, w = blur(fill), blur(weight)
        hole = weight < 0.02
        fill = np.where(hole, c, fill)
        weight = np.where(hole, w, weight)
    rgb = np.where(a[..., 3:] > 0.02, a[..., :3], fill / np.maximum(weight, 1e-4))
    return Image.fromarray((np.concatenate([rgb.clip(0, 1), a[..., 3:]], -1) * 255 + 0.5).astype(np.uint8), "RGBA")


def tight(img, pad=6):
    box = img.getchannel("A").point(lambda v: 255 if v > 16 else 0).getbbox()
    return img.crop((max(box[0] - pad, 0), max(box[1] - pad, 0), min(box[2] + pad, img.width), min(box[3] + pad, img.height)))


def core(img, cover=0.6):
    """The solid middle: rows and columns mostly covered by paint, ignoring leaves and icicles."""
    a = np.asarray(img.getchannel("A")) > 128
    rows, cols = a.mean(1), a.mean(0)
    r, c = np.where(rows > cover * rows.max())[0], np.where(cols > cover * cols.max())[0]
    return [round(float(v), 4) for v in (c[0] / img.width, r[0] / img.height, (c[-1] + 1) / img.width, (r[-1] + 1) / img.height)]


def save(name, img, manifest, cap=4096, solid=False):
    if img.mode == "RGBA":
        img = bleed(img)
    manifest[name] = {"w": img.width, "h": img.height, "core": core(img) if solid else [0, 0, 1, 1]}
    img.resize((pot(img.width, cap), pot(img.height, cap)), Image.LANCZOS).save(TEX / f"{name}.png")


def pieces(img, count=5, step=8, grow=1):
    """Bounding boxes of the separate objects; small loose bits join whichever object is nearest."""
    small = np.asarray(img.getchannel("A").resize((img.width // step, img.height // step), Image.BOX)) > 40
    m = small.copy()
    for _ in range(grow):
        m = m | np.roll(m, 1, 0) | np.roll(m, -1, 0) | np.roll(m, 1, 1) | np.roll(m, -1, 1)
    seen, found = np.zeros_like(m), []
    for y, x in zip(*np.where(m)):
        if seen[y, x]:
            continue
        stack, cells = [(y, x)], []
        seen[y, x] = True
        while stack:
            cy, cx = stack.pop()
            cells.append((cy, cx))
            for ny, nx in ((cy + 1, cx), (cy - 1, cx), (cy, cx + 1), (cy, cx - 1)):
                if 0 <= ny < m.shape[0] and 0 <= nx < m.shape[1] and m[ny, nx] and not seen[ny, nx]:
                    seen[ny, nx] = True
                    stack.append((ny, nx))
        c = np.array(cells)
        found.append((len(cells), c[:, 1].min() * step, c[:, 0].min() * step, (c[:, 1].max() + 1) * step, (c[:, 0].max() + 1) * step))
    found = [list(f[1:]) for f in sorted(found, reverse=True) if f[0] > 6]
    big = found[:count]
    for b in found[count:]:
        gap = [max(o[0] - b[2], b[0] - o[2], 0) + max(o[1] - b[3], b[1] - o[3], 0) for o in big]
        o = big[int(np.argmin(gap))]
        o[:] = [min(o[0], b[0]), min(o[1], b[1]), max(o[2], b[2]), max(o[3], b[3])]
    return big


def parts(img, step=8):
    """Every separate object as (box, picture of only that object), biggest first."""
    alpha = np.asarray(img.getchannel("A"))
    small = np.asarray(img.getchannel("A").resize((img.width // step, img.height // step), Image.BOX)) > 24
    label, n = np.zeros(small.shape, np.int32), 0
    for y, x in zip(*np.where(small)):
        if label[y, x]:
            continue
        n += 1
        stack = [(y, x)]
        label[y, x] = n
        while stack:
            cy, cx = stack.pop()
            for ny in range(max(cy - 1, 0), min(cy + 2, small.shape[0])):
                for nx in range(max(cx - 1, 0), min(cx + 2, small.shape[1])):
                    if small[ny, nx] and not label[ny, nx]:
                        label[ny, nx] = n
                        stack.append((ny, nx))
    out = []
    for i in np.argsort(-np.bincount(label.ravel())[1:]) + 1:
        mask = Image.fromarray(((label == i) * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(3)).resize(img.size, Image.NEAREST)
        only = img.copy()
        only.putalpha(Image.fromarray(np.where(np.asarray(mask) > 0, alpha, 0).astype(np.uint8)))
        out.append((only.getchannel("A").point(lambda v: 255 if v > 60 else 0).getbbox(), only))
        if len(out) >= 6:
            break
    return [p for p in out if p[0]]


def poses(file, spec):
    """Cuts a pose sheet. Every pose gets the same frame and scale, so the game can swap them freely.
    Only the biggest object per pose is kept, which drops painted stars and sweat; the game draws its own."""
    img = raw(file).convert("RGBA")
    cell, out = (img.width // 3, img.height // 2), {}
    found = sorted(parts(img)[:6], key=lambda p: ((p[0][1] + p[0][3]) // 2 // cell[1], p[0][0]))
    if len(found) != 6:
        raise SystemExit(f"{file}: expected 6 poses, found {len(found)}")
    k = spec["tall"] / (found[0][0][3] - found[0][0][1])
    for name, (box, only) in zip(spec["names"], found):
        cut = only.crop(box)
        cut = cut.resize((round(cut.width * k), round(cut.height * k)), Image.LANCZOS)
        weight = np.asarray(cut.getchannel("A")).sum(0).astype(np.float64)
        mass = (weight * np.arange(cut.width)).sum() / weight.sum()          # the body, not a cape or an ear, sits in the middle
        x = round(spec["frame"][0] / 2 - (mass + cut.width / 2) / 2)
        y = round(spec["feet"] - (spec["tall"] + cut.height) / 2) if name in spec["middle"] else spec["feet"] - cut.height
        x, y = (min(max(v, 0), max(room, 0)) for v, room in ((x, spec["frame"][0] - cut.width), (y, spec["frame"][1] - cut.height)))
        over = max(-x, x + cut.width - spec["frame"][0], -y, y + cut.height - spec["frame"][1], 0)
        if over:
            print(f"  {name} sticks {over} px out of its frame")
        out[name] = Image.new("RGBA", spec["frame"])
        out[name].paste(cut, (x, y))
    return out


def wings():
    """Four wing pictures with the shoulder on one spot."""
    found = sorted(parts(raw("wing_poses").convert("RGBA"))[:4], key=lambda p: p[0][0])
    out = {}
    for name, (box, only) in zip(WINGS, found, strict=True):
        cut = only.crop(box)
        tuft = np.asarray(cut.getchannel("A"))[:, -110:] > 128               # the round shoulder is the right end
        rows = np.where(tuft.any(1))[0]
        out[name] = Image.new("RGBA", WING_FRAME)
        out[name].paste(cut, (WING_SHOULDER[0] - (cut.width - 75), WING_SHOULDER[1] - int(rows.mean())))
    return out


def kits(manifest):
    for w in WORLDS:
        img = raw(f"kit_{w}").convert("RGBA")
        boxes = pieces(img)
        if len(boxes) != 5:
            raise SystemExit(f"kit_{w}: expected 5 objects, found {len(boxes)}")
        pillar = max(boxes, key=lambda b: (b[3] - b[1]) / (b[2] - b[0]))
        beam = max(boxes, key=lambda b: (b[2] - b[0]) / (b[3] - b[1]))
        rest = sorted((b for b in boxes if b not in (pillar, beam)), key=lambda b: b[0])
        for part, b in zip(("pillar", "beam", "block", "deco1", "deco2"), (pillar, beam, *rest)):
            cut = tight(img.crop(b))
            if part == "beam":                                                # caps that stick out past the straight part are cut off
                x0, _, x1, _ = core(cut)
                cut = cut.crop((round(x0 * cut.width) - 3, 0, round(x1 * cut.width) + 3, cut.height))
            save(f"{part}_{w}", cut, manifest, solid=part in ("pillar", "beam", "block"))


def sheet(file, names, manifest):
    img = raw(file).convert("RGBA")
    boxes = pieces(img, len(names))
    boxes.sort(key=lambda b: (b[1] + b[3] > img.height, b[0]))     # top row first, then left to right
    for n, b in zip(names, boxes, strict=True):
        save(n, tight(img.crop(b)), manifest, 1024)


def turn_hue(img, degrees):
    """Same turn as the game's sprite material (YIQ), so an icon shows the exact colours the bird will wear."""
    a = np.asarray(img).astype(np.float32) / 255
    to = np.array([[.299, .587, .114], [.596, -.274, -.322], [.211, -.523, .312]], np.float32)
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    spin = np.array([[1, 0, 0], [0, c, -s], [0, s, c]], np.float32)
    rgb = a[..., :3] @ (np.linalg.inv(to) @ spin @ to).T
    return Image.fromarray((np.concatenate([rgb.clip(0, 1), a[..., 3:]], -1) * 255 + 0.5).astype(np.uint8), "RGBA")


def skins(manifest):
    """One icon per bird colour, listed in the catalog."""
    bird = poses("bird_poses", BIRD)["bird_body"]
    for reward in json.loads((ROOT / "Content/Data/Catalog.json").read_text(encoding="utf8"))["rewards"]:
        if reward["kind"] == "skin":
            save(reward["icon"], turn_hue(bird, reward["hue"]), manifest, 512)


def runs(line):
    """Where a row of yes and no is yes, as (start, end)."""
    edge = np.flatnonzero(np.diff(np.concatenate([[0], line.astype(np.int8), [0]])))
    return [(a, b) for a, b in zip(edge[::2], edge[1::2]) if b - a > 6]


def font(manifest):
    img = raw("font").convert("RGBA")
    cells = {}
    size, atlas = 224, Image.new("RGBA", (2048, 1280))
    ink = np.asarray(img.getchannel("A")) > 40
    for row, (top, bottom) in zip(GLYPHS, runs(ink.any(1)), strict=True):
        for ch, (left, right) in zip(row, runs(ink[top:bottom].any(0))):           # a sign after the last one we know is left out
            cells[ch] = tight(img.crop((left - 4, top - 4, right + 4, bottom + 4)), 2)
    assert len(cells) == 40, "the letters could not be told apart"
    cap = np.median([g.height for ch, g in cells.items() if ch.isalnum()])
    out = {}
    for i, (ch, g) in enumerate(cells.items()):
        # Letters all share one height; punctuation keeps its natural size.
        k = size / (g.height if ch.isalnum() or ch in "!?" else cap)
        g = g.resize((min(248, round(g.width * k)), max(1, round(g.height * k))), Image.LANCZOS)
        x, y = (i % 8) * 256 + 4, (i // 8) * 256 + 16
        dy = {"+": (size - g.height) // 2}.get(ch, 0)
        atlas.paste(g, (x, y + dy))
        out[ch] = [x / 2048, y / 1280, g.width / 2048, size / 1280, round(g.width / size, 4)]
    atlas = bleed(atlas)
    atlas.resize((2048, 1024), Image.LANCZOS).save(TEX / "font.png")
    (ROOT / "Content/Data/Font.json").write_text(json.dumps(out, indent=1))


def effects(manifest):
    n = 512
    y, x = np.mgrid[0:n, 0:n] / (n - 1) * 2 - 1
    d = np.hypot(x, y)
    edge = np.clip(1 - np.maximum(abs(x), abs(y)), 0, 1).clip(0, 0.08) / 0.08
    rng = np.random.default_rng(7)
    cloud = sum(np.asarray(Image.fromarray(rng.random((k, k)).astype(np.float32)).resize((n, n), Image.BICUBIC)) / k ** 0.7 for k in (4, 8, 16, 32))
    cloud = (cloud - cloud.min()) / np.ptp(cloud)
    shapes = {
        "glow": np.exp(-d * d * 5) * (1 - d).clip(0, 1) ** 0.5,
        "spark": np.exp(-(y * 9) ** 2) * (1 - abs(x)).clip(0, 1) ** 1.2,
        "smoke": ((1 - d) * 1.5).clip(0, 1) ** 1.7 * (0.5 + 0.7 * cloud).clip(0, 1),
        "ring": np.exp(-((d - 0.82) * 14) ** 2) + 0.35 * np.exp(-((d - 0.70) * 7) ** 2),
        "star": (np.exp(-(abs(x * y) * 90) ** 0.8) * (1 - d).clip(0, 1) ** 1.2),
        "shard": ((0.75 - abs(x) * 1.6 - (y + 0.1).clip(0, 2) * 0.55 - (-y - 0.35).clip(0, 2) * 1.8) * 14).clip(0, 1),
        "ray": np.exp(-(x * 2.6 / (0.45 + 0.55 * (y + 1) / 2)) ** 2) * np.sin(np.clip((y + 1) / 2, 0, 1) * np.pi) ** 0.8,
        "dot": ((0.8 - d) * 12).clip(0, 1),
        "band": np.clip((0.92 - np.abs(y)) * 12, 0, 1),
        "wind": np.exp(-((y - 0.12 * np.sin(x * 3)) * 26) ** 2) * (1 - x * x).clip(0, 1),
    }
    for name, a in shapes.items():
        a = (np.maximum(a, 0) * edge).clip(0, 1)
        img = np.full((n, n, 4), 255, np.uint8)
        img[..., 3] = (a * 255).astype(np.uint8)
        Image.fromarray(img, "RGBA").save(TEX / f"fx_{name}.png")
        manifest[f"fx_{name}"] = {"w": n, "h": n, "core": [0, 0, 1, 1]}


def mist(manifest):
    """A long bank of mist: soft lumps that thin out upwards and to both ends."""
    w, h = 2048, 512
    rng = np.random.default_rng(11)
    lumps = sum(np.asarray(Image.fromarray(rng.random((b, a)).astype(np.float32)).resize((w, h), Image.BICUBIC)) * k
                for a, b, k in ((9, 3, 1), (20, 6, .6), (44, 12, .32), (96, 26, .15)))
    lumps = (lumps - lumps.min()) / np.ptp(lumps)
    y, x = np.mgrid[0:h, 0:w] / np.array([h - 1, w - 1])[:, None, None]
    body = np.sin(np.clip(y * 1.05, 0, 1) * np.pi) ** 1.3 * np.clip(np.minimum(x, 1 - x) * 5, 0, 1)
    img = np.full((h, w, 4), 255, np.uint8)
    img[..., 3] = (np.clip(body * (lumps * 1.7 - .35), 0, 1) * 255).astype(np.uint8)
    Image.fromarray(img, "RGBA").save(TEX / "fx_mist.png")
    manifest["fx_mist"] = {"w": w, "h": h, "core": [0, 0, 1, 1]}


def painted_effects(manifest):
    """The painted blast and smoke animations, and the painted light shapes that replace the computed ones."""
    def put(name, img):
        bleed(img).save(TEX / f"{name}.png")
        manifest[name] = {"w": img.width, "h": img.height, "core": [0, 0, 1, 1]}

    def cells(file, size):
        img = raw(file).convert("RGBA")
        side = img.width // 4
        for i in range(8):
            cell = img.crop((i % 4 * side, i // 4 * side, (i % 4 + 1) * side, (i // 4 + 1) * side)).resize((size, size), Image.LANCZOS)
            rim = np.minimum.outer(*[np.minimum(np.arange(size), np.arange(size)[::-1])] * 2)
            a = np.asarray(cell.getchannel("A")) * np.clip(rim / (size * .03), 0, 1)     # nothing leaks into the next frame
            cell.putalpha(Image.fromarray(a.astype(np.uint8)))
            yield cell

    book = Image.new("RGBA", (2048, 1024))
    for i, cell in enumerate(cells("fx_boom", 512)):
        book.paste(cell, (i % 4 * 512, i // 4 * 512))
    put("fx_boom", book)
    light = list(cells("fx_light", 512))
    smoke = Image.new("RGBA", (1024, 1024))
    for i in range(4):
        smoke.paste(light[i], (i % 2 * 512, i // 2 * 512))
    put("fx_smoke", smoke)
    for name, i in (("burst", 4), ("ring", 5), ("flame", 7)):
        put(f"fx_{name}", light[i])


def decode(path):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", str(path), "-f", "f32le", "-ac", "2", "-ar", str(RATE), "-"], capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).reshape(-1, 2)


def write(path, x):
    with wave.open(str(path), "wb") as f:
        f.setnchannels(x.shape[1]); f.setsampwidth(2); f.setframerate(RATE)
        f.writeframes((x.clip(-1, 1) * 32767).astype("<i2").tobytes())


def sound(path):
    x = decode(path)
    level = np.abs(x).max(1)
    if path.stem.startswith("music"):
        win = RATE // 2
        rms = np.sqrt((x[: len(x) // win * win] ** 2).mean(1).reshape(-1, win).mean(1))
        loud = np.where(rms > 0.45 * np.median(rms))[0]          # drop a quiet intro or fade-out
        x = x[loud[0] * win:(loud[-1] + 1) * win]
        fade, t = RATE * 2, np.linspace(0, np.pi / 2, RATE * 2)[:, None]
        tail = x[-fade:] * np.cos(t) + x[:fade] * np.sin(t)       # the end blends into the start
        x = np.concatenate([x[fade:-fade], tail])
        x = x * min(0.13 / np.sqrt((x ** 2).mean()), 0.9 / np.abs(x).max())
    elif path.stem.startswith("voice"):                         # already trimmed; whispers stay a little softer than shouts
        x = x.mean(1, keepdims=True)
        active = max(np.sqrt(np.sort(x[:, 0] ** 2)[-len(x) // 3:].mean()), 1e-5)
        x = 0.89 * np.tanh(x * 0.25 * (active / 0.15) ** 0.35 / active / 0.89)
    else:
        start = max(int(np.argmax(level > 0.03 * level.max())) - 96, 0)
        end = len(level) - int(np.argmax(level[::-1] > 0.01 * level.max()))
        x = x[start:end].mean(1, keepdims=True).copy()
        n = min(len(x) // 4, RATE // 25)
        x[-n:] *= np.linspace(1, 0, n)[:, None]
        active = np.sqrt(np.sort(x[:, 0] ** 2)[-len(x) // 3:].mean())
        x = 0.89 * np.tanh(x * 0.3 / max(active, 1e-5))          # rounds off spikes so short cracks stay loud
    write(SFX / f"{path.stem}.wav", x)
    return f"{path.stem} {len(x) / RATE:.2f}s rms {np.sqrt((x ** 2).mean()):.2f}"


SHEETS = {
    "props": ["slingshot", "barrel", "feather_fire", "feather_ice", "feather_bolt", "feather_gold"],
    "gadgets": ["pad", "portal", "egg", "balloon", "helmet", "chest"],
    "hats": ["hat_crown", "hat_wizard", "hat_pirate", "hat_viking", "hat_tophat", "hat_aviator"],
    "ui": ["star", "star_empty", "ring", "button", "panel", "feather"],
}


def cast(m, file, spec):
    for n, img in poses(file, spec).items():
        save(n, img, m, spec["size"])


def flap(m):
    for n, img in wings().items():
        save(n, img, m, 512)


def title(m):
    save("logo", tight(raw("logo").convert("RGBA")), m, 2048)


def void_feather(m):
    """The Black Hole feather is the gold one, recoloured. The button gets its deeper orange."""
    save("feather_void", turn_hue(Image.open(TEX / "feather_gold.png").convert("RGBA"), 85), m, 1024)
    save("button", deepen(Image.open(TEX / "button.png").convert("RGBA")), m, 1024)


def scenery(m, kind, w):
    name = f"{kind}_{w}"
    if kind != "ground":
        return save(name, grade(raw(name), GRADE[name]), m, *((2048,) if kind == "far" else ()))
    g = raw(name).convert("RGBA")
    surface = int(np.argmax((np.asarray(g.getchannel("A")) > 128).mean(1) > 0.9))
    g = g.crop((0, max(surface - PLANTS, 0), g.width, g.height))
    save(name, g, m)
    m[name]["core"] = [0, round(min(surface, PLANTS) / g.height, 4), 1, 1]


def main():
    TEX.mkdir(parents=True, exist_ok=True); SFX.mkdir(parents=True, exist_ok=True)
    m = {}
    # Every job reads its own sheet, so they run side by side.
    jobs = [partial(f, m) for f in (effects, mist, painted_effects, kits, skins, font)]
    jobs += [partial(cast, m, file, spec) for file, spec in (("bird_poses", BIRD), ("grumblin_poses", GREMLIN), ("king_poses", KING))]
    jobs += [partial(sheet, file, names, m) for file, names in SHEETS.items()]
    jobs += [partial(scenery, m, kind, w) for w in WORLDS for kind in ("bg", "mid", "far", "ground")]
    jobs += [partial(flap, m), partial(title, m)]
    with ThreadPoolExecutor(12) as pool:
        for job in [pool.submit(j) for j in jobs]:
            job.result()
    void_feather(m)
    palettes()
    m = dict(sorted(m.items()))
    (ROOT / "Content/Data/Sprites.json").write_text(json.dumps(m, indent=1))
    with ThreadPoolExecutor(8) as pool:
        lines = list(pool.map(sound, sorted(p for p in (RAW / "audio").iterdir() if p.suffix in (".mp3", ".wav"))))
    print(len(m), "sprites,", len(lines), "sounds")
    for k, v in m.items():
        if v["core"] != [0, 0, 1, 1]: print(k, v)
    print(" | ".join(lines))


if __name__ == "__main__":
    main()
