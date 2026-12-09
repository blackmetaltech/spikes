class_name PoolsView
extends RefCounted
## The Populations chapter's world view (BodyViews kind "pools"): the two pools a decision level reads ('a' and 'b'), and what they did over a run of trials.
## Top left: a raster of the trial that is running (or the last one that finished), pool a on top and pool b below, and under it each pool's rate per cell against
## the bound the judge uses (20 Hz per cell). The reset, the silent gap and the evidence of a trial are marked quietly. Right: how often the choice was right against
## the size of the coherence (psychometric), and the mean time to commit against the same (reaction time). Bottom: one dot per trial.
## Only what the data holds is drawn: the plots use the trials the task has published (readouts r<i>_c, _choice, _rt, _ok, trials_done), nothing else. Called from BodyViews.

## The trial layout. The engine task publishes it (readouts reset_ms, gap_ms, stim_ms, bound_hz, bin_ms, hold_ms: engine/src/tasks/pop_trials.h), and sync_layout() copies it
## here before anything is read or drawn; the values below are what an old run without those readouts falls back to.
static var RESET_MS := 80.0
static var GAP_MS := 70.0
static var STIM_MS := 600.0
static var TRIAL_MS := 750.0
static var BOUND_HZ := 20.0          # the judge's bound, per cell
static var BIN_MS := 20.0            # the judge's bin
static var HOLD_MS := 60.0           # how long a pool holds the bound to count as a choice

static func sync_layout(t: Telemetry) -> void:
	var d := BodyViews.ro(t)
	if not d.has("trial_ms"): return
	RESET_MS = float(d.get("reset_ms", RESET_MS)); GAP_MS = float(d.get("gap_ms", GAP_MS)); STIM_MS = float(d.get("stim_ms", STIM_MS)); TRIAL_MS = float(d["trial_ms"])
	BOUND_HZ = float(d.get("bound_hz", BOUND_HZ)); BIN_MS = float(d.get("bin_ms", BIN_MS)); HOLD_MS = float(d.get("hold_ms", HOLD_MS))
const MIN_PLOT_H := 60.0
## What the last draw used, for the flow tests (the drawing itself leaves nothing to read): {trial, spikes, cells_a, cells_b, finished, psychometric, reaction, rect}.
static var last := {}

# ---------------------------------------------------------------- data (no drawing: tests call these)

## How many trials the run has: the task's own count once one trial is over, before that the run's length over one trial.
static func trial_count(t: Telemetry) -> int:
	sync_layout(t)
	var d := BodyViews.ro(t)
	if d.has("trials_total"): return int(d["trials_total"])
	return maxi(int(floorf(t.duration() / TRIAL_MS)), 1) if t != null else 0

## The finished trials, in order: [{i, c (signed coherence), choice (0 a, 1 b, -1 none), rt (ms from the start of the evidence, -1 none), ok (1 right, 0 wrong, -1 no right answer)}].
static func trials(t: Telemetry) -> Array:
	var out := []
	var d := BodyViews.ro(t)
	for i in int(d.get("trials_done", 0)):
		var k := "r%d" % i
		if not d.has(k + "_c"): break
		out.append({"i": i, "c": float(d[k + "_c"]), "choice": int(d.get(k + "_choice", -1)), "rt": float(d.get(k + "_rt", -1.0)), "ok": int(d.get(k + "_ok", -1))})
	return out

## Accuracy against the size of the coherence, from the trials that have a right answer: [{c (|coherence|), n, k (right)}] in rising order. A trial with no commitment counts as not right.
static func psychometric(tr: Array) -> Array:
	var by := {}
	for q in tr:
		if int(q["ok"]) < 0: continue
		var c := snappedf(absf(float(q["c"])), 0.0001)
		var e: Array = by.get(c, [0, 0]); e[0] += 1; e[1] += int(q["ok"]); by[c] = e
	var keys := by.keys(); keys.sort()
	var out := []
	for c in keys: out.append({"c": float(c), "n": int(by[c][0]), "k": int(by[c][1])})
	return out

## Mean time to commit against the size of the coherence, from the trials that committed: [{c, n, rt (ms)}] in rising order (zero coherence included: a choice is made there too).
static func reaction(tr: Array) -> Array:
	var by := {}
	for q in tr:
		if float(q["rt"]) < 0.0: continue
		var c := snappedf(absf(float(q["c"])), 0.0001)
		var e: Array = by.get(c, [0, 0.0]); e[0] += 1; e[1] += float(q["rt"]); by[c] = e
	var keys := by.keys(); keys.sort()
	var out := []
	for c in keys: out.append({"c": float(c), "n": int(by[c][0]), "rt": float(by[c][1]) / float(by[c][0])})
	return out

