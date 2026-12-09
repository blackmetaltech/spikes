class_name GateView
extends RefCounted
## The Populations chapter's gating view (BodyViews kind "gate", level p_gate): which of two senders the receiver hears, and where in the cycle of the reference rhythm things happen.
## Top left: the rhythms of the last 200 ms for the epoch that is running: the reference (blue; the inhibition of the receiver follows it), sender a (sienna) and sender b (violet) at the
## phases of this epoch, and under them the spikes of the receiver cells. Under that, one bar per finished epoch: the rate of the receiver, coloured by which sender sent the message.
## Right, top: the gain of the receiver to each sender's message, with the phases as the player set them and with them swapped. Right, bottom: where in the cycle of the reference
## the receiver's spikes fall (the spike-phase histogram against the reference, 0 is its peak), with the peak of each sender's wave marked.
## The data come from the task (readouts epoch_ms, freq_hz, phase_a, phase_b, cur_setting, cur_message, ep<k>_setting / _message / _hz, gain_own_a ..., pho_*); this file draws them.
## What the last draw used, for the flow tests: {epoch, spikes_out, cells_out, bars, gains, hist_n, rect}.
static var last := {}

const WINDOW_MS := 200.0
const MAX_ROWS := 40
const MESSAGES := ["no message", "message on a", "message on b"]

static func msg_color(m: int) -> Color:
	return [Kit.TEXT_SOFT, Kit.exc(), Gfx.VIOLET][clampi(m, 0, 2)]

# ---------------------------------------------------------------- data (no drawing: tests call these)

static func epoch_ms(t: Telemetry) -> float: return float(BodyViews.ro(t).get("epoch_ms", 2500.0))

## The finished epochs: [{i, setting (0 the phases as set, 1 swapped), message (0 none, 1 a, 2 b), hz}].
static func epochs(t: Telemetry) -> Array:
	var d := BodyViews.ro(t)
	var out := []
	for i in int(d.get("epochs_done", 0)):
		if not d.has("ep%d_setting" % i): break
		out.append({"i": i, "setting": int(d["ep%d_setting" % i]), "message": int(d.get("ep%d_message" % i, 0)), "hz": float(d.get("ep%d_hz" % i, 0.0))})
	return out

## The gains {own_a, own_b, swap_a, swap_b}; a key is missing until its setting has its three epochs.
static func gains(t: Telemetry) -> Dictionary:
	var d := BodyViews.ro(t)
	var out := {}
	for k in ["own_a", "own_b", "swap_a", "swap_b"]:
		if d.has("gain_" + k): out[k] = float(d["gain_" + k])
	return out

## The spike-phase histogram of the receiver against the reference: {counts (12 bins, -pi..pi), n, plv, mean}.
static func phase_hist(t: Telemetry) -> Dictionary:
	var d := BodyViews.ro(t)
	var c := PackedFloat32Array()
	for b in 12: c.append(float(d.get("pho_%d" % b, 0.0)))
	return {"counts": c, "n": int(d.get("pho_n", 0)), "plv": float(d.get("pho_plv", 0.0)), "mean": float(d.get("pho_mean", 0.0))}

## Where the wave of a sender (phase in degrees as the circuit gives it) peaks in the cycle of the reference, in radians (-pi..pi; 0 is the reference's peak): the wave sin(2 pi f t + phase)
## peaks where the reference's coordinate 2 pi f t - pi / 2 equals -phase.
static func peak_phase(deg: float) -> float: return wrapf(-deg_to_rad(deg), -PI, PI)

## The cells the motor channel 'out' reads.
static func out_cells(t: Telemetry) -> PackedInt32Array:
	if t == null or t.sim == null or t.task == null: return PackedInt32Array()
	var ms: Array = t.task.motor_channels()
	for o in t.sim.outputs():
		if ms.size() > 0 and str(o["name"]) == str(ms[0]): return o["neurons"]
	return PackedInt32Array()

static func shown_epoch(t: Telemetry) -> int:
	var n := maxi(int(BodyViews.ro(t).get("epochs_total", 6)), 1)
	return clampi(int(floorf(t.t_ms / epoch_ms(t))), 0, n - 1)

