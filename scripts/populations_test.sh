#!/usr/bin/env bash
# The Populations chapter's game side (godot/tests/populations_test.gd): the chapter and its gating, the level cards, the pool view's data, the lab running the reference circuits, the text rules. Same export-and-run setup as ui_graph_test.sh; skips (77) without godot or the built extension.
#   scripts/populations_test.sh
set -uo pipefail
root=$(cd "$(dirname "$0")/.." && pwd); cd "$root"
GODOT=${GODOT:-godot}
command -v "$GODOT" > /dev/null 2>&1 || { echo "SKIP populations: godot ($GODOT) not found"; exit 77; }
dbg=godot/bin/libspike_gd_debug.so; rel=godot/bin/libspike_gd_release.so
[ -f "$dbg" ] || [ -f "$rel" ] || { echo "SKIP populations: the GDExtension is not built (scripts/build-gd.sh)"; exit 77; }
[ -x godot/bin/spike-run ] || { echo "SKIP populations: godot/bin/spike-run is missing (scripts/build-gd.sh)"; exit 77; }
tmp=$(mktemp -d); log="$tmp/log"; trap 'rm -rf "$tmp"' EXIT
# a throw-away save and settings (the game and the editor write under XDG_*), the export templates linked in, at most 4 threads for the software renderer
share=${XDG_DATA_HOME:-$HOME/.local/share}; mkdir -p "$tmp/xdg-data/godot" "$tmp/xdg-config"
[ -d "$share/godot/export_templates" ] && ln -s "$share/godot/export_templates" "$tmp/xdg-data/godot/export_templates"
export XDG_DATA_HOME="$tmp/xdg-data" XDG_CONFIG_HOME="$tmp/xdg-config" LP_NUM_THREADS=${LP_NUM_THREADS:-4}
SP_NOAUTOSAVE=1 "$GODOT" --headless --path godot --import > "$log" 2>&1
if grep -qE "SCRIPT ERROR|Parse Error" "$log" && ! grep -q "Identifier \"Spike\(Sim\|Task\)\" not declared" "$log"; then cat "$log"; echo "FAIL populations: the project does not load"; exit 1; fi
if [ -f "$rel" ]; then kind=release; else kind=debug; fi
run=()
if "$GODOT" --headless --path godot --export-$kind "Linux x86_64" "$tmp/Spike.x86_64" > "$tmp/export.log" 2>&1 && [ -x "$tmp/Spike.x86_64" ]; then
  chmod +x "$tmp"/spike-run 2> /dev/null; cp -r godot/circuits godot/catalog "$tmp"/   # spike-run (CHECK) reads them loose, as in the shipped zip
  run=("$tmp/Spike.x86_64" --headless)
else
  echo "populations: no export templates ($kind); running through $GODOT --path godot"
  run=("$GODOT" --headless --path godot)
fi
( cd "$tmp" && [ "${run[0]}" != "$GODOT" ] || cd "$root"; SP_POPULATIONS=1 SP_NOAUTOSAVE=1 SP_NODISPLAY=1 timeout 1500 "${run[@]}" > "$log" 2>&1 )
status=$?
grep -E "^POPULATIONS|SCRIPT ERROR|Parse Error|^ERROR:" "$log"
if ! grep -q "^POPULATIONS OK" "$log"; then
  tail -30 "$log"; echo "FAIL populations: no POPULATIONS OK line (exit $status)"; exit 1
fi
if grep -qE "SCRIPT ERROR|Parse Error" "$log"; then echo "FAIL populations: script errors while walking the UI"; exit 1; fi
[ "$status" = 0 ] || { echo "FAIL populations: exit status $status"; exit 1; }
echo "populations: all good"
