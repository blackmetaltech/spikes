class_name Play2Test
extends RefCounted
## The second round of bugs the owner found while playing, checked in the running game (needs the GDExtension; scripts/play2_test.sh, ctest `play2`):
##   SP_PLAY2=1 godot --headless --path godot            prints "PLAY2 OK (n checks)" or "PLAY2 FAIL ..." and quits (exit 1 on failure)
##   bench   the lab's bars never change the size of the bench: its rectangle is the same before and after a selection, an add, a link, a run, a hint, a banner,
##           a pass (the buttons that appear) and the brief; the zoom and the pan are the player's: a click, a selection, an edit, an add, a run leave them alone
##   enter   Enter, typed by a real key event in every number field of the inspector (neuron, axon, sensor, motor), applies the value and the game stays in
##           the lab with the same selection (it used to go back to the lobby: the first Enter switched the gamepad navigation on, which put the focus on Back)
##   scopes  after a whole run the first spike and the first voltage sample are still on the raster and the trace (they show 0 to now and never scroll)
##   gone    no "What is real" screen, button or route; no "never punished" text

var app: Node
var vp: Viewport
var fails := 0
var checks := 0

static func run(app_: Node) -> void:
	var t := Play2Test.new()
	await t._run(app_)

func _check(ok: bool, msg: String) -> void:
	checks += 1
	if not ok: fails += 1; printerr("PLAY2 FAIL: ", msg)

func _frames(n := 2) -> void:
	for i in n: await app.get_tree().process_frame

func _wait(cond: Callable, secs: float) -> bool:
	var t0 := Time.get_ticks_msec()
	while Time.get_ticks_msec() - t0 < secs * 1000.0:
		if cond.call(): return true
		await _frames(1)
	return cond.call()

func _lab() -> LabScreen: return app.screen as LabScreen

func _open(task: String, reference := false) -> void:
	app.cur = ""; app.origin = {}; app.lab_keep = {}; app.lab_reference = false
	Progress._best = {}; Progress._loaded = true; Progress._mode = "standard"
	LabScreen._fails = {}; LabScreen._hint_tier = {}; LabScreen._ref_loaded = {}; LabScreen._fail_fp = {}
	OS.set_environment("SP_UNLOCK_ALL", "1")
	app.tutorial.reset_for_test(); Tutorial.test_world("seen")
	LabUnlocks.refresh(); Campaign.refresh()
	app.show_screen("title", false, true); await _frames(2)
	app.open_lab(task, reference); await _frames(6)
	await _settle()

func _settle() -> void:
	await _wait(func(): return _lab().editor._pending < 0.0 and _lab()._dirty < 0.0, 5.0)
	await _frames(8)

func _run(app_: Node) -> void:
	app = app_; vp = app.get_viewport()
	OS.set_environment("SP_NOAUTOSAVE", "1"); Settings.no_save = true; Kit.instant = true; Engine.max_fps = 0
	app.get_window().size = Vector2i(1920, 1080); await _frames(3)
	Settings.layout = "desktop"; app.relayout(); await _frames(2)
	await _bench_and_view()
	await _enter_keeps_the_lab()
	await _scopes_show_the_whole_run()
	await _gone()
	print("PLAY2 %s (%d checks)" % ["OK" if fails == 0 else "FAILED: %d" % fails, checks])
	app.get_tree().quit(0 if fails == 0 else 1)

# ---------------------------------------------------------------------------------------------------- bench size, zoom, pan
func _rect(lab: LabScreen) -> Rect2: return lab.editor.get_global_rect()