## The trial to show: the one running now, or the last when the run is over.
static func shown_trial(t: Telemetry) -> int:
	sync_layout(t)
	var n := trial_count(t)
	return clampi(int(floorf(t.t_ms / TRIAL_MS)), 0, maxi(n - 1, 0))

## The cells each pool reads: {"a": PackedInt32Array, "b": PackedInt32Array} (the task's motor channels, in order).
static func pool_cells(t: Telemetry) -> Dictionary:
	var out := {"a": PackedInt32Array(), "b": PackedInt32Array()}
	if t == null or t.sim == null: return out
	var ms: Array = t.task.motor_channels() if t.task != null else []
	var kinds := {}
	for o in t.sim.outputs(): kinds[str(o["name"])] = o
	for k in ms.size():
		if k > 1 or not kinds.has(str(ms[k])): continue
		out["a" if k == 0 else "b"] = kinds[str(ms[k])]["neurons"]
	return out

## Rate per cell (Hz) of a pool in bins of BIN_MS across trial `ti`, up to the present; `nb` bins in all (later ones are 0 and `known` says how many are real).
static func pool_rate(t: Telemetry, cells: PackedInt32Array, ti: int) -> Dictionary:
	sync_layout(t)
	var nb := int(TRIAL_MS / BIN_MS)
	var r := PackedFloat32Array(); r.resize(nb)
	var t0 := float(ti) * TRIAL_MS
	var known := clampi(int(floorf((t.t_ms - t0) / BIN_MS)), 0, nb)
	if cells.is_empty(): return {"rate": r, "known": known}
	var mine := {}
	for c in cells: mine[int(c)] = true
	var i := t.sp_t.bsearch(t0)
	while i < t.sp_t.size() and t.sp_t[i] < t0 + TRIAL_MS:
		if mine.has(int(t.sp_n[i])):
			var b := int((t.sp_t[i] - t0) / BIN_MS)
			if b >= 0 and b < nb: r[b] += 1.0
		i += 1
	for b in nb: r[b] = r[b] / (BIN_MS / 1000.0) / float(cells.size())
	return {"rate": r, "known": known}

## Three-bin running mean (a gentle smoothing; the judge itself reads the 20 ms bins).
static func smooth(r: PackedFloat32Array, known: int) -> PackedFloat32Array:
	var out := PackedFloat32Array(); out.resize(r.size())
	for b in known:
		var s := 0.0; var n := 0
		for q in range(maxi(b - 1, 0), mini(b + 2, known)): s += r[q]; n += 1
		out[b] = s / float(n)
	return out

static func _x(R: Rect2, ms: float) -> float: return R.position.x + R.size.x * clampf(ms / TRIAL_MS, 0.0, 1.0)

static func pct(c: float) -> String: return "%d%%" % int(roundf(c * 100.0))

# ---------------------------------------------------------------- drawing

static func draw(c: Control, t: Telemetry, r: Rect2) -> void:
	sync_layout(t)
	var fz := Kit.fs(14)
	if t == null or t.sim == null or t.task == null: BodyViews._empty(c, r, "Build the pools: the decision appears here."); return
	var pools := pool_cells(t)
	var done := trials(t); var total := trial_count(t)
	var compact := is_compact(r, fz)   # a short panel (a 1280x800 window): the figures stay, the footnotes, the strip of dots and the numbers beside the points go
	var wide := r.size.x >= 600.0 or (compact and r.size.x >= 380.0)
	var strip_h := _strip_h(total, r.size.x, fz) if r.size.y >= (290.0 if compact else 240.0) else 0.0
	var main := Rect2(r.position.x, r.position.y, r.size.x, r.size.y - strip_h - (6.0 if strip_h > 0.0 else 0.0))
	var left: Rect2; var right: Rect2
	if wide:
		var lw := main.size.x * (0.54 if compact else 0.58)
		left = Rect2(main.position.x, main.position.y, lw - 8.0, main.size.y); right = Rect2(main.position.x + lw + 8.0, main.position.y, main.size.x - lw - 8.0, main.size.y)
	else:
		left = Rect2(main.position.x, main.position.y, main.size.x, main.size.y * 0.55); right = Rect2(main.position.x, main.position.y + main.size.y * 0.55 + 4.0, main.size.x, main.size.y * 0.45 - 4.0)
	var drawn := _trial_panel(c, t, left, pools, fz, compact)
	last = {"trial": shown_trial(t), "spikes": drawn, "cells_a": (pools["a"] as PackedInt32Array).size(), "cells_b": (pools["b"] as PackedInt32Array).size(), "finished": done.size(),
		"psychometric": psychometric(done).size(), "reaction": reaction(done).size(), "rect": r}
	_curves(c, t, done, right, fz, wide, compact)
	if strip_h > 0.0: _dots(c, t, done, total, Rect2(r.position.x, r.end.y - strip_h, r.size.x, strip_h), fz)

