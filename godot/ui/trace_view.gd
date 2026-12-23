class_name TraceView
extends Control
## Membrane-potential chart recorder of the whole run (0 to now; the time axis only compresses, nothing scrolls away, see RunBins): 1 to 4 traces (1 ms samples of V_m from NEST), each a pen line in its cell's stain on its own chart-paper strip,
## with an inked stroke at every recorded spike (NEST models reset V_m at the threshold, so the stroke shows the action potential).
var tele: Telemetry = null
const MIN_SPAN := 500.0          # the shortest time axis (ms)
var _bins := RunBins.new()       # voltage per watched neuron: lowest and highest per time bin
var _sbins := RunBins.new()      # spikes per watched neuron
var _layer: Control
var folded := false              # put away: one line (the caption and "show")
var _fold_h := -1.0
func set_folded(on: bool) -> void:
	if on == folded: return
	if on:
		_set_collapsed(false); _fold_h = custom_minimum_size.y; custom_minimum_size.y = COLLAPSED_H; size_flags_vertical = Control.SIZE_FILL
	else:
		if _fold_h >= 0.0: custom_minimum_size.y = _fold_h
		size_flags_vertical = Control.SIZE_EXPAND_FILL
	folded = on; queue_redraw()
	if _layer != null: _layer.queue_redraw()
var _range := {}    # neuron -> Vector2(lo, hi), eased
const V_MIN := -90.0  # the voltage axis is clamped to a membrane's real range: current-based synapses have no reversal floor, so a model can sink
const V_MAX := 40.0   # to -400 mV (the fly's Kenyon cells); the lane says so instead of rescaling to an impossible axis
var _clipped := {}  # neuron -> true while its trace leaves the axis

class Layer extends Control:
	var owner_view: Control
	func _draw() -> void: owner_view.call("_draw_traces", self)

func _ready() -> void:
	clip_contents = true; custom_minimum_size = Vector2(300, custom_minimum_size.y if custom_minimum_size.y > 0.0 else 120.0)   # the lab may have asked for less (a body view needs the room)
	_layer = Layer.new(); _layer.owner_view = self; _layer.set_anchors_preset(Control.PRESET_FULL_RECT); _layer.mouse_filter = Control.MOUSE_FILTER_IGNORE
	add_child(_layer)

func min_text_px() -> float: return float(Kit.fs(14)) * Kit.ppl
var _picked_ep := -1
var _collapsed := false          # the probed cell has no membrane: the panel shrinks to one line and gives its room to the others
var _full_h := -1.0              # the minimum height the lab gave the panel, kept while it is collapsed
var _full_flags := Control.SIZE_EXPAND_FILL
const COLLAPSED_H := 34.0
const COMPACT_LANE_H := 60.0     # a lane shorter than this has its name and voltage on the title line

## True once every watched cell has been sampled and none of them reports a voltage (a parrot neuron, a spike generator): there is nothing to trace.
func membraneless() -> bool:
	if tele == null or tele.sim == null or tele.watched.is_empty(): return false
	for w in tele.watched:
		var a: PackedFloat32Array = tele.volt.get(int(w), PackedFloat32Array())
		if a.size() == 0 or is_finite(a[a.size() - 1]): return false
	return true

## The watched cells, those that have a membrane first (a parrot neuron among them would otherwise take the lane and leave a slab of spike strokes): the first cell that has one is probed.
func _ordered_watch() -> Array:
	var with := []; var without := []
	for w in tele.watched:
		var a: PackedFloat32Array = tele.volt.get(int(w), PackedFloat32Array())
		if a.size() > 0 and not is_finite(a[a.size() - 1]): without.append(w)
		else: with.append(w)
	return with + without

