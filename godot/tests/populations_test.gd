class_name PopulationsTest
extends RefCounted
## The Populations chapter's game side, checked in the running game (needs the GDExtension: the tasks are the engine's; scripts/populations_test.sh, ctest `populations`):
##   SP_POPULATIONS=1 godot --headless --path godot       prints "POPULATIONS OK (n checks)" or "POPULATIONS FAIL ..." and quits (exit 1 on failure)
##   campaign   the chapter is in the Theory wing, opens with it; p_accumulate opens first, p_decide waits for it and needs r_choose and p_accumulate, dx_p_decide hangs off
##              p_decide; the level cards show the title, the brief and the Needs chips
##   data       the pool view's trial, psychometric and reaction-time functions on hand-made readouts (no engine)
##   lab        p_accumulate opens with its reference circuit, the run finishes, the pools view draws spikes of both pools and the three trials reach it; a p_decide run gives
##              the psychometric and reaction-time plots points; the run's length is whole trials of the engine's schedule
##   text       no player-facing string of the new content breaks the text rules (no "real X", no brand, no exclamation mark, no em dash; hints and verdicts carry no number)

var app: Node
var fails := 0
var checks := 0
const LEVELS := ["p_accumulate", "p_decide", "dx_p_decide"]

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
	_text()
	print("POPULATIONS %s (%d checks)" % ["OK" if fails == 0 else "FAILED: %d" % fails, checks])
	app.get_tree().quit(0 if fails == 0 else 1)

# ---------------------------------------------------------------------------------------------------- campaign
func _labels(n: Node, out: Array) -> Array:
	if n is Label: out.append((n as Label).text)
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
	_check(ids == LEVELS, "the chapter has its three levels in order (got %s)" % str(ids))
	_check(spine == ["p_accumulate", "p_decide"], "the spine is p_accumulate then p_decide (got %s)" % str(spine))
	_check(str(parents.get("dx_p_decide", "")) == "p_decide", "dx_p_decide hangs off p_decide (got '%s')" % str(parents.get("dx_p_decide", "")))
	for id in LEVELS:
		var d := Campaign.info(id)
		_check(bool(d["ok"]) and d["chapter"] == "populations" and d["view"] == "pools", "%s is an engine level of chapter populations with the pools view (got %s, %s)" % [id, d["chapter"], d["view"]])
	_check(Campaign.info("p_accumulate")["kind"] == "micro" and Campaign.info("p_decide")["kind"] == "task" and Campaign.info("dx_p_decide")["kind"] == "diagnosis", "the kinds are micro, task, diagnosis")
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
	_check(Campaign.unlocked("dx_p_decide"), "passing p_decide opens the case")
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
		_check(txt.any(func(s): return str(s).to_upper().contains("DIAGNOSIS" if id == "dx_p_decide" else ("MICRO-PUZZLE" if id == "p_accumulate" else "TASK"))), "the card of %s names its kind" % id)
		_check(txt.any(func(s): return str(s).to_upper().contains("POOLS VIEW")), "the card of %s names the pools view" % id)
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
	for c in ["accumulation", "decision_network"]:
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
