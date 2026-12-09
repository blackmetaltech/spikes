class_name LfpView
extends RefCounted
## The Populations chapter's rhythm view (BodyViews kind "lfp", level p_gamma and its case): the three instruments of a population rhythm, drawn from what the engine task publishes.
## Top left: a raster of the pyramidal cells (sienna) over the interneurons (blue) for the last 400 ms. Under it the LFP proxy: the rate of the pyramidal population through an offline zero-phase band-pass filter,
## on the same time axis. Top right: the spectrum of that rate, 0 to 150 Hz, with the gamma band shaded and the peak marked. Bottom right: where in the cycle the spikes of each
## group fall (the spike-phase histogram, with the phase-locking value). The numbers all come from the task (readouts spec_*, lfp_*, phe_*, phi_*, peak_hz); this file draws them.
## The proxy is made from the pyramidal spikes themselves, so the locking of those same spikes to it is partly built in: a caption says so.
## What the last draw used, for the flow tests: {spikes_e, spikes_i, cells_e, cells_i, lfp_points, spectrum_bins, peak_hz, plv_e, plv_i, rect}.
static var last := {}

const WINDOW_MS := 400.0
const BAND_LO := 30.0
const BAND_HI := 80.0
const SPEC_MAX_HZ := 150.0
const MAX_ROWS_E := 44   # fewer, taller rows: a tick of the pyramidal raster is 2 px wide and as tall as its row, not a 1 px speck
const MAX_ROWS_I := 14

# ---------------------------------------------------------------- data (no drawing: tests call these)

## The spectrum of the pyramidal rate: {df (Hz per bin), power (PackedFloat32Array from 0 Hz)}; empty before the first one is published.
static func spectrum(t: Telemetry) -> Dictionary:
	var d := BodyViews.ro(t)
	var n := int(d.get("spec_n", 0))
	var p := PackedFloat32Array()
	for k in n: p.append(float(d.get("spec_%d" % k, 0.0)))
	return {"df": float(d.get("spec_df", 0.0)), "power": p}

## The LFP proxy of the last published window: {t0 (ms), dt (ms), v (PackedFloat32Array, Hz per cell)}.
static func lfp(t: Telemetry) -> Dictionary:
	var d := BodyViews.ro(t)
	var n := int(d.get("lfp_n", 0))
	var v := PackedFloat32Array()
	for k in n: v.append(float(d.get("lfp_%d" % k, 0.0)))
	return {"t0": float(d.get("lfp_t0", 0.0)), "dt": float(d.get("lfp_dt", 2.0)), "v": v}

## The spike-phase histogram of a group ("e" or "i"): {counts (12 bins, -pi..pi), n, plv, mean (radians; 0 is the peak of the rhythm)}.
static func phase_hist(t: Telemetry, key: String) -> Dictionary:
	var d := BodyViews.ro(t)
	var c := PackedFloat32Array()
	for b in 12: c.append(float(d.get("ph%s_%d" % [key, b], 0.0)))
	return {"counts": c, "n": int(d.get("ph%s_n" % key, 0)), "plv": float(d.get("ph%s_plv" % key, 0.0)), "mean": float(d.get("ph%s_mean" % key, 0.0))}

## The frequency of the largest bin of a spectrum between `lo` and `hi` Hz (0 when there is none).
static func peak_of(sp: Dictionary, lo: float, hi: float) -> float:
	var p: PackedFloat32Array = sp["power"]; var df := float(sp["df"])
	var best := 0.0; var at := 0.0
	for k in p.size():
		var f := float(k) * df
		if f >= lo and f <= hi and p[k] > best: best = p[k]; at = f
	return at

## The cells each motor channel reads: {"e": PackedInt32Array, "i": PackedInt32Array} (the task's motor channels, in order).
static func group_cells(t: Telemetry) -> Dictionary:
	var out := {"e": PackedInt32Array(), "i": PackedInt32Array()}
	if t == null or t.sim == null: return out
	var ms: Array = t.task.motor_channels() if t.task != null else []
	var kinds := {}
	for o in t.sim.outputs(): kinds[str(o["name"])] = o
	for k in ms.size():
		if k > 1 or not kinds.has(str(ms[k])): continue
		out["e" if k == 0 else "i"] = kinds[str(ms[k])]["neurons"]
	return out