## True when the rect is too short for the whole figure at this text size.
static func is_compact(r: Rect2, fz: int) -> bool: return r.size.y < float(fz) * 21.0 or r.size.x < 600.0

## The raster of the shown trial with the pool rates under it.
static func _trial_panel(c: Control, t: Telemetry, r: Rect2, pools: Dictionary, fz: int, compact := false) -> int:
	var ti := shown_trial(t)
	var lab_w := 24.0
	var tz := Kit.fs(16)
	var head := float(tz) + 6.0
	var ras_h := maxf((r.size.y - head) * 0.5, 30.0) if not compact else maxf((r.size.y - head - float(fz) - 12.0) * 0.46, 30.0)
	var R := Rect2(r.position.x + lab_w, r.position.y + head, r.size.x - lab_w - 4.0, ras_h)
	var Q := Rect2(R.position.x, R.end.y + 6.0, R.size.x, maxf(r.end.y - R.end.y - 6.0 - float(fz) * 2.0 - 14.0, MIN_PLOT_H * 0.5) if not compact else maxf(r.end.y - R.end.y - 6.0 - float(fz) - 8.0, 30.0))
	var t0 := float(ti) * TRIAL_MS
	c.draw_string(Gfx.serif_italic(), Vector2(r.position.x, r.position.y + float(tz)), Kit.fit_words(Gfx.serif_italic(), "Trial %d of %d" % [ti + 1, trial_count(t)], r.size.x, tz), HORIZONTAL_ALIGNMENT_LEFT, r.size.x, tz, Kit.TEXT)
	for P in [R, Q]:   # the paper, and the reset and the gap shaded quietly
		c.draw_rect(P, Color(Gfx.SHEET, 0.9))
		c.draw_rect(Rect2(P.position.x, P.position.y, _x(R, RESET_MS) - P.position.x, P.size.y), Color(Kit.INK, 0.10))
		c.draw_rect(Rect2(_x(R, RESET_MS), P.position.y, _x(R, RESET_MS + GAP_MS) - _x(R, RESET_MS), P.size.y), Color(Kit.INK, 0.04))
		c.draw_line(Vector2(_x(R, RESET_MS + GAP_MS), P.position.y), Vector2(_x(R, RESET_MS + GAP_MS), P.end.y), Color(Kit.INK, 0.35), 1.0)
		c.draw_rect(P, Kit.INK, false, 1.2)
	var cap := Gfx.serif_italic(); var tf := fz
	var cols := {"a": Kit.exc(), "b": Kit.MOTOR}
	# rows: pool a, a hairline, pool b
	var na := (pools["a"] as PackedInt32Array).size(); var nb := (pools["b"] as PackedInt32Array).size()
	var rows := maxi(na + nb, 1)
	var rh := R.size.y / float(rows)
	var rowof := {}
	var k := 0
	for key in ["a", "b"]:
		for cell in pools[key]: rowof[int(cell)] = [k, key]; k += 1
	var i := t.sp_t.bsearch(t0)
	var tick := clampf(rh * 0.8, 1.0, 5.0); var drawn := 0
	while i < t.sp_t.size() and t.sp_t[i] < t0 + TRIAL_MS and t.sp_t[i] <= t.t_ms:
		var id := int(t.sp_n[i])
		if rowof.has(id):
			var x := _x(R, t.sp_t[i] - t0); var rw: Array = rowof[id]
			var y := R.position.y + rh * float(rw[0]) + (rh - tick) * 0.5
			c.draw_line(Vector2(x, y), Vector2(x, y + tick), Color(cols[rw[1]], 0.9), 1.0); drawn += 1
		i += 1
	for q in [["reset", R.position.x + 3.0], ["evidence", _x(R, RESET_MS + GAP_MS) + 4.0]]:   # the captions of the raster, on a paper halo over the spikes (they were under the dots)
		var qp := Vector2(float(q[1]), R.position.y + float(tf) + 1.0)
		c.draw_string_outline(cap, qp, str(q[0]), HORIZONTAL_ALIGNMENT_LEFT, -1, tf, 5, Color(Gfx.SHEET, 0.95))
		c.draw_string(cap, qp, str(q[0]), HORIZONTAL_ALIGNMENT_LEFT, -1, tf, Kit.INK_SOFT)
	if na > 0 and nb > 0: c.draw_line(Vector2(R.position.x, R.position.y + rh * float(na)), Vector2(R.end.x, R.position.y + rh * float(na)), Color(Kit.INK, 0.6), 1.0)
	c.draw_string(Fonts.bold, Vector2(r.position.x + 4.0, R.position.y + rh * float(na) * 0.5 + float(fz) * 0.35), "a", HORIZONTAL_ALIGNMENT_LEFT, -1, fz, Kit.EXC_INK)
	c.draw_string(Fonts.bold, Vector2(r.position.x + 4.0, R.position.y + rh * (float(na) + float(nb) * 0.5) + float(fz) * 0.35), "b", HORIZONTAL_ALIGNMENT_LEFT, -1, fz, Kit.MOTOR)
	if na + nb == 0: c.draw_string(cap, Vector2(R.position.x + 6.0, R.get_center().y), "No cells are read by 'a' or 'b' yet.", HORIZONTAL_ALIGNMENT_LEFT, R.size.x - 12.0, fz, Kit.TEXT_SOFT)
	# the rates, against the bound
	var hi := 40.0
	var rates := {}
	for key in ["a", "b"]:
		var pr := pool_rate(t, pools[key], ti); var sm := smooth(pr["rate"], int(pr["known"])); rates[key] = [sm, int(pr["known"])]
		for b in int(pr["known"]): hi = maxf(hi, sm[b])
	hi = ceilf(hi * 1.1 / 10.0) * 10.0
	var yb := Q.end.y - Q.size.y * BOUND_HZ / hi
	Gfx.dashed(c, PackedVector2Array([Vector2(Q.position.x, yb), Vector2(Q.end.x, yb)]), Kit.INK, 1.4, 7.0, 5.0)
	c.draw_string(Fonts.regular, Vector2(Q.end.x - 4.0 - Q.size.x * 0.5, yb - 3.0), "bound %d Hz" % int(BOUND_HZ), HORIZONTAL_ALIGNMENT_RIGHT, Q.size.x * 0.5, tf, Kit.TEXT_SOFT)
	for key in ["a", "b"]:
		var sm: PackedFloat32Array = rates[key][0]; var known: int = rates[key][1]
		var line := PackedVector2Array()
		for b in known: line.append(Vector2(_x(R, (float(b) + 0.5) * BIN_MS), Q.end.y - Q.size.y * clampf(sm[b] / hi, 0.0, 1.0)))
		if line.size() > 1: c.draw_polyline(line, cols[key], 2.2, true)
	var hzt := "Hz per cell, to %d" % int(hi); var hzw := Fonts.regular.get_string_size(hzt, HORIZONTAL_ALIGNMENT_LEFT, -1, tf).x
	if hzw + 150.0 < Q.size.x: c.draw_string(Fonts.regular, Vector2(Q.position.x, Q.end.y + float(tf) + 2.0), hzt, HORIZONTAL_ALIGNMENT_CENTER, Q.size.x, tf, Kit.TEXT_SOFT)   # centred in the axis row, off the curves
	elif Fonts.regular.get_string_size("Hz/cell, to %d" % int(hi), HORIZONTAL_ALIGNMENT_LEFT, -1, tf).x + 110.0 < Q.size.x:   # a narrow panel: the short wording still fits between "0" and "750 ms", off the curves
		c.draw_string(Fonts.regular, Vector2(Q.position.x, Q.end.y + float(tf) + 2.0), "Hz/cell, to %d" % int(hi), HORIZONTAL_ALIGNMENT_CENTER, Q.size.x, tf, Kit.TEXT_SOFT)
	else:   # no room even for that, so the scale goes in the top left corner on a paper halo (the rates start low and late)
		c.draw_string_outline(Fonts.regular, Vector2(Q.position.x + 3.0, Q.position.y + float(tf) + 1.0), hzt, HORIZONTAL_ALIGNMENT_LEFT, -1, tf, 5, Color(Gfx.SHEET, 0.95))
		c.draw_string(Fonts.regular, Vector2(Q.position.x + 3.0, Q.position.y + float(tf) + 1.0), hzt, HORIZONTAL_ALIGNMENT_LEFT, -1, tf, Kit.TEXT_SOFT)
	c.draw_string(Fonts.regular, Vector2(Q.position.x, Q.end.y + float(tf) + 2.0), "0", HORIZONTAL_ALIGNMENT_LEFT, -1, tf, Kit.TEXT_SOFT)
	c.draw_string(Fonts.regular, Vector2(Q.end.x - 80.0, Q.end.y + float(tf) + 2.0), "%d ms" % int(TRIAL_MS), HORIZONTAL_ALIGNMENT_RIGHT, 80.0, tf, Kit.TEXT_SOFT)
	if not compact:
		c.draw_string(cap, Vector2(r.position.x, r.end.y - 2.0), Kit.fit_words(cap, "dashed: the bound a pool must hold to commit", r.size.x, tf), HORIZONTAL_ALIGNMENT_LEFT, r.size.x, tf, Kit.TEXT_SOFT)
	return drawn

