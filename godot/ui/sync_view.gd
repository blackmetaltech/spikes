class_name SyncView
extends RefCounted
## The Populations chapter's coincidence view (BodyViews kind "sync", level p_coincide and its readouts): what the input cells did and whether the cell downstream answered.
## Left: a raster of the epoch that is running (or the last finished): the input cells on top, the answering cells under them, with the kind of the epoch named. Under it, one bar
## per finished epoch: the rate of the answering cells, coloured by the kind of input (independent, synchronous, jittered). Right: the shuffle-corrected cross-correlogram of two halves
## of the input cells, one panel per kind that has two finished epochs: the raw count, the shift predictor (what the rates alone would give) and the corrected difference.
## The data come from the task (readouts epoch_ms, drop_ms, epochs_done, ep<k>_cond / _out_hz / _in_hz, cc<kind>_raw / _pred / _cor <bin>); this file draws them.
## What the last draw used, for the flow tests: {epoch, spikes_in, spikes_out, cells_in, cells_out, bars, panels, rect}.
static var last := {}

const KINDS := ["independent", "synchronous", "jittered"]
const MAX_ROWS_IN := 40
const MAX_ROWS_OUT := 10

static func kind_color(k: int) -> Color:
	return [Kit.TEXT_SOFT, Kit.exc(), Kit.GAMBOGE][clampi(k, 0, 2)]

# ---------------------------------------------------------------- data (no drawing: tests call these)

static func epoch_ms(t: Telemetry) -> float: return float(BodyViews.ro(t).get("epoch_ms", 1500.0))

## The finished epochs: [{i, cond (0 independent, 1 synchronous, 2 jittered), out_hz, in_hz}].
static func epochs(t: Telemetry) -> Array:
	var d := BodyViews.ro(t)
	var out := []
	for i in int(d.get("epochs_done", 0)):
		if not d.has("ep%d_cond" % i): break
		out.append({"i": i, "cond": int(d["ep%d_cond" % i]), "out_hz": float(d.get("ep%d_out_hz" % i, 0.0)), "in_hz": float(d.get("ep%d_in_hz" % i, 0.0))})
	return out

## The correlogram of a kind, or {} when it has none yet: {raw, pred, cor (PackedFloat32Array, lags -50..50 ms in steps of 2), trials}.
static func correlogram(t: Telemetry, kind: int) -> Dictionary:
	var d := BodyViews.ro(t)
	var n := int(d.get("cc%d_n" % kind, 0))
	if n < 3: return {}
	var raw := PackedFloat32Array(); var pred := PackedFloat32Array(); var cor := PackedFloat32Array()
	for q in n:
		raw.append(float(d.get("cc%d_raw%d" % [kind, q], 0.0))); pred.append(float(d.get("cc%d_pred%d" % [kind, q], 0.0))); cor.append(float(d.get("cc%d_cor%d" % [kind, q], 0.0)))
	return {"raw": raw, "pred": pred, "cor": cor, "trials": int(d.get("cc%d_trials" % kind, 0))}

static func group_cells(t: Telemetry) -> Dictionary:
	var out := {"in": PackedInt32Array(), "out": PackedInt32Array()}
	if t == null or t.sim == null: return out
	var ms: Array = t.task.motor_channels() if t.task != null else []
	var kinds := {}
	for o in t.sim.outputs(): kinds[str(o["name"])] = o
	for k in ms.size():
		if k > 1 or not kinds.has(str(ms[k])): continue
		out["in" if k == 0 else "out"] = kinds[str(ms[k])]["neurons"]
	return out

## The epoch to show: the one running now, or the last when the run is over.
static func shown_epoch(t: Telemetry) -> int:
	var n := maxi(int(BodyViews.ro(t).get("epochs_total", 6)), 1)
	return clampi(int(floorf(t.t_ms / epoch_ms(t))), 0, n - 1)

# ---------------------------------------------------------------- drawing

