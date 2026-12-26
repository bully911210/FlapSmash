"""Checks from the level files alone that every villain is in view and uncovered while the player aims.

python Tools/view_from_data.py            # every level, on five screen shapes, with and without power icons
It copies the camera (AFlapGameMode::FrameLevel, AStage::Frame) and the parts of AFlapHUD::DrawStatus that lie over the level.
Villains stand where the file puts them. Where they roll to later is only seen by check_view.py, in the real game.
"""
import itertools, sys

import remix_levels as rl

LEFT, ROOM, BOTTOM, CEILING, CLOSEST, SHAPE = -430, 230, -60, 1900, 1900, 9 / 16
SCREENS = {"PC": (9 / 16, False), "wide PC": (9 / 21, False), "phone": (9 / 20, True), "old phone": (9 / 16, True), "tablet": (3 / 4, True)}
FONT = rl.read_json(rl.DATA / "Font.json")
POWERS = 4


def words_width(text, height):
    return sum((FONT[c][4] - .045 if c in FONT else .34) * height for c in text.upper())


def stands(level):
    """Every set of villains to check: all of them, each one alone, and the king on each of his spots."""
    blocks = [b for b in level["blocks"] if b["material"] in ("target", "armored", "king")]
    boxes = [(b["x"], b["z"], b["width"] / 2, b["height"] / 2 + b.get("float", 0)) for b in blocks]
    sets = [boxes] + [[b] for b in boxes]
    king = next((b for b in blocks if b["material"] == "king"), None)
    for s in level.get("kingSpots", []) if king else []:
        sets.append([(s["x"], s["z"], king["width"] / 2, king["height"] / 2)] + [x for x, b in zip(boxes, blocks) if b is not king])
    return sets


def frame(level, villains, powers):
    """Centre and width of the view while aiming."""
    king = next((b for b in level["blocks"] if b["material"] == "king"), None)
    edges = [b["x"] + b["width"] / 2 for b in level["blocks"]] + [s["x"] + king["width"] / 2 for s in level.get("kingSpots", []) if king]
    edge = max([1500] + [e + ROOM for e in edges])
    right = max([edge] + [x + w + ROOM for x, _, w, _ in villains])
    top = min(max(z + h + ROOM for _, z, _, h in villains), CEILING)
    across = max(right - LEFT, (top - BOTTOM) / SHAPE, CLOSEST)
    if powers:
        for x, z, w, h in villains:
            share = .3 if z - h < BOTTOM + .13 * across else .24
            across = max(across, (right - (x - w)) / (1 - share))
    half = across * SHAPE / 2
    high = min(max(640, top - half), half + BOTTOM)
    return max(right - across / 2, LEFT + across / 2), max(high, half - 250), across


def parts(level, wide, touch, powers):
    """What lies over the level, as (name, left, top, right, bottom) on a screen 1080 high."""
    edge, key = (90, 92) if touch else (0, 62)
    out, score = [], words_width("000000", 60)
    out.append(("score", wide - edge - 48 - score, 28, wide - edge - 48, 88))
    x, step = wide - edge - 48 - max(200, score) - key * 2.9 / 2, key * 2.9
    for name in ["PAUSE"] if touch else ["RETRY", "PAUSE"]:
        half = max(words_width(name, key * .42) + key * .95, key * 2) / 2
        out.append((name, x - half, 58 - key / 2, x + half, 58 + key / 2 + 7))
        x -= step
    apart = min(74, (x + step / 2 - edge - 140) / max(1, level["birds"] - 1))
    out += [("bird", edge + 31 + i * apart, 25, edge + 125 + i * apart, 119) for i in range(level["birds"])]
    out += [("feather", edge + 40 + i * 48, 124, edge + 92 + i * 48, 192) for i in range(level["flaps"])]
    hint = words_width("PULL THE BIRD BACK AND LET GO", 38) / 2
    out.append(("hint", wide / 2 - hint, 123, wide / 2 + hint, 161))
    if powers and touch:
        out += [("power", edge + 40, 712 - 124 * i - 116, edge + 156, 712 - 124 * i) for i in range(POWERS)]
    elif powers:
        x = 92
        for i in range(POWERS):
            size = 84 if i else 128
            out.append(("power", x - size / 2, 985 - size / 2, x + size / 2, 985 + size / 2))
            x += size / 2 + 62
    return out


def errors(level):
    found = set()
    for villains, powers, (screen, (shape, touch)) in itertools.product(stands(level), (False, True), SCREENS.items()):
        cx, cz, across = frame(level, villains, powers)
        tall, wide = across * max(1, shape / SHAPE) * SHAPE, 1080 / shape
        over = parts(level, wide, touch, powers)
        king = next((k for k in villains if k[2] == 125), None) if level.get("kingSpots") else None
        if king:  # his health bar rides above his head
            kx = min(max((king[0] - cx) / tall * 1080 + wide / 2, 170), wide - 170)
            ky = max(122, 540 - (king[1] + king[3] + 60 - cz) / tall * 1080 - 20)
            over.append(("the king's bar", kx - 122, ky - 29, kx + 122, ky + 29))
        for x, z, w, h in villains:
            if abs(x - cx) + w > across / 2 or abs(z - cz) + h > across * SHAPE / 2:
                found.add(f"a villain at {x:.0f}, {z:.0f} is out of view")
            l, r = ((x + s * w - cx) / tall * 1080 + wide / 2 for s in (-1, 1))
            t, b = (540 - (z + s * h - cz) / tall * 1080 for s in (1, -1))
            for name, pl, pt, pr, pb in over:
                if max(0, min(r, pr) - max(l, pl)) * max(0, min(b, pb) - max(t, pt)) > .1 * (r - l) * (b - t):
                    found.add(f"a villain at {x:.0f}, {z:.0f} is behind {name} on a {screen}")
    return sorted(found)


def main():
    bad = 0
    files = sorted((rl.DATA / "Levels").glob("*.json"), key=lambda f: rl.number_of(f.name))
    for f in files:
        for e in errors(rl.read_json(f)):
            bad += 1
            print(f"{f.stem}: {e}")
    print(f"{len(files)} levels checked, {bad} problems")
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
