class_name RasterView
extends Control
## Spike raster of the whole run, drawn as a chart-paper strip: one row per neuron grouped by population, each spike a pen tick in sienna (excitatory) or Prussian blue
## (inhibitory). The time axis runs from 0 to now and only ever compresses (RunBins): the first spike stays on the strip. A ruled time grid and an inked "now" edge.
var tele: Telemetry = null
const MIN_SPAN := 500.0          # the shortest time axis (ms): a run just begun is not stretched over the whole strip
var _bins := RunBins.new()       # spikes per neuron (up to HEAT_CELLS cells), the whole run in a fixed number of time bins
var _pbins := RunBins.new(512)   # spikes per population (heat mode)
var _rbins := RunBins.new()      # rate units: the highest and lowest rate per bin
var _cols := {}                  # the columns drawn, rebuilt a few times a second
var _cols_ms := -1000
var _cols_w := 0
var _cols_n := -1   # the neuron count the cached columns were made for: a lab circuit that changes under the same Telemetry must not reuse them
var _rate_t := -1000.0
var _layer: Control
var folded := false              # put away: one line (the caption and "show"), the room goes to the body view
const FOLDED_H := 34.0
func set_folded(on: bool) -> void:
	folded = on; size_flags_vertical = Control.SIZE_FILL if on else Control.SIZE_EXPAND_FILL
	if on: custom_minimum_size.y = FOLDED_H
	queue_redraw()
	if _layer != null: _layer.queue_redraw()

class Layer extends Control:
	var owner_view: Control
	func _draw() -> void: owner_view.call("_draw_spikes", self)

func _ready() -> void:
	clip_contents = true; custom_minimum_size = Vector2(300, custom_minimum_size.y if custom_minimum_size.y > 0.0 else 150.0)
	_layer = Layer.new(); _layer.owner_view = self; _layer.set_anchors_preset(Control.PRESET_FULL_RECT); _layer.mouse_filter = Control.MOUSE_FILTER_IGNORE
	add_child(_layer)

func min_text_px() -> float: return float(Kit.fs(14)) * Kit.ppl
func attach(t: Telemetry) -> void:
	tele = t; _bins.forget(); _pbins.forget(); _rbins.forget(); _cols = {}; _cols_ms = -1000; _rate_t = -1000.0; queue_redraw()

## The time axis: 0 to now (never shorter than MIN_SPAN).
func span_ms() -> float: return maxf(tele.view_t if tele != null else 0.0, MIN_SPAN)
## v0.6: a circuit made only of rate units has no spikes: the raster becomes a heat strip, one row per unit, colour = rate (sienna up, blue below zero), the whole run.
func _rate_only() -> bool:
	if tele == null or tele.sim == null or tele.n == 0: return false
	for p in tele.circuit.get("populations", []):
		if not Circuits.is_rate_model(str(p.get("model", ""))): return false
	return true
func _sample_rates() -> void:
	if _rbins.sync(tele): _rate_t = -1000.0
	if tele.t_ms - _rate_t < 4.0: return
	_rate_t = tele.t_ms
	for i in tele.n:
		var v := float(tele.sim.neuron_state(i, "rate")); _rbins.add_value(i, tele.t_ms, v if is_finite(v) else 0.0)

func _draw_rate_strip(pl: Rect2) -> void:
	var fz := Kit.fs(14); var n := tele.n; var row := pl.size.y / float(n); var span := span_ms()
	var vmax := 1.0
	var cols := maxi(int(pl.size.x / 2.0), 8); var per := []
	for i in n:
		var lo := _rbins.columns(i, cols, span, 1); var hi := _rbins.columns(i, cols, span, 2); var vals := PackedFloat32Array(); vals.resize(cols)
		for c in cols:
			if hi[c] < lo[c]: continue   # no sample in this column
			vals[c] = hi[c] if absf(hi[c]) >= absf(lo[c]) else lo[c]; vmax = maxf(vmax, absf(vals[c]))
		per.append([vals, hi])
	var first := 0; var pops: Array = tele.circuit.get("populations", [])
	for pi in pops.size():
		var cnt := Circuits.pop_n(pops[pi])
		draw_string(Gfx.serif_italic(), Vector2(8, pl.position.y + row * (float(first) + float(cnt) * 0.5) + float(fz) * 0.35), str(pops[pi].get("id", "")), HORIZONTAL_ALIGNMENT_LEFT, pl.position.x - 12, fz, Kit.TEXT)
		first += cnt
	var cw := pl.size.x / float(cols)
	for i in n:
		var vals: PackedFloat32Array = per[i][0]; var hi: PackedFloat32Array = per[i][1]
		for c in cols:
			if is_inf(hi[c]): continue
			var k := clampf(absf(vals[c]) / vmax, 0.0, 1.0); var col := Kit.exc() if vals[c] >= 0.0 else Kit.inh()
			draw_rect(Rect2(pl.position.x + cw * float(c), pl.position.y + row * float(i) + 1.0, maxf(cw, 1.5), row - 2.0), Color(col, 0.08 + 0.9 * k))
	draw_string(Gfx.mono(), Vector2(size.x - 300, 20), "rate, whole run, full colour = %.1f" % vmax, HORIZONTAL_ALIGNMENT_RIGHT, 286, fz, Kit.TEXT_SOFT)

