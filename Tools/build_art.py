"""Turns the raw paintings and sounds in Art/raw into game-ready files (default folder Saved/GameArt).

Cuts sheets into sprites, cleans edges, draws the effect textures, builds the font, and
loops and levels the audio. Writes Content/Data/Sprites.json: per sprite its size and its
"core" (the solid part, as fractions of the image) so art lines up with collision.
Run: python Tools/build_art.py [output folder]   then import with Tools/import_assets.py
"""
import json, math, subprocess, sys, wave
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
RAW = ROOT / "Art/raw"
OUT = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "Saved/GameArt"
TEX, SFX = OUT / "tex", OUT / "sfx"
WORLDS = ("meadow", "frost", "foundry", "cosmos")
GLYPHS = ["ABCDEFGH", "IJKLMNOP", "QRSTUVWX", "YZ012345", "6789!?+'"]
ROW_EDGES = (10, 108, 205, 302, 398, 502)    # where the gaps between glyph rows fall, out of 512
RATE = 48000


def pot(n, cap):
    return min(cap, 2 ** math.ceil(math.log2(max(n, 8))))


def backdrop(name):
    """The painting at twice its size (Art/raw/large), so it stays sharp at 1440p and up."""
    base = Image.open(RAW / f"{name}.png")
    big = Image.open(RAW / f"large/{name}.webp").convert("RGB")
    if base.mode != "RGBA":
        return big
    plain = base.resize(big.size, Image.LANCZOS)
    solid = plain.getchannel("A").point(lambda v: 255 if v > 250 else 0).filter(ImageFilter.MinFilter(5))
    out = Image.composite(big, plain.convert("RGB"), solid)     # soft edges keep the original, already cleaned colour
    out.putalpha(plain.getchannel("A"))
    return out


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


def kits(manifest):
    for w in WORLDS:
        img = Image.open(RAW / f"kit_{w}.png").convert("RGBA")
        boxes = pieces(img)
        if len(boxes) != 5:
            raise SystemExit(f"kit_{w}: expected 5 objects, found {len(boxes)}")
        pillar = max(boxes, key=lambda b: (b[3] - b[1]) / (b[2] - b[0]))
        beam = max(boxes, key=lambda b: (b[2] - b[0]) / (b[3] - b[1]))
        rest = sorted((b for b in boxes if b not in (pillar, beam)), key=lambda b: b[0])
        for part, b in zip(("pillar", "beam", "block", "deco1", "deco2"), (pillar, beam, *rest)):
            save(f"{part}_{w}", tight(img.crop(b)), manifest, solid=part in ("pillar", "beam", "block"))


def sheet(file, names, manifest):
    img = Image.open(RAW / f"{file}.png").convert("RGBA")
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
    bird = Image.open(RAW / "bird_body.png").convert("RGBA")
    for reward in json.loads((ROOT / "Content/Data/Catalog.json").read_text(encoding="utf8"))["rewards"]:
        if reward["kind"] == "skin":
            save(reward["icon"], turn_hue(bird, reward["hue"]), manifest, 512)


def font(manifest):
    img = Image.open(RAW / "font.png").convert("RGBA")
    cells = {}
    size, atlas = 224, Image.new("RGBA", (2048, 1280))
    for r, row in enumerate(GLYPHS):
        for c, ch in enumerate(row):
            top, bottom = (int(v / 512 * img.height) for v in ROW_EDGES[r:r + 2])
            cell = img.crop((c * img.width // 8, top, (c + 1) * img.width // 8, bottom))
            cells[ch] = tight(cell, 2)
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


def main():
    TEX.mkdir(parents=True, exist_ok=True); SFX.mkdir(parents=True, exist_ok=True)
    m = {}
    effects(m)
    for n in ("bird_body", "bird_fly", "bird_hurt", "bird_win", "bird_wing", "grumblin", "grumblin_hurt", "king"):
        save(n, Image.open(RAW / f"{n}.png").convert("RGBA"), m)     # poses keep their shared framing
    kits(m)
    sheet("props", ["slingshot", "barrel", "feather_fire", "feather_ice", "feather_bolt", "feather_gold"], m)
    sheet("gadgets", ["pad", "portal", "egg", "balloon", "helmet", "chest"], m)
    sheet("hats", ["hat_crown", "hat_wizard", "hat_pirate", "hat_viking", "hat_tophat", "hat_aviator"], m)
    skins(m)
    gold = Image.open(TEX / "feather_gold.png").convert("RGBA")
    save("feather_void", turn_hue(gold, 85), m, 1024)             # the Black Hole feather is the gold one, recoloured
    if (RAW / "ui.png").exists():
        sheet("ui", ["star", "star_empty", "ring", "button", "panel", "feather"], m)
        save("button", deepen(Image.open(TEX / "button.png").convert("RGBA")), m, 1024)
    if (RAW / "font.png").exists():
        font(m)
    save("logo", tight(Image.open(RAW / "logo.png").convert("RGBA")), m)
    for w in WORLDS:
        save(f"bg_{w}", backdrop(f"bg_{w}"), m)
        save(f"mid_{w}", backdrop(f"mid_{w}"), m)
        g = Image.open(RAW / f"ground_{w}.png").convert("RGBA")
        cover = (np.asarray(g.getchannel("A")) > 128).mean(1)
        surface = int(np.argmax(cover > 0.9))
        g = g.crop((0, max(surface - 90, 0), g.width, g.height))
        save(f"ground_{w}", g, m)
        m[f"ground_{w}"]["core"] = [0, round(min(surface, 90) / g.height, 4), 1, 1]
    (ROOT / "Content/Data/Sprites.json").write_text(json.dumps(m, indent=1))
    with ThreadPoolExecutor(8) as pool:
        lines = list(pool.map(sound, sorted(p for p in (RAW / "audio").iterdir() if p.suffix in (".mp3", ".wav"))))
    print(len(m), "sprites,", len(lines), "sounds")
    for k, v in m.items():
        if v["core"] != [0, 0, 1, 1]: print(k, v)
    print(" | ".join(lines))


if __name__ == "__main__":
    main()