## The phase of a wave in the shown epoch, in degrees: sender a and b swap their phases in a swapped epoch.
static func wave_phase(t: Telemetry, who: int) -> float:
	var d := BodyViews.ro(t)
	var a := float(d.get("phase_a", 0.0)); var b := float(d.get("phase_b", 0.0))
	var swapped := int(d.get("cur_setting", 0)) == 1
	return (b if swapped else a) if who == 0 else (a if swapped else b)

# ---------------------------------------------------------------- drawing

static func draw(c: Control, t: Telemetry, r: Rect2) -> void:
	var fz := Kit.fs(14)
	if t == null or t.sim == null or t.task == null: BodyViews._empty(c, r, "Build the senders' relay cells and the receiver: the rhythms appear here."); return
	var compact := r.size.y < float(fz) * 21.0 or r.size.x < 600.0   # a short panel (a 1280x800 window): footnotes, the second row of the key and the axis row go, titles shorten
	var wide := r.size.x >= 600.0 or (compact and r.size.x >= 380.0)
	var left: Rect2; var right: Rect2
	if wide:
		var lw := r.size.x * 0.52
		left = Rect2(r.position.x, r.position.y, lw - 8.0, r.size.y); right = Rect2(r.position.x + lw + 8.0, r.position.y, r.size.x - lw - 8.0, r.size.y)
	else:
		left = Rect2(r.position.x, r.position.y, r.size.x, r.size.y * 0.5); right = Rect2(r.position.x, r.position.y + r.size.y * 0.5 + 4.0, r.size.x, r.size.y * 0.5 - 4.0)
	var eps := epochs(t)
	var drawn := _waves_and_bars(c, t, left, eps, fz, compact)
	var top := Rect2(right.position.x, right.position.y, right.size.x, right.size.y * 0.45 - 4.0)
	var bottom := Rect2(right.position.x, right.position.y + right.size.y * 0.45 + 4.0, right.size.x, right.size.y * 0.55 - 4.0)
	var g := gains(t)
	_gains(c, g, top, fz, compact)
	var h := phase_hist(t)
	_phases(c, t, h, bottom, fz, compact)
	last = {"epoch": shown_epoch(t), "spikes_out": drawn[0], "cells_out": out_cells(t).size(), "bars": eps.size(), "gains": g.size(), "hist_n": int(h["n"]), "rect": r}

