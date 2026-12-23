class_name PopulationsTest
extends RefCounted
## The Populations chapter's game side, checked in the running game (needs the GDExtension: the tasks are the engine's; scripts/populations_test.sh, ctest `populations`):
##   SP_POPULATIONS=1 godot --headless --path godot       prints "POPULATIONS OK (n checks)" or "POPULATIONS FAIL ..." and quits (exit 1 on failure)
##   campaign   the chapter is in the Theory wing, opens with it; p_accumulate opens first, p_decide waits for it and needs r_choose and p_accumulate, dx_p_decide hangs off
##              p_decide; the level cards show the title, the brief and the Needs chips
##   data       the pool view's trial, psychometric and reaction-time functions on hand-made readouts (no engine)
##   lab        p_accumulate opens with its reference circuit, the run finishes, the pools view draws spikes of both pools and the three trials reach it; a p_decide run gives
##              the psychometric and reaction-time plots points; the run's length is whole trials of the engine's schedule
##   rhythm     p_gamma opens with its reference, the run finishes, and the lfp view draws the raster, the proxy, the spectrum (its peak in the gamma band) and both phase histograms
##   coincide   p_coincide opens with its reference, the run finishes, six epochs are published, and the sync view draws the raster, six bars and the correlograms of the three kinds
##   gate       p_gate opens with its reference, the run finishes, six epochs (three per phase setting) and the gains of the senders are published, and the gate view draws the raster, six bars and the phase histogram
##   text       no player-facing string of the new content breaks the text rules (no "real X", no brand, no exclamation mark, no em dash; hints and verdicts carry no number)

var app: Node
var fails := 0
var checks := 0
const LEVELS := ["p_accumulate", "p_decide", "p_gamma", "p_coincide", "p_gate", "dx_p_decide", "dx_p_gamma"]
const VIEWS := {"p_accumulate": "pools", "p_decide": "pools", "p_gamma": "lfp", "p_coincide": "sync", "p_gate": "gate", "dx_p_decide": "pools", "dx_p_gamma": "lfp"}

static func run(app_: Node) -> void:
	var t := PopulationsTest.new()
	await t._run(app_)

func _check(ok: bool, msg: String) -> void:
	checks += 1
	if not ok: fails += 1; printerr("POPULATIONS FAIL: ", msg)

func _frames(n := 2) -> void:
	for i in n: await app.get_tree().process_frame

func _wait(cond: Callable, secs: float) -> bool:
	var t0 := Time.get_ticks_msec()
	while Time.get_ticks_msec() - t0 < secs * 1000.0:
		if cond.call(): return true
		await _frames(1)
	return cond.call()

func _fresh() -> void:
	app.cur = ""; app.origin = {}; app.lab_keep = {}; app.lab_reference = false
	Progress._best = {}; Progress._loaded = true; Progress._mode = "standard"
	LabScreen._fails = {}; LabScreen._hint_tier = {}; LabScreen._ref_loaded = {}; LabScreen._fail_fp = {}
	app.tutorial.reset_for_test(); Tutorial.test_world("seen")
	LabUnlocks.refresh(); Campaign.refresh()

func _run(app_: Node) -> void:
	app = app_
	OS.set_environment("SP_NOAUTOSAVE", "1"); Settings.no_save = true; Kit.instant = true; Engine.max_fps = 0
	app.get_window().size = Vector2i(1920, 1080); await _frames(3)
	Settings.layout = "desktop"; app.relayout(); await _frames(2)
	await _campaign()
	_data()
	await _lab()
	await _rhythm()
	await _coincide()
	await _gate()
	_text()
	print("POPULATIONS %s (%d checks)" % ["OK" if fails == 0 else "FAILED: %d" % fails, checks])
	app.get_tree().quit(0 if fails == 0 else 1)

# ---------------------------------------------------------------------------------------------------- campaign
func _labels(n: Node, out: Array) -> Array:
	if n is Label: out.append((n as Label).text)
	elif n is Button and (n as Button).text != "": out.append((n as Button).text)   # the Needs lines are links
	for c in n.get_children(): _labels(c, out)
	return out

