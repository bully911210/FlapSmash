"""Makes the power sounds from plain maths, so they cost nothing and can be tuned here.

python Tools/make_sounds.py   (then build_art.py and import_assets.py)
"""
import pathlib, wave

import numpy as np

RATE = 48000
OUT = pathlib.Path(__file__).resolve().parents[1] / "Art/raw/audio"


def clock(seconds):
    return np.arange(int(RATE * seconds)) / RATE


def sweep(freqs):
    return np.sin(2 * np.pi * np.cumsum(freqs) / RATE)


def low(x, hertz):
    """Smooths away everything above about this pitch."""
    spectrum = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / RATE)
    return np.fft.irfft(spectrum / (1 + (f / hertz) ** 4), len(x))


def high(x, hertz):
    return x - low(x, hertz)


def zap(rng):
    """A hard crack, a tearing buzz that falls in pitch, then a few sparks."""
    t = clock(.55)
    noise = rng.normal(size=len(t))
    crack = high(noise, 1800) * np.exp(-t * 55) * 1.6
    buzz = np.sign(sweep(1700 * np.exp(-t * 7) + 90 + 60 * low(rng.normal(size=len(t)), 90) * 12)) * np.exp(-t * 11) * .5
    sparks = high(noise, 3500) * (low(rng.random(len(t)) ** 24, 900) > .045) * np.exp(-t * 6) * .8
    thump = sweep(150 * np.exp(-t * 18) + 42) * np.exp(-t * 14) * 1.2
    return crack + low(buzz, 6000) + sparks + thump


def split(rng):
    """Glass notes running upward over a rush of air."""
    t = clock(.7)
    x = high(rng.normal(size=len(t)), 2500) * np.exp(-((t - .07) / .06) ** 2) * .35
    for i, note in enumerate((1175, 1480, 1760, 2349, 2960)):
        s = np.clip(t - i * .045, 0, None)
        ring = np.sin(2 * np.pi * note * s) + .5 * np.sin(2 * np.pi * note * 2.76 * s) + .25 * np.sin(2 * np.pi * note * 5.4 * s)
        x = x + ring * np.exp(-s * 11) * (t >= i * .045) * .4
    return x


def hole(rng):
    """Air rushing in, a sinking groan and a sub that trembles faster and faster. As long as the hole stays open."""
    t = clock(1.45)
    grow = np.clip(t / 1.3, 0, 1)
    rush = low(rng.normal(size=len(t)), 900) * (.4 + 2.4 * grow ** 2)
    groan = low(np.sign(sweep(130 * np.exp(-t * .9) + 24)), 420) * .9
    sub = sweep(52 - 14 * grow) * (.7 + .3 * np.sin(2 * np.pi * np.cumsum(5 + 22 * grow) / RATE)) * 1.1
    whine = sweep(240 + 900 * grow ** 3) * grow ** 2 * .18
    return (rush + groan + sub + whine) * np.minimum(t / .05, 1) * np.minimum((1.45 - t) / .06, 1)


def nova(rng):
    """Everything at once: a drop, a wall of low noise, and a shimmer left in the air."""
    t = clock(1.9)
    noise = rng.normal(size=len(t))
    drop = sweep(210 * np.exp(-t * 6) + 30) * np.exp(-t * 2.4) * 1.6
    wall = low(noise, 1500) * np.exp(-t * 3.6) * 2.2
    crack = high(noise, 1500) * np.exp(-t * 30) * 1.2
    air = sum(np.sin(2 * np.pi * f * t + p) for p, f in enumerate((622, 932, 1245, 1864))) * np.exp(-t * 2.2) * np.minimum(t / .2, 1) * .12
    return drop + wall + crack + air


def card(rng):
    """A card slapped on a table, with a two-note chime."""
    t = clock(.6)
    slap = low(rng.normal(size=len(t)), 2600) * np.exp(-t * 60) * 1.6
    chime = sum(np.sin(2 * np.pi * f * np.clip(t - d, 0, None)) * np.exp(-np.clip(t - d, 0, None) * 9) * (t >= d) for f, d in ((880, .03), (1318, .1))) * .5
    return slap + chime


def main():
    for make, takes in ((zap, 3), (split, 2), (hole, 1), (nova, 2), (card, 1)):
        for take in range(takes):
            x = make(np.random.default_rng(100 * take + len(make.__name__)))
            x = (x / np.abs(x).max() * .9 * 32767).astype(np.int16)
            with wave.open(str(OUT / f"{make.__name__}_{take}.wav"), "wb") as f:
                f.setnchannels(1); f.setsampwidth(2); f.setframerate(RATE); f.writeframes(x.tobytes())
            print(f"{make.__name__}_{take} {len(x) / RATE:.2f}s")


if __name__ == "__main__":
    main()