func _process(_dt: float) -> void:
	if tele != null: _feed()   # also while hidden (a phone's other tab): the history must not have holes
	if not is_visible_in_tree(): return
	_want_height()
	queue_redraw(); _layer.queue_redraw()

## Take the new spikes into the bins (the whole run is kept, compressed).
func _feed() -> void:
	if tele.sim == null: return
	if _rate_only(): _sample_rates(); return
	if heat_mode():
		_pbins.sync(tele); _pbins.feed_spikes(tele, func(id: int) -> int: return int(tele.pop_of[id]) if id < tele.pop_of.size() else -1)
	else:
		_bins.sync(tele); _bins.feed_spikes(tele, func(id: int) -> int: return id)

## Spike counts per pixel column over the whole run, per drawn neuron: {neuron: PackedFloat32Array}. Rebuilt at most ten times a second (`force`: now).
func spike_columns(force := false) -> Dictionary:
	var w := maxi(int(_plot().size.x), 8)
	var n_now := tele.n if tele != null else 0
	if not force and w == _cols_w and n_now == _cols_n and Time.get_ticks_msec() - _cols_ms < 100 and _cols.size() == _row_y.size(): return _cols
	_cols_ms = Time.get_ticks_msec(); _cols_w = w; _cols_n = n_now; _cols = {}
	var span := span_ms()
	for id in _row_y.keys(): _cols[id] = _bins.columns(int(id), w, span)
	return _cols

## The label gutter: a fixed 72 px column (wider only when Large text needs it), so labels never move with the data.
func _gutter() -> float: return maxf(72.0, float(Kit.fs(14)) * 4.6)
func _plot() -> Rect2:
	var fz := float(Kit.fs(14)); var g := _gutter(); return Rect2(Vector2(g, 26.0), Vector2(size.x - g - 12.0, size.y - 26.0 - fz - 12.0))

var _heat_max := 0.0
const MAX_ROWS := 12      # rows drawn per population (more cells: an even sample)
const HEAT_CELLS := 40    # above this many cells, or HEAT_POPS populations, one rate-heat row per population
const HEAT_POPS := 8

## Every population gets at least one label line: the panel asks for that much height (up to HEAT_POPS bands; more bands than that thin their labels).
func _want_height() -> void:
	if folded: custom_minimum_size.y = FOLDED_H; return
	var np := (tele.circuit.get("populations", []) as Array).size() if tele != null else 1
	var fz := float(Kit.fs(14))
	var want := 26.0 + float(clampi(np, 2, 6)) * (fz + 2.0) + fz + 14.0   # the body view keeps its room: past six groups the bands share the height
	want = minf(want, maxf(90.0, Kit.vh * 0.125))   # a short window (1366x768, Large text) keeps the column inside the screen
	if absf(custom_minimum_size.y - want) > 0.5: custom_minimum_size.y = want

func heat_mode() -> bool:
	if tele == null: return false
	return tele.n > HEAT_CELLS or (tele.circuit.get("populations", []) as Array).size() > HEAT_POPS

