class_name InProcCheck
extends RefCounted
## CHECK without a child process: the same job as SpikeTask.score_headless_quick_async (the task's quick episode on one or five seeds), run inside the game,
## a time slice per frame, on its own SpikeSim and task. Platform.inproc() picks it (phones and tablets: spike-run is never started there).
## The engine is one per process (NEST's kernel is a singleton), so the caller stops its live run first and reloads it when this is done or cancelled;
## anything else that loads a circuit while a check runs takes the kernel away, and the lab cancels the check then (LabPlayBar.check_cancel).
## poll() answers in the shape of SpikeTask.score_headless_poll: {done, ok, error, ms, runs, seeds, passes, value, passed}.
##
## Seeds as spike-run takes them: each task seed resets the task, and the circuit is reseeded 1000 * seed + its own seed, unless `pin` (>= 0) fixes the
## circuit seed for every task seed (the live run's own, for a one-world check of a challenge variant).

var task_id := ""
var failed := ""
var ms := 0
var runs: Array = []
var _base := {}
var _seeds: Array = []
var _pin := -1
var _mode := "standard"
var _variant := ""
var _quick := true
var _sim = null
var _task = null
var _si := 0                  # seed being run
var _t := -1.0                # model time into the episode, -1 = not started
var _dur := 0.0
var _spikes := 0
var _n := 0                   # neurons of the circuit being run
var _t0 := 0
var _done := false
var _cancelled := false
var _sim_factory: Callable
var _task_factory: Callable

## `sim_factory` and `task_factory` default to the extension's SpikeSim and the game's tasks; a test passes stand-ins.
func _init(sim_factory := Callable(), task_factory := Callable()) -> void:
	_sim_factory = sim_factory if sim_factory.is_valid() else func(): return ClassDB.instantiate("SpikeSim")
	_task_factory = task_factory if task_factory.is_valid() else func(id: String): return Campaign.make(id)

## False (with `failed` set) when the circuit is not JSON or the task does not exist.
func begin(tid: String, circuit_json: String, seeds: Array, mode := "standard", variant := "", pin := -1, quick := true) -> bool:
	task_id = tid; _seeds = seeds if not seeds.is_empty() else [1]; _pin = pin; _mode = mode; _variant = variant; _quick = quick
	runs = []; failed = ""; _si = 0; _t = -1.0; _done = false; _cancelled = false; ms = 0; _t0 = Time.get_ticks_msec()
	var parsed: Variant = JSON.parse_string(circuit_json)
	if not parsed is Dictionary: failed = "the circuit is not JSON"; _done = true; return false
	_base = parsed
	if not _base.has("seed"): _base["seed"] = 1
	_sim = _sim_factory.call(); _task = _task_factory.call(tid)
	if _sim == null or _task == null: failed = "the engine is not available" if _sim == null else "unknown task " + tid; _done = true; return false
	return true

func running() -> bool: return not _done

func cancel() -> void:
	_cancelled = true; _done = true
	if _sim != null: _sim.stop()

## Fraction of the whole job done, 0..1 (for a progress line).
func fraction() -> float:
	if _done: return 1.0
	var per := maxf(_dur, 1.0)
	return (float(_si) + clampf(maxf(_t, 0.0) / per, 0.0, 1.0)) / float(maxi(_seeds.size(), 1))

## Run for up to `budget_us` of wall time. Finishes the job (poll() then answers done) or stops at the first error, as spike-run does.
func step(budget_us := 12000) -> void:
	if _done: return
	var t0 := Time.get_ticks_usec()
	if _t < 0.0 and not _start_seed(): return
	while _t < _dur and Time.get_ticks_usec() - t0 < budget_us:
		_task.step(_sim, 1.0); _t += 1.0
		var e := str(_sim.error())
		if not bool(_task.step_ok(_sim)) or (e != "" and not e.begins_with("set_input")): _fail("seed %d: the run stopped: %s" % [int(_seeds[_si]), e]); return
		if int(_t) % 200 == 0: _spikes += (_sim.drain_spikes() as PackedFloat64Array).size() / 2
	if _t < _dur: return
	_spikes += (_sim.drain_spikes() as PackedFloat64Array).size() / 2
	var sc: Dictionary = _task.score()
	var n := float(_n)
	runs.append({"seed": int(_seeds[_si]), "circuit_seed": _circuit_seed(), "value": float(sc.get("value", 0.0)), "passed": bool(sc.get("passed", false)), "verdict": str(sc.get("verdict", "")),
		"parts": (sc.get("parts", {}) as Dictionary).duplicate(), "spikes": _spikes, "duration_ms": _dur, "rate_hz_per_neuron": 0.0 if n <= 0.0 else float(_spikes) / n / (_dur * 0.001)})
	_t = -1.0; _si += 1
	if _si >= _seeds.size(): _finish()

func _circuit_seed() -> int:
	return _pin if _pin >= 0 else 1000 * int(_seeds[_si]) + int(_base.get("seed", 1))

func _start_seed() -> bool:
	var c := _base.duplicate(true)
	var cs := _circuit_seed()
	if cs < 1 or cs > 4294967295: _fail("seed %d: the circuit seed %d is outside 1 .. 4294967295" % [int(_seeds[_si]), cs]); return false
	c["seed"] = cs
	if not _sim.load_circuit(JSON.stringify(c)): _fail("seed %d: %s" % [int(_seeds[_si]), str(_sim.error())]); return false
	# the quick episode is chosen before reset(); an older extension without set_quick runs the full episode by the same scoring rules, only longer
	if _quick and _task.has_method("set_quick"): _task.call("set_quick", true)
	else: _quick = false
	Telemetry.configure(_task, _mode, _variant)
	_task.reset(int(_seeds[_si]))
	_dur = float(_task.quick_duration_ms()) if _quick else float(_task.duration_ms())
	_t = 0.0; _spikes = 0; _n = int(_sim.neuron_count())
	return true

func _fail(why: String) -> void:
	failed = why; _finish()

func _finish() -> void:
	_done = true; ms = Time.get_ticks_msec() - _t0
	if _sim != null: _sim.stop()

## The same dictionary as SpikeTask.score_headless_poll, after one time slice of work.
func poll(budget_us := 12000) -> Dictionary:
	step(budget_us)
	if not _done: return {"done": false, "ok": false, "error": "", "ms": Time.get_ticks_msec() - _t0}
	if _cancelled: return {"done": true, "ok": false, "error": "cancelled", "ms": ms}
	if failed != "": return {"done": true, "ok": false, "error": failed, "ms": ms}
	var passes := 0; var sum := 0.0
	for r in runs: passes += 1 if bool(r["passed"]) else 0; sum += float(r["value"])
	return {"done": true, "ok": true, "error": "", "ms": ms, "runs": runs, "seeds": runs.size(), "passes": passes, "value": sum / float(maxi(runs.size(), 1)), "passed": not runs.is_empty() and passes == runs.size()}