func _set_collapsed(on: bool) -> void:
	if on == _collapsed: return
	_collapsed = on
	if on:
		_full_h = custom_minimum_size.y; _full_flags = size_flags_vertical
		custom_minimum_size.y = COLLAPSED_H; size_flags_vertical = Control.SIZE_FILL
	elif _full_h >= 0.0:
		custom_minimum_size.y = _full_h; size_flags_vertical = _full_flags
	queue_redraw(); _layer.queue_redraw()
func attach(t: Telemetry) -> void: _picked_ep = -1; _set_collapsed(false); tele = t; _range = {}; _bins.forget(); _sbins.forget(); queue_redraw()

## The time axis: 0 to now (never shorter than MIN_SPAN).
func span_ms() -> float: return maxf(tele.view_t if tele != null else 0.0, MIN_SPAN)

func _process(_dt: float) -> void:
	if tele != null: _feed()   # also while hidden: the history must not have holes
	if not is_visible_in_tree(): return
	if not folded: _set_collapsed(membraneless())
	if tele != null: _auto_pick()
	queue_redraw(); _layer.queue_redraw()

## Take the new voltage samples and spikes of the watched cells into the bins.
func _feed() -> void:
	if tele.sim == null: return
	_bins.sync(tele); _bins.feed_volt(tele)
	_sbins.sync(tele); _sbins.feed_spikes(tele, func(id: int) -> int: return id if tele.watched.has(id) else -1)

## The default trace follows the activity: once per episode, a second into the run, if the scope still shows the circuit's default cells (the player has
## not chosen any) and they include a silent one, it shows the most active cell of the most active populations instead, busiest first (heart CC sat
## flat at -70 mV all run). A diagnosis case is left alone: opening a scope there is a probe the player chooses.
func _auto_pick() -> void:
	if _picked_ep == tele.episode or tele.sim == null or tele.t_ms < 1000.0: return
	_picked_ep = tele.episode
	if (tele.task_id != "" and str(Campaign.info(tele.task_id).get("kind", "")) == "diagnosis") or tele.watched != Circuits.default_watch(tele.circuit): return
	var silent := false
	for w in tele.watched: silent = silent or (int(w) < tele.count.size() and tele.count[int(w)] == 0)
	if not silent: return
	var pops: Array = tele.circuit.get("populations", []); var cand := []
	for pi in pops.size():
		if Circuits.is_rate_model(str(pops[pi].get("model", ""))): continue
		var f := Circuits.pop_first(tele.circuit, pi); var best := f; var tot := 0
		for i in range(f, mini(f + Circuits.pop_n(pops[pi]), tele.count.size())):
			tot += tele.count[i]
			if tele.count[i] > tele.count[best]: best = i
		cand.append([tot, best])
	cand.sort_custom(func(a, b): return int(a[0]) > int(b[0]))
	var pick := []
	for c in cand.slice(0, 4): pick.append(int(c[1]))
	if not pick.is_empty() and int(cand[0][0]) > 0: tele.set_watched(pick)

## Grid spacing (ms) for a span: about 5 to 10 lines.
static func grid_step(ms: float) -> float:
	for st in [10.0, 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0, 50000.0, 100000.0]:
		if ms / float(st) <= 10.0: return float(st)
	return 200000.0

## A time-axis label. The decimals come from the spacing of the LABELLED ticks (`step`, ms), so neighbouring labels never print the same text:
## 1 s steps -> "3 s", 200 ms -> "1.2 s", 50 ms -> "1.25 s".
static func tick_text(t_ms: float, step: float) -> String:
	var d := tick_decimals(step)
	if d == 0: return "%d s" % int(roundf(t_ms * 0.001))
	var v := t_ms * 0.001
	if absf(v) < 0.5 * pow(10.0, -d): v = 0.0   # no "-0.00 s"
	return ("%." + str(d) + "f s") % v

static func tick_decimals(step_ms: float) -> int:
	return maxi(0, ceili(-log(maxf(step_ms, 1.0) * 0.001) / log(10.0) - 1e-6))

