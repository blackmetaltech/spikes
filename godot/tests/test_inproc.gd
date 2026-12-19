extends SceneTree
## CHECK without a child process (game/inproc_check.gd, game/platform.gd), tested against stand-ins for SpikeSim and SpikeTask so it needs no GDExtension:
##   godot --headless --path godot -s tests/test_inproc.gd        prints "INPROC OK" or "INPROC FAIL: ..." (exit 1)
## The stand-ins record what the check asks of the engine: the circuit seed of every world, the task seed, quick or full, the order of calls, and that it
## stops the engine when done or cancelled. The numbers they score are made up; the real scores are the engine's and are compared by scripts/check_export.

var fails := 0
func _check(ok: bool, msg: String) -> void:
	if not ok: fails += 1; print("INPROC FAIL: ", msg)

class FakeSim extends RefCounted:
	var loaded: Array = []          # the circuit seeds it was given, in order
	var stopped := 0
	var steps := 0
	var err := ""
	var reject := false
	func load_circuit(json: String) -> bool:
		if reject: err = "no such cell model"; return false
		loaded.append(int((JSON.parse_string(json) as Dictionary).get("seed", 0))); return true
	func error() -> String: return err
	func drain_spikes() -> PackedFloat64Array: return PackedFloat64Array([1.0, 0.0, 2.0, 1.0])
	func neuron_count() -> int: return 10
	func stop() -> void: stopped += 1

class TaskBase extends RefCounted:
	var quick_mode := false
	var seed := 0
	var mode := ""
	var variant := ""
	var bad_step_at := -1
	var _t := 0
	var resets: Array = []
	func set_mode(m: String) -> void: mode = m
	func set_variant(v: String) -> void: variant = v
	func reset(s: int) -> void: seed = s; _t = 0; resets.append([s, quick_mode])
	func duration_ms() -> float: return 3000.0
	func quick_duration_ms() -> float: return 1200.0
	func step(_sim, _ms: float) -> void: _t += 1
	func step_ok(_sim) -> bool: return bad_step_at < 0 or _t < bad_step_at
	func score() -> Dictionary: return {"value": float(seed % 7) * 10.0, "passed": seed % 2 == 1, "verdict": "seed %d" % seed, "parts": {"x": 1.0}}

class FakeTask extends TaskBase:
	func set_quick(q: bool) -> void: quick_mode = q

## An older extension: no set_quick.
class OldTask extends TaskBase:
	pass

func _run(job: InProcCheck, max_polls := 100000) -> Dictionary:
	var r := {}
	for i in max_polls:
		r = job.poll(2000)
		if bool(r["done"]): break
	return r