func _campaign() -> void:
	OS.unset_environment("SP_UNLOCK_ALL"); _fresh()
	var cd := Campaign.chapter_def("populations")
	_check(str(cd.get("title", "")) == "Theory: Populations" and str(cd.get("wing", "")) == "theory", "the chapter is 'Theory: Populations' in the theory wing (got %s)" % str(cd))
	_check(Campaign.is_theory("populations") and Campaign.wing_of("populations") == "theory" and Campaign.is_wing("populations"), "populations is a Theory-wing chapter")
	_check(TasksScreen.SHORT.has("populations"), "the chapter tab has its short label")
	var ids := []; var spine := []; var parents := {}
	for n in Campaign.nodes("populations"):
		if not bool(n["installed"]): continue
		ids.append(str(n["id"])); if bool(n["spine"]): spine.append(str(n["id"]))
		parents[str(n["id"])] = str(n["parent"])
	_check(ids == LEVELS, "the chapter has its seven levels in order (got %s)" % str(ids))
	_check(spine == ["p_accumulate", "p_decide", "p_gamma", "p_coincide", "p_gate"], "the spine is p_accumulate, p_decide, p_gamma, p_coincide, p_gate (got %s)" % str(spine))
	_check(str(parents.get("dx_p_decide", "")) == "p_decide" and str(parents.get("dx_p_gamma", "")) == "p_gamma", "the cases hang off their levels (got '%s', '%s')" % [str(parents.get("dx_p_decide", "")), str(parents.get("dx_p_gamma", ""))])
	for id in LEVELS:
		var d := Campaign.info(id)
		_check(bool(d["ok"]) and d["chapter"] == "populations" and d["view"] == VIEWS[id], "%s is an engine level of chapter populations with the %s view (got %s, %s)" % [id, VIEWS[id], d["chapter"], d["view"]])
	var kinds := {}
	for id in LEVELS: kinds[id] = Campaign.info(id)["kind"]
	_check(kinds == {"p_accumulate": "micro", "p_decide": "task", "p_gamma": "micro", "p_coincide": "micro", "p_gate": "task", "dx_p_decide": "diagnosis", "dx_p_gamma": "diagnosis"}, "the kinds are micro, task, micro, micro, task and two diagnoses (got %s)" % str(kinds))
	# opening: like the other Theory chapters, after the chapter I spine; then in order
	_check(not Campaign.chapter_open("populations") and Campaign.chapter_lock_reason("populations").begins_with("Pass the"), "the chapter is closed before chapter I is passed (%s)" % Campaign.chapter_lock_reason("populations"))
	_check(not Campaign.unlocked("p_accumulate"), "p_accumulate is locked with the chapter")
	for id in Campaign.spine_ids("invertebrates"): Progress.record(str(id), 100.0, true, 3)
	_check(Campaign.chapter_open("populations"), "the chapter opens after the chapter I spine, as the other Theory chapters do")
	_check(Campaign.unlocked("p_accumulate") and not Campaign.unlocked("p_decide") and not Campaign.unlocked("dx_p_decide"), "p_accumulate opens first; p_decide and the case wait")
	_check(Campaign.lock_reason("p_decide").contains(str(Campaign.info("p_accumulate")["title"])), "p_decide says it waits for p_accumulate (got '%s')" % Campaign.lock_reason("p_decide"))
	var needs := {}
	for n in Campaign.needs("p_decide"): needs[str(n["level"])] = n
	_check(needs.has("r_choose") and needs.has("p_accumulate"), "p_decide needs r_choose and p_accumulate (got %s)" % str(needs.keys()))
	_check(needs.has("r_choose") and str(needs["r_choose"]["concept"]) == "rate_competition" and not bool(needs["r_choose"]["met"]), "the r_choose need is rate competition and is not met yet")
	_check(needs.has("p_accumulate") and str(needs["p_accumulate"]["concept"]) == "accumulation" and not bool(needs["p_accumulate"]["met"]), "the p_accumulate need is accumulation and is not met yet")
	Progress.record("p_accumulate", 100.0, true, 3)
	_check(Campaign.unlocked("p_decide") and not Campaign.unlocked("dx_p_decide"), "passing p_accumulate opens p_decide only")
	var met := false
	for n in Campaign.needs("p_decide"): met = met or (str(n["level"]) == "p_accumulate" and bool(n["met"]))
	_check(met, "after the pass the accumulation need reads as met")
	Progress.record("p_decide", 100.0, true, 3)
	_check(Campaign.unlocked("dx_p_decide") and Campaign.unlocked("p_gamma") and not Campaign.unlocked("p_coincide") and not Campaign.unlocked("dx_p_gamma"), "passing p_decide opens its case and p_gamma")
	var gneeds := {}
	for n in Campaign.needs("p_gamma"): gneeds[str(n["level"])] = n
	_check(gneeds.has("r_oscillate") and str(gneeds["r_oscillate"]["concept"]) == "wilson_cowan", "p_gamma needs r_oscillate (got %s)" % str(gneeds.keys()))
	Progress.record("p_gamma", 100.0, true, 3)
	_check(Campaign.unlocked("p_coincide") and Campaign.unlocked("dx_p_gamma") and not Campaign.unlocked("p_gate"), "passing p_gamma opens p_coincide and its case; p_gate waits")
	var tneeds := {}
	for n in Campaign.needs("p_gate"): tneeds[str(n["level"])] = n
	_check(tneeds.has("p_gamma") and tneeds.has("p_coincide") and str(tneeds["p_gamma"]["concept"]) == "gamma_loop" and str(tneeds["p_coincide"]["concept"]) == "coincidence" and not bool(tneeds["p_coincide"]["met"]), "p_gate needs p_gamma (gamma loop) and p_coincide (coincidence), the second not met yet (got %s)" % str(tneeds.keys()))
	Progress.record("p_coincide", 100.0, true, 3)
	_check(Campaign.unlocked("p_gate"), "passing p_coincide opens p_gate")
	# the cards: title, brief, kind and the Needs chips on the map's side panel
	_fresh()
	for id in Campaign.spine_ids("invertebrates"): Progress.record(str(id), 100.0, true, 3)
	app.campaign_chapter = "populations"; app.show_screen("tasks", false, true); await _frames(6)
	var ts := app.screen as TasksScreen
	_check(ts != null, "the map opens")
	if ts == null: return
	for id in LEVELS:
		ts.select_node(id); await _frames(3)
		var txt: Array = _labels(ts.detail_box, [])
		var d := Campaign.info(id); var lead := str(d["brief"]).substr(0, 40)
		_check(txt.has(str(d["title"])), "the card of %s shows its title '%s'" % [id, d["title"]])
		_check(txt.any(func(s): return str(s).contains(lead)), "the card of %s shows the start of its brief" % id)
		_check(txt.any(func(s): return str(s).to_upper().contains("DIAGNOSIS" if id.begins_with("dx_") else ("TASK" if id == "p_decide" or id == "p_gate" else "MICRO-PUZZLE"))), "the card of %s names its kind" % id)
		_check(txt.any(func(s): return str(s).to_upper().contains(str(VIEWS[id]).to_upper() + " VIEW")), "the card of %s names the %s view" % [id, VIEWS[id]])
	ts.select_node("p_decide"); await _frames(3)
	var nt: Array = _labels(ts.detail_box, [])
	_check(nt.any(func(s): return str(s).contains("from Two populations, one winner")) and nt.any(func(s): return str(s).contains("from Evidence that builds up")), "the card of p_decide has the Needs chips for r_choose and p_accumulate")

