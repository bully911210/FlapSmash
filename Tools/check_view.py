"""Plays every level and whole Wild Runs, and fails if an enemy was ever out of view, or behind a button, icon or word.

python Tools/check_view.py --game <packaged Windows folder>
"""
import argparse
import collections
import concurrent.futures as cf
import pathlib
import re
import subprocess
import tempfile

from playtest import STEADY

POWERS = ["", "comet", "frost", "thunder", "hole", "comet,frost,thunder,hole"]
STRONG = "horizon:3,nova:3,keg:4,twin:3,storm:3,charge:2,birds:3"


LEVELS = pathlib.Path(__file__).resolve().parent.parent / "Content/Data/Levels"


def jobs(attempts, runs, first, last):
    for level in range(first - 1, min(last, len(list(LEVELS.glob("*.json"))))):
        for power in POWERS:
            flags = [f"-Level={level}", f"-Random={attempts}", f"-Seed={level + 1}"]
            yield flags + ([f"-Powers={power}", f"-Upgrades={STRONG}"] if power else [])
    for seed in range(1, 9) if runs else ():
        yield ["-WildRun", f"-Random={runs}", f"-Seed={seed}"]


def play(exe, flags, folder, n):
    log = pathlib.Path(folder) / f"{n}.log"
    subprocess.run([exe, "-AutoPlay", *flags, "-nullrhi", "-nosound", "-unattended", "-benchmark", "-fps=60", *STEADY,
                    f"-userdir={folder}/{n}", f"-abslog={log}"], timeout=500, check=False)
    return flags, log.read_text(encoding="utf8", errors="ignore")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--game", required=True)
    p.add_argument("--attempts", type=int, default=6)
    p.add_argument("--levels", type=int, nargs=2, default=(1, 999), metavar=("FIRST", "LAST"), help="only these levels, to split a long check")
    p.add_argument("--runs", type=int, default=3, help="Wild Runs with each seed; 0 leaves them out")
    p.add_argument("--jobs", type=int, default=12)
    a = p.parse_args()
    exe = str(next(pathlib.Path(a.game).glob("*/Binaries/Win64/FlapSmash.exe")))
    aims, blind, hidden, unfinished = 0, 0, collections.Counter(), []
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder, cf.ThreadPoolExecutor(a.jobs) as pool:
        for done in cf.as_completed([pool.submit(play, exe, f, folder, n) for n, f in enumerate(jobs(a.attempts, a.runs, *a.levels))]):
            flags, text = done.result()
            aims += text.count("AIM CHECKED")
            blind += len(re.findall(r"AIM CHECKED level=\d+ screen parts=0\b", text))
            found = re.findall(r"(?:HIDDEN|COVERED) ENEMY in '(.+?)' (.*)", text)
            hidden.update(name for name, _ in found)
            for name, detail in found[:3]:
                print(f"  {name}: {detail}")
            if "AUTOPLAY DONE" not in text and "RUN END" not in text:
                unfinished.append(flags)
    print(f"{aims} aims checked, {sum(hidden.values())} hidden or covered enemies, {blind} aims without a known screen layout, {len(unfinished)} games did not finish")
    for name, count in hidden.most_common():
        print(f"  {name}: {count}")
    for flags in unfinished:
        print("  did not finish:", *flags)
    raise SystemExit(bool(hidden or unfinished or blind or not aims))


if __name__ == "__main__":
    main()
