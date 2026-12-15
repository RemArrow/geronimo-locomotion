#!/bin/sh
# build.sh            builds build/Locomotion/Locomotion.dll and the test harness (Linux; build.bat is the Windows one)
# build.sh install    and copies the plugin into the game (not while it runs)
# Needs: zig in $ZIG and the GML include folder in $GML_SDK.
cd "$(dirname "$0")" || exit 1
ZIG="${ZIG:-$HOME/.cache/patches-job/zigenv/bin/python -m ziglang}"
GML_SDK="${GML_SDK:-$HOME/geronimo-revolver/ref/geronimo-mod-loader/include}"
GAME="$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam/steamapps/common/GERONIMO/Geronimo"
mkdir -p build/Locomotion build/tests || exit 1
cc() { $ZIG c++ -target x86_64-windows-gnu -std=c++20 -O2 -shared -s -DUNICODE -D_UNICODE -I "$GML_SDK" "$1" -o "$2"; }
cc src/Locomotion.cpp build/Locomotion/Locomotion.dll || exit 1
cc tests/LocomotionDev/LocomotionDev.cpp build/tests/LocomotionDev.dll || exit 1
rm -f build/*/*.lib
[ "$1" = install ] || exit 0
pgrep -f '[G]eronimo-Win64-Shipping' >/dev/null && { echo "game is running"; exit 1; }
P="$GAME/Binaries/Win64/GML/plugins/Locomotion"
mkdir -p "$P" && cp build/Locomotion/Locomotion.dll README.md "$P/" && echo "installed to $P"