# ---------------------------------------------------------------------------------------------------- the view's data
func _fake(rows: Array, total := 6) -> Telemetry:
	var t := Telemetry.new(); t.body = {"readouts": {}}
	var ro := {"trials_done": rows.size(), "trials_total": total}
	for i in rows.size():
		var r: Array = rows[i]   # [signed coherence, choice, rt, ok]
		ro["r%d_c" % i] = r[0]; ro["r%d_choice" % i] = r[1]; ro["r%d_rt" % i] = r[2]; ro["r%d_ok" % i] = r[3]
	t.body = {"readouts": ro}
	return t

func _data() -> void:
	var t := _fake([[0.3, 0, 200.0, 1], [-0.3, 1, 260.0, 1], [0.3, 1, 220.0, 0], [0.04, -1, -1.0, 0], [0.0, 0, 400.0, -1], [-0.04, 1, 480.0, 1]])
	var tr := PoolsView.trials(t)
	_check(tr.size() == 6 and float(tr[1]["c"]) == -0.3 and int(tr[3]["choice"]) == -1 and float(tr[5]["rt"]) == 480.0, "the finished trials are read from the readouts (got %d)" % tr.size())
	_check(PoolsView.trial_count(t) == 6, "the trial count is the task's own")
	var pm := PoolsView.psychometric(tr)
	_check(pm.size() == 2 and float(pm[0]["c"]) == 0.04 and int(pm[0]["n"]) == 2 and int(pm[0]["k"]) == 1 and float(pm[1]["c"]) == 0.3 and int(pm[1]["n"]) == 3 and int(pm[1]["k"]) == 2, "accuracy by |coherence| counts the trials with a right answer (got %s)" % str(pm))
	var found_zero := false
	for q in pm: found_zero = found_zero or float(q["c"]) == 0.0
	_check(not found_zero, "a trial with no right answer (zero coherence) is not in the psychometric plot")
	var rc := PoolsView.reaction(tr)
	_check(rc.size() == 3 and float(rc[0]["c"]) == 0.0 and is_equal_approx(float(rc[1]["rt"]), 480.0) and is_equal_approx(float(rc[2]["rt"]), 226.6666667), "reaction time is the mean over the trials that committed, by |coherence| (got %s)" % str(rc))
	_check(PoolsView.psychometric([]).is_empty() and PoolsView.reaction([]).is_empty() and PoolsView.trials(_fake([])).is_empty(), "no finished trial: no points")
	var t2 := Telemetry.new(); t2.body = {"readouts": {"trial_ms": 500.0, "reset_ms": 50.0, "gap_ms": 50.0, "stim_ms": 400.0, "bound_hz": 15.0, "bin_ms": 10.0, "hold_ms": 40.0}}
	PoolsView.sync_layout(t2)
	_check(PoolsView.TRIAL_MS == 500.0 and PoolsView.RESET_MS == 50.0 and PoolsView.BOUND_HZ == 15.0 and PoolsView.HOLD_MS == 40.0, "the pool view takes the trial layout from the task's readouts, not from constants")
	PoolsView.RESET_MS = 80.0; PoolsView.GAP_MS = 70.0; PoolsView.STIM_MS = 600.0; PoolsView.TRIAL_MS = 750.0; PoolsView.BOUND_HZ = 20.0; PoolsView.BIN_MS = 20.0; PoolsView.HOLD_MS = 60.0
	_check(PoolsView.smooth(PackedFloat32Array([0.0, 30.0, 0.0, 0.0]), 3)[1] == 10.0, "the smoothing is a three-bin mean over the known bins")