static func draw(c: Control, t: Telemetry, r: Rect2) -> void:
	var fz := Kit.fs(14)
	if t == null or t.sim == null or t.task == null: BodyViews._empty(c, r, "Build the input cells and the cell that answers: the epochs appear here."); return
	var cells := group_cells(t)
	var compact := r.size.y < float(fz) * 21.0 or r.size.x < 600.0   # a short panel (a 1280x800 window): the footnote, the key's second row and long titles go
	var wide := r.size.x >= 600.0 or (compact and r.size.x >= 380.0)
	var left: Rect2; var right: Rect2
	if wide:
		var lw := r.size.x * 0.52
		left = Rect2(r.position.x, r.position.y, lw - 8.0, r.size.y); right = Rect2(r.position.x + lw + 8.0, r.position.y, r.size.x - lw - 8.0, r.size.y)
	else:
		left = Rect2(r.position.x, r.position.y, r.size.x, r.size.y * 0.5); right = Rect2(r.position.x, r.position.y + r.size.y * 0.5 + 4.0, r.size.x, r.size.y * 0.5 - 4.0)
	var eps := epochs(t)
	var drawn := _raster_and_bars(c, t, left, cells, eps, fz, compact)
	var panels := _correlograms(c, t, right, fz, compact)
	last = {"epoch": shown_epoch(t), "spikes_in": drawn[0], "spikes_out": drawn[1], "cells_in": (cells["in"] as PackedInt32Array).size(), "cells_out": (cells["out"] as PackedInt32Array).size(), "bars": eps.size(), "panels": panels, "rect": r}

