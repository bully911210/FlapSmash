"""Lists the Unreal plugins the phone app leaves out because the game never uses them. The PC game never reads this list.

Run after `Tools/package.sh Android Shipping`: python Tools/phone_plugins.py
It adds the unused plugins it finds in that app to Config/Android/PluginsLeftOut.txt. Then package again.
"""
import json, os, pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
LIST = ROOT / "Config/Android/PluginsLeftOut.txt"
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


def main():
    target = ROOT / "Binaries/Android/FlapSmash-Android-Shipping.target"
    if not target.exists():
        sys.exit("Run Tools/package.sh Android Shipping first.")
    engine = read_plugins()
    if not engine:
        sys.exit(f"No plugins in {PLUGINS}. Set UE_ROOT to the Unreal folder.")
    before = set(LIST.read_text(encoding="utf-8").split()) if LIST.exists() else set()
    built = set(json.loads(target.read_text(encoding="utf-8"))["BuildPlugins"])
    # Plugins that are used now, or that an Unreal update took away, drop off the list here.
    names = ((before | built) & set(engine)) - with_needs(USED, engine)
    LIST.write_text("\n".join(sorted(names)) + "\n", encoding="utf-8", newline="\n")
    print(f"{len(names)} plugins left out on phones, {len(names - before)} new, {len(before - names)} taken off the list")


if __name__ == "__main__":
    main()