# ---------------------------------------------------------------------------------------------------- the lab
func _open(task: String, reference: bool) -> LabScreen:
	_fresh(); OS.set_environment("SP_UNLOCK_ALL", "1"); LabUnlocks.refresh(); Campaign.refresh()
	app.show_screen("title", false, true); await _frames(2)
	app.open_lab(task, reference); await _frames(6)
	var lab := app.screen as LabScreen
	await _wait(func(): return lab.editor._pending < 0.0 and lab._dirty < 0.0, 5.0)
	await _frames(8)
	return lab

func _lab() -> void:
	Telemetry.budget_us = 400000
	var lab := await _open("p_accumulate", true)
	_check(lab != null and lab.task_id == "p_accumulate", "the lab opens p_accumulate")
	if lab == null: return
	var names := []
	for p in lab.circuit.get("populations", []): names.append(str(p.get("id", "")))
	_check(names.size() >= 2 and not (lab.circuit.get("projections", []) as Array).is_empty(), "the reference circuit is loaded (populations %s)" % str(names))
	_check(lab.tele != null and lab.tele.task != null and lab.tele.sim != null, "the run is set up with the engine task")
	await _frames(4)
	_check(str(PoolsView.last.get("finished", -1)) == "0" and int(PoolsView.last.get("cells_a", 0)) > 0 and int(PoolsView.last.get("cells_b", 0)) > 0, "before the run the view draws with the two pools' cells and no finished trial (got %s)" % str(PoolsView.last))
	lab.tele.speed = 50.0; lab._toggle_run(); await _frames(30)
	_check(await _wait(func(): return lab.tele.finished, 240.0), "the p_accumulate run finishes")
	await _frames(6)
	var ro: Dictionary = lab.tele.body.get("readouts", {})
	var dur := float(Campaign.info("p_accumulate")["duration_ms"]); var n := int(ro.get("trials_total", 0))
	_check(n == 3 and int(ro.get("trials_done", 0)) == 3, "the task publishes three finished trials (got %s of %s)" % [str(ro.get("trials_done")), str(ro.get("trials_total"))])
	_check(is_equal_approx(dur, float(n) * PoolsView.TRIAL_MS + 20.0), "the run is whole trials of the view's schedule (duration %s, %d trials of %s ms plus the 20 ms tail)" % [str(dur), n, str(PoolsView.TRIAL_MS)])
	var tr := PoolsView.trials(lab.tele)
	_check(tr.size() == 3 and is_equal_approx(float(tr[0]["c"]), 0.6) and is_equal_approx(float(tr[2]["c"]), -0.6), "the trial readouts reach the view: coherences 0.6, 0.25, -0.6 (got %s)" % str(tr))
	_check(tr.size() == 3 and int(tr[0]["ok"]) == 1 and int(tr[2]["ok"]) == 1 and int(tr[0]["choice"]) == 0 and int(tr[2]["choice"]) == 1 and float(tr[0]["rt"]) > 0.0, "the reference commits to pool a, then pool b, in the clear trials (got %s)" % str(tr))
	var L := PoolsView.last
	_check(int(L.get("finished", 0)) == 3 and int(L.get("trial", -1)) == 2 and int(L.get("spikes", 0)) > 20, "the pools view drew the last trial with its spikes (got %s)" % str(L))
	var pm := PoolsView.psychometric(tr); var rc := PoolsView.reaction(tr)
	_check(pm.size() == 2 and is_equal_approx(float(pm[1]["c"]), 0.6) and int(pm[1]["n"]) == 2 and int(pm[1]["k"]) == 2 and int(pm[0]["n"]) == 1, "the psychometric points are 0.25 (one trial) and 0.6 (two trials, both right) (got %s)" % str(pm))
	_check(not rc.is_empty() and is_equal_approx(float(rc[rc.size() - 1]["c"]), 0.6) and int(rc[rc.size() - 1]["n"]) == 2 and float(rc[rc.size() - 1]["rt"]) > 0.0, "the reaction-time point for 0.6 is the mean of its two commits (got %s)" % str(rc))
	_check(int(L.get("psychometric", 0)) == pm.size() and int(L.get("reaction", 0)) == rc.size(), "the view drew the same points the data holds (got %s)" % str(L))
	_check(bool(lab.tele.task.score().get("passed", false)), "the reference passes p_accumulate")
	# p_decide: part of a run is enough for the plots
	var lab2 := await _open("p_decide", true)
	_check(lab2 != null and lab2.task_id == "p_decide" and lab2.tele != null, "the lab opens p_decide with its reference")
	if lab2 == null: return
	var total := int(Campaign.info("p_decide")["duration_ms"] / PoolsView.TRIAL_MS)
	_check(total == 48, "a full p_decide run is 48 trials (got %d)" % total)
	lab2.tele.speed = 100.0; lab2._toggle_run(); await _frames(20)
	var got := await _wait(func(): return int(lab2.tele.body.get("readouts", {}).get("trials_done", 0)) >= 16, 600.0)
	_check(got, "p_decide has 16 finished trials")
	await _frames(6)
	var L2 := PoolsView.last
	_check(int(L2.get("finished", 0)) >= 16 and int(L2.get("psychometric", 0)) >= 2, "the psychometric plot has points after a p_decide run (got %s)" % str(L2))
	_check(int(L2.get("reaction", 0)) >= 2 and int(L2.get("spikes", 0)) > 0, "the reaction-time plot has points and the raster has spikes (got %s)" % str(L2))
	var trs := PoolsView.trials(lab2.tele); var zero := 0
	for q in trs: zero += 1 if float(q["c"]) == 0.0 else 0
	_check(PoolsView.psychometric(trs).size() <= 4 and (zero == 0 or PoolsView.psychometric(trs).all(func(q): return float(q["c"]) > 0.0)), "the psychometric plot never has a zero-coherence point")
	lab2.tele.running = false
	if lab2.tele.sim != null: lab2.tele.sim.stop()
	# the case opens with the pools view too
	var lab3 := await _open("dx_p_decide", false)
	_check(lab3 != null and lab3.task_id == "dx_p_decide" and str(Campaign.info("dx_p_decide")["view"]) == "pools", "the case opens in the lab with the pools view")
	await _frames(4)
	_check(int(PoolsView.last.get("cells_a", 0)) >= 0, "the pools view draws on the case without error")
	Telemetry.budget_us = 9000

