"""Builds each world's palette in OKLCH and checks it, including for colour-blind players.

Rules: background layers step evenly in lightness and stay low in chroma. The bird and the target keep
one colour in every world, and must stand out from every background layer under normal vision and three
kinds of colour blindness. Writes Content/Data/Palettes.json. Run: python Tools/palette.py
"""
import json, math, pathlib, sys

HERO = (0.76, 0.175, 58)      # warm orange, lightness, chroma, hue
TARGET = (0.68, 0.21, 15)       # coral red-pink
MIN_DISTANCE = 0.16           # OKLab distance the bird and target must keep from each layer
MIN_STEP = 0.07               # lightness gap between neighbouring layers

# Harmony: split-complementary to the bird, so the background hue always opposes the action hue.
WORLDS = {
    "meadow":  dict(harmony="complementary",       sky=(0.94, 0.040, 215), far=(0.87, 0.060, 212), mid=(0.80, 0.085, 222), play=(0.36, 0.080, 165), accent=(0.90, 0.15, 98)),
    "frost":   dict(harmony="split-complementary", sky=(0.93, 0.035, 285), far=(0.86, 0.065, 275), mid=(0.79, 0.090, 268), play=(0.38, 0.110, 272), accent=(0.92, 0.09, 200)),
    "foundry": dict(harmony="triadic",             sky=(0.42, 0.100, 320), far=(0.34, 0.090, 312), mid=(0.27, 0.070, 300), play=(0.18, 0.045, 290), accent=(0.84, 0.13, 190)),
    "cosmos":  dict(harmony="split-complementary", sky=(0.40, 0.130, 285), far=(0.32, 0.120, 278), mid=(0.24, 0.085, 272), play=(0.16, 0.050, 268), accent=(0.87, 0.14, 165)),
}
CVD = {  # Machado et al. 2009, full severity, applied to linear RGB
    "normal": [[1, 0, 0], [0, 1, 0], [0, 0, 1]],
    "protan": [[.152286, 1.052583, -.204868], [.114503, .786281, .099216], [-.003882, -.048116, 1.051998]],
    "deutan": [[.367322, .860646, -.227968], [.280085, .672501, .047413], [-.011820, .042940, .968881]],
    "tritan": [[1.255528, -.076749, -.178779], [-.078411, .930809, .147602], [.004733, .691367, .303900]],
}

def mul(m, v): return [sum(a * b for a, b in zip(row, v)) for row in m]

def to_linear(lch):
    L, C, h = lch
    a, b = C * math.cos(math.radians(h)), C * math.sin(math.radians(h))
    l, m, s = (L + .3963377774*a + .2158037573*b)**3, (L - .1055613458*a - .0638541728*b)**3, (L - .0894841775*a - 1.2914855480*b)**3
    return mul([[4.0767416621, -3.3077115913, .2309699292], [-1.2684380046, 2.6097574011, -.3413193965], [-.0041960863, -.7034186147, 1.7076147010]], [l, m, s])

def in_gamut(lch):
    """Lowers chroma until the colour fits sRGB, keeping lightness and hue."""
    L, C, h = lch
    while C > 0 and any(c < -1e-4 or c > 1.0001 for c in to_linear((L, C, h))): C -= .002
    return (L, max(C, 0), h)

def to_lab(rgb):
    rgb = [min(max(c, 0), 1) for c in rgb]
    lms = [x ** (1/3) for x in mul([[.4122214708, .5363325363, .0514459929], [.2119034982, .6806995451, .1073969566], [.0883024619, .2817188376, .6299787005]], rgb)]
    return mul([[.2104542553, .7936177850, -.0040720468], [1.9779984951, -2.4285922050, .4505937099], [.0259040371, .7827717662, -.8086757660]], lms)

def to_hex(lch):
    enc = lambda c: 12.92*c if c <= .0031308 else 1.055*c**(1/2.4) - .055
    return "".join("%02X" % round(255 * enc(min(max(c, 0), 1))) for c in to_linear(lch))

def main():
    out, ok = {}, True
    for name, world in WORLDS.items():
        layers = {k: in_gamut(world[k]) for k in ("sky", "far", "mid", "play", "accent")}
        steps = [layers[a][0] - layers[b][0] for a, b in (("sky", "far"), ("far", "mid"), ("mid", "play"))]
        ok &= min(steps) >= MIN_STEP - 1e-6
        worst = {}
        for role, colour in (("bird", HERO), ("target", TARGET)):
            for vision, m in CVD.items():
                seen = to_lab(mul(m, to_linear(in_gamut(colour))))
                for layer in ("sky", "far", "mid", "play"):
                    d = math.dist(seen, to_lab(mul(m, to_linear(layers[layer]))))
                    if d < worst.get(role, (9,))[0]: worst[role] = (d, layer, vision)
        ok &= all(w[0] >= MIN_DISTANCE for w in worst.values())
        print(f"{name:8} steps {['%.2f' % s for s in steps]} worst", {r: ("%.2f" % w[0],) + w[1:] for r, w in worst.items()})
        out[name] = dict(harmony=world["harmony"], **{k: to_hex(v) for k, v in layers.items()})
    out["shared"] = dict(bird=to_hex(in_gamut(HERO)), target=to_hex(in_gamut(TARGET)))
    path = pathlib.Path(__file__).parent.parent / "Content/Data/Palettes.json"
    path.write_text(json.dumps(out, indent="\t") + "\n")
    print("PASS" if ok else "FAIL"); sys.exit(not ok)

main()