func _bench_and_view() -> void:
	await _open("m_excitation")
	var lab := _lab(); var ed := lab.editor
	var base := _rect(lab)
	print("PLAY2 info: base bar %s palette %s inspector %s" % [str(lab.layout.bar.size), str(lab.layout.palette_row.size), str(lab.inspector.size)])
	_check(base.size.x > 300.0 and base.size.y > 200.0, "the bench has a size (%s)" % str(base))
	# the player zooms out and pans: that view must survive everything below
	ed.zoom_at(ed.size * 0.5, 0.6); ed.pan_by(Vector2(23, 11)); await _frames(2)
	var sc := ed.view_scale; var off := ed.view_off
	var kids := func() -> String:
		var o := ""
		for c in lab.layout.palette_row.get_children(): o += "[%s %s min %s] " % [(c as Control).name, str((c as Control).size), str((c as Control).get_combined_minimum_size())]
		return o + "row min " + str(lab.layout.palette_row.custom_minimum_size)
	print("PLAY2 info: palette at base: ", kids.call())
	var step := func(what: String) -> void:
		await _frames(10); await _settle()
		_check(_rect(lab) == base, "%s: the bench keeps its rectangle (%s, was %s; bar %s palette %s inspector %s)" % [what, str(_rect(lab)), str(base), str(lab.layout.bar.size), str(lab.layout.palette_row.size), str(lab.inspector.size)])
		_check(is_equal_approx(ed.view_scale, sc) and ed.view_off.distance_to(off) < 0.01, "%s: the zoom and the pan are unchanged (%.3f %s, was %.3f %s)" % [what, ed.view_scale, str(ed.view_off), sc, str(off)])
	lab._add_neuron("E"); await step.call("an add")
	lab._add_neuron("E"); await step.call("a second add")
	var ids := []
	for p in lab.circuit["populations"]: ids.append(str(p["id"]))
	ed._make_link({"t": "in", "name": "tap"}, {"t": "pop", "id": ids[0]}); ed._make_link({"t": "pop", "id": ids[0]}, {"t": "pop", "id": ids[1]})
	ed._make_link({"t": "pop", "id": ids[0]}, {"t": "out", "name": "source"}); ed._make_link({"t": "pop", "id": ids[1]}, {"t": "out", "name": "echo"})
	await step.call("a link")
	for sel in [{"t": "pop", "id": ids[0]}, {"t": "proj", "i": 0}, {"t": "in", "name": "tap"}, {"t": "out", "name": "echo"}, {}]:
		ed.select(sel); await step.call("selecting %s" % str(sel))
	# a click on a group with the mouse
	var g := ed._geo(); var at: Vector2 = ed._g2s(g["pops"][0]["c"]); ed._press(at); ed._release(at); await step.call("a click on a group")
	# a value typed into the inspector and applied
	ed.select({"t": "proj", "i": 0}); await _frames(4)
	Circuits.set_proj_delay(lab.circuit["projections"][0], 4.3); lab._on_structure(); await step.call("a changed delay")
	# the brief, the hint card, the banner
	lab.layout.show_brief(); await step.call("the brief")
	lab.layout.show_brief(); await _frames(4)
	if lab.play.hint_btn != null: lab.play.hint_toggle(); await step.call("the hint card")
	if lab.play.hint_btn != null: lab.play.hint_toggle(); await _frames(4)
	lab._banner_raw("The engine rejected the circuit: a long message that needs a second line when the window is narrow. " + "More words. ".repeat(12)); await step.call("a long banner")
	lab.banner.visible = false; await step.call("the banner going away")
	# a run, and what a pass does to the bar (the Test x5 button appears)
	lab.tele.speed = 50.0; lab._toggle_run(); await _frames(30)
	await _wait(func(): return lab.tele.finished, 120.0); await step.call("a run")
	Progress._best["m_excitation"] = {"value": 100.0, "passed": true, "stars": 1, "modes": {"standard": {"value": 100.0, "passed": true, "stars": 1}}}
	lab.layout.refresh_bar(); await _frames(10)
	print("PLAY2 info: palette after the pass: ", kids.call())
	await step.call("a pass opening the Test button")
	# the explicit Fit changes the view; nothing else does
	ed.fit(); await _frames(4); ed._geo()
	_check(not (is_equal_approx(ed.view_scale, sc) and ed.view_off.distance_to(off) < 0.01), "Fit fits again")

# ---------------------------------------------------------------------------------------------------- Enter in a value field
func _key(code: Key) -> void:
	for down in [true, false]:
		var k := InputEventKey.new(); k.keycode = code; k.physical_keycode = code; k.pressed = down
		vp.push_input(k)
		await _frames(1)
	await _frames(3)

func _fields(lab: LabScreen) -> Array: return lab.inspector.find_children("*", "LineEdit", true, false)

func _enter_keeps_the_lab() -> void:
	await _open("m_excitation")
	var lab := _lab(); var ed := lab.editor
	lab._add_neuron("E"); lab._add_neuron("E"); await _settle()
	var ids := []
	for p in lab.circuit["populations"]: ids.append(str(p["id"]))
	ed._make_link({"t": "in", "name": "tap"}, {"t": "pop", "id": ids[0]}); ed._make_link({"t": "pop", "id": ids[0]}, {"t": "pop", "id": ids[1]})
	ed._make_link({"t": "pop", "id": ids[1]}, {"t": "out", "name": "echo"}); await _settle()
	var tried := 0
	lab._adv_open = true   # the neuron's advanced parameters are fields too
	for sel in [{"t": "proj", "i": 0}, {"t": "pop", "id": ids[0]}, {"t": "in", "name": "tap"}, {"t": "out", "name": "echo"}]:
		ed.select(sel); await _settle()
		var n := _fields(lab).size()
		print("PLAY2 info: %s has %d value fields" % [str(sel), n])
		for i in n:
			var f: Array = _fields(lab)
			if i >= f.size(): break
			var le: LineEdit = f[i]
			le.grab_focus(); await _frames(2)
			var shown := le.text
			_check(le.has_focus(), "the field %d of %s takes the focus" % [i, str(sel)])
			le.text = shown if i % 2 == 0 else str(snappedf(shown.to_float() + 0.3, 0.1))   # applied unchanged, and with a new value
			await _key(KEY_ENTER)
			tried += 1
			_check(app.cur == "lab" and is_instance_valid(lab) and app.screen == lab, "Enter in field %d of %s keeps the game in the lab (now on '%s')" % [i, str(sel), app.cur])
			_check(ed.sel == sel or ed.sel.get("t", "") == sel.get("t", "x"), "Enter in field %d of %s keeps the selection (%s)" % [i, str(sel), str(ed.sel)])
			_check(not Kit.pad_mode, "Enter does not switch the gamepad navigation on")
			if app.cur != "lab": return
			if ed.sel != sel: ed.select(sel); await _settle()
	_check(tried >= 6, "Enter was tried in %d value fields" % tried)

