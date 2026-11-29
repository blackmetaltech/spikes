class_name RunBins
extends RefCounted
## The whole run in a fixed amount of memory, for the raster and the voltage trace: time is cut into at most `maxb` bins; when the run outgrows them every pair of
## bins is merged and the bins double in width. So the scopes show 0 to now at all times and the time axis only ever compresses; nothing scrolls away, and drawing
## costs the same after a minute as after a second. Per row (a neuron, a population): a spike count per bin, or the lowest and highest voltage per bin.
var maxb := 2048                  # bins kept (a power of two)
var bin_ms := 1.0
var used := 0                     # bins from 0 that hold anything (the newest bin's index + 1)
var cnt := {}                     # row -> PackedFloat32Array(maxb): spikes per bin
var lo := {}                      # row -> PackedFloat32Array(maxb): lowest value per bin (INF: none)
var hi := {}                      # row -> PackedFloat32Array(maxb): highest value per bin (-INF: none)
var _ep := -1

func _init(max_bins := 2048) -> void: maxb = max_bins

## Start over, and take the next telemetry as a new run whatever its episode number.
func forget() -> void: _ep = -1; clear()
var _sp_fed := 0                  # tele.total_spikes already taken
var _vt_fed := {}                 # neuron -> the last voltage sample (ms index) already taken
var _last_t := 0.0

func clear() -> void:
	bin_ms = 1.0; used = 0; cnt = {}; lo = {}; hi = {}; _sp_fed = 0; _vt_fed = {}; _last_t = 0.0

## A new episode, or time running backwards (a reset): start empty. True when it did.
func sync(tele: Telemetry) -> bool:
	if tele == null: return false
	if tele.episode != _ep or tele.t_ms < _last_t - 0.5:
		_ep = tele.episode; clear(); _last_t = tele.t_ms; return true
	_last_t = tele.t_ms
	return false

func _bin_of(t_ms: float) -> int:
	var b := int(maxf(t_ms, 0.0) / bin_ms)
	while b >= maxb: _merge(); b = int(maxf(t_ms, 0.0) / bin_ms)
	used = maxi(used, b + 1)
	return b

func _merge() -> void:
	for r in cnt.keys():
		var a: PackedFloat32Array = cnt[r]
		for i in maxb / 2: a[i] = a[2 * i] + a[2 * i + 1]
		for i in range(maxb / 2, maxb): a[i] = 0.0
		cnt[r] = a
	for r in lo.keys():
		var l: PackedFloat32Array = lo[r]; var h: PackedFloat32Array = hi[r]
		for i in maxb / 2: l[i] = minf(l[2 * i], l[2 * i + 1]); h[i] = maxf(h[2 * i], h[2 * i + 1])
		for i in range(maxb / 2, maxb): l[i] = INF; h[i] = -INF
		lo[r] = l; hi[r] = h
	bin_ms *= 2.0; used = (used + 1) / 2

func add_count(row: int, t_ms: float, n := 1.0) -> void:
	var b := _bin_of(t_ms)
	var a: PackedFloat32Array = cnt.get(row, PackedFloat32Array())
	if a.is_empty(): a.resize(maxb)
	a[b] += n; cnt[row] = a

func add_value(row: int, t_ms: float, v: float) -> void:
	if not is_finite(v): return
	var b := _bin_of(t_ms)
	var l: PackedFloat32Array = lo.get(row, PackedFloat32Array())
	var h: PackedFloat32Array = hi.get(row, PackedFloat32Array())
	if l.is_empty(): l.resize(maxb); l.fill(INF); h.resize(maxb); h.fill(-INF)
	l[b] = minf(l[b], v); h[b] = maxf(h[b], v); lo[row] = l; hi[row] = h

## Take the spikes the telemetry has gathered since the last call. `row_of` maps a neuron to its row (-1: not wanted).
func feed_spikes(tele: Telemetry, row_of: Callable) -> void:
	var fresh := tele.total_spikes - _sp_fed
	if fresh <= 0: _sp_fed = tele.total_spikes; return
	_sp_fed = tele.total_spikes
	for j in range(maxi(tele.sp_t.size() - fresh, 0), tele.sp_t.size()):
		var r: int = row_of.call(int(tele.sp_n[j]))
		if r >= 0: add_count(r, tele.sp_t[j])

## Take the voltage samples of the watched neurons gathered since the last call (1 ms apart, the newest last).
func feed_volt(tele: Telemetry) -> void:
	var t_end := int(roundf(tele.t_ms))
	for w in tele.watched:
		var a: PackedFloat32Array = tele.volt.get(w, PackedFloat32Array())
		var last: int = _vt_fed.get(w, -1)
		var first := t_end - (a.size() - 1)   # ms index of a[0]
		for j in range(maxi(0, last + 1 - first), a.size()): add_value(int(w), float(first + j), a[j])
		if a.size() > 0: _vt_fed[w] = t_end

## One value per pixel column across 0..span_ms for `row`: spike counts summed, or (`mode` 1) the lowest / (`mode` 2) the highest value (INF / -INF where empty).
func columns(row: int, cols: int, span_ms: float, mode := 0) -> PackedFloat32Array:
	var out := PackedFloat32Array(); out.resize(cols)
	if mode == 1: out.fill(INF)
	elif mode == 2: out.fill(-INF)
	var src: PackedFloat32Array = (cnt if mode == 0 else (lo if mode == 1 else hi)).get(row, PackedFloat32Array())
	if src.is_empty() or span_ms <= 0.0: return out
	for b in used:
		var c := clampi(int((float(b) + 0.5) * bin_ms / span_ms * float(cols)), 0, cols - 1)
		if mode == 0: out[c] += src[b]
		elif mode == 1: out[c] = minf(out[c], src[b])
		else: out[c] = maxf(out[c], src[b])
	return out
