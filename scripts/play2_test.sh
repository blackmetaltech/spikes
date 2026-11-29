#!/usr/bin/env bash
# The second round of play bugs (godot/tests/play2_test.gd): the bench keeps its size and its zoom, Enter in a value field stays in the lab, the scopes show the
# whole run, 'What is real' and 'never punished' are gone. Same export-and-run setup as ui_graph_test.sh; skips (77) without godot or the built extension.
#   scripts/play2_test.sh
set -uo pipefail
root=$(cd "$(dirname "$0")/.." && pwd); cd "$root"
GODOT=${GODOT:-godot}
command -v "$GODOT" > /dev/null 2>&1 || { echo "SKIP play2: godot ($GODOT) not found"; exit 77; }
dbg=godot/bin/libspike_gd_debug.so; rel=godot/bin/libspike_gd_release.so
[ -f "$dbg" ] || [ -f "$rel" ] || { echo "SKIP play2: the GDExtension is not built (scripts/build-gd.sh)"; exit 77; }
[ -x godot/bin/spike-run ] || { echo "SKIP play2: godot/bin/spike-run is missing (scripts/build-gd.sh)"; exit 77; }
tmp=$(mktemp -d); log="$tmp/log"; trap 'rm -rf "$tmp"' EXIT
SP_NOAUTOSAVE=1 "$GODOT" --headless --path godot --import > "$log" 2>&1
if grep -qE "SCRIPT ERROR|Parse Error" "$log" && ! grep -q "Identifier \"Spike\(Sim\|Task\)\" not declared" "$log"; then cat "$log"; echo "FAIL play2: the project does not load"; exit 1; fi
if [ -f "$rel" ]; then kind=release; else kind=debug; fi
run=()
if "$GODOT" --headless --path godot --export-$kind "Linux x86_64" "$tmp/Spike.x86_64" > "$tmp/export.log" 2>&1 && [ -x "$tmp/Spike.x86_64" ]; then
  chmod +x "$tmp"/spike-run 2> /dev/null; cp -r godot/circuits godot/catalog "$tmp"/   # spike-run (CHECK) reads them loose, as in the shipped zip
  run=("$tmp/Spike.x86_64" --headless)
else
  echo "play2: no export templates ($kind); running through $GODOT --path godot"
  run=("$GODOT" --headless --path godot)
fi
( cd "$tmp" && [ "${run[0]}" != "$GODOT" ] || cd "$root"; SP_PLAY2=1 SP_NOAUTOSAVE=1 SP_NODISPLAY=1 timeout 900 "${run[@]}" > "$log" 2>&1 )
status=$?
grep -E "^PLAY2|SCRIPT ERROR|Parse Error|^ERROR:" "$log"
if ! grep -q "^PLAY2 OK" "$log"; then
  tail -30 "$log"; echo "FAIL play2: no PLAY2 OK line (exit $status)"; exit 1
fi
if grep -qE "SCRIPT ERROR|Parse Error" "$log"; then echo "FAIL play2: script errors while walking the UI"; exit 1; fi
[ "$status" = 0 ] || { echo "FAIL play2: exit status $status"; exit 1; }
echo "play2: all good"