## The rhythms of the last 200 ms of the shown epoch, the receiver's raster under them, and one bar per finished epoch. Returns [receiver spikes drawn].
static func _waves_and_bars(c: Control, t: Telemetry, r: Rect2, eps: Array, fz: int, compact := false) -> Array:
	var tf := fz; var tz := Kit.fs(16)
	var cap := Gfx.serif_italic()
	var d := BodyViews.ro(t)
	var ei := shown_epoch(t)
	var freq := float(d.get("freq_hz", 40.0))
	var msg := int(d.get("cur_message", 0))
	var title := "Epoch %d of %d" % [ei + 1, int(d.get("epochs_total", 6))] if compact else "Epoch %d of %d: %s, %s" % [ei + 1, int(d.get("epochs_total", 6)), "your phases" if int(d.get("cur_setting", 0)) == 0 else "phases swapped", MESSAGES[clampi(msg, 0, 2)]]
	c.draw_string(cap, Vector2(r.position.x, r.position.y + float(tz)), Kit.fit_words(cap, title, r.size.x, tz), HORIZONTAL_ALIGNMENT_LEFT, r.size.x, tz, Kit.TEXT)
	var head := float(tz) + 6.0
	var row := float(tf) + 4.0
	# the rows that are not plots: the caption of the bars, two rows of key under them (the swatches, then what the outline means), and the gaps
	var avail := maxf(r.size.y - head - 6.0 - 12.0 - row * (2.0 if compact else 3.0) - 6.0, 90.0)
	var W := Rect2(r.position.x + 34.0, r.position.y + head, r.size.x - 38.0, avail * (0.3 if compact else 0.34))
	var R := Rect2(W.position.x, W.end.y + 6.0, W.size.x, avail * (0.2 if compact else 0.22))
	var B := Rect2(W.position.x, R.end.y + 12.0 + row, W.size.x, maxf(avail * (0.5 if compact else 0.44) - row, 30.0))
	var t1 := minf(t.t_ms, (float(ei) + 1.0) * epoch_ms(t)); var t0 := t1 - WINDOW_MS
	for P in [W, R]:
		c.draw_rect(P, Color(Gfx.SHEET, 0.9)); c.draw_rect(P, Kit.INK, false, 1.2)
	# the three waves: rate = 1 + sin(2 pi f t + phase), drawn for the same time axis as the raster
	var waves := [[0.0, Kit.inh(), "reference"], [wave_phase(t, 0), Kit.exc(), "a"], [wave_phase(t, 1), Gfx.VIOLET, "b"]]
	for q in waves.size():
		var pl := PackedVector2Array()
		var base := W.position.y + W.size.y * (0.18 + 0.32 * float(q))
		for k in 121:
			var tm := t0 + WINDOW_MS * float(k) / 120.0
			pl.append(Vector2(W.position.x + W.size.x * float(k) / 120.0, base - W.size.y * 0.15 * sin(TAU * freq * tm / 1000.0 + deg_to_rad(float(waves[q][0])))))
		c.draw_polyline(pl, waves[q][1], 1.8, true)
		c.draw_string(Fonts.bold, Vector2(r.position.x + 2.0, base + float(tf) * 0.35), str(waves[q][2]).substr(0, 1), HORIZONTAL_ALIGNMENT_LEFT, -1, tf, waves[q][1])
	# the receiver's spikes, a sample of the cells
	var cells := out_cells(t)
	var n := cells.size()
	var step := maxi(int(ceil(float(n) / float(MAX_ROWS))), 1)
	var rowof := {}
	var rows := 0
	for k in n:
		if k % step == 0: rowof[int(cells[k])] = rows; rows += 1
	var rh := R.size.y / float(maxi(rows, 1))
	var tick := clampf(rh * 0.8, 1.0, 4.0)
	var drawn := 0
	var i := t.sp_t.bsearch(t0)
	while i < t.sp_t.size() and t.sp_t[i] < t1 and t.sp_t[i] <= t.t_ms:
		var id := int(t.sp_n[i])
		if rowof.has(id):
			var x := R.position.x + R.size.x * (t.sp_t[i] - t0) / WINDOW_MS
			var y := R.position.y + rh * float(rowof[id]) + (rh - tick) * 0.5
			c.draw_line(Vector2(x, y), Vector2(x, y + tick), Color(Kit.exc(), 0.9), 1.0)
			drawn += 1
		i += 1
	c.draw_string(Fonts.bold, Vector2(r.position.x + 2.0, R.get_center().y + float(tf) * 0.35), "out", HORIZONTAL_ALIGNMENT_LEFT, -1, tf, Kit.EXC_INK)
	if n == 0: c.draw_string(cap, Vector2(R.position.x + 6.0, R.get_center().y), "No cells are read by 'out' yet.", HORIZONTAL_ALIGNMENT_LEFT, R.size.x - 12.0, fz, Kit.TEXT_SOFT)
	# one bar per finished epoch
	c.draw_string(cap, Vector2(B.position.x, B.position.y - 4.0), Kit.fit_words(Fonts.regular, "Rate. Outlined: swapped" if compact else "Rate of the receiver, per epoch", B.size.x, tf), HORIZONTAL_ALIGNMENT_LEFT, B.size.x, tf, Kit.TEXT)
	c.draw_rect(B, Color(Gfx.SHEET, 0.9)); c.draw_rect(B, Kit.INK, false, 1.2)
	var top := 5.0
	for e in eps: top = maxf(top, float(e["hz"]))
	var nb := maxi(int(d.get("epochs_total", 6)), 1)
	var bw := B.size.x / float(nb)
	var room := B.size.y - float(tf) - 6.0   # the tallest bar leaves a row for its value inside the frame
	for e in eps:
		var h := room * float(e["hz"]) / top
		var x := B.position.x + bw * float(int(e["i"]))
		c.draw_rect(Rect2(x + 3.0, B.end.y - h, bw - 6.0, h), Color(msg_color(int(e["message"])), 0.85))
		if int(e["setting"]) == 1: c.draw_rect(Rect2(x + 3.0, B.end.y - h, bw - 6.0, h), Color(Kit.INK, 0.5), false, 1.4)
		c.draw_string(Fonts.regular, Vector2(x, B.end.y - h - 2.0), "%d" % int(roundf(float(e["hz"]))), HORIZONTAL_ALIGNMENT_CENTER, bw, tf, Kit.TEXT)
	var lx := B.position.x
	var ky := B.end.y + 6.0
	var keys: Array = ["none", "a", "b"] if compact else MESSAGES
	for k in 3:
		var wk := 14.0 + Fonts.regular.get_string_size(keys[k], HORIZONTAL_ALIGNMENT_LEFT, -1, tf).x + 12.0
		if lx + wk > B.end.x and lx > B.position.x: lx = B.position.x; ky += row   # the key wraps rather than run out of its column
		c.draw_rect(Rect2(lx, ky + 1.0, 10.0, 10.0), msg_color(k))
		c.draw_string(Fonts.regular, Vector2(lx + 14.0, ky + float(tf) - 2.0), keys[k], HORIZONTAL_ALIGNMENT_LEFT, -1, tf, Kit.TEXT_SOFT)
		lx += wk
	if compact: return [drawn]   # (the outline is explained in the caption of the bars)
	if lx + Fonts.regular.get_string_size("outlined: swapped", HORIZONTAL_ALIGNMENT_LEFT, -1, tf).x > B.end.x and lx > B.position.x: lx = B.position.x; ky += row
	c.draw_string(cap, Vector2(lx, ky + float(tf) - 2.0), "outlined: swapped", HORIZONTAL_ALIGNMENT_LEFT, B.end.x - lx, tf, Kit.TEXT_SOFT)
	return [drawn]