func _lanes() -> Array:
	var out := []
	if tele == null: return out
	var ws := _ordered_watch()
	var k := ws.size(); if k == 0: return out
	var top := 26.0; var gap := 8.0; var fz := float(Kit.fs(14))
	k = clampi(int((size.y - top - fz - 14.0 + gap) / (46.0 + gap)), 1, k)   # lanes stay at least 46 px tall: fewer lanes in a short panel
	var h := (size.y - top - fz - 14.0 - gap * float(k - 1)) / float(k)
	var x0 := fz * 3.4; var w := size.x - x0 - 12.0
	for i in k: out.append({"n": ws[i], "rect": Rect2(x0, top + (h + gap) * i, w, h)})
	return out

## The width of the panel's head, "Fig. 4. Membrane potential", as Kit.draw_fig sets it.
static func _head_w() -> float:
	var z := Kit.fs(16)
	return Fonts.display.get_string_size("Fig. 4.", HORIZONTAL_ALIGNMENT_LEFT, -1, z).x + z * 0.45 + Fonts.italic.get_string_size("Membrane potential", HORIZONTAL_ALIGNMENT_LEFT, -1, z).x

func _kind(i: int) -> String: return str(tele.kinds[i]) if tele != null and i < tele.kinds.size() else "E"

func _draw() -> void:
	var fz := Kit.fs(14); var f := Fonts.regular
	Gfx.card(self, size)
	Kit.draw_fig(self, Vector2(14, 21), 4, "Membrane potential", _head_w() + 12.0, "", 16)
	draw_string(Gfx.serif_italic(), Vector2(size.x - 74, 21), "show" if folded else "hide", HORIZONTAL_ALIGNMENT_RIGHT, 60, fz, Kit.TEXT_SOFT)
	if folded: return
	if tele == null or tele.sim == null:   # nothing built yet: the blank chart paper the first trace will be drawn on, and a line saying so
		var er := Rect2(fz * 3.4, 30.0, size.x - fz * 3.4 - 12.0, size.y - 42.0)
		if er.size.y > 30.0:
			Gfx.chart_strip(self, er, 10.0)
			draw_string(Gfx.serif_italic(), Vector2(er.position.x, er.get_center().y + float(fz) * 0.35), "the voltage of a cell is drawn here once the circuit runs", HORIZONTAL_ALIGNMENT_CENTER, er.size.x, fz, Kit.TEXT_SOFT)
		return
	if _collapsed:   # one line: the cell has no membrane, so there is no trace to draw
		var nid0 := int(tele.watched[0]) if not tele.watched.is_empty() else 0
		var pi0: int = tele.pop_of[nid0] if nid0 < tele.pop_of.size() else 0
		var pops0: Array = tele.circuit.get("populations", [])
		var mdl := str(pops0[pi0].get("model", "this cell")) if pi0 < pops0.size() else "this cell"
		var x0 := 14.0 + _head_w() + 14.0
		draw_string(Gfx.serif_italic(), Vector2(x0, 20), Kit.fit_words(Gfx.serif_italic(), "%s has no membrane: there is no voltage to trace." % mdl, size.x - x0 - 8.0, fz), HORIZONTAL_ALIGNMENT_LEFT, size.x - x0 - 8.0, fz, Kit.TEXT_SOFT)
		return
	var span := span_ms()
	var lanes := _lanes()
	if lanes.is_empty():
		draw_string(f, Vector2(0, size.y * 0.55), "Select a neuron and press “Trace” to watch its voltage.", HORIZONTAL_ALIGNMENT_CENTER, size.x, fz, Kit.TEXT_SOFT); return
	var gs := grid_step(span)
	for ln in lanes:
		var r: Rect2 = ln["rect"]; var nid: int = ln["n"]
		Gfx.chart_strip(self, r, 10.0)
		var rg := _lane_range(nid); var lo := rg.x; var hi := rg.y
		# graticule: horizontal every 10/20 mV, vertical ticks on the time grid
		var step := 10.0 if hi - lo <= 60.0 else 20.0; var mv := ceilf(lo / step) * step; var last_lab_y := -1000.0
		while mv <= hi:
			var y := r.end.y - r.size.y * (mv - lo) / (hi - lo)
			draw_line(Vector2(r.position.x - 4.0, y), Vector2(r.position.x, y), Color(Kit.INK, 0.6), 1.0)
			if absf(y - last_lab_y) >= float(fz) * 1.25 and y > r.position.y + float(fz) * 0.5 and y < r.end.y - float(fz) * 0.4: last_lab_y = y; draw_string(Gfx.mono(), Vector2(4, y + float(fz) * 0.35), "%d" % int(mv), HORIZONTAL_ALIGNMENT_LEFT, r.position.x - 8, fz, Kit.TEXT_SOFT)
			mv += step
		var tt := 0.0
		while tt <= span:
			var x := r.position.x + r.size.x * tt / span; draw_line(Vector2(x, r.end.y), Vector2(x, r.end.y - 4.0), Color(Kit.INK, 0.5), 1.0); tt += gs
	var lab_every := maxi(1, int(ceilf(64.0 / maxf(lanes[0]["rect"].size.x * gs / span, 1.0)))); var tt2 := 0.0
	var bot: Rect2 = lanes[lanes.size() - 1]["rect"]
	while tt2 <= span:
		var xx := bot.position.x + bot.size.x * tt2 / span
		if int(roundf(tt2 / gs)) % lab_every == 0: draw_string(Gfx.mono(), Vector2(xx - 30, bot.end.y + float(fz) + 3.0), tick_text(tt2, gs * lab_every), HORIZONTAL_ALIGNMENT_CENTER, 60, fz, Kit.TEXT_SOFT)
		tt2 += gs

