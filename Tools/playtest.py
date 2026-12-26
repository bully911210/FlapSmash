"""Lets the test player play the Game Master's drafts and writes the win rates that `game_master.py judge` reads.

python Tools/playtest.py all --out results.json
python Tools/playtest.py 7 12 13 --attempts 40 --power
python Tools/playtest.py 26-50 --out results.json          # a range of levels
No window opens and no sound plays. Give --game to use another build than Play.
"""
import argparse, json, os, pathlib, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

import remix_levels as rl

DRAFTS = rl.ROOT / "Tools/gm_drafts"
GAME = rl.ROOT / "Play"
BELOW_NORMAL = 0x4000
# Without these a busy computer changes who wins: one level went from 33% to 85% with 24 games at once.
STEADY = ["-nothreading", "-dpcvars=p.Chaos.Solver.Deterministic=1"]
SEEDS = 2  # each level is split over this many runs, so one long level does not hold up the rest


def numbers(text):
    """"12" or a range such as "26-50"."""
    first, _, last = text.partition("-")
    return range(int(first), int(last or first) + 1)


def command(exe, slot, draft, attempts, seed, mode, folder):
    log = folder / f"{slot}-{mode}-{seed}.log"
    extra = {"plain": [], "power": ["-Equip=ember-comet"], "noflap": ["-MaxFlaps=0"]}[mode]
    return log, [str(exe), "-AutoPlay", f"-Level={slot - 1}", f"-Try={draft}", f"-Random={attempts}", f"-Seed={seed}",
                 "-unattended", "-nullrhi", "-nosound", "-benchmark", "-fps=60", *STEADY,
                 f"-userdir={folder / f'user-{slot}-{mode}-{seed}'}", f"-abslog={log}", *extra]


def play(job):
    """Runs one bot. Returns (slot, mode, wins, attempts finished)."""
    slot, mode, log, args, limit = job
    try:
        subprocess.run(args, timeout=limit, creationflags=BELOW_NORMAL if os.name == "nt" else 0)
    except subprocess.TimeoutExpired:
        pass  # the attempts it finished still count
    text = log.read_text(encoding="utf8", errors="ignore") if log.exists() else ""
    if "Could not try" in text or "Fatal error" in text:
        raise SystemExit(f"slot {slot}: the game refused the draft, see {log}")
    results = re.findall(r"Attempt L\d+ (\w+)", text)
    return slot, mode, results.count("WIN"), len(results)


def tally(rows):
    """[(slot, mode, wins, tries)] to {slot: {mode: rate}}."""
    totals = {}
    for slot, mode, wins, tries in rows:
        old = totals.get((slot, mode), (0, 0))
        totals = {**totals, (slot, mode): (old[0] + wins, old[1] + tries)}
    out = {}
    for (slot, mode), (wins, tries) in sorted(totals.items()):
        if tries:
            out = {**out, str(slot): {**out.get(str(slot), {}), mode: round(wins / tries, 3), f"{mode}Tries": tries}}
    return out


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("slots", nargs="+", help="slot numbers, or all")
    parser.add_argument("--drafts", default=str(DRAFTS))
    parser.add_argument("--game", default=str(GAME))
    parser.add_argument("--attempts", type=int, default=24)
    parser.add_argument("--power", action="store_true", help="also play with a power")
    parser.add_argument("--noflap", action="store_true", help="also play without flapping")
    parser.add_argument("--jobs", type=int, default=max(2, (os.cpu_count() or 4) // 2))
    parser.add_argument("--limit", type=int, default=100, help="seconds before a run is stopped")
    parser.add_argument("--out", default="results.json")
    args = parser.parse_args(argv)
    exe = pathlib.Path(args.game) / "FlapSmash/Binaries/Win64/FlapSmash.exe"
    if not exe.exists():
        raise SystemExit(f"no game at {exe}")
    files = {rl.number_of(f.name): f.resolve() for f in pathlib.Path(args.drafts).glob("[0-9]*-*.json")}
    wanted = sorted(files) if args.slots == ["all"] else [n for s in args.slots for n in numbers(s)]
    missing = [s for s in wanted if s not in files]
    if missing:
        raise SystemExit(f"no draft for slot {missing}")
    modes = ["plain"] + ["power"] * args.power + ["noflap"] * args.noflap
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        jobs = [(s, m, *command(exe, s, files[s], -(-args.attempts // SEEDS), seed, m, pathlib.Path(tmp)), args.limit)
                for s in wanted for m in modes for seed in range(1, SEEDS + 1)]
        with ThreadPoolExecutor(args.jobs) as pool:
            results = tally(pool.map(play, jobs))
    pathlib.Path(args.out).write_text(json.dumps(results, indent=2), encoding="utf8")
    for slot, r in results.items():
        print(f"slot {slot:>2}: " + ", ".join(f"{m} {r[m]:.0%} of {r[m + 'Tries']}" for m in modes if m in r))
    return 0


if __name__ == "__main__":
    sys.exit(main())