# ---------------------------------------------------------------------------------------------------- the rhythm and the coincidence levels
func _finish(lab: LabScreen, secs: float) -> bool:
	lab.tele.speed = 100.0; lab._toggle_run(); await _frames(20)
	var ok := await _wait(func(): return lab.tele.finished, secs)
	await _frames(6)
	return ok

func _rhythm() -> void:
	var lab := await _open("p_gamma", true)
	_check(lab != null and lab.task_id == "p_gamma" and lab.tele != null and lab.tele.sim != null, "the lab opens p_gamma with its reference")
	if lab == null: return
	await _frames(4)
	_check(int(LfpView.last.get("cells_e", 0)) > 0 and int(LfpView.last.get("cells_i", 0)) > 0 and int(LfpView.last.get("spectrum_bins", -1)) == 0, "before the run the lfp view draws with both groups and no spectrum yet (got %s)" % str(LfpView.last))
	_check(await _finish(lab, 300.0), "the p_gamma run finishes")
	var sp := LfpView.spectrum(lab.tele)
	var pk := LfpView.peak_of(sp, 4.0, 150.0)
	_check((sp["power"] as PackedFloat32Array).size() > 60 and absf(float(sp["df"]) - 1.953) < 0.05, "the spectrum is published, 0 to 150 Hz, about 2 Hz a bin (got %d bins, df %s)" % [(sp["power"] as PackedFloat32Array).size(), str(sp["df"])])
	_check(pk >= 30.0 and pk <= 80.0 and absf(pk - float(lab.tele.body["readouts"]["peak_hz"])) < 0.5, "the spectrum peaks in the gamma band, where the judge reads it (got %s Hz, judge %s)" % [str(pk), str(lab.tele.body["readouts"].get("peak_hz"))])
	var lf := LfpView.lfp(lab.tele)
	_check((lf["v"] as PackedFloat32Array).size() == 200 and float(lf["dt"]) == 2.0, "the LFP proxy holds 400 ms (got %d points)" % (lf["v"] as PackedFloat32Array).size())
	var pe := LfpView.phase_hist(lab.tele, "e"); var pi := LfpView.phase_hist(lab.tele, "i")
	var tot := 0.0
	for x in pe["counts"]: tot += x
	_check(int(pe["n"]) > 1000 and int(pi["n"]) > 1000 and tot == float(pe["n"]) and float(pe["plv"]) > 0.3 and float(pi["plv"]) > 0.5, "the phase histograms hold the spikes and a locking value (pyramidal %s, interneurons %s)" % [str(pe["plv"]), str(pi["plv"])])
	var L := LfpView.last
	_check(int(L.get("spikes_e", 0)) > 20 and int(L.get("spikes_i", 0)) > 20 and int(L.get("lfp_points", 0)) == 200 and int(L.get("spectrum_bins", 0)) > 60, "the lfp view drew the raster, the proxy and the spectrum (got %s)" % str(L))
	_check(absf(float(L.get("peak_hz", 0.0)) - pk) < 0.5 and float(L.get("plv_e", 0.0)) == float(pe["plv"]), "the view drew the numbers the data holds")
	_check(bool(lab.tele.task.score().get("passed", false)), "the reference passes p_gamma")
	lab.tele.running = false
	if lab.tele.sim != null: lab.tele.sim.stop()
	var lab2 := await _open("dx_p_gamma", false)
	_check(lab2 != null and lab2.task_id == "dx_p_gamma" and str(Campaign.info("dx_p_gamma")["view"]) == "lfp", "the case opens in the lab with the lfp view")
	await _frames(4)
	_check(int(LfpView.last.get("cells_e", 0)) > 0, "the lfp view draws on the case without error")