static func _raster_and_bars(c: Control, t: Telemetry, r: Rect2, cells: Dictionary, eps: Array, fz: int, compact := false) -> Array:
	var tf := fz; var tz := Kit.fs(16)
	var cap := Gfx.serif_italic()
	var em := epoch_ms(t)
	var ei := shown_epoch(t)
	var t0 := float(ei) * em
	var head := float(tz) + 6.0
	var R := Rect2(r.position.x + 34.0, r.position.y + head, r.size.x - 38.0, maxf((r.size.y - head) * (0.36 if compact else 0.5), 30.0))
	var B := Rect2(R.position.x, R.end.y + 12.0 + float(tf), R.size.x, maxf(r.end.y - R.end.y - 12.0 - float(tf) * 2.0 - 14.0, 36.0))
	var shown_kind := -1
	for e in eps:
		if int(e["i"]) == ei: shown_kind = int(e["cond"])
	if shown_kind < 0 and ei < 6 and BodyViews.ro(t).has("ep%d_cond" % ei): shown_kind = int(BodyViews.ro(t)["ep%d_cond" % ei])
	var title := "Epoch %d of %d" % [ei + 1, int(BodyViews.ro(t).get("epochs_total", 6))]
	if shown_kind >= 0 and not compact: title += ": %s input" % KINDS[shown_kind]
	elif shown_kind >= 0: title += ": %s" % KINDS[shown_kind]
	c.draw_string(cap, Vector2(r.position.x, r.position.y + float(tz)), Kit.fit_words(cap, title, r.size.x, tz), HORIZONTAL_ALIGNMENT_LEFT, r.size.x, tz, Kit.TEXT)
	c.draw_rect(R, Color(Gfx.SHEET, 0.9)); c.draw_rect(R, Kit.INK, false, 1.2)
	var ni := (cells["in"] as PackedInt32Array).size(); var no := (cells["out"] as PackedInt32Array).size()
	var si := maxi(int(ceil(float(ni) / float(MAX_ROWS_IN))), 1); var so := maxi(int(ceil(float(no) / float(MAX_ROWS_OUT))), 1)
	var rowof := {}
	var ri := 0; var ro_ := 0
	for k in ni:
		if k % si == 0: rowof[int(cells["in"][k])] = [ri, "in"]; ri += 1
	for k in no:
		if k % so == 0: rowof[int(cells["out"][k])] = [ri + ro_, "out"]; ro_ += 1
	var rows := maxi(ri + ro_, 1)
	var rh := R.size.y / float(rows)
	var tick := clampf(rh * 0.8, 1.0, 5.0)
	var di := 0; var dout := 0
	var i := t.sp_t.bsearch(t0)
	while i < t.sp_t.size() and t.sp_t[i] < t0 + em and t.sp_t[i] <= t.t_ms:
		var id := int(t.sp_n[i])
		if rowof.has(id):
			var x := R.position.x + R.size.x * (t.sp_t[i] - t0) / em
			var rw: Array = rowof[id]
			var y := R.position.y + rh * float(rw[0]) + (rh - tick) * 0.5
			c.draw_line(Vector2(x, y), Vector2(x, y + tick), Color(Kit.INK_SOFT if rw[1] == "in" else Kit.exc(), 0.9), 1.0)
			if rw[1] == "in": di += 1
			else: dout += 1
		i += 1
	if ri > 0 and ro_ > 0: c.draw_line(Vector2(R.position.x, R.position.y + rh * float(ri)), Vector2(R.end.x, R.position.y + rh * float(ri)), Color(Kit.INK, 0.6), 1.0)
	c.draw_string(Fonts.bold, Vector2(r.position.x + 2.0, R.position.y + rh * float(ri) * 0.5 + float(fz) * 0.35), "in", HORIZONTAL_ALIGNMENT_LEFT, -1, tf, Kit.TEXT_SOFT)
	c.draw_string(Fonts.bold, Vector2(r.position.x + 2.0, R.position.y + rh * (float(ri) + float(ro_) * 0.5) + float(fz) * 0.35), "out", HORIZONTAL_ALIGNMENT_LEFT, -1, tf, Kit.EXC_INK)
	if ni + no == 0: c.draw_string(cap, Vector2(R.position.x + 6.0, R.get_center().y), "No cells are read by 'in' or 'out' yet.", HORIZONTAL_ALIGNMENT_LEFT, R.size.x - 12.0, fz, Kit.TEXT_SOFT)
	# one bar per finished epoch: the rate of the answering cells
	c.draw_string(cap, Vector2(B.position.x, B.position.y - 4.0), Kit.fit_words(Fonts.regular, "Rate of answering cells" if compact else "Rate of the answering cells, per epoch", B.size.x, tf), HORIZONTAL_ALIGNMENT_LEFT, B.size.x, tf, Kit.TEXT)
	c.draw_rect(B, Color(Gfx.SHEET, 0.9)); c.draw_rect(B, Kit.INK, false, 1.2)
	var top := 5.0
	for e in eps: top = maxf(top, float(e["out_hz"]))
	var nb := maxi(int(BodyViews.ro(t).get("epochs_total", 6)), 1)
	var bw := B.size.x / float(nb)
	var room := B.size.y - float(tf) - 6.0   # the tallest bar leaves a row for its value, under the caption
	for e in eps:
		var h := room * float(e["out_hz"]) / top
		var x := B.position.x + bw * float(int(e["i"]))
		c.draw_rect(Rect2(x + 3.0, B.end.y - h, bw - 6.0, h), Color(kind_color(int(e["cond"])), 0.85))
		c.draw_string(Fonts.regular, Vector2(x, B.end.y - h - 2.0), "%d" % int(roundf(float(e["out_hz"]))), HORIZONTAL_ALIGNMENT_CENTER, bw, tf, Kit.TEXT)
	var lx := B.position.x
	var names: Array = ["indep.", "sync.", "jittered"] if compact else KINDS   # the key never runs out of its column
	for k in 3:
		c.draw_rect(Rect2(lx, B.end.y + 6.0, 10.0, 10.0), kind_color(k))
		c.draw_string(Fonts.regular, Vector2(lx + 14.0, B.end.y + 5.0 + float(tf) - 2.0), names[k], HORIZONTAL_ALIGNMENT_LEFT, -1, tf, Kit.TEXT_SOFT)
		lx += 14.0 + Fonts.regular.get_string_size(names[k], HORIZONTAL_ALIGNMENT_LEFT, -1, tf).x + 14.0
	return [di, dout]