## The gain of the receiver to a message of each sender, as the phases were set and swapped. Rows: title, plot, the two group names, the footnote.
static func _gains(c: Control, g: Dictionary, r: Rect2, fz: int, compact := false) -> void:
	var tf := fz; var tz := Kit.fs(16)
	var cap := Gfx.serif_italic()
	c.draw_string(cap, Vector2(r.position.x + 2.0, r.position.y + float(tz)), Kit.fit_words(cap, "Gain to each sender" if compact else "How much each sender's message gets through", r.size.x, tz), HORIZONTAL_ALIGNMENT_LEFT, r.size.x, tz, Kit.TEXT)
	var row := float(tf) + 4.0
	var foot := "Gain: Hz per cell added when that sender sends."
	var P := Rect2(r.position.x + 4.0, r.position.y + float(tz) + 8.0, r.size.x - 8.0, maxf(r.size.y - float(tz) - 8.0 - row * (1.0 if compact else 2.0) - 6.0, 28.0))
	c.draw_rect(P, Color(Gfx.SHEET, 0.9)); c.draw_rect(P, Kit.INK, false, 1.2)
	var top := 5.0
	for k in g: top = maxf(top, absf(float(g[k])))
	var gw := P.size.x / 2.0
	var room := P.size.y - float(tf) - 8.0   # the tallest bar leaves a row for its value under the frame's top edge
	var any := false
	for s in 2:
		var tag := "own" if s == 0 else "swap"
		for w in 2:
			var key := "%s_%s" % [tag, "a" if w == 0 else "b"]
			if not g.has(key): continue
			any = true
			var v := float(g[key])
			var h := room * clampf(v, 0.0, top) / top
			var x := P.position.x + gw * float(s) + gw * (0.2 + 0.32 * float(w))
			c.draw_rect(Rect2(x, P.end.y - h, gw * 0.26, h), Color(Kit.exc() if w == 0 else Gfx.VIOLET, 0.85))
			c.draw_string(Fonts.regular, Vector2(x - 6.0, P.end.y - h - 2.0), String.num(v, 1), HORIZONTAL_ALIGNMENT_CENTER, gw * 0.26 + 12.0, tf, Kit.TEXT)
	if not any: c.draw_string(cap, Vector2(P.position.x + 6.0, P.get_center().y + 4.0), Kit.fit_words(cap, "A setting needs its three epochs.", P.size.x - 12.0, tf), HORIZONTAL_ALIGNMENT_LEFT, P.size.x - 12.0, tf, Kit.TEXT_SOFT)
	c.draw_string(Fonts.regular, Vector2(P.position.x, P.end.y + row - 1.0), "yours" if compact else "your phases (a, b)", HORIZONTAL_ALIGNMENT_CENTER, gw, tf, Kit.TEXT_SOFT)
	c.draw_string(Fonts.regular, Vector2(P.position.x + gw, P.end.y + row - 1.0), "swapped" if compact else "swapped (a, b)", HORIZONTAL_ALIGNMENT_CENTER, gw, tf, Kit.TEXT_SOFT)
	if not compact: c.draw_string(cap, Vector2(r.position.x + 2.0, r.end.y - 2.0), Kit.fit_words(cap, foot, r.size.x - 2.0, tf), HORIZONTAL_ALIGNMENT_LEFT, r.size.x, tf, Kit.TEXT_SOFT)