## A small plot of points against the sizes of coherence that the trials had. `pts`: [{c, y, label}], y in 0..1 of the axis.
static func _plot(c: Control, P: Rect2, pts: Array, slots: Array, ytop: String, title_w: float, chance: bool, fz: int, empty_msg: String, compact := false) -> void:
	c.draw_rect(P, Color(Gfx.SHEET, 0.9)); c.draw_rect(P, Kit.INK, false, 1.2)
	var tf := fz
	if chance:
		var yy := P.end.y - P.size.y * 0.5
		Gfx.dashed(c, PackedVector2Array([Vector2(P.position.x, yy), Vector2(P.end.x, yy)]), Color(Kit.INK, 0.5), 1.0, 5.0, 4.0)
	var hw := Fonts.regular.get_string_size(ytop, HORIZONTAL_ALIGNMENT_LEFT, -1, tf).x   # the scale of the top edge, at the right end of the title line (the points may reach the top)
	if title_w + hw + 12.0 < P.size.x: c.draw_string(Fonts.regular, Vector2(P.end.x - hw, P.position.y - 4.0), ytop, HORIZONTAL_ALIGNMENT_LEFT, -1, tf, Kit.TEXT_SOFT)
	else:   # no room on the title line: the scale goes inside the frame at the top right (the reaction curve falls, so the corner is free), on a paper halo (the points are drawn over it)
		c.draw_string_outline(Fonts.regular, Vector2(P.end.x - hw - 5.0, P.position.y + float(tf) + 1.0), ytop, HORIZONTAL_ALIGNMENT_LEFT, -1, tf, 5, Color(Gfx.SHEET, 0.95))
		c.draw_string(Fonts.regular, Vector2(P.end.x - hw - 5.0, P.position.y + float(tf) + 1.0), ytop, HORIZONTAL_ALIGNMENT_LEFT, -1, tf, Kit.TEXT_SOFT)
	var ns := maxi(slots.size(), pts.size())
	var line := PackedVector2Array(); var at := {}   # slot index -> point position
	for k in ns:
		var x := P.position.x + P.size.x * (float(k) + 0.5) / float(ns)
		c.draw_line(Vector2(x, P.end.y), Vector2(x, P.end.y + 4.0), Kit.INK, 1.0)
		if k < slots.size(): c.draw_string(Fonts.regular, Vector2(x - 24.0, P.end.y + float(tf) + 5.0), pct(float(slots[k])), HORIZONTAL_ALIGNMENT_CENTER, 48.0, tf, Kit.TEXT_SOFT)
	var placed := []
	for q in pts:
		var k := _slot_of(slots, float(q["c"])) if not slots.is_empty() else placed.size()
		var x := P.position.x + P.size.x * (float(k) + 0.5) / float(ns)
		var top_room := 14.0 if Kit.vh < 900.0 and not compact else 7.0   # a short window (1280x800): room above the top point for its count, beside it, clear of the line and of "chance"
		var y := P.end.y - 7.0 - (P.size.y - 7.0 - top_room) * clampf(float(q["y"]), 0.0, 1.0)   # a little room inside the frame at both ends
		placed.append(k); line.append(Vector2(x, y)); at[k] = true
		if slots.is_empty(): c.draw_string(Fonts.regular, Vector2(x - 24.0, P.end.y + float(tf) + 5.0), pct(float(q["c"])), HORIZONTAL_ALIGNMENT_CENTER, 48.0, tf, Kit.TEXT_SOFT)
	for k in slots.size():   # the coherences the run still has to show: a faint hollow marker on the axis, so the frame is not empty
		if at.has(k): continue
		var x := P.position.x + P.size.x * (float(k) + 0.5) / float(ns)
		c.draw_arc(Vector2(x, P.end.y - 7.0), 4.5, 0.0, TAU, 16, Color(Kit.INK, 0.35), 1.2, true)
	var chance_y := P.end.y - P.size.y * 0.5
	var chance_w := Fonts.regular.get_string_size("chance", HORIZONTAL_ALIGNMENT_LEFT, -1, tf).x
	var chance_r := Rect2(P.end.x - 4.0 - chance_w, chance_y - 3.0 - float(tf), chance_w, float(tf) + 2.0)   # the word sits at the right end of the dashed line, or at the left end when the line of points runs through it
	if chance and line.size() > 1:
		var left := Rect2(P.position.x + 4.0, chance_r.position.y, chance_w, chance_r.size.y); var cr := 0.0; var cl := 0.0
		for j in line.size() - 1:
			for u in 13:
				var q := line[j].lerp(line[j + 1], float(u) / 12.0)
				if chance_r.grow(3.0).has_point(q): cr += 1.0
				if left.grow(3.0).has_point(q): cl += 1.0
		if cl < cr: chance_r = left
	if chance and pts.is_empty(): c.draw_string(Fonts.regular, chance_r.position + Vector2(0.0, chance_r.size.y - 2.0), "chance", HORIZONTAL_ALIGNMENT_LEFT, -1, tf, Kit.TEXT_SOFT)
	if pts.is_empty():
		var msg := Kit.fit_words(Gfx.serif_italic(), empty_msg, P.size.x - 12.0, tf)
		c.draw_string(Gfx.serif_italic(), Vector2(P.position.x + 6.0, P.get_center().y), msg, HORIZONTAL_ALIGNMENT_LEFT, P.size.x - 12.0, tf, Kit.TEXT_SOFT)
		return
	if line.size() > 1: c.draw_polyline(line, Kit.INK, 1.4, true)
	for k in line.size():
		c.draw_circle(line[k], 5.0, Kit.GAMBOGE); c.draw_arc(line[k], 5.0, 0.0, TAU, 20, Kit.INK, 1.2, true)
	var taken := []   # the label rectangles already placed
	if chance:
		taken.append(chance_r)
		c.draw_string(Fonts.regular, chance_r.position + Vector2(0.0, chance_r.size.y - 2.0), "chance", HORIZONTAL_ALIGNMENT_LEFT, -1, tf, Kit.TEXT_SOFT)
	if chance: taken.append(Rect2(P.end.x - 4.0 - Fonts.regular.get_string_size("chance", HORIZONTAL_ALIGNMENT_LEFT, -1, tf).x, chance_y - 3.0 - float(tf), Fonts.regular.get_string_size("chance", HORIZONTAL_ALIGNMENT_LEFT, -1, tf).x, float(tf) + 2.0))   # the word "chance" is in the way too
	for k in (0 if compact else line.size()):   # the label goes to the side of the point where the line is not (above, left or right of it, else under it)
		var txt := str(pts[k]["label"])
		var tw := Fonts.regular.get_string_size(txt, HORIZONTAL_ALIGNMENT_LEFT, -1, tf).x
		var best := Rect2(); var bs := INF
		var cands := [Vector2(-tw - 8.0, -8.0 - float(tf)), Vector2(-tw * 0.5, -8.0 - float(tf)), Vector2(8.0, -8.0 - float(tf)), Vector2(-tw - 8.0, 6.0), Vector2(8.0, 6.0), Vector2(-tw * 0.5, 7.0),
			Vector2(-tw - 11.0, -float(tf) * 0.5), Vector2(11.0, -float(tf) * 0.5), Vector2(-tw - 10.0, -4.0 - float(tf)), Vector2(10.0, 8.0)]
		for o in cands:
			var rc := Rect2(line[k] + o, Vector2(tw, float(tf) + 2.0))
			var sc := 0.0
			if rc.position.x < P.position.x + 2.0 or rc.end.x > P.end.x - 2.0 or rc.position.y < P.position.y + 2.0 or rc.end.y > P.end.y - 2.0: sc += 100.0
			for j in line.size() - 1:   # the line, sampled
				for u in 13:
					if rc.grow(4.0).has_point(line[j].lerp(line[j + 1], float(u) / 12.0)): sc += 4.0
			if chance and rc.position.y - 2.0 < chance_y and rc.end.y + 2.0 > chance_y: sc += 14.0   # the dashed chance line
			for j in line.size():
				if j != k and rc.grow(4.0).has_point(line[j]): sc += 20.0
			for o2 in taken:
				if rc.grow(6.0).intersects(o2): sc += 30.0
			if sc < bs: bs = sc; best = rc
		taken.append(best)
		c.draw_string(Fonts.regular, Vector2(best.position.x, best.end.y - 3.0), txt, HORIZONTAL_ALIGNMENT_LEFT, -1, tf, Kit.TEXT)

