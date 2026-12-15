#!/bin/bash
# tests/run.sh [seconds]: one flat (-nohmd) launch with LocomotionDev and the built plugin (DebugLog on).
# Saves, settings and mod configs are put back after. Log: build/last.log
cd "$(dirname "$0")/.." || exit 1
S=$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam/steamapps
W=$S/common/GERONIMO/Geronimo/Binaries/Win64
SAV=$S/compatdata/2019620/pfx/drive_c/users/steamuser/AppData/Local/Geronimo/Saved
B=$HOME/GeronimoBackups/locomotion/$(date +%m%d-%H%M%S)
pgrep -f '[G]eronimo-Win64-Shipping' >/dev/null && { echo "game already running, abort"; exit 1; }
mkdir -p "$B" && cp -a "$SAV/SaveGames" "$SAV/Config" "$B/" && cp -a "$W/GML/config" "$B/config" || exit 1
PIDS=
restore() {
  [ -n "$PIDS" ] && kill $PIDS 2>/dev/null
  for i in $(seq 40); do pgrep -f '[G]eronimo-Win64-Shipping' >/dev/null || break; read -t 1 <> <(:); done
  read -t 3 <> <(:)
  cp "$W/GML/LogOutput.log" build/last.log
  rm -rf "$W/GML/plugins/LocomotionDev"
  rsync -a --delete "$B/SaveGames/" "$SAV/SaveGames/"; cp -a "$B/Config/." "$SAV/Config/"; cp -a "$B/config/." "$W/GML/config/"
  diff -r "$B/SaveGames" "$SAV/SaveGames" && echo "saves restored; test plugin removed"
}
trap restore EXIT
mkdir -p "$W/GML/plugins/LocomotionDev" "$W/GML/plugins/Locomotion" || exit 1
cp build/tests/LocomotionDev.dll "$W/GML/plugins/LocomotionDev/"
cp build/Locomotion/Locomotion.dll "$W/GML/plugins/Locomotion/"
printf '[General]\nDebugLog = true\n' > "$W/GML/config/com.remarrow.locomotion.cfg"
start=$(date +%s)
flatpak run com.valvesoftware.Steam -applaunch 2019620 -nohmd >/dev/null 2>&1 &
for i in $(seq "${1:-200}"); do
  [ -z "$PIDS" ] && PIDS=$(pgrep -f "[G]eronimo-Win64-Shipping")   # nothing ran before: these are ours
  read -t 1 <> <(:)
  L=$W/GML/LogOutput.log
  [ "$(stat -c %Y "$L")" -ge $start ] || continue
  grep -q "DEV TEST COMPLETE" "$L" && { echo "done after ${i}s"; read -t 3 <> <(:); break; }
  [ $i -gt 60 ] && ! pgrep -f '[G]eronimo-Win64-Shipping' >/dev/null && { echo "game exited after ${i}s"; break; }
done