## The voltage axis of a lane: the range the whole run has covered (so the first seconds stay inside the lane too), eased.
func _lane_range(nid: int) -> Vector2:
	var l: PackedFloat32Array = _bins.lo.get(nid, PackedFloat32Array()); var h: PackedFloat32Array = _bins.hi.get(nid, PackedFloat32Array())
	var lo := 1e9; var hi := -1e9
	for b in mini(_bins.used, l.size()):
		if is_inf(l[b]): continue
		lo = minf(lo, l[b]); hi = maxf(hi, h[b])
	if lo > hi: lo = -75.0; hi = -50.0
	_clipped[nid] = lo < V_MIN   # a spike overshooting the top is real and simply clipped; a membrane far below -90 mV is not, and the lane says so
	lo = maxf(lo, V_MIN); hi = minf(maxf(hi, lo + 1.0), V_MAX)
	# leave headroom for the spike marker, and a stable minimum span
	hi = maxf(hi, lo + 12.0) + 8.0; lo = lo - 4.0
	if hi - lo < 36.0: var m := (hi + lo) * 0.5; lo = m - 18.0; hi = m + 18.0
	lo = maxf(lo, V_MIN - 4.0); hi = minf(hi, V_MAX + 8.0)
	lo = floorf(lo / 5.0) * 5.0; hi = ceilf(hi / 5.0) * 5.0
	var cur: Vector2 = _range.get(nid, Vector2(lo, hi)); cur = cur.lerp(Vector2(lo, hi), 0.06); _range[nid] = cur
	return cur