# ---------------------------------------------------------------------------------------------------- the scopes show the whole run
func _scopes_show_the_whole_run() -> void:
	await _open("m_excitation", true)
	var lab := _lab(); var tele := lab.tele
	tele.speed = 50.0; lab._toggle_run(); await _frames(10)
	await _wait(func(): return tele.finished, 180.0); await _frames(6)
	var r := lab.raster
	r.bands(); var cols := r.spike_columns(true)
	_check(tele.sp_t.size() > 0, "the run produced spikes")
	if tele.sp_t.size() == 0: return
	var id := int(tele.sp_n[0]); var t0 := float(tele.sp_t[0]); var pl := r._plot(); var span := r.span_ms()
	_check(span >= tele.t_ms - 50.0, "the time axis runs to now (%.0f of %.0f ms)" % [span, tele.t_ms])
	_check(cols.has(id), "the first spiking cell has a row")
	if cols.has(id):
		var a: PackedFloat32Array = cols[id]; var c := int(pl.size.x * t0 / span); var near := 0.0
		for k in range(maxi(c - 2, 0), mini(c + 3, a.size())): near += a[k]
		_check(near > 0.0, "the first spike (at %.0f ms) is still drawn after the whole run (column %d of %d)" % [t0, c, a.size()])
		var tot := 0.0
		for v in a: tot += v
		var mine := 0
		for j in tele.sp_t.size():
			if int(tele.sp_n[j]) == id: mine += 1
		_check(int(tot) == mine, "every spike of that cell is on the raster (%d of %d)" % [int(tot), mine])
	var tr := lab.traces
	_check(not tele.watched.is_empty(), "a cell is watched")
	if not tele.watched.is_empty():
		var w := int(tele.watched[0]); var tw := tr.span_ms()
		var lo := tr._bins.columns(w, 600, tw, 1); var any_first := false
		for k in range(0, 6): any_first = any_first or is_finite(lo[k])
		_check(any_first, "the first voltage samples are still on the trace after the whole run")
		_check(tr._bins.bin_ms * float(tr._bins.used) >= tele.t_ms - 20.0, "the trace holds the run up to now (%.0f ms)" % (tr._bins.bin_ms * float(tr._bins.used)))

# ---------------------------------------------------------------------------------------------------- what was removed
func _text_of(n: Node, out: Array) -> void:
	if n is Button: out.append((n as Button).text)
	elif n is Label: out.append((n as Label).text)
	for c in n.get_children(): _text_of(c, out)

func _scan(dir: String, hits: Array) -> void:
	var d := DirAccess.open(dir)
	if d == null: return
	for f in d.get_files():
		if f.ends_with(".gd"):
			var t := FileAccess.get_file_as_string(dir.path_join(f)).to_lower()
			for bad in ["never punished", "not punished", "what is real"]:
				if t.contains(bad) and not dir.ends_with("tests"): hits.append("%s has '%s'" % [dir.path_join(f), bad])
	for sub in d.get_directories(): _scan(dir.path_join(sub), hits)

func _gone() -> void:
	_check(not app.SCREENS.has("real"), "there is no 'real' screen route")
	_check(not FileAccess.file_exists("res://ui/screens/real.gd"), "the screen's script is gone")
	_check(not app.has_method("open_real"), "there is no open_real")
	for s in ["title", "credits", "notebook"]:
		app.show_screen(s, false, true); await _frames(4)
		var texts := []; _text_of(app.screen, texts)
		for t in texts: _check(not str(t).to_lower().contains("what is real"), "%s shows no 'What is real' (%s)" % [s, str(t)])
	var hits := []; _scan("res://ui", hits); _scan("res://game", hits); _scan("res://main.gd".get_base_dir(), hits)
	_check(hits.is_empty(), "no banned text in the game's scripts: %s" % str(hits))
