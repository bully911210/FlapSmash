"""Leaves Unreal plugins the game never uses out of the phone app. The editor and the PC game keep them all.

Run after `Tools/package.sh Android Shipping`: python Tools/phone_plugins.py
It reads which plugins went into that app and lists them in FlapSmash.uproject as not for Android. Then package again.
"""
import json, os, pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
PLUGINS = pathlib.Path(os.environ.get("UE_ROOT", "C:/Users/baden/Epic Games/UE_5.9")) / "Engine/Plugins"
# Kept: picks the quality for each phone, asks for permissions, and reads input. Whatever these need is kept too.
# Add a plugin here when the game starts to use it, then run this again.
USED = ("AndroidDeviceProfileSelector", "ExampleDeviceProfileSelector", "AndroidPermission", "EnhancedInput")


def read_plugins():
    """Every engine plugin's own description. Some of the files have commas JSON does not allow."""
    out = {}
    for path in PLUGINS.rglob("*.uplugin"):
        out[path.stem] = json.loads(re.sub(r",(\s*[}\]])", r"\1", path.read_text(encoding="utf-8-sig")), strict=False)
    return out


def with_needs(names, plugins):
    """The named plugins and everything they need."""
    kept, queue = set(), list(names)
    while queue:
        name = queue.pop()
        if name not in kept:
            kept.add(name)
            queue += [p["Name"] for p in plugins.get(name, {}).get("Plugins", []) if p.get("Enabled", True)]
    return kept


def left_out(name, info):
    """The project's line for a plugin. Unreal refuses to build for PC if the platforms differ from the plugin's own."""
    platforms = info.get("SupportedTargetPlatforms")
    return {"Name": name, "Enabled": True, "PlatformDenyList": ["Android"], **({"SupportedTargetPlatforms": platforms} if platforms else {})}


def entry(plugin):
    return "\t\t" + json.dumps(plugin).replace("{", "{ ").replace("}", " }")


def main():
    target = ROOT / "Binaries/Android/FlapSmash-Android-Shipping.target"
    if not target.exists():
        sys.exit("Run Tools/package.sh Android Shipping first.")
    engine = read_plugins()
    if not engine:
        sys.exit(f"No plugins in {PLUGINS}. Set UE_ROOT to the Unreal folder.")
    project = json.loads((ROOT / "FlapSmash.uproject").read_text(encoding="utf-8"))
    before = {p["Name"] for p in project["Plugins"] if "Android" in p.get("PlatformDenyList", [])}
    others = [p for p in project["Plugins"] if p["Name"] not in before]
    built = set(json.loads(target.read_text(encoding="utf-8"))["BuildPlugins"])
    # Plugins that are used now, or that an Unreal update took away, drop off the list here.
    names = ((before | built) & set(engine)) - with_needs(USED, engine) - {p["Name"] for p in others}
    plugins = sorted(others + [left_out(n, engine[n]) for n in names], key=lambda p: p["Name"])
    text = json.dumps({**project, "Plugins": []}, indent="\t")
    text = text.replace('"Plugins": []', '"Plugins": [\n' + ",\n".join(map(entry, plugins)) + "\n\t]")
    (ROOT / "FlapSmash.uproject").write_text(text + "\n", encoding="utf-8", newline="\n")
    print(f"{len(names)} plugins left out on phones, {len(names - before)} new, {len(before - names)} taken off the list")


if __name__ == "__main__":
    main()
