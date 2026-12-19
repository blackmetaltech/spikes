#!/usr/bin/env bash
# scripts/touch-test.sh [WxH ...]: touch on a phone without the GDExtension (godot/tests/test_touch.gd; docs/TOUCH.md). Real screen-touch events into the bench
# (ui/editor_view.gd), the list scroller, the safe-area guard and the introduction, headless and, where Xvfb is there, drawn by a software renderer in a phone
# window. The test sets its own window (2400x1080, then 1080x2400) and the phone layout's content scale. It does not start the game: no lab, no NEST.
#   OUT=dir   also saves pictures of the drawn run (the bench with the wire handle, every introduction page)
# Exit 77 (ctest SKIP) when godot is missing.
set -uo pipefail
root=$(cd "$(dirname "$0")/.." && pwd); cd "$root"
GODOT=${GODOT:-godot}
command -v "$GODOT" > /dev/null 2>&1 || { echo "SKIP touch: godot ($GODOT) not found"; exit 77; }
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
export XDG_DATA_HOME="$tmp/data" XDG_CONFIG_HOME="$tmp/config" XDG_CACHE_HOME="$tmp/cache"; mkdir -p "$XDG_DATA_HOME"
export BM_NOSPLASH=1 BM_FORCE_MOBILE=phone   # the kit says "a phone": 48 dp targets, the finger wording
unset SP_INTRO SP_SAFE_AREA BM_SAFE_AREA SP_SAFE_RECT SP_SHOT
"$GODOT" --headless --path godot --import > "$tmp/import.log" 2>&1
keep='^TOUCH|SCRIPT ERROR|Parse Error'
drop='Identifier "Spike(Sim|Task)" not declared|libspike_gd|spike\.gdextension|open_dynamic_library|open_library|load_extensions|tests/(check_export|ui_graph_test|play2_test|populations_test)|ui/screens/(analysis|lab|wiring)|Failed to compile depended'
fail=0
run() {   # label, then the command
	local label=$1; shift
	echo "== $label"
	"$@" > "$tmp/log" 2>&1; local st=$?
	grep -E "$keep" "$tmp/log" | grep -Ev "$drop"
	grep -q "^TOUCH OK" "$tmp/log" || { echo "FAIL touch ($label): no TOUCH OK line (exit $st)"; fail=1; }
	if grep -E "SCRIPT ERROR|Parse Error" "$tmp/log" | grep -Evq "$drop"; then echo "FAIL touch ($label): script errors"; fail=1; fi
}
run headless timeout 300 "$GODOT" --headless --path godot -s tests/test_touch.gd
if command -v xvfb-run > /dev/null 2>&1; then
	[ -n "${OUT:-}" ] && mkdir -p "$OUT"
	TOUCH_SHOTS=${OUT:+$OUT/} run "drawn (software renderer)" timeout 600 xvfb-run -a -s "-screen 0 2600x2600x24" "$GODOT" --path godot --rendering-method gl_compatibility --rendering-driver opengl3 --resolution 2400x1080 -s tests/test_touch.gd
else echo "== drawn: skipped (no xvfb-run)"; fi
[ "$fail" = 0 ] && echo "touch: all good"
exit $fail
