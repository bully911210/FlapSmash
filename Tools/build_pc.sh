#!/usr/bin/env bash
# Compiles the PC game and puts it in Play/, ready for phone_check.sh. Set UE_ROOT if Unreal is somewhere else.
here="$(cd "$(dirname "$0")/.." && pwd -W)"
"${UE_ROOT:-C:/Users/baden/Epic Games/UE_5.9}/Engine/Build/BatchFiles/Build.bat" FlapSmash Win64 Development "-Project=$here/FlapSmash.uproject" -WaitMutex > "$here/Saved-build.log" 2>&1
status=$?
grep -E "error|Result:" "$here/Saved-build.log" | cut -c1-250 | head -20
[ $status -eq 0 ] && cp "$here/Binaries/Win64/FlapSmash.exe" "$here/Play/FlapSmash/Binaries/Win64/FlapSmash.exe"
exit $status