## The window the raster and the proxy share: the published proxy window when there is one, else the last WINDOW_MS.
static func window(t: Telemetry) -> Vector2:
	var l := lfp(t)
	if (l["v"] as PackedFloat32Array).size() > 1: return Vector2(float(l["t0"]), float(l["t0"]) + float((l["v"] as PackedFloat32Array).size()) * float(l["dt"]))
	var t1 := maxf(t.t_ms, WINDOW_MS) if t != null else WINDOW_MS
	return Vector2(t1 - WINDOW_MS, t1)

# ---------------------------------------------------------------- drawing

static func draw(c: Control, t: Telemetry, r: Rect2) -> void:
	var fz := Kit.fs(14)
	if t == null or t.sim == null or t.task == null: BodyViews._empty(c, r, "Build the two groups of cells: the rhythm appears here."); return
	var cells := group_cells(t)
	var compact := r.size.y < float(fz) * 21.0 or r.size.x < 600.0   # a short panel (a 1280x800 window): the raster takes the left column alone, the instruments keep their plots and lose the footnotes
	var wide := r.size.x >= 600.0 or (compact and r.size.x >= 380.0)
	var left: Rect2; var right: Rect2
	if wide:
		var lw := r.size.x * (0.4 if compact else 0.55)
		left = Rect2(r.position.x, r.position.y, lw - 8.0, r.size.y); right = Rect2(r.position.x + lw + 8.0, r.position.y, r.size.x - lw - 8.0, r.size.y)
	else:
		left = Rect2(r.position.x, r.position.y, r.size.x, r.size.y * 0.5); right = Rect2(r.position.x, r.position.y + r.size.y * 0.5 + 4.0, r.size.x, r.size.y * 0.5 - 4.0)
	var drawn := _raster_and_lfp(c, t, left, cells, fz, compact)
	var sp := spectrum(t)
	var pe := phase_hist(t, "e"); var pi := phase_hist(t, "i")
	var top := Rect2(right.position.x, right.position.y, right.size.x, right.size.y * 0.5 - 4.0)
	var bottom := Rect2(right.position.x, right.position.y + right.size.y * 0.5 + 4.0, right.size.x, right.size.y * 0.5 - 4.0)
	_spectrum(c, sp, BodyViews.rv(BodyViews.ro(t), "peak_hz"), top, fz, compact)
	_phases(c, pe, pi, bottom, fz, compact)
	last = {"spikes_e": drawn[0], "spikes_i": drawn[1], "cells_e": (cells["e"] as PackedInt32Array).size(), "cells_i": (cells["i"] as PackedInt32Array).size(), "lfp_points": (lfp(t)["v"] as PackedFloat32Array).size(),
		"spectrum_bins": (sp["power"] as PackedFloat32Array).size(), "peak_hz": BodyViews.rv(BodyViews.ro(t), "peak_hz"), "plv_e": float(pe["plv"]), "plv_i": float(pi["plv"]), "rect": r}

