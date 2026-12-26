"""Draws levels with the real sprites, so a map can be judged by eye without starting the game.

python Tools/build_art.py                                     # once: cuts the sprites into Saved/GameArt
python Tools/draw_maps.py 26-50 --out Saved/maps              # one picture per level
python Tools/draw_maps.py all --out Saved/maps --sheet 5      # and sheets, five maps across
The colours and layers are close to the game's, not equal: there is no light, weather or movement.
"""
import argparse, functools, math, multiprocessing, pathlib
import numpy as np
from PIL import Image, ImageDraw, ImageFont

import remix_levels as rl
from playtest import numbers

LEFT, RIGHT, FLOOR = -330, 3460, -240  # what the picture shows, in centimetres
WIDE = RIGHT - LEFT
MIDDLE, EYE, DISTANCE = (LEFT + RIGHT) / 2, FLOOR + WIDE * 9 / 32, 1.866 * WIDE  # the camera, as in Stage.cpp
GROUND = 2800
SPRITES = rl.read_json(rl.DATA / "Sprites.json")
MATERIALS = {m["id"]: m for m in rl.read_json(rl.DATA / "Catalog.json")["materials"]}


@functools.lru_cache(None)
def art(folder, name, width, height):
    """The sprite at the size it is drawn, so big pictures are only read once."""
    return Image.open(pathlib.Path(folder) / f"{name}.png").convert("RGBA").resize((max(width, 1), max(height, 1)), Image.LANCZOS, reducing_gap=2)


def painted(image, look, tint):
    """Turns and tints a painting the way the game does."""
    if not look["hue"] and look["saturation"] == 1 and tint == "FFFFFF":
        return image
    turn, sat = math.radians(look["hue"]), look["saturation"]
    a = np.asarray(image).astype(np.float32)
    c, s, k = math.cos(turn), math.sin(turn), .57735
    grey = (1 - c) / 3
    m = np.array([[c + grey, grey - k * s, grey + k * s], [grey + k * s, c + grey, grey - k * s], [grey - k * s, grey + k * s, c + grey]], np.float32)
    rgb = a[..., :3] @ m.T
    light = rgb @ np.array([.3, .59, .11], np.float32)
    rgb = light[..., None] + (rgb - light[..., None]) * sat
    rgb *= np.array([int(tint[i:i + 2], 16) / 255 for i in (0, 2, 4)], np.float32)
    return Image.fromarray(np.dstack([rgb.clip(0, 255), a[..., 3:]]).astype(np.uint8), "RGBA")


