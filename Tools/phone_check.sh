#!/usr/bin/env bash
# Plays the PC build with made-up fingers and saves pictures at phone and tablet shapes.
# Usage: Tools/phone_check.sh NAME WIDTHxHEIGHT [game options...]
# Runs on a fixed 60 steps a second, so slow pictures cannot change how it plays.
# Needs a packaged game in Play/. Pictures and the log land in Saved/phone/NAME.
set -u
here="$(cd "$(dirname "$0")/.." && pwd -W)"
name="$1"; size="$2"; shift 2
out="$here/Saved/phone/$name"
mkdir -p "$out"
timeout "${LIMIT:-75}" "$here/Play/FlapSmash/Binaries/Win64/FlapSmash.exe" -AutoPlay -Touch -RenderOffscreen -nosound -unattended -benchmark -fps=60 \
  -windowed -ForceRes -ResX="${size%x*}" -ResY="${size#*x}" -userdir="$out" -abslog="$out/log.txt" "$@" > /dev/null 2>&1
echo "$name exit=$?"
grep -hE "AUTOPLAY DONE|Shot L|Button|Click|Error|Owned power" "$out/log.txt" | grep -v "LogConfig" | cut -c1-200 | tail -25
find "$out" -name '*.png' | sort | tail -40