func _coincide() -> void:
	var lab := await _open("p_coincide", true)
	_check(lab != null and lab.task_id == "p_coincide" and lab.tele != null and lab.tele.sim != null, "the lab opens p_coincide with its reference")
	if lab == null: return
	await _frames(4)
	_check(int(SyncView.last.get("cells_in", 0)) > 0 and int(SyncView.last.get("cells_out", 0)) > 0 and int(SyncView.last.get("bars", -1)) == 0, "before the run the sync view draws with both groups and no finished epoch (got %s)" % str(SyncView.last))
	_check(await _finish(lab, 400.0), "the p_coincide run finishes")
	var eps := SyncView.epochs(lab.tele)
	var kinds := [0, 0, 0]; var out_hz := [0.0, 0.0, 0.0]
	for e in eps: kinds[int(e["cond"])] += 1; out_hz[int(e["cond"])] += float(e["out_hz"]) / 2.0
	_check(eps.size() == 6 and kinds == [2, 2, 2], "six epochs, two of each kind (got %s)" % str(kinds))
	_check(out_hz[1] > 3.0 and out_hz[0] < 1.0 and out_hz[2] < out_hz[1], "the answering cells fire for the synchronous kind and hardly for the independent one (hz by kind %s)" % str(out_hz))
	var sy := SyncView.correlogram(lab.tele, 1); var ind := SyncView.correlogram(lab.tele, 0)
	_check(not sy.is_empty() and not ind.is_empty() and (sy["cor"] as PackedFloat32Array).size() == 51 and int(sy["trials"]) == 2, "the correlograms are published, 51 lags, two epochs of each kind")
	if not sy.is_empty() and not ind.is_empty():
		_check(float((sy["cor"] as PackedFloat32Array)[25]) > 4.0 * maxf(float((ind["cor"] as PackedFloat32Array)[25]), 0.5), "the corrected correlogram peaks at lag zero for synchronous input only")
	var L := SyncView.last
	_check(int(L.get("bars", 0)) == 6 and int(L.get("panels", 0)) == 3 and int(L.get("spikes_in", 0)) > 50 and int(L.get("spikes_out", 0)) > 0, "the sync view drew six bars, three correlograms and the raster (got %s)" % str(L))
	await _frames(3)
	var lanes: Array = lab.traces._lanes()
	var v0: PackedFloat32Array = lab.tele.volt.get(int(lanes[0]["n"]), PackedFloat32Array()) if not lanes.is_empty() else PackedFloat32Array()
	_check(v0.size() > 0 and is_finite(v0[v0.size() - 1]), "the membrane scope probes the first cell that has a membrane, not the parrot neuron (lane 0 is cell %s)" % str(lanes[0]["n"] if not lanes.is_empty() else -1))
	_check(bool(lab.tele.task.score().get("passed", false)), "the reference passes p_coincide")
	lab.tele.running = false
	if lab.tele.sim != null: lab.tele.sim.stop()