class Canvas:
    def __init__(self, level, folder, width):
        self.look, self.folder, self.scale = level["look"], folder, width / WIDE
        self.image = Image.new("RGBA", (width, round(width * 9 / 16)), (0, 0, 0, 255))

    def at(self, x, z, depth=0):
        near = self.scale * DISTANCE / (DISTANCE + depth)
        return self.image.width / 2 + (x - MIDDLE) * near, self.image.height / 2 - (z - EYE) * near, near

    def put(self, name, x, z, w=None, h=None, turn=0, flip=False, tint=None, alpha=1, depth=0):
        """Centre and size in centimetres. With one of the two sizes the sprite keeps its shape."""
        shape = SPRITES[name]["h"] / SPRITES[name]["w"]
        w, h = w or h / shape, h or w * shape
        px, py, near = self.at(x, z, depth)
        image = art(self.folder, name, round(w * near), round(h * near))
        if turn:
            image = image.rotate(turn, expand=True, resample=Image.BICUBIC)
        left, top = round(px - image.width / 2), round(py - image.height / 2)
        if flip:
            image = image.transpose(Image.FLIP_LEFT_RIGHT)
        box = max(0, -left), max(0, -top), min(image.width, self.image.width - left), min(image.height, self.image.height - top)
        if box[0] >= box[2] or box[1] >= box[3]:
            return
        image = image.crop(box)
        if tint:
            image = painted(image, self.look, tint)
        if alpha < 1:
            image.putalpha(image.getchannel("A").point(lambda v: int(v * alpha)))
        self.image.alpha_composite(image, (left + box[0], top + box[1]))

    def fitted(self, name, x, z, w, h):
        """The solid part of the sprite covers the block. Beams are painted lying down."""
        l, t, r, b = SPRITES[name]["core"]
        long, short = max(w, h), min(w, h)
        self.put(name, x, z, long / (r - l), short / (b - t), turn=90 if h > w else 0)

    def pillar(self, world, x, low, high):
        """The end by the gap keeps its cap, the other end runs out of the picture."""
        name = f"pillar_{world}"
        l, t, r, b = SPRITES[name]["core"]
        w = 150 / (r - l)
        tall = w * SPRITES[name]["h"] / SPRITES[name]["w"]
        near = self.scale
        image = painted(art(self.folder, name, round(w * near), round(tall * near)), self.look, self.look["groundTint"])
        top, bottom = round(t * image.height), round(b * image.height)
        cap = (bottom - top) // 3
        px, _, _ = self.at(x, 0)
        y0, y1 = (round(self.at(0, z)[1]) for z in (high, low))
        length = y1 - y0
        if length < 4:
            return
        body = Image.new("RGBA", (image.width, length))
        middle = image.crop((0, top + cap, image.width, bottom - cap))
        for y in range(0, length, middle.height):
            body.paste(middle, (0, y))
        body.paste(image.crop((0, top, image.width, top + cap)).crop((0, 0, image.width, min(cap, length))), (0, 0))
        if length > 2 * cap:
            body.paste(image.crop((0, bottom - cap, image.width, bottom)), (0, length - cap))
        self.clip(body, round(px - image.width / 2), y0)

    def clip(self, image, left, top):
        box = max(0, -left), max(0, -top), min(image.width, self.image.width - left), min(image.height, self.image.height - top)
        if box[0] < box[2] and box[1] < box[3]:
            self.image.alpha_composite(image.crop(box), (left + box[0], top + box[1]))

    def wind(self, w):
        layer = Image.new("RGBA", self.image.size)
        pen, up = ImageDraw.Draw(layer), w["lift"] > 0
        colour = (235, 250, 255) if up else (196, 150, 255)
        x0, y1, near = self.at(w["x"] - w["width"] / 2, 0)
        x1, y0, _ = self.at(w["x"] + w["width"] / 2, w["height"])
        pen.rectangle((x0, y0, x1, y1), fill=(*colour, 34))
        for i in range(4):
            x = x0 + (x1 - x0) * (i + .5) / 4
            for z in range(120 + 90 * (i % 2), w["height"] - 60, 260):
                y, head = self.at(0, z)[1], 24 * near * (1 if up else -1)
                pen.line((x, y + 60 * near, x, y - 60 * near), fill=(*colour, 170), width=max(1, round(9 * near)))
                tip = y - 60 * near if up else y + 60 * near
                pen.line((x - 24 * near, tip + head, x, tip, x + 24 * near, tip + head), fill=(*colour, 170), width=max(1, round(9 * near)))
        self.image.alpha_composite(layer)

    def arrows(self, g):
        """Which way a moving gate starts."""
        pen, (x, y, near) = ImageDraw.Draw(self.image), self.at(g["x"], g["gapZ"])
        reach = abs(g["travel"]) * near
        pen.line((x, y - reach, x, y + reach), fill=(255, 255, 255, 230), width=max(2, round(12 * near)))
        for way in (-1, 1):
            tip = y + way * reach
            pen.polygon((x - 30 * near, tip - way * 30 * near, x + 30 * near, tip - way * 30 * near, x, tip + way * 14 * near), fill=(255, 255, 255, 230))