## Where in the cycle of the reference the receiver's spikes fall, with the peak of each sender's wave marked (0 is the reference's peak; its inhibition is strongest a little after).
## Rows under the plot: the locking readout, the axis row (-pi, 0, pi), the footnote.
static func _phases(c: Control, t: Telemetry, h: Dictionary, r: Rect2, fz: int, compact := false) -> void:
	var tf := fz; var tz := Kit.fs(16)
	var cap := Gfx.serif_italic()
	c.draw_string(cap, Vector2(r.position.x + 2.0, r.position.y + float(tz)), Kit.fit_words(cap, "Receiver spikes in the cycle" if compact else "Where in the reference cycle the receiver fires", r.size.x, tz), HORIZONTAL_ALIGNMENT_LEFT, r.size.x, tz, Kit.TEXT)
	var row := float(tf) + 4.0
	var foot := "Lines: where each sender's wave peaks in that cycle."
	var P := Rect2(r.position.x + 4.0, r.position.y + float(tz) + 8.0, r.size.x - 8.0, maxf(r.size.y - float(tz) - 8.0 - row * (2.0 if compact else 3.0) - 6.0, 28.0))
	c.draw_rect(P, Color(Gfx.SHEET, 0.9)); c.draw_rect(P, Kit.INK, false, 1.2)
	var counts: PackedFloat32Array = h["counts"]
	var top := 1.0
	for x in counts: top = maxf(top, x)
	var bw := P.size.x / float(counts.size())
	for b in counts.size():
		var bh := (P.size.y - 4.0) * counts[b] / top
		c.draw_rect(Rect2(P.position.x + bw * float(b) + 1.0, P.end.y - bh, bw - 2.0, bh), Color(Kit.exc(), 0.8))
	var d := BodyViews.ro(t)
	for q in 2:
		var ph := peak_phase(float(d.get("phase_a" if q == 0 else "phase_b", 0.0)))
		var x := P.position.x + P.size.x * (ph + PI) / TAU
		c.draw_line(Vector2(x, P.position.y), Vector2(x, P.end.y), Color(Kit.exc() if q == 0 else Gfx.VIOLET, 0.95), 2.0)
		c.draw_string(Fonts.bold, Vector2(x + 3.0, P.position.y + float(tf)), "a" if q == 0 else "b", HORIZONTAL_ALIGNMENT_LEFT, -1, tf, Kit.exc() if q == 0 else Gfx.VIOLET)
	var txt := "receiver spikes: locking %s" % String.num(float(h["plv"]), 2) if int(h["n"]) > 0 else "no receiver spikes yet"
	c.draw_string(Fonts.regular, Vector2(P.position.x, P.end.y + row - 1.0), Kit.fit_words(Fonts.regular, txt, P.size.x, tf), HORIZONTAL_ALIGNMENT_LEFT, P.size.x, tf, Kit.TEXT_SOFT)   # soft ink: sienna is for strokes, never small text
	var ay := P.end.y + row * 2.0 - 1.0
	c.draw_string(Fonts.regular, Vector2(P.position.x, ay), "-pi", HORIZONTAL_ALIGNMENT_LEFT, P.size.x, tf, Kit.TEXT_SOFT)
	c.draw_string(Fonts.regular, Vector2(P.position.x, ay), "0", HORIZONTAL_ALIGNMENT_CENTER, P.size.x, tf, Kit.TEXT_SOFT)
	c.draw_string(Fonts.regular, Vector2(P.position.x, ay), "pi", HORIZONTAL_ALIGNMENT_RIGHT, P.size.x, tf, Kit.TEXT_SOFT)
	if not compact: c.draw_string(cap, Vector2(r.position.x + 2.0, r.end.y - 2.0), Kit.fit_words(cap, foot, r.size.x - 2.0, tf), HORIZONTAL_ALIGNMENT_LEFT, r.size.x, tf, Kit.TEXT_SOFT)
