"""Finds the mistakes in story scenes without starting the game.

python Tools/check_scenes.py            # every scene in Content/Data/Scenes
python Tools/check_scenes.py 7 9-12     # scene 7 and 7-end, and 9 to 12

One line for each problem, "007: cue 12 (at 4.2): ...", cues counted from 1 as they stand in the file. Exits 1 when
there is one. After the words are right it plays each scene with preview_scene.py, to see that the camera shows it.
The lists of acts below follow Cutscene.cpp.
"""
import argparse, json, pathlib, re, sys

import preview_scene as ps
import remix_levels as rl

NUMBER, WORD, FLAG = (int, float), (str,), (bool,)
SCENE_KEYS = {"secs": NUMBER, "actors": (list,), "cues": (list,)}
ACTOR_KEYS = {**{k: WORD for k in "id look face pose hat".split()}, **{k: NUMBER for k in "x z high hue turn depth layer".split()}, "bHidden": FLAG}
CUE_KEYS = {**{k: WORD for k in "who act how to text color voice".split()}, **{k: NUMBER for k in "at x z secs up wide power pitch".split()}}
NEED_WHO = "go pose say do face turn size fade hat glow trail squash give".split()
HOWS = {
    "go": "walk run back hop fly fall throw slide".split() + [""],
    "do": "jump nod shake shiver laugh sleep sad puff spin look flap float stomp roll".split(),
    "face": ["left", "right", ""],
    "fx": "boom puff sparkle feathers impact shatter ring confetti".split(),
    "trail": ["", "star", "glow", "feather", "smoke", "shard", "flame", "dot"],
}
ACTS = set(NEED_WHO) | {"cam", "fx", "shake", "flash", "veil", "title", "sound"}
CHARACTERS = ("bird", "grumblin", "king")
TEXT = re.compile(r"[A-Za-z0-9 !?+']*")


def poses(look):
    if look == "bird":
        return {""} | {n[5:] for n in ps.SPRITES if n.startswith("bird_")}
    if look in CHARACTERS:
        return {""} | {n[len(look) + 1:] for n in ps.SPRITES if n.startswith(look + "_")}
    return {""} | set(ps.SPRITES)


def say_length(cue):
    return cue["secs"] if cue.get("secs", 0) > 0 else 1.2 + len(cue.get("text", "")) * 0.05


def keys(thing, known, where, report):
    if not isinstance(thing, dict):
        report(f"{where}: not an object")
        return False
    good = True
    for key, value in thing.items():
        if key not in known:
            report(f"{where}: unknown key '{key}'")
        elif not isinstance(value, known[key]) or (known[key] == NUMBER and isinstance(value, bool)):
            report(f"{where}: '{key}' has the wrong kind of value")
            good = False
    return good


def words(text, where, report):
    if not TEXT.fullmatch(text):
        report(f"{where}: only letters, digits, spaces and ! ? + ' can be written, not \"{text}\"")
    if len(text) > 48:
        report(f"{where}: {len(text)} characters of text, the most is 48")


def check_words(scene, report):
    """Everything that can be judged from the file alone. False when the scene cannot be played."""
    if not keys(scene, SCENE_KEYS, "scene", report):
        return False
    secs = scene.get("secs", 0)
    if secs <= 0:
        report("scene: 'secs' must be above 0")
        return False
    playable, cast = True, {}
    for n, a in enumerate(scene.get("actors", []), 1):
        where = f"actor {n}"
        if not keys(a, ACTOR_KEYS, where, report):
            playable = False
            continue
        where = f"actor {n} ({a.get('id', '')})"
        look = a.get("look", "")
        if not a.get("id"):
            report(f"{where}: no id")
        elif a["id"] in cast:
            report(f"{where}: the id is used twice")
        cast.setdefault(a.get("id", ""), look)
        if look not in CHARACTERS and look not in ps.SPRITES:
            report(f"{where}: unknown look '{look}'")
            playable = False
        elif a.get("pose", "") not in poses(look):
            report(f"{where}: '{look}' has no pose '{a['pose']}'")
        if a.get("hat") and a["hat"] not in ps.SPRITES:
            report(f"{where}: unknown hat '{a['hat']}'")
            playable = False
        if a.get("face", "") not in ("", "left", "right"):
            report(f"{where}: face is left or right, not '{a['face']}'")
    lines, cam_first = [], False
    for n, c in enumerate(scene.get("cues", []), 1):
        where = f"cue {n}"
        if not keys(c, CUE_KEYS, where, report):
            playable = False
            continue
        at, act, how, who, to = c.get("at", 0), c.get("act", ""), c.get("how", ""), c.get("who", ""), c.get("to", "")
        where = f"cue {n} (at {at:g})"
        look = cast.get(who)
        if at < 0 or at > secs:
            report(f"{where}: outside the scene, which lasts {secs:g}")
        if act not in ACTS:
            report(f"{where}: '{act}' is no act")
            continue
        if who and who not in cast:
            report(f"{where}: nobody is called '{who}'")
        elif not who and act in NEED_WHO:
            report(f"{where}: '{act}' needs 'who'")
        if act in HOWS and how not in HOWS[act]:
            report(f"{where}: '{how}' is not a way to '{act}'")
        if act == "give" or (act == "face" and not how):
            if to not in cast:
                report(f"{where}: 'to' names nobody: '{to}'")
        elif act == "face" and to and to not in cast:
            report(f"{where}: nobody is called '{to}'")
        if act == "pose" and look is not None and how not in poses(look):
            report(f"{where}: '{look}' has no pose '{how}'")
            playable = playable and look in CHARACTERS
        if act == "hat" and how and how not in ps.SPRITES:
            report(f"{where}: unknown hat '{how}'")
            playable = False
        if act == "sound" and not ((ps.SFX / f"{how}_0.wav").exists() or (rl.ROOT / f"Content/Sound/{how}_0.uasset").exists()):
            report(f"{where}: there is no sound '{how}'")
        if c.get("voice") and not any((rl.ROOT / f"Art/raw/audio/{c['voice']}_0{kind}").exists() for kind in (".mp3", ".wav")):
            report(f"{where}: there is no recording '{c['voice']}'")
        if "color" in c and c["color"] and not re.fullmatch(r"[0-9A-Fa-f]{6}", c["color"]):
            report(f"{where}: a colour is 6 hex digits, not '{c['color']}'")
            playable = False
        if act == "cam":
            cam_first = cam_first or at == 0
            if "wide" in c and not 620 <= c["wide"] <= 3000:
                report(f"{where}: wide {c['wide']:g} is not between 620 and 3000")
        if act == "title":
            words(c.get("text", ""), where, report)
            words(to, where, report)
        if act == "say":
            text, length = c.get("text", ""), say_length(c)
            words(text, where, report)
            if not text.strip():
                report(f"{where}: nothing is said")
            need = 0.9 + 0.045 * sum(ch.isalnum() for ch in text)
            if length < need - 1e-6:
                report(f"{where}: shows for {length:.2f} s, reading it takes {need:.2f}")
            if at + length > secs + 1e-6:
                report(f"{where}: is still being said when the scene ends at {secs:g}")
            lines.append((at, at + length, who, where))
    if not cam_first:
        report("scene: no cam cue at time 0")
    lines.sort()
    for i, (start, end, who, where) in enumerate(lines):
        for other_start, other_end, other, other_where in lines[i + 1:]:
            shared = min(end, other_end) - other_start
            if shared > (1e-6 if who == other else 0.3 + 1e-6):
                report(f"{other_where}: talks over {where.split(' (')[0]} for {shared:.2f} s")
    return playable