## The shuffle-corrected correlograms, one panel per kind that has one. The synchronous panel has twice the height of the others (its peak is the point). Each panel has a label row of its own under it
## and the footnote has a row at the foot of the column. Returns how many panels were drawn.
static func _correlograms(c: Control, t: Telemetry, r: Rect2, fz: int, compact := false) -> int:
	var tf := fz; var tz := Kit.fs(16)
	var cap := Gfx.serif_italic()
	c.draw_string(cap, Vector2(r.position.x + 2.0, r.position.y + float(tz)), Kit.fit_words(cap, "Halves of the input together?" if compact else "Do two halves of the input fire together?", r.size.x, tz), HORIZONTAL_ALIGNMENT_LEFT, r.size.x, tz, Kit.TEXT)
	var row := float(tf) + 6.0
	var weights := [1.0, 2.0, 1.0]
	var foot := "Bars: raw. Dashed: shift predictor. Sienna: corrected. Lags -50 to 50 ms."
	var lh := cap.get_height(tf)
	var nfoot := 0 if compact else clampi(roundi(cap.get_multiline_string_size(foot, HORIZONTAL_ALIGNMENT_LEFT, maxf(r.size.x - 4.0, 40.0), tf).y / lh), 1, 3)
	var avail := r.size.y - float(tz) - 8.0 - float(nfoot) * lh - 6.0 - row * 3.0   # the title, the footnote, and a label row for each panel
	var unit := avail / 4.0
	var drawn := 0
	var y := r.position.y + float(tz) + 8.0
	for k in 3:
		var P := Rect2(r.position.x + 4.0, y, r.size.x - 8.0, maxf(unit * float(weights[k]), 24.0))
		y = P.end.y + row
		c.draw_rect(P, Color(Gfx.SHEET, 0.9)); c.draw_rect(P, Kit.INK, false, 1.2)
		var cg := correlogram(t, k)
		c.draw_rect(Rect2(P.position.x + 2.0, P.end.y + float(tf) * 0.35 + 1.0, 10.0, 10.0), kind_color(k))   # the swatch carries the colour, the words are in ink
		c.draw_string(Fonts.regular, Vector2(P.position.x + 16.0, P.end.y + float(tf) + 1.0), "%s input" % KINDS[k], HORIZONTAL_ALIGNMENT_LEFT, P.size.x - 16.0, tf, Kit.TEXT)
		if cg.is_empty():
			c.draw_string(cap, Vector2(P.position.x + 6.0, P.get_center().y + 4.0), Kit.fit_words(cap, "Needs two epochs of this kind.", P.size.x - 12.0, tf), HORIZONTAL_ALIGNMENT_LEFT, P.size.x - 12.0, tf, Kit.TEXT_SOFT)
			continue
		var raw: PackedFloat32Array = cg["raw"]; var pred: PackedFloat32Array = cg["pred"]; var cor: PackedFloat32Array = cg["cor"]
		var top := 1.0
		for q in raw.size(): top = maxf(top, maxf(raw[q], absf(cor[q])))
		var n := raw.size()
		var bw := P.size.x / float(n)
		for q in n:
			var h := (P.size.y - 4.0) * raw[q] / top
			c.draw_rect(Rect2(P.position.x + bw * float(q), P.end.y - h, maxf(bw - 0.5, 1.0), h), Color(Kit.INK_SOFT, 0.15))
		var pl := PackedVector2Array(); var cl := PackedVector2Array()
		for q in n:
			var x := P.position.x + bw * (float(q) + 0.5)
			pl.append(Vector2(x, P.end.y - (P.size.y - 4.0) * pred[q] / top))
			cl.append(Vector2(x, P.end.y - (P.size.y - 4.0) * clampf(cor[q], 0.0, top) / top))
		Gfx.dashed(c, pl, Kit.INK, 1.4, 5.0, 3.0)   # the shift predictor: a dashed ink line (blue is for inhibition)
		c.draw_polyline(cl, Kit.exc(), 2.0, true)
		c.draw_line(Vector2(P.get_center().x, P.position.y), Vector2(P.get_center().x, P.end.y), Color(Kit.INK, 0.25), 1.0)
		drawn += 1
	if not compact: c.draw_multiline_string(cap, Vector2(r.position.x + 2.0, r.end.y - 3.0 - float(nfoot - 1) * lh), foot, HORIZONTAL_ALIGNMENT_LEFT, r.size.x - 4.0, tf, nfoot, Kit.TEXT_SOFT)
	return drawn