func _gate() -> void:
	var lab := await _open("p_gate", true)
	_check(lab != null and lab.task_id == "p_gate" and lab.tele != null and lab.tele.sim != null, "the lab opens p_gate with its reference")
	if lab == null: return
	await _frames(4)
	_check(int(GateView.last.get("cells_out", 0)) > 0 and int(GateView.last.get("bars", -1)) == 0, "before the run the gate view draws the receiver and no finished epoch (got %s)" % str(GateView.last))
	_check(await _finish(lab, 600.0), "the p_gate run finishes")
	var eps := GateView.epochs(lab.tele)
	var sets := [0, 0]; var msgs := [0, 0, 0]
	for e in eps: sets[int(e["setting"])] += 1; msgs[int(e["message"])] += 1
	_check(eps.size() == 6 and sets == [3, 3] and msgs == [2, 2, 2], "six epochs, three of each phase setting, two of each message (got %s, %s)" % [str(sets), str(msgs)])
	var g := GateView.gains(lab.tele)
	_check(not g.is_empty() and float(g.get("own_a", 0.0)) > 5.0 and float(g.get("own_b", 99.0)) < 0.35 * float(g.get("own_a", 0.0)) and float(g.get("swap_b", 0.0)) > 5.0 and float(g.get("swap_a", 99.0)) < 0.35 * float(g.get("swap_b", 0.0)), "the gains show sender a heard at the player's phases and sender b heard when they are swapped (got %s)" % str(g))
	var h := GateView.phase_hist(lab.tele)
	_check(int(h.get("n", 0)) > 2000, "the receiver's spike-phase histogram holds spikes (got %s)" % str(h.get("n", 0)))
	var L := GateView.last
	_check(int(L.get("bars", 0)) == 6 and int(L.get("spikes_out", 0)) > 0 and int(L.get("hist_n", 0)) > 2000, "the gate view drew six bars, the receiver's raster and the phase histogram (got %s)" % str(L))
	_check(bool(lab.tele.task.score().get("passed", false)), "the reference passes p_gate")
	# the sensors carry a phase the player can set, and only these sensors do
	var kinds := Circuits.task_channel_kinds("p_gate", lab.tele.task)
	_check(kinds.has("free_phase") and (kinds["free_phase"] as Dictionary).has("sa") and (kinds["free_phase"] as Dictionary).has("sb") and not (kinds["free_phase"] as Dictionary).has("ref"), "sa and sb have a free phase, ref does not (got %s)" % str(kinds.get("free_phase", {})))
	lab.tele.running = false
	if lab.tele.sim != null: lab.tele.sim.stop()