## The population bands of the raster: [{pi, id, first, cnt, y, h, rows: [neuron ids drawn]}]. Every band is at least one label line tall; a band
## shows at most MAX_ROWS of its cells (evenly sampled), heat mode one row per band. `_row_y` maps a drawn neuron to the centre of its row.
var _row_y := {}
var _row_h := 0.0
func bands() -> Array:
	var out := []; _row_y = {}
	if tele == null or tele.n == 0: return out
	var pl := _plot(); var pops: Array = tele.circuit.get("populations", [])
	var heat := heat_mode(); var lab_h := float(Kit.fs(14)) + 2.0
	var first := 0; var weights := []; var tot := 0.0
	for pi in pops.size():
		var cnt := Circuits.pop_n(pops[pi]); var shown := 1 if heat else mini(cnt, MAX_ROWS)
		var rows := []
		for k in shown: rows.append(first + (int(floor(float(k) * float(cnt) / float(shown))) if shown < cnt else k))
		out.append({"pi": pi, "id": str(pops[pi].get("id", "")), "first": first, "cnt": cnt, "rows": rows, "kind": str(tele.kinds[first]) if first < tele.kinds.size() else "E"})
		weights.append(float(shown)); tot += float(shown); first += cnt
	if out.is_empty(): return out
	# heights: proportional to the rows shown, never below one label line (the rest shrinks to make room)
	var H := pl.size.y; var hs := []
	for w in weights: hs.append(H * float(w) / tot)
	for it in 4:
		var short := 0.0; var free := 0.0
		for i in hs.size():
			if hs[i] < lab_h: short += lab_h - hs[i]; hs[i] = lab_h
			else: free += hs[i] - lab_h
		if short <= 0.01 or free <= 0.01: break
		for i in hs.size():
			if hs[i] > lab_h: hs[i] -= short * (hs[i] - lab_h) / free
	var sum := 0.0
	for h in hs: sum += h
	var y := pl.position.y; var k := H / maxf(sum, 1.0)
	for i in out.size():
		var h: float = hs[i] * k; out[i]["y"] = y; out[i]["h"] = h
		var rows: Array = out[i]["rows"]; var rh := h / float(maxi(rows.size(), 1))
		for j in rows.size(): _row_y[int(rows[j])] = y + rh * (float(j) + 0.5)
		_row_h = rh if i == 0 else minf(_row_h, rh)
		y += h
	return out

func _draw() -> void:
	var fz := Kit.fs(14); var pl := _plot()
	Gfx.card(self, size)
	draw_string(Gfx.serif_italic(), Vector2(size.x - 74, 21), "show" if folded else "hide", HORIZONTAL_ALIGNMENT_RIGHT, 60, fz, Kit.TEXT_SOFT)
	if folded:
		Kit.draw_fig(self, Vector2(14, 21), 3, "Spike raster" if not heat_mode() else "Population activity", 280.0, "", 16); return
	Gfx.chart_strip(self, pl, 12.0)
	if _rate_only():
		Kit.draw_fig(self, Vector2(14, 21), 3, "Population rates", 260.0, "", 16)
		_draw_rate_strip(pl); return
	var heat := heat_mode()
	Kit.draw_fig(self, Vector2(14, 21), 3, "Spike raster" if not heat else "Population activity", 280.0, "", 16)
	var span := span_ms()
	var gs := TraceView.grid_step(span); var lab_every := maxi(1, int(ceilf(64.0 / maxf(pl.size.x * gs / span, 1.0)))); var t := 0.0
	while t <= span:
		var x := pl.position.x + pl.size.x * t / span
		draw_line(Vector2(x, pl.end.y), Vector2(x, pl.end.y + 4.0), Color(Kit.INK, 0.7), 1.0)
		if int(roundf(t / gs)) % lab_every == 0: draw_string(Gfx.mono(), Vector2(x - 30, pl.end.y + float(fz) + 3.0), TraceView.tick_text(t, gs * lab_every), HORIZONTAL_ALIGNMENT_CENTER, 60, fz, Kit.TEXT_SOFT)
		t += gs
	if heat and size.x > 620: draw_string(Gfx.mono(), Vector2(size.x - 540, 20), "full stain %d spikes/s per cell" % int(roundf(_heat_max)), HORIZONTAL_ALIGNMENT_RIGHT, 456, fz, Kit.TEXT_SOFT)   # only what the picture needs: the scale of the stain
	if tele == null or tele.n == 0: return
	var g := _gutter(); var last_y := -1e9
	var bl := bands(); var pitch := 1e9   # the closest two bands (their centres): when the labels would touch, they are set in a smaller italic (down to 11 px) so every band keeps its name
	for q in range(1, bl.size()): pitch = minf(pitch, (float(bl[q]["y"]) + float(bl[q]["h"]) * 0.5) - (float(bl[q - 1]["y"]) + float(bl[q - 1]["h"]) * 0.5))
	var lz := fz if pitch >= float(fz) * 1.05 else clampi(int(pitch / 1.05), 11, fz)
	for b in bl:
		var y: float = b["y"]; var h: float = b["h"]
		if y > pl.position.y + 0.5: draw_line(Vector2(pl.position.x - 6, y), Vector2(pl.end.x, y), Color(Kit.INK, 0.28), 1.0)
		var ly := y + h * 0.5 + float(lz) * 0.35
		if ly - last_y < float(lz) * 1.05: continue   # bands thinner than a label line: skip a label rather than overprint it
		last_y = ly
		var lab := str(b["id"]); var n: int = b["cnt"]
		if n > (b["rows"] as Array).size() and not heat: lab += " ×%d" % n
		var lw := g - 12.0
		var fi := Gfx.serif_italic()
		var txt := lab if fi.get_string_size(lab, HORIZONTAL_ALIGNMENT_LEFT, -1, lz).x <= lw else str(b["id"])
		draw_string(fi, Vector2(8, ly), txt, HORIZONTAL_ALIGNMENT_LEFT, lw, lz, Kit.TEXT)