func _init() -> void:
	# --- the platform switch ---
	_check(not OS.has_feature("android") or Platform.inproc(), "android takes the in-process path")
	_check(Platform.inproc() == (OS.get_environment("SP_INPROC") != "0" and (OS.get_environment("SP_INPROC") != "" or OS.has_feature("mobile") or OS.has_feature("android") or OS.has_feature("ios"))), "Platform.inproc agrees with the env and the feature tags")
	# --- five worlds: seeds 101-105, circuit reseeded 1000 * seed + base seed, quick episode ---
	var sim := FakeSim.new(); var task: TaskBase = FakeTask.new()
	var job := InProcCheck.new(func(): return sim, func(_id): return task)
	var circuit := JSON.stringify({"seed": 7, "populations": []})
	_check(job.begin("reflex", circuit, [101, 102, 103, 104, 105], "standard", "", -1, true), "begin: " + job.failed)
	_check(job.running(), "running after begin")
	var r := _run(job)
	_check(bool(r["done"]) and bool(r["ok"]), "five worlds finish ok: %s" % str(r))
	_check(sim.loaded == [101007, 102007, 103007, 104007, 105007], "circuit seeds are 1000 * seed + base: %s" % str(sim.loaded))
	_check((task.resets as Array).map(func(x): return x[0]) == [101, 102, 103, 104, 105], "task seeds %s" % str(task.resets))
	_check((task.resets as Array).all(func(x): return x[1]), "every world ran the quick episode")
	_check(task.mode == "standard" and task.variant == "", "mode and variant reach the task")
	_check(int(r["seeds"]) == 5 and int(r["passes"]) == 3 and not bool(r["passed"]), "101, 103, 105 pass (odd): %s" % str(r))
	_check(absf(float(r["value"]) - (101 % 7 + 102 % 7 + 103 % 7 + 104 % 7 + 105 % 7) * 10.0 / 5.0) < 1e-6, "value is the mean")
	_check((r["runs"] as Array).size() == 5 and str(r["runs"][0]["verdict"]) == "seed 101" and r["runs"][0].has("parts"), "each run keeps its verdict and parts")
	# spikes: 1200 steps, a drain of 2 spikes every 200 steps (6) and one at the end; rate = spikes / neurons / seconds
	var run0: Dictionary = r["runs"][0]
	_check(int(run0["spikes"]) == 2 * 7 and absf(float(run0["rate_hz_per_neuron"]) - 14.0 / 10.0 / 1.2) < 1e-6, "spike count and rate: %s" % str(run0))
	_check(sim.stopped >= 1, "the engine is stopped when the check is done")
	_check(float(job.fraction()) == 1.0, "fraction is 1 when done")
	# --- one world pinned to the live circuit's seed (a challenge variant) ---
	sim = FakeSim.new(); task = FakeTask.new()
	job = InProcCheck.new(func(): return sim, func(_id): return task)
	job.begin("reflex", circuit, [7], "researcher", "hard", 7, true)
	r = _run(job)
	_check(sim.loaded == [7] and task.mode == "researcher" and task.variant == "hard" and int(r["seeds"]) == 1, "pin: %s mode %s variant %s" % [str(sim.loaded), task.mode, task.variant])
	# --- an extension without set_quick runs the full episode ---
	sim = FakeSim.new(); task = OldTask.new()
	job = InProcCheck.new(func(): return sim, func(_id): return task)
	job.begin("reflex", circuit, [101], "standard", "", -1, true); r = _run(job)
	_check(not (task.resets[0][1] as bool) and float((r["runs"][0] as Dictionary)["duration_ms"]) == 3000.0, "no set_quick: the full episode (%s)" % str(r["runs"][0]))
	# --- time slicing: a small budget never finishes a world in one call, and the check needs several polls ---
	sim = FakeSim.new(); task = FakeTask.new()
	job = InProcCheck.new(func(): return sim, func(_id): return task)
	job.begin("reflex", circuit, [101, 102], "standard", "", -1, true)
	var polls := 0; var half := false
	while true:
		var p := job.poll(300); polls += 1
		if float(job.fraction()) > 0.0 and float(job.fraction()) < 1.0: half = true
		if bool(p["done"]): break
	_check(polls > 2 and half, "a small budget slices the work (%d polls, partial fraction seen %s)" % [polls, str(half)])
	# --- cancel ---
	sim = FakeSim.new(); task = FakeTask.new()
	job = InProcCheck.new(func(): return sim, func(_id): return task)
	job.begin("reflex", circuit, [101, 102, 103], "standard", "", -1, true); job.poll(300)
	job.cancel(); r = job.poll(300)
	_check(bool(r["done"]) and not bool(r["ok"]) and str(r["error"]) == "cancelled" and sim.stopped == 1 and not job.running(), "cancel: %s stopped %d" % [str(r), sim.stopped])
	# --- the engine rejects the circuit / a step fails / the circuit is not JSON / the task is unknown ---
	sim = FakeSim.new(); sim.reject = true; task = FakeTask.new()
	job = InProcCheck.new(func(): return sim, func(_id): return task)
	job.begin("reflex", circuit, [101], "standard", "", -1, true); r = _run(job)
	_check(bool(r["done"]) and not bool(r["ok"]) and str(r["error"]).contains("no such cell model") and sim.stopped >= 1, "rejected circuit: %s" % str(r))
	sim = FakeSim.new(); task = FakeTask.new(); task.bad_step_at = 500
	job = InProcCheck.new(func(): return sim, func(_id): return task)
	job.begin("reflex", circuit, [101], "standard", "", -1, true); r = _run(job)
	_check(not bool(r["ok"]) and str(r["error"]).contains("stopped"), "a failed step is final: %s" % str(r))
	job = InProcCheck.new(func(): return FakeSim.new(), func(_id): return FakeTask.new())
	_check(not job.begin("reflex", "{not json", [1], "standard", "", -1, true) and str(job.poll()["error"]).contains("not JSON"), "bad JSON refused")
	job = InProcCheck.new(func(): return FakeSim.new(), func(_id): return null)
	_check(not job.begin("nope", circuit, [1], "standard", "", -1, true) and str(job.poll()["error"]).contains("unknown task"), "unknown task refused")
	job = InProcCheck.new(func(): return null, func(_id): return FakeTask.new())
	_check(not job.begin("reflex", circuit, [1], "standard", "", -1, true) and str(job.poll()["error"]).contains("not available"), "no engine: said plainly, no crash")
	# a circuit seed outside the engine's range is refused, as spike-run does
	sim = FakeSim.new(); task = FakeTask.new()
	job = InProcCheck.new(func(): return sim, func(_id): return task)
	job.begin("reflex", JSON.stringify({"seed": 4294967295}), [101], "standard", "", -1, true); r = _run(job)
	_check(not bool(r["ok"]) and str(r["error"]).contains("outside"), "seed out of range: %s" % str(r))
	# --- the phone layout classes and the safe-area helpers (the kit's switch imitates a phone; headless has no notch) ---
	_check(Layout.safe().size() == 4 and float(Layout.safe()["left"]) == 0.0, "no notch on a desktop or headless")
	var holder := Control.new(); Layout.inset(holder)
	_check(holder.offset_left == 0.0 and holder.offset_right == 0.0 and holder.anchor_right == 1.0, "inset on zero margins is full-rect")
	holder.free()
	print("INPROC OK" if fails == 0 else "INPROC FAILED: %d" % fails)
	quit(0 if fails == 0 else 1)