def draw(level, folder, width=1280):
    c, look, world = Canvas(level, folder, width), level["look"], level["world"]
    flip = look["bFlip"]
    c.put(f"bg_{world}", 1000 + look["skyShift"], 640, 11200, 4800, flip=flip, tint=look["skyTint"], depth=6000)
    if f"far_{world}" in SPRITES:
        c.put(f"far_{world}", 1000 + look["skyShift"] * .8, 760, 9900, 3300, flip=flip, tint=look["skyTint"], depth=4000)
    size = max(look["midScale"], .5) * (1 + max(look["midLift"], 0) / 2600)
    slack = max(0, 3900 * size - 1000 - 2650)
    c.put(f"mid_{world}", 1000 + max(-slack, min(slack, look["midShift"])), 860 + 1300 * (size - 1) + min(look["midLift"], 0),
          7800 * size, 2600 * size, flip=flip, tint=look["midTint"], depth=2200)
    decos = lambda layer: [c.put(d["sprite"], d["x"], d["z"] + d["height"] * .46, h=d["height"], tint=look["groundTint"]) for d in level["decos"] if d["layer"] == layer]
    decos(0)
    for w in level.get("winds", []):
        c.wind(w)
    for g in level["gates"]:
        c.pillar(world, g["x"], 0, g["gapZ"] - g["gapSize"] / 2)
        c.pillar(world, g["x"], g["gapZ"] + g["gapSize"] / 2, 2700)
        if g.get("travel"):
            c.arrows(g)
    name = f"ground_{world}"
    deep = GROUND * SPRITES[name]["h"] / SPRITES[name]["w"]
    for i in range(-1, 3):
        c.put(name, GROUND * i, -(.5 - SPRITES[name]["core"][1]) * deep, GROUND + 6, deep, flip=i % 2 == 1, tint=look["groundTint"])
    c.put("slingshot", level["slingX"], level["slingZ"] * .53, h=level["slingZ"] * 1.2)
    c.put("bird_body", level["slingX"], level["slingZ"], h=170)
    for p in level.get("pads", []):
        if p["z"]:
            c.put("fx_glow", p["x"], p["z"], 330, 200, alpha=.35)
        c.put("pad", p["x"], p["z"] + 40, 250)
    for p in level.get("portals", []):
        c.put("portal", p["x"], p["z"], h=330)
        c.put("portal", p["toX"], p["toZ"], h=280, tint="FFB060")
    for r in level.get("rings", []):
        c.put("ring", r["x"], r["z"], h=270)
    for e in level.get("eggs", []):
        c.put("egg", e["x"], e["z"], h=95)
    for b in level["blocks"]:
        sprite = MATERIALS[b["material"]]["sprite"]
        if b.get("float"):
            c.put("balloon", b["x"], b["z"] + b["height"] * .6 + 110, h=250)
        if sprite in ("grumblin", "king"):
            c.put(sprite, b["x"], b["z"], h=b["height"] * 1.28)
            if b["material"] == "armored":
                c.put("helmet", b["x"], b["z"] + b["height"] * .45, b["height"] * .7)
        elif sprite == "barrel":
            c.put(sprite, b["x"], b["z"], b["width"] * 1.06, b["height"] * 1.06)
        else:
            ratio = max(b["width"], b["height"]) / min(b["width"], b["height"])
            c.fitted(("beam_" if ratio > 1.8 else "block_") + sprite, b["x"], b["z"], b["width"], b["height"])
    decos(1)
    return c.image.convert("RGB")


def job(args):
    path, folder, out, width = args
    level = rl.read_json(path)
    picture = draw(level, folder, width)
    picture.save(pathlib.Path(out) / f"{path.stem}.jpg", quality=90)
    return path.stem


def sheet(paths, out, columns, width):
    """Many maps on one picture, each with its number and name."""
    high = round(width * 9 / 16)
    page = Image.new("RGB", (columns * width, -(-len(paths) // columns) * high))
    font = ImageFont.load_default(max(12, width // 22))
    for i, p in enumerate(paths):
        small = Image.open(out / f"{p.stem}.jpg").resize((width, high), Image.LANCZOS, reducing_gap=2)
        words = f"{rl.number_of(p.name)}  {rl.read_json(p)['name']}"
        ImageDraw.Draw(small).text((width // 40, width // 60), words, font=font, fill="white", stroke_width=max(2, width // 200), stroke_fill=(20, 16, 40))
        page.paste(small, (i % columns * width, i // columns * high))
    return page


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("slots", nargs="+", help="numbers, ranges such as 26-50, or all")
    p.add_argument("--levels", default=str(rl.DATA / "Levels"))
    p.add_argument("--art", default=str(rl.ROOT / "Saved/GameArt/tex"))
    p.add_argument("--out", default=str(rl.ROOT / "Saved/maps"))
    p.add_argument("--width", type=int, default=1280)
    p.add_argument("--sheet", type=int, default=0, help="also make sheet.jpg with this many maps across")
    a = p.parse_args()
    files = {rl.number_of(f.name): f for f in pathlib.Path(a.levels).glob("[0-9]*.json")}
    wanted = sorted(files) if a.slots == ["all"] else [n for s in a.slots for n in numbers(s) if n in files]
    out = pathlib.Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    with multiprocessing.Pool() as pool:
        pool.map(job, [(files[n], a.art, a.out, a.width) for n in wanted], chunksize=5)
    if a.sheet:
        sheet([files[n] for n in wanted], out, a.sheet, 480).save(out / "sheet.jpg", quality=88)
    print(f"{len(wanted)} maps drawn into {out}")


if __name__ == "__main__":
    main()