## The index of a coherence in the sorted slots (the nearest one).
static func _slot_of(slots: Array, v: float) -> int:
	var b := 0; var bd := INF
	for k in slots.size():
		if absf(float(slots[k]) - v) < bd: bd = absf(float(slots[k]) - v); b = k
	return b

## The coherences each task plans (the schedule is in the engine task; the view only needs it to show what is still to come).
const PLANNED := {"p_accumulate": [0.25, 0.6], "p_decide": [0.0, 0.04, 0.12, 0.3, 0.7], "dx_p_decide": [0.0, 0.04, 0.12, 0.3, 0.7]}

## The sorted coherences of a plot: the planned ones (without zero when `no_zero`) and any a finished trial had.
static func slots_for(t: Telemetry, pts: Array, no_zero: bool) -> Array:
	var out := []
	var planned: Array = PLANNED.get(t.task_id if t != null else "", [])
	for c0 in planned:
		if no_zero and float(c0) == 0.0: continue
		out.append(float(c0))
	for q in pts:
		var have := false
		for o in out: have = have or absf(float(o) - float(q["c"])) < 0.0005
		if not have: out.append(float(q["c"]))
	out.sort()
	return out

## The psychometric plot over the reaction-time plot (wide) or side by side (narrow).
static func _curves(c: Control, t: Telemetry, done: Array, r: Rect2, fz: int, stacked: bool, compact := false) -> void:
	var tf := fz; var tz := Kit.fs(16); var lab := float(tf) + (6.0 if compact else 10.0)
	var A: Rect2; var B: Rect2
	if stacked:
		var h := maxf((r.size.y - float(tz) - 4.0 - (lab + float(tz) + 6.0) - lab - 2.0) * 0.5, 24.0 if compact else MIN_PLOT_H * 0.7)
		A = Rect2(r.position.x + 4.0, r.position.y + float(tz) + 4.0, r.size.x - 8.0, h)
		B = Rect2(A.position.x, A.end.y + lab + float(tz) + 6.0, A.size.x, maxf(r.end.y - (A.end.y + lab + float(tz) + 6.0) - lab - 2.0, 24.0 if compact else MIN_PLOT_H * 0.7))
	else:
		var w := (r.size.x - 12.0) * 0.5
		A = Rect2(r.position.x + 2.0, r.position.y + float(tz) + 4.0, w, r.size.y - float(tz) - 4.0 - lab - 2.0)
		B = Rect2(A.end.x + 8.0, A.position.y, w, A.size.y)
	var cap := Gfx.serif_italic()
	var ta := "Right choices" if compact else "Right choices by coherence"; var tb := "Time to commit" if compact else "Time to commit by coherence"
	c.draw_string(cap, Vector2(A.position.x, A.position.y - 4.0), ta, HORIZONTAL_ALIGNMENT_LEFT, A.size.x, tz, Kit.TEXT)
	var pm := []
	for q in psychometric(done): pm.append({"c": q["c"], "y": float(q["k"]) / float(q["n"]), "label": "%d/%d" % [q["k"], q["n"]]})
	_plot(c, A, pm, slots_for(t, pm, true), "top: all right", cap.get_string_size(ta, HORIZONTAL_ALIGNMENT_LEFT, -1, tz).x, true, fz, "No trial has finished yet." if done.is_empty() else "No trial with a right answer yet.", compact and A.size.y < 80.0)
	c.draw_string(cap, Vector2(B.position.x, B.position.y - 4.0), tb, HORIZONTAL_ALIGNMENT_LEFT, B.size.x, tz, Kit.TEXT)
	var rc := reaction(done); var rmax := 100.0
	for q in rc: rmax = maxf(rmax, float(q["rt"]))
	rmax = ceilf(rmax * 1.15 / 100.0) * 100.0
	var rp := []
	for q in rc: rp.append({"c": q["c"], "y": float(q["rt"]) / rmax, "label": "%d" % int(roundf(float(q["rt"])))})
	_plot(c, B, rp, slots_for(t, rp, false), "top: %d ms" % int(rmax), cap.get_string_size(tb, HORIZONTAL_ALIGNMENT_LEFT, -1, tz).x, false, fz, "No trial has finished yet." if done.is_empty() else "No pool has committed yet.", compact and B.size.y < 80.0)