## The raster (pyramidal cells over interneurons) and under it the LFP proxy. Returns [pyramidal spikes drawn, interneuron spikes drawn].
static func _raster_and_lfp(c: Control, t: Telemetry, r: Rect2, cells: Dictionary, fz: int, compact := false) -> Array:
	var tf := fz; var tz := Kit.fs(16)
	var cap := Gfx.serif_italic()
	var win := window(t)
	var head := float(tz) + 6.0
	var ras_h := maxf((r.size.y - head) * 0.55, 40.0) if not compact else maxf(r.size.y - head - 2.0, 40.0)
	var R := Rect2(r.position.x + 22.0, r.position.y + head, r.size.x - 26.0, ras_h)
	var Q := Rect2(R.position.x, R.end.y + 8.0 + float(tf) + 4.0, R.size.x, maxf(r.end.y - R.end.y - 8.0 - float(tf) * 2.0 - 12.0, 40.0))
	c.draw_string(cap, Vector2(r.position.x, r.position.y + float(tz)), Kit.fit_words(cap, "The last 400 ms", r.size.x, tz), HORIZONTAL_ALIGNMENT_LEFT, r.size.x, tz, Kit.TEXT)
	for P in ([R] if compact else [R, Q]):
		c.draw_rect(P, Color(Gfx.SHEET, 0.9)); c.draw_rect(P, Kit.INK, false, 1.2)
	var ne := (cells["e"] as PackedInt32Array).size(); var ni := (cells["i"] as PackedInt32Array).size()
	# a sample of the cells (every k-th), so a large group stays readable: the rows are the cells in index order
	var step_e := maxi(int(ceil(float(ne) / float(MAX_ROWS_E))), 1); var step_i := maxi(int(ceil(float(ni) / float(MAX_ROWS_I))), 1)
	var rowof := {}
	var rows_e := 0; var rows_i := 0
	for k in ne:
		if k % step_e == 0: rowof[int(cells["e"][k])] = [rows_e, "e"]; rows_e += 1
	for k in ni:
		if k % step_i == 0: rowof[int(cells["i"][k])] = [rows_e + rows_i, "i"]; rows_i += 1
	var rows := maxi(rows_e + rows_i, 1)
	var rh := R.size.y / float(rows)
	var tick := clampf(rh * 0.8, 2.0, 6.0)
	var de := 0; var di := 0
	var i := t.sp_t.bsearch(win.x)
	while i < t.sp_t.size() and t.sp_t[i] < win.y and t.sp_t[i] <= t.t_ms:
		var id := int(t.sp_n[i])
		if rowof.has(id):
			var x := R.position.x + R.size.x * (t.sp_t[i] - win.x) / (win.y - win.x)
			var rw: Array = rowof[id]
			var y := R.position.y + rh * float(rw[0]) + (rh - tick) * 0.5
			c.draw_line(Vector2(x, y), Vector2(x, y + tick), Color(Kit.exc() if rw[1] == "e" else Kit.inh(), 0.9), 2.0)
			if rw[1] == "e": de += 1
			else: di += 1
		i += 1
	if rows_e > 0 and rows_i > 0: c.draw_line(Vector2(R.position.x, R.position.y + rh * float(rows_e)), Vector2(R.end.x, R.position.y + rh * float(rows_e)), Color(Kit.INK, 0.6), 1.0)
	c.draw_string(Fonts.bold, Vector2(r.position.x + 4.0, R.position.y + rh * float(rows_e) * 0.5 + float(fz) * 0.35), "e", HORIZONTAL_ALIGNMENT_LEFT, -1, fz, Kit.EXC_INK)
	c.draw_string(Fonts.bold, Vector2(r.position.x + 4.0, R.position.y + rh * (float(rows_e) + float(rows_i) * 0.5) + float(fz) * 0.35), "i", HORIZONTAL_ALIGNMENT_LEFT, -1, fz, Kit.CYAN)
	if ne + ni == 0: c.draw_string(cap, Vector2(R.position.x + 6.0, R.get_center().y), "No cells are read by 'e' or 'i' yet.", HORIZONTAL_ALIGNMENT_LEFT, R.size.x - 12.0, fz, Kit.TEXT_SOFT)
	if compact: return [de, di]   # (the proxy needs a taller panel)
	# the LFP proxy
	var l := lfp(t)
	var v: PackedFloat32Array = l["v"]
	var amp := 1.0
	for q in v: amp = maxf(amp, absf(q))
	var mid := Q.get_center().y
	c.draw_line(Vector2(Q.position.x, mid), Vector2(Q.end.x, mid), Color(Kit.INK, 0.25), 1.0)
	if v.size() > 1:
		var line := PackedVector2Array()
		for k in v.size(): line.append(Vector2(Q.position.x + Q.size.x * float(k) / float(v.size() - 1), mid - (Q.size.y * 0.45) * clampf(v[k] / amp, -1.0, 1.0)))
		c.draw_polyline(line, Kit.exc(), 2.0, true)
	else:
		c.draw_string(cap, Vector2(Q.position.x + 6.0, mid + float(tf) * 0.4), "The proxy appears after about a second.", HORIZONTAL_ALIGNMENT_LEFT, Q.size.x - 12.0, tf, Kit.TEXT_SOFT)
	c.draw_string(Fonts.regular, Vector2(Q.position.x, Q.position.y - 4.0), Kit.fit_words(Fonts.regular, "LFP proxy: rate of 'e', gamma band, zero-phase", Q.size.x, tf), HORIZONTAL_ALIGNMENT_LEFT, Q.size.x, tf, Kit.TEXT_SOFT)
	c.draw_string(Fonts.regular, Vector2(Q.position.x, Q.end.y + float(tf) + 2.0), "%d ms" % int(win.x), HORIZONTAL_ALIGNMENT_LEFT, 90.0, tf, Kit.TEXT_SOFT)
	c.draw_string(Fonts.regular, Vector2(Q.end.x - 90.0, Q.end.y + float(tf) + 2.0), "%d ms" % int(win.y), HORIZONTAL_ALIGNMENT_RIGHT, 90.0, tf, Kit.TEXT_SOFT)
	return [de, di]