def check_picture(name, folder, scene, report):
    """Plays the scene: speakers must be in view, and somebody always."""
    sim = ps.load(name, folder, air=False)
    # The simulation read the file again: a cue is found in the file by what it says.
    order = scene.get("cues", [])
    told, empty = set(), False

    def seen(p):
        (cx, cz), width = sim.view()
        far = max(1 + p.depth / (width * 1.8660254), 0.05)
        return abs(p.middle[0] + ps.MIDDLE - cx) <= width * far / 2 and abs(p.middle[1] - cz) <= width * far * 9 / 32

    for tick in range(int(sim.secs / ps.STEP) + 1):
        if tick:
            sim.step()
        for p in sim.puppets:
            if p.say_age < p.say_secs and p.say_age > 0.1 and id(p.say_cue) not in told and not seen(p):
                told.add(id(p.say_cue))
                report(f"cue {order.index(p.say_cue) + 1} (at {p.say_cue.get('at', 0):g}): '{p.id}' speaks out of view at {sim.clock:.1f} s")
        if tick % 15 == 0:
            titled = sim.title and sim.title_age < sim.title_secs
            alone = not titled and sim.veil_strength.now() <= 0.9 and not any(p.depth == 0 and p.fade.now() > 0.05 and seen(p) for p in sim.puppets)
            if alone and not empty:
                report(f"scene: nobody is in view at {sim.clock:.1f} s")
            empty = alone


def check(path):
    number, dash, end = path.stem.partition("-")
    label, found = f"{int(number):03d}{dash}{end}", []
    report = lambda text: found.append(f"{label}: {text}")
    try:
        scene = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        report(f"cannot be read: {error}")
        return found
    try:
        if check_words(scene, report):
            check_picture(path.stem, path.parent, scene, report)
    except KeyError as error:
        report(f"there is no level {error} to take the set from")
    except Exception as error:  # A broken scene must not stop the others.
        report(f"cannot be played: {type(error).__name__}: {error}")
    return found


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("numbers", nargs="*", help="scene numbers and ranges; every scene without any")
    p.add_argument("--scenes", default=str(rl.DATA / "Scenes"), help="folder with the scene files")
    a = p.parse_intermixed_args()
    folder = pathlib.Path(a.scenes)
    files = sorted(folder.glob("*.json"), key=lambda f: (int(re.match(r"\d*", f.stem).group() or 0), f.stem))
    found, checked = [], 0
    if a.numbers:
        wanted = []
        for word in a.numbers:
            first, _, last = word.partition("-")
            names = [word] if last == "end" else [n for i in range(int(first), int(last or first) + 1) for n in (str(i), f"{i}-end")]
            here = [folder / f"{n}.json" for n in names if (folder / f"{n}.json").exists()]
            if not here:
                found.append(f"{word}: no scene file")
            wanted += here
        files = wanted
    for path in files:
        if not re.fullmatch(r"[1-9]\d*(-end)?", path.stem):
            found.append(f"{path.name}: the game only reads <level>.json and <level>-end.json")
            continue
        found += check(path)
        checked += 1
    for line in found:
        print(line)
    bad = len({line.split(":")[0] for line in found})
    print(f"{checked} scenes checked, {len(found)} problems in {bad}")
    sys.exit(1 if found else 0)


if __name__ == "__main__":
    main()