## The trace of the whole run: one pixel column per bin group, a vertical stroke from the lowest to the highest voltage in it, joined to the column before so the
## line has no gaps (a run just begun has fewer bins than columns: then it is a plain polyline). The newest column ends at the "now" edge.
func _draw_traces(layer: Control) -> void:
	if tele == null or tele.sim == null or _collapsed or folded: return
	var span := span_ms()
	var all_lanes := _lanes()
	for ln in all_lanes:
		var r: Rect2 = ln["rect"]; var nid: int = ln["n"]; var col: Color = Kit.inh() if _kind(nid) == "I" else Kit.exc()
		var rg: Vector2 = _range.get(nid, Vector2(-80, -40)); var lo := rg.x; var hi := rg.y
		var cols := maxi(int(r.size.x), 2)
		var mn := _bins.columns(nid, cols, span, 1); var mx := _bins.columns(nid, cols, span, 2)
		var y := func(v: float) -> float: return r.end.y - r.size.y * (clampf(v, lo, hi) - lo) / (hi - lo)
		var lines := PackedVector2Array(); var line := PackedVector2Array(); var prev := NAN; var last := Vector2.ZERO
		var floor_line := PackedVector2Array()   # the lowest voltage of each column: the membrane's own shape under the spikes
		var poly := _bins.used <= cols
		var tall := 0; var seen := 0
		for c in cols:
			if mn[c] > mx[c]: continue
			var x := r.position.x + float(c) + 0.5
			var mid := (mn[c] + mx[c]) * 0.5
			seen += 1
			if poly: line.append(Vector2(x, y.call(mid))); floor_line.append(Vector2(x, y.call(mn[c])))
			else:
				var a := mn[c]; var b := mx[c]
				if not is_nan(prev): a = minf(a, prev); b = maxf(b, prev)
				lines.append(Vector2(x, y.call(b))); lines.append(Vector2(x, y.call(a) + 0.8))
				floor_line.append(Vector2(x, y.call(mn[c])))
				if y.call(a) - y.call(b) > r.size.y * 0.5: tall += 1
			prev = mid; last = Vector2(x, y.call(mid))
		# a fast cell has a spike in nearly every column: the strokes would fill the lane (a slab). Then they are a pale haze and the membrane's floor is drawn as the line, the needles thinned.
		var sc := _sbins.columns(nid, cols, span)
		var spiking := 0
		for c in cols: spiking += 1 if sc[c] > 0.0 else 0
		var dense := (seen > 0 and float(tall) > 0.5 * float(seen)) or float(spiking) > 0.4 * float(cols)   # most columns hold a spike or span the lane
		if line.size() > 1: layer.draw_polyline(line, Color(col, 0.35 if dense else 0.95), 1.5, true)
		if lines.size() > 0: layer.draw_multiline(lines, Color(col, 0.30 if dense else 0.9), 1.0)
		if dense and floor_line.size() > 1: layer.draw_polyline(floor_line, Color(col, 0.95), 1.4, true)
		# spike markers: a vertical needle from the trace to the top of the lane
		var needles := PackedVector2Array(); var last_n := -100
		for c in cols:
			if sc[c] <= 0.0 or (dense and c - last_n < 5): continue
			last_n = c
			var x := r.position.x + float(c) + 0.5
			needles.append(Vector2(x, y.call(mx[c]) if not is_inf(mx[c]) else r.end.y)); needles.append(Vector2(x, r.position.y + 3.0))
		if needles.size() > 0: layer.draw_multiline(needles, Color(col, 0.55 if dense else 0.95), 1.5)
		_lane_label(layer, r, nid, col, all_lanes.size() == 1)
		# the pen: a small nib of ink where the trace is being written
		if not is_nan(prev): layer.draw_circle(last, 3.0, Color(Gfx.SHEET, 0.9)); layer.draw_circle(last, 2.0, Kit.INK)