## The spectrum of the pyramidal rate with the gamma band shaded and the peak marked. Rows: title, the plot, the tick row (numbers only), the caption row (the unit and the shaded band).
static func _spectrum(c: Control, sp: Dictionary, peak: float, r: Rect2, fz: int, compact := false) -> void:
	var tf := fz; var tz := Kit.fs(16)
	var cap := Gfx.serif_italic()
	c.draw_string(cap, Vector2(r.position.x + 2.0, r.position.y + float(tz)), Kit.fit_words(cap, "Spectrum of the pyramidal rate", r.size.x, tz), HORIZONTAL_ALIGNMENT_LEFT, r.size.x, tz, Kit.TEXT)
	var row := float(tf) + 5.0
	var P := Rect2(r.position.x + 4.0, r.position.y + float(tz) + 8.0, r.size.x - 8.0, maxf(r.size.y - float(tz) - 8.0 - row * (1.0 if compact else 2.0) - 4.0, 30.0))
	c.draw_rect(P, Color(Gfx.SHEET, 0.9))
	var bx0 := P.position.x + P.size.x * BAND_LO / SPEC_MAX_HZ; var bx1 := P.position.x + P.size.x * BAND_HI / SPEC_MAX_HZ
	c.draw_rect(Rect2(bx0, P.position.y, bx1 - bx0, P.size.y), Color(Kit.GAMBOGE, 0.16))
	c.draw_rect(P, Kit.INK, false, 1.2)
	var p: PackedFloat32Array = sp["power"]; var df := float(sp["df"])
	if p.size() < 3 or df <= 0.0:
		c.draw_string(cap, Vector2(P.position.x + 6.0, P.get_center().y), Kit.fit_words(cap, "The spectrum appears after about a second.", P.size.x - 12.0, tf), HORIZONTAL_ALIGNMENT_LEFT, P.size.x - 12.0, tf, Kit.TEXT_SOFT)
	else:
		var top := 1e-9
		for k in range(1, p.size()): top = maxf(top, p[k])   # (the 0 Hz bin is left out: the mean is removed)
		var line := PackedVector2Array()
		for k in range(1, p.size()): line.append(Vector2(P.position.x + P.size.x * (float(k) * df) / SPEC_MAX_HZ, P.end.y - (P.size.y - 6.0) * p[k] / top))
		c.draw_polyline(line, Kit.exc(), 2.0, true)
		if peak > 0.0:
			var px := P.position.x + P.size.x * peak / SPEC_MAX_HZ
			c.draw_line(Vector2(px, P.position.y + float(tf) + 4.0), Vector2(px, P.end.y), Color(Kit.INK, 0.5), 1.0)
			var pt := "peak %d Hz" % int(roundf(peak)); var pw := Fonts.regular.get_string_size(pt, HORIZONTAL_ALIGNMENT_LEFT, -1, tf).x
			if px + 6.0 + pw < P.end.x: c.draw_string(Fonts.regular, Vector2(px + 6.0, P.position.y + float(tf) + 1.0), pt, HORIZONTAL_ALIGNMENT_LEFT, -1, tf, Kit.TEXT)   # beside the peak, not over it
			else: c.draw_string(Fonts.regular, Vector2(px - 6.0 - pw, P.position.y + float(tf) + 1.0), pt, HORIZONTAL_ALIGNMENT_LEFT, -1, tf, Kit.TEXT)
	for f in [0, 50, 100, 150]:
		var x := P.position.x + P.size.x * float(f) / SPEC_MAX_HZ
		c.draw_line(Vector2(x, P.end.y), Vector2(x, P.end.y + 4.0), Kit.INK, 1.0)
		var al := HORIZONTAL_ALIGNMENT_CENTER
		var tx := x - 20.0
		if f == 0: al = HORIZONTAL_ALIGNMENT_LEFT; tx = x
		elif f == 150: al = HORIZONTAL_ALIGNMENT_RIGHT; tx = x - 40.0
		c.draw_string(Fonts.regular, Vector2(tx - (24.0 if compact and f == 150 else 0.0), P.end.y + row - 1.0), ("%d Hz" % f) if compact and f == 150 else ("%d" % f), al, 40.0 + (24.0 if compact and f == 150 else 0.0), tf, Kit.TEXT_SOFT)
	if not compact: c.draw_string(cap, Vector2(P.position.x, P.end.y + row * 2.0 - 1.0), Kit.fit_words(cap, "Hz. Shaded: the gamma band.", P.size.x, tf), HORIZONTAL_ALIGNMENT_LEFT, P.size.x, tf, Kit.TEXT_SOFT)