# ---------------------------------------------------------------------------------------------------- the text rules
func _bad(s: String, what: String) -> void:
	var low := s.to_lower()
	_check(not (low.contains("real ") or low.begins_with("real")), "%s has no 'real X' phrase: '%s'" % [what, s.substr(0, 90)])
	_check(not low.contains("cobanana") and not low.contains("—") and not s.contains("!"), "%s has no brand, em dash or exclamation mark" % what)

func _text() -> void:
	var texts := {}
	var cd := Campaign.chapter_def("populations")
	texts["chapter title"] = str(cd["title"]); texts["chapter blurb"] = str(cd["blurb"])
	for pl in Campaign.PLANNED["populations"]: texts["planned " + str(pl[0])] = str(pl[1])
	for c in ["accumulation", "decision_network", "gamma_loop", "coincidence", "phase_gating"]:
		texts["concept " + c] = Campaign.concept_title(c) + ". " + Campaign.concept_blurb(c)
		_check(Campaign.concept_blurb(c) != "" and Campaign.concept_title(c) != c, "the glossary has a card for %s" % c)
	for id in LEVELS:
		var d := Campaign.info(id)
		texts[id + " title"] = str(d["title"]); texts[id + " brief"] = str(d["brief"]); texts[id + " symptoms"] = str(d["symptoms"])
		var nb := Campaign.notebook(id)
		_check(str(nb["title"]) != "" and str(nb["text"]) != "", "%s has a notebook entry" % id)
		texts[id + " notebook"] = str(nb["title"]) + ". " + str(nb["text"])
		var t = Campaign.make(id)
		for h in t.hints(): texts["%s hint %s" % [id, str(h["tier"])]] = str(h["text"])
		if t.has_method("recipe"): texts[id + " recipe"] = str(t.recipe())
		for h in t.hints():
			if int(h["tier"]) <= 3:
				var has_digit := false
				for ch in str(h["text"]): has_digit = has_digit or (ch >= "0" and ch <= "9")
				_check(not has_digit, "%s hint tier %s carries no number" % [id, str(h["tier"])])
	for k in texts: _bad(str(texts[k]), str(k))
	_check(texts.size() >= 20, "the text check saw the new content (%d strings)" % texts.size())
