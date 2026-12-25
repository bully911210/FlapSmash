#!/usr/bin/env bash
# Builds the whole game: package.sh Win64 (then replaces Play/) or package.sh Android (test APK in Saved/packaged/Android).
# Add Shipping as the second word for the version players get, without test tools.
# Set UE_ROOT, ANDROID_HOME, NDKROOT or JAVA_HOME if they are somewhere else.
platform="${1:?Win64 or Android}"
config="${2:-Development}"
here="$(cd "$(dirname "$0")/.." && pwd -W)"
log="$here/Saved/package-$platform.log"
out="$here/Saved/packaged"
export ANDROID_HOME="${ANDROID_HOME:-C:/Android/Sdk}"
export NDKROOT="${NDKROOT:-$ANDROID_HOME/ndk/27.2.12479018}"
export NDK_ROOT="$NDKROOT"
export JAVA_HOME="${JAVA_HOME:-C:/Program Files/Android/openjdk/jdk-21.0.13.1}"
extra=()
mkdir -p "$here/Saved"
if [ "$platform" = Android ]; then
	# The packing step runs in the PC editor, so it needs to be told which plugins the phone app leaves out.
	# Cascade stays on for this step only, because the editor counts its missing settings as errors.
	# Naming the map keeps Unreal from packing everything it finds.
	left_out="$here/Saved/phone_plugins_off.txt"
	python - "$here/FlapSmash.uproject" "$left_out" <<-'EOF' || exit 1
		import json, sys
		plugins = json.load(open(sys.argv[1], encoding="utf-8"))["Plugins"]
		names = [p["Name"] for p in plugins if "Android" in p.get("PlatformDenyList", []) and p["Name"] != "Cascade"]
		open(sys.argv[2], "w", newline="\n").write("\n".join(names))
	EOF
	extra=(-cookflavor=ASTC -map=/Engine/Maps/Entry "-AdditionalCookerOptions=-DisablePlugins=$left_out")
	export MSYS2_ARG_CONV_EXCL="-map=;-AdditionalCookerOptions=" # Git Bash would change these into other paths.
fi
# Only one packaging run fits on a computer, so wait for another one instead of failing.
for _ in $(seq 1 40); do
	"${UE_ROOT:-C:/Users/baden/Epic Games/UE_5.9}/Engine/Build/BatchFiles/RunUAT.bat" BuildCookRun "-project=$here/FlapSmash.uproject" \
		-noP4 -utf8output -unattended "-platform=$platform" "${extra[@]}" "-clientconfig=$config" \
		-build -cook -stage -pak -package -archive "-archivedirectory=$out" > "$log" 2>&1
	status=$?
	grep -qiE "already running|conflicting instance" "$log" || break
	sleep 30
done
grep -E "error|ERROR|BUILD SUCCESSFUL|BUILD FAILED|AutomationTool exiting" "$log" | cut -c1-260 | sort -u | head -25
[ $status -eq 0 ] || exit $status
if [ "$platform" = Win64 ]; then
	title="$(sed -n 's/^ProjectName=//p' "$here/Config/DefaultGame.ini" | tr -d '\r')"
	mv -f "$out/Windows/FlapSmash.exe" "$out/Windows/$title.exe" # The starter carries the game's real name.
	mkdir -p "$here/Play" && rm -f "$here"/Play/*.exe && cp -r "$out/Windows/." "$here/Play/"
fi
ls "$out"
