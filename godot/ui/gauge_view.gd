class_name GaugeView
extends Control
## Output-rate gauges: one engraved rail per motor channel, filled with madder-plum hatching up to its rate (Hz), the number in mono at its end.
## The value is Telemetry.display(channel): the same 500 ms mean the body view's gauge and the timeline strip read, so the three never disagree.
var tele: Telemetry = null
var _max := {}
var mods: Array = []   # read-only neuromodulator levels shown in the header ("NE 0.02  ACh 0.63") when the lab has no room for their own panel

func _ready() -> void: clip_contents = true
func min_text_px() -> float: return float(Kit.fs(14)) * Kit.ppl
func attach(t: Telemetry) -> void: tele = t; _max = {}
func _process(_dt: float) -> void:
	if is_visible_in_tree(): queue_redraw()

## Spikes per neuron per second of the channel's cells over the whole run.
func _run_mean(ch: String) -> float:
	var m: PackedByteArray = tele.out_mask[ch]; var cnt := 0; var nn := 0
	for i in mini(tele.n, m.size()):
		if m[i] == 1: nn += 1; cnt += tele.count[i]
	return float(cnt) / (maxf(tele.t_ms, 1.0) * 0.001 * maxf(float(nn), 1.0))

func _any_run_mean() -> bool:
	for name in tele.rates:
		if tele.out_mask.has(name) and not tele.rate_units.has(name) and not _has_readout(str(name)): return true
	return false

func _has_readout(ch: String) -> bool:
	var ro: Dictionary = tele.body.get("readouts", {})
	return ro.has(ch) or ro.has(ch + "_hz")

func rows() -> int: return maxi(1, tele.rates.size() if tele != null else 1)

## A short window (1280x800) sets many channels (a boss has six) in two columns, so the panel does not push the lab off the bottom of the screen.
static func cols_for(n: int) -> int: return 2 if n > 3 and Kit.vh < 900.0 and not Layout.phone else 1
## The rows one column holds.
## The panel's minimum height for n channels: header, then a row each (a short window sets them in columns).
## Numbered channels of one stem (ach0..ach7) are one pool: [[stem, [names]], ...] when every channel belongs to a pool of four or more, else [].
static func pools_of(names: Array) -> Array:
	var order := []; var by := {}
	for nm in names:
		var stem := str(nm).rstrip("0123456789")
		if stem == str(nm) or stem == "": return []
		if not by.has(stem): by[stem] = []; order.append(stem)
		(by[stem] as Array).append(str(nm))
	for st in order:
		if (by[st] as Array).size() < 4: return []
	return order.map(func(st): return [st, by[st]])

static func height_for(names: Array) -> float:
	var g := pools_of(names)
	return min_height(maxi(1, names.size())) if g.is_empty() or Layout.phone else 34.0 + float(Kit.fs(14)) + 6.0 + (46.0 if Kit.vh >= 900.0 else 34.0) * float(g.size())

## One strip per pool: a small upright bar for each member in order along the body, the pool's highest rate at the right, the member numbers once at the foot.
func _draw_pools(g: Array, fz: int) -> void:
	var foot := float(fz) + 6.0; var top := 32.0; var ph := (size.y - top - foot) / float(g.size())
	var x0 := 14.0 + float(fz) * 4.6; var x1 := size.x - 70.0
	for k in g.size():
		var names: Array = g[k][1]; var y0 := top + ph * float(k); var bot := y0 + ph - 5.0; var bh := ph - 9.0
		var vals := []; var mx := 40.0; var seen := false
		for nm in names:
			var dv := tele.display(nm) if tele != null and tele.sim != null else NAN
			if tele != null and tele.finished and tele.out_mask.has(nm) and not tele.rate_units.has(nm) and not _has_readout(nm): dv = _run_mean(nm)
			vals.append(dv)
			if not is_nan(dv): seen = true; mx = maxf(mx, dv * 1.15)
		draw_string(Gfx.serif_italic(), Vector2(14, bot - bh * 0.5 + float(fz) * 0.35), str(g[k][0]), HORIZONTAL_ALIGNMENT_LEFT, float(fz) * 4.4, fz, Kit.TEXT)
		draw_line(Vector2(x0, bot), Vector2(x1, bot), Color(Kit.INK, 0.7), 1.0)
		var cw := (x1 - x0) / float(names.size()); var hi := 0.0
		for i in names.size():
			var v := 0.0 if is_nan(vals[i]) else float(vals[i]); hi = maxf(hi, v)
			var h := bh * clampf(v / mx, 0.0, 1.0)
			if h >= 1.0: Gfx.ink_bar(self, Rect2(x0 + cw * float(i) + cw * 0.18, bot - h, cw * 0.64, h), Kit.MOTOR)
			if k == g.size() - 1: draw_string(Gfx.mono(), Vector2(x0 + cw * float(i), size.y - 7.0), str(i + 1), HORIZONTAL_ALIGNMENT_CENTER, cw, fz, Kit.TEXT_SOFT)
		draw_string(Gfx.mono(), Vector2(x1 + 8.0, bot - bh * 0.5 + float(fz) * 0.35), ("%d" % int(roundf(hi))) if seen else "–", HORIZONTAL_ALIGNMENT_RIGHT, 52, fz, Kit.TEXT)

static func min_height(n: int) -> float: return (40.0 + 30.0 * n) if Kit.vh >= 900.0 else (32.0 + 24.0 * rows_in_col(n))
static func rows_in_col(n: int) -> int: return maxi(1, ceili(float(n) / float(cols_for(n))))