func _draw_spikes(layer: Control) -> void:
	if tele == null or tele.n == 0 or _rate_only() or folded: return
	var pl := _plot()
	var bl := bands()
	if heat_mode(): _draw_heat(layer, pl, bl); return
	var th := clampf(_row_h * 0.78, 2.0, 20.0); var w := 1.4
	var ec := Kit.exc(); var ic := Kit.inh()
	var lines_e := PackedVector2Array(); var lines_i := PackedVector2Array()
	var cols := spike_columns()
	for id in cols.keys():
		if not _row_y.has(id) or int(id) >= tele.kinds.size(): continue   # columns of a circuit that has just been replaced
		var a: PackedFloat32Array = cols[id]; var y: float = _row_y[id]; var inh: bool = tele.kinds[id] == "I"
		var dst := lines_i if inh else lines_e
		for c in a.size():
			if a[c] <= 0.0: continue
			var x := pl.position.x + float(c) + 0.5
			dst.append(Vector2(x, y - th * 0.5)); dst.append(Vector2(x, y + th * 0.5))
	if lines_e.size() > 0: layer.draw_multiline(lines_e, Color(ec, 0.95), w, true)
	if lines_i.size() > 0: layer.draw_multiline(lines_i, Color(ic, 0.95), w, true)
	var nx := pl.position.x + pl.size.x * minf(tele.view_t / span_ms(), 1.0)
	layer.draw_line(Vector2(nx, pl.position.y), Vector2(nx, pl.end.y), Color(Kit.INK, 0.55), 1.2)   # the inked "now" edge

## The population columns of heat mode, rebuilt at most ten times a second.
var _hcols := []
var _hcols_ms := -1000
var _hcols_nb := 0
func _heat_cols(bl: Array, nb: int, span: float) -> Array:
	if nb == _hcols_nb and _hcols.size() == bl.size() and Time.get_ticks_msec() - _hcols_ms < 100: return _hcols
	_hcols_ms = Time.get_ticks_msec(); _hcols_nb = nb; _hcols = []
	for b in bl: _hcols.append(_pbins.columns(int(b["pi"]), nb, span))
	return _hcols

## Heat mode: one row per population, a column every few px whose stain is the group's mean rate in that bin (spikes per cell per second), scaled to the
## busiest bin on screen; sienna for excitatory groups, Prussian blue for inhibitory ones.
func _draw_heat(layer: Control, pl: Rect2, bl: Array) -> void:
	var nb := maxi(8, int(pl.size.x / 4.0)); var span := span_ms(); var bin_ms := span / float(nb)
	var counts := _heat_cols(bl, nb, span)
	var vmax := 1.0
	for i in bl.size():
		var arr: PackedFloat32Array = counts[i].duplicate(); var nn := float(maxi(int(bl[i]["cnt"]), 1))
		for k in nb: arr[k] = arr[k] / nn / (bin_ms * 0.001); vmax = maxf(vmax, arr[k])
		counts[i] = arr
	for i in bl.size():
		var arr: PackedFloat32Array = counts[i]; var col := Kit.inh() if str(bl[i]["kind"]) == "I" else Kit.exc()
		var y: float = bl[i]["y"] + 1.5; var h: float = bl[i]["h"] - 3.0
		for k in nb:
			if arr[k] <= 0.0: continue
			var x0 := pl.position.x + pl.size.x * float(k) / float(nb)
			layer.draw_rect(Rect2(x0, y, pl.size.x / float(nb) + 0.5, h), Color(col, 0.12 + 0.85 * clampf(arr[k] / vmax, 0.0, 1.0)))
	var nx := pl.position.x + pl.size.x * minf(tele.view_t / span, 1.0)
	layer.draw_line(Vector2(nx, pl.position.y), Vector2(nx, pl.end.y), Color(Kit.INK, 0.55), 1.2)
	_heat_max = vmax