const DOT := 11.0

## The strip of dots: one row when the dots fit at their size or a little smaller, else two even rows. {per_row, step, dot, rows}
static func _dot_geom(total: int, width: float) -> Dictionary:
	var avail := width - 12.0
	var step := minf(DOT + 4.0, avail / float(maxi(total, 1)))
	var rows := 1
	if step < 9.0: rows = 2; step = minf(DOT + 4.0, avail / float(maxi(int(ceilf(float(total) / 2.0)), 1)))
	return {"per_row": maxi(int(ceilf(float(total) / float(rows))), 1), "step": step, "dot": minf(DOT, step - 3.0), "rows": rows}

## Height of the strip of dots: its rows, and a line for what the dots mean.
static func _strip_h(total: int, width: float, fz: int) -> float:
	return float(_dot_geom(total, width)["rows"]) * (DOT + 6.0) + float(fz) + 8.0

## One dot per trial: right (filled), wrong (crossed), no commitment (hollow), a choice at zero coherence (grey: there is no right answer); not yet run: a faint point.
static func _dots(c: Control, t: Telemetry, done: Array, total: int, r: Rect2, fz: int) -> void:
	var tf := fz; var cap := Gfx.serif_italic()
	var g := _dot_geom(total, r.size.x)
	var step: float = g["step"]; var per_row: int = g["per_row"]; var dot: float = g["dot"]
	var shown := shown_trial(t)
	for k in total:
		var p := Vector2(r.position.x + 6.0 + dot * 0.5 + float(k % per_row) * step, r.position.y + 4.0 + DOT * 0.5 + float(k / per_row) * (DOT + 6.0))
		if k >= done.size():
			c.draw_circle(p, 1.8, Color(Kit.INK, 0.3))
		else:
			var q: Dictionary = done[k]
			if int(q["choice"]) < 0: c.draw_arc(p, dot * 0.5 - 0.5, 0.0, TAU, 16, Kit.INK, 1.4, true)
			elif int(q["ok"]) == 1: c.draw_circle(p, dot * 0.5, Kit.success()); c.draw_arc(p, dot * 0.5, 0.0, TAU, 16, Kit.INK, 1.0, true)
			elif int(q["ok"]) == 0:
				var x := dot * 0.27
				c.draw_circle(p, dot * 0.5, Color(Gfx.SHEET, 0.9)); c.draw_arc(p, dot * 0.5, 0.0, TAU, 16, Kit.RED, 1.6, true)
				c.draw_line(p + Vector2(-x, -x), p + Vector2(x, x), Kit.RED, 1.6); c.draw_line(p + Vector2(-x, x), p + Vector2(x, -x), Kit.RED, 1.6)
			else: c.draw_circle(p, dot * 0.5 - 1.0, Color(Kit.INK, 0.35))
		if k == shown: c.draw_arc(p, dot * 0.5 + 3.0, 0.0, TAU, 20, Kit.GAMBOGE, 1.6, true)
	var legend := "filled: right. crossed: wrong. hollow: none. grey: no right answer."
	c.draw_string(cap, Vector2(r.position.x + 6.0, r.end.y - 3.0), Kit.fit_words(cap, legend, r.size.x - 12.0, tf), HORIZONTAL_ALIGNMENT_LEFT, r.size.x - 12.0, tf, Kit.TEXT_SOFT)