func _draw() -> void:
	var fz := Kit.fs(14); var f := Fonts.regular
	Gfx.card(self, size)
	Kit.draw_fig(self, Vector2(14, 21), 5, "Motor output", 260.0, "", 16)
	var chans: Array = tele.rates.keys() if tele != null and tele.sim != null else ((Campaign.info(str(tele.task.id())).get("motors", []) as Array) if tele != null and tele.task != null else [])
	var pools := pools_of(chans)
	if not pools.is_empty() and not Layout.phone:
		draw_string(Gfx.mono(), Vector2(170, 20), "Hz, highest", HORIZONTAL_ALIGNMENT_RIGHT, size.x - 184.0, fz, Kit.TEXT_SOFT)
		_draw_pools(pools, fz); return
	if tele == null or tele.sim == null:   # nothing built yet: the level's motor channels as empty rails
		var names: Array = (Campaign.info(str(tele.task.id())).get("motors", []) as Array) if tele != null and tele.task != null else []
		var ebh := minf(18.0, (size.y - 34.0) / float(maxi(names.size(), 1)) - 6.0); var elw := float(fz) * 9.0
		for i in names.size():
			var ey := 32.0 + float(i) * (ebh + 8.0)
			if ey + ebh > size.y - 4.0: break
			draw_string(Gfx.serif_italic(), Vector2(14, ey + ebh * 0.5 + float(fz) * 0.35), str(names[i]), HORIZONTAL_ALIGNMENT_LEFT, elw, fz, Kit.TEXT_SOFT)
			var er := Rect2(14.0 + elw, ey + 2.0, size.x - 14.0 - elw - 70.0, ebh - 4.0)
			draw_rect(er, Color("#FBF7EE")); draw_rect(er, Color(Kit.INK, 0.45), false, 1.0)
			draw_string(Gfx.mono(), Vector2(er.end.x + 8, ey + ebh * 0.5 + float(fz) * 0.35), "–", HORIZONTAL_ALIGNMENT_RIGHT, 52, fz, Kit.TEXT_SOFT)
		return
	var unit := ("rate" if not tele.rate_units.is_empty() else "Hz") + ((", whole run" if tele.finished and _any_run_mean() else "") if size.x > 420.0 else "")
	if not mods.is_empty(): unit = "   ".join(mods.map(func(m): return "%s %.2f" % [str(m), tele.modulator_level(str(m))])) + "     " + ("rate" if not tele.rate_units.is_empty() else "Hz")
	draw_string(Gfx.mono(), Vector2(170, 20), unit, HORIZONTAL_ALIGNMENT_RIGHT, size.x - 184.0, fz, Kit.TEXT_SOFT)
	var r := 0; var nc := cols_for(rows()); var per := rows_in_col(rows()); var colw := (size.x - 14.0) / float(nc)
	var lab_w := float(fz) * (9.0 if nc == 1 else 7.0); var bh := minf(18.0, (size.y - 34.0) / float(per) - 6.0)
	for name in tele.rates:
		var dv := tele.display(str(name)); var measuring := is_nan(dv)
		if tele.finished and tele.out_mask.has(name) and not tele.rate_units.has(name) and not _has_readout(str(name)): dv = _run_mean(str(name)); measuring = false   # the run is over: its whole-run mean, not the last half second
		var v := 0.0 if measuring else dv; var ru: bool = tele.rate_units.has(name); var floor_mx := 1.0 if ru and v < 20.0 else 40.0   # rate units: arbitrary units around 1 (a siegert unit is in Hz)
		var mx := maxf(float(_max.get(name, floor_mx)) * 0.995, maxf(floor_mx, v * 1.25)); _max[name] = mx
		var y := 32.0 + (r % per) * (bh + 8.0); var cx := colw * float(r / per); r += 1
		draw_string(Gfx.serif_italic(), Vector2(cx + 14, y + bh * 0.5 + float(fz) * 0.35), str(name), HORIZONTAL_ALIGNMENT_LEFT, lab_w, fz, Kit.TEXT)
		var x0 := cx + 14.0 + lab_w; var x1 := cx + colw - (70.0 if nc == 1 else 56.0)
		var rail := Rect2(x0, y + 2.0, x1 - x0, bh - 4.0); var fw := rail.size.x * clampf(v / mx, 0.0, 1.0)
		draw_rect(rail, Color("#FBF7EE"))
		if measuring:   # not measured yet: a pale hatched rail and the word, never a bar parked at zero
			Kit.draw_hatch(self, rail, Color(Kit.INK, 0.12), 6.0, 1.0)
			draw_rect(rail, Color(Kit.INK, 0.8), false, 1.0)
			draw_string(Gfx.serif_italic(), Vector2(rail.position.x, y + bh * 0.5 + float(fz) * 0.35), "measuring…", HORIZONTAL_ALIGNMENT_CENTER, rail.size.x, fz, Kit.TEXT_SOFT)
			continue
		if fw > 0.5:
			var fr := Rect2(rail.position, Vector2(fw, rail.size.y)); draw_rect(fr, Color(Kit.MOTOR, 0.12))
			Gfx.hatch(self, PackedVector2Array([fr.position, Vector2(fr.end.x, fr.position.y), fr.end, Vector2(fr.position.x, fr.end.y)]), -PI * 0.3, 4.0, Kit.MOTOR, 1.6)
		draw_rect(rail, Color(Kit.INK, 0.8), false, 1.0)
		draw_string(Gfx.mono(), Vector2(x1 + 8, y + bh * 0.5 + float(fz) * 0.35), ("%.2f" % v if ru and v < 20.0 else "%d" % int(roundf(v))), HORIZONTAL_ALIGNMENT_RIGHT, 40 if nc > 1 else 52, fz, Kit.TEXT)