## The lane's name (population, model, index) and its present voltage, on paper chips over the chart (drawn after the trace so the pen never covers them).
func _lane_label(ci: CanvasItem, r: Rect2, nid: int, col: Color, alone := false) -> void:
	var fz := Kit.fs(14); var fi := Gfx.serif_italic()
	var pop_i: int = tele.pop_of[nid] if nid < tele.pop_of.size() else 0
	var pops: Array = tele.circuit.get("populations", [])
	if pop_i >= pops.size(): return   # a neuron of a circuit that has just been replaced: no label rather than a wrong one
	var label := "%s  %s" % [str(tele.circuit["populations"][pop_i].get("id", "")), str(tele.circuit["populations"][pop_i].get("model", ""))]
	if tele.circuit["populations"][pop_i].get("n", 1) > 1: label += "  [%d]" % (nid - Circuits.pop_first(tele.circuit, pop_i))
	var lab_w := fi.get_string_size(label, HORIZONTAL_ALIGNMENT_LEFT, -1, fz).x
	if alone and r.size.y < COMPACT_LANE_H:   # a short lane (1280x800): the name and the voltage go on the title line, so no chip covers the trace
		var title_w := _head_w()
		var vx := 14.0 + title_w + 16.0
		var av: PackedFloat32Array = tele.volt.get(nid, PackedFloat32Array())
		var vt := ""
		if av.size() > 0: vt = ("%.1f mV" % av[av.size() - 1]) if is_finite(av[av.size() - 1]) else "no membrane"
		var vw := Gfx.mono().get_string_size(vt, HORIZONTAL_ALIGNMENT_LEFT, -1, fz).x if vt != "" else 0.0
		var wr := Gfx.mono().get_string_size("whole run", HORIZONTAL_ALIGNMENT_LEFT, -1, fz).x
		var vend := size.x - 14.0 - wr - 16.0
		var room := vend - vw - 12.0 - vx
		ci.draw_string(fi, Vector2(vx, 20.0), Kit.fit_words(fi, label, maxf(room, 40.0), fz), HORIZONTAL_ALIGNMENT_LEFT, maxf(room, 40.0), fz, col.darkened(0.1))
		if vt != "": ci.draw_string(Gfx.mono(), Vector2(vend - vw, 20.0), vt, HORIZONTAL_ALIGNMENT_RIGHT, vw + 2.0, fz, Kit.TEXT)
		return
	var note := ""   # the axis is clamped: said in soft ink after the name, the longer wording when it fits, the short one if not, never cut mid-word
	if bool(_clipped.get(nid, false)):
		for cand in ["  (axis clamped to -90 to +40 mV: no voltage floor)", "  (axis clamped to -90 to +40 mV)", "  (axis clamped)"]:
			if lab_w + fi.get_string_size(cand, HORIZONTAL_ALIGNMENT_LEFT, -1, fz).x + 12.0 <= r.size.x - 110.0: note = cand; break
	var note_w := fi.get_string_size(note, HORIZONTAL_ALIGNMENT_LEFT, -1, fz).x if note != "" else 0.0
	var lw := minf(lab_w + note_w + 12.0, r.size.x - 110.0)
	ci.draw_rect(Rect2(r.position + Vector2(2, 2), Vector2(lw, float(fz) + 6.0)), Color(Gfx.SHEET, 0.92))
	ci.draw_string(fi, r.position + Vector2(8, float(fz) + 3.0), label, HORIZONTAL_ALIGNMENT_LEFT, r.size.x * 0.7, fz, col.darkened(0.1))
	if note != "": ci.draw_string(fi, r.position + Vector2(8.0 + lab_w, float(fz) + 3.0), note, HORIZONTAL_ALIGNMENT_LEFT, -1, fz, Kit.TEXT_SOFT)
	var a: PackedFloat32Array = tele.volt.get(nid, PackedFloat32Array())
	if a.size() > 0:
		ci.draw_rect(Rect2(Vector2(r.end.x - 96, r.position.y + 2), Vector2(94, float(fz) + 6.0)), Color(Gfx.SHEET, 0.92))
		ci.draw_string(Gfx.mono(), Vector2(r.end.x - 120, r.position.y + float(fz) + 3.0), ("%.1f mV" % a[a.size() - 1]) if is_finite(a[a.size() - 1]) else "no membrane", HORIZONTAL_ALIGNMENT_RIGHT, 112, fz, Kit.TEXT)