## The spike-phase histograms of the two groups, side by side: where in the cycle of the rhythm their spikes fall (0 is the peak), and the locking value.
## Rows under the plots: the locking readout, the axis row (-pi, 0, pi), the footnote; each has its own row in the layout.
static func _phases(c: Control, pe: Dictionary, pi: Dictionary, r: Rect2, fz: int, compact := false) -> void:
	var tf := fz; var tz := Kit.fs(16)
	var cap := Gfx.serif_italic()
	c.draw_string(cap, Vector2(r.position.x + 2.0, r.position.y + float(tz)), Kit.fit_words(cap, "Cycle phase and its locking" if compact else "Where in the cycle the spikes fall", r.size.x, tz), HORIZONTAL_ALIGNMENT_LEFT, r.size.x, tz, Kit.TEXT)
	var row := float(tf) + 4.0
	var w := (r.size.x - 16.0) * 0.5
	var foot := "Number: locking. The proxy is made from e, so e's locking is partly built in."
	var lh := cap.get_height(tf)
	var nfoot := clampi(roundi(cap.get_multiline_string_size(foot, HORIZONTAL_ALIGNMENT_LEFT, maxf(r.size.x - 4.0, 40.0), tf).y / lh), 1, 3)
	var h := maxf(r.size.y - float(tz) - 8.0 - row * 2.0 - float(nfoot) * lh - 6.0, 30.0) if not compact else maxf(r.size.y - float(tz) - 8.0 - row - 4.0, 24.0)
	var k := 0
	for q in [[pe, "pyramidal", Kit.exc(), Kit.TEXT_SOFT], [pi, "interneurons", Kit.inh(), Kit.TEXT_SOFT]]:   # soft ink for both: sienna is for strokes, never small text
		var d: Dictionary = q[0]
		var P := Rect2(r.position.x + 4.0 + float(k) * (w + 8.0), r.position.y + float(tz) + 8.0, w, h)
		c.draw_rect(P, Color(Gfx.SHEET, 0.9)); c.draw_rect(P, Kit.INK, false, 1.2)
		var counts: PackedFloat32Array = d["counts"]
		var top := 1.0
		for x in counts: top = maxf(top, x)
		var bw := P.size.x / float(counts.size())
		for b in counts.size():
			var bh := (P.size.y - 4.0) * counts[b] / top
			c.draw_rect(Rect2(P.position.x + bw * float(b) + 1.0, P.end.y - bh, bw - 2.0, bh), Color(q[2], 0.85))
		c.draw_line(Vector2(P.get_center().x, P.position.y), Vector2(P.get_center().x, P.end.y), Color(Kit.INK, 0.25), 1.0)
		var txt := "%s %s" % [q[1], String.num(float(d["plv"]), 2)] if int(d["n"]) > 0 else "%s: no spikes" % q[1]
		c.draw_string(Fonts.regular, Vector2(P.position.x, P.end.y + row - 1.0), Kit.fit_words(Fonts.regular, txt, P.size.x, tf), HORIZONTAL_ALIGNMENT_LEFT, P.size.x, tf, q[3])
		var ay := P.end.y + row * 2.0 - 1.0
		if not compact:
			c.draw_string(Fonts.regular, Vector2(P.position.x, ay), "-pi", HORIZONTAL_ALIGNMENT_LEFT, P.size.x, tf, Kit.TEXT_SOFT)
			c.draw_string(Fonts.regular, Vector2(P.position.x, ay), "0", HORIZONTAL_ALIGNMENT_CENTER, P.size.x, tf, Kit.TEXT_SOFT)
			c.draw_string(Fonts.regular, Vector2(P.position.x, ay), "pi", HORIZONTAL_ALIGNMENT_RIGHT, P.size.x, tf, Kit.TEXT_SOFT)
		k += 1
	if not compact: c.draw_multiline_string(cap, Vector2(r.position.x + 2.0, r.end.y - 3.0 - float(nfoot - 1) * lh), foot, HORIZONTAL_ALIGNMENT_LEFT, r.size.x - 4.0, tf, nfoot, Kit.TEXT_SOFT)
