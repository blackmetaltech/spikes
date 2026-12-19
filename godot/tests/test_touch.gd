extends SceneTree
## Touch on a phone, without the GDExtension (scripts/touch-test.sh; docs/TOUCH.md): the bench (ui/editor_view.gd), the list scroller (game/touch_scroll.gd),
## the safe-area guard (game/safe.gd) and the introduction (ui/intro.gd). Real InputEventScreenTouch / InputEventScreenDrag events go in through
## Input.parse_input_event, so the engine makes its mouse copy of the first finger and the GUI routes every event as on a phone, in a phone window in landscape
## (2400x1080, the game's orientation) and upright (1080x2400, to see that nothing depends on the shape), at the phone layout's own content scale.
## It does not start the game: no lab screen, no simulation, no NEST. It proves the input code, not where the lab's panels are or what a real finger does.
##   godot --headless --path godot -s tests/test_touch.gd      prints "TOUCH OK (n checks)" or "TOUCH FAIL: ..." lines (exit 1)
##   TOUCH_SHOTS=<prefix> under a display: a picture of the bench with the wire handle and of each introduction page
var checks := 0
var fails := 0
func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok: fails += 1; print("TOUCH FAIL [%s]: %s" % [_mode, what])
func frames(n: int) -> void:
	for i in n: await process_frame

var _mode := ""
var scale := 1.0   # window pixels in one logical pixel

# ---- injection: positions are logical px (what a Control sees); the engine gets window px -----------------------------------------------------------
func finger(idx: int, p: Vector2, down: bool) -> void:
	var t := InputEventScreenTouch.new(); t.index = idx; t.position = p * scale; t.pressed = down
	Input.parse_input_event(t); Input.flush_buffered_events()
func slide(idx: int, a: Vector2, b: Vector2, steps := 8) -> void:
	var prev := a
	for i in range(1, steps + 1):
		var p := a.lerp(b, float(i) / steps)
		var d := InputEventScreenDrag.new(); d.index = idx; d.position = p * scale; d.relative = (p - prev) * scale
		Input.parse_input_event(d); Input.flush_buffered_events(); prev = p
## Two fingers moving together, reported one at a time as the engine does.
func slide2(a0: Vector2, a1: Vector2, b0: Vector2, b1: Vector2, steps := 10) -> void:
	var pa := a0; var pb := b0
	for i in range(1, steps + 1):
		var u := float(i) / steps
		var qa := a0.lerp(a1, u); var qb := b0.lerp(b1, u)
		var d := InputEventScreenDrag.new(); d.index = 0; d.position = qa * scale; d.relative = (qa - pa) * scale; Input.parse_input_event(d)
		var e := InputEventScreenDrag.new(); e.index = 1; e.position = qb * scale; e.relative = (qb - pb) * scale; Input.parse_input_event(e)
		Input.flush_buffered_events(); pa = qa; pb = qb
func tap(p: Vector2) -> void:
	finger(0, p, true); finger(0, p, false)
func mouse_btn(p: Vector2, down: bool) -> void:
	var b := InputEventMouseButton.new(); b.button_index = MOUSE_BUTTON_LEFT; b.pressed = down; b.position = p * scale; b.global_position = b.position; b.button_mask = MOUSE_BUTTON_MASK_LEFT if down else 0
	Input.parse_input_event(b); Input.flush_buffered_events()

func window(px: Vector2i) -> void:
	root.content_scale_mode = Window.CONTENT_SCALE_MODE_CANVAS_ITEMS; root.content_scale_aspect = Window.CONTENT_SCALE_ASPECT_EXPAND
	root.content_scale_size = Vector2i(1920, 1080)
	for i in 4:   # (the headless display resets the first size it is given)
		await frames(2)
		if root.size == px: break
		root.size = px
	await frames(2)
	Layout.kind = "phone"; Layout.portrait = px.y > px.x
	root.content_scale_factor = Settings.effective_ui_scale(root)   # as main.gd does (the phone layout: 480 logical px on the short side)
	Layout.kind = "phone"
	await frames(2)
	scale = float(root.size.y) / root.get_visible_rect().size.y
	SpGesture.dp_override = 2.625 / scale   # a 420 dpi phone, whatever this machine's screen says
	Kit.vh = root.get_visible_rect().size.y; Kit.ppl = Layout.text_scale(root)

func _initialize() -> void:
	Settings.no_save = false; Kit.instant = true
	OS.set_environment("SP_LAYOUT", "phone")   # the phone layout whatever the window (Layout.detect)
	print("TOUCH kit=%s mobile=%s" % [str(Platform.bm() != null), str(Platform.mobile())])
	SpGesture.dp_override = 1.0
	_gesture_unit(); _safe_unit(); _intro_words()
	for m in [["landscape", Vector2i(2400, 1080)], ["upright", Vector2i(1080, 2400)]]:
		_mode = m[0]
		await window(m[1])
		var vr := root.get_visible_rect().size
		print("TOUCH %s: window %s, logical %s, %.2f px per logical px, 48 dp = %.1f logical px" % [_mode, str(root.size), str(vr.round()), scale, SpGesture.dp(48.0)])
		check(absf(vr.x * scale - float(root.size.x)) < 2.0 and absf(minf(vr.x, vr.y) - 480.0) < 1.0, "the phone layout shows 480 logical px on the short side (%s)" % str(vr))
		await _bench(); await _scroll(); await _safe_watch(); await _intro()
	print("TOUCH %s (%d checks)" % ["OK" if fails == 0 else "FAILED: %d" % fails, checks])
	quit(0 if fails == 0 else 1)

# ---------------------------------------------------------------------------------------------------- the gesture state machine, by itself
func _gesture_unit() -> void:
	_mode = "gesture"
	var g := SpGesture.new(); var log: Array = []
	g.tapped.connect(func(p): log.append("tap"))
	g.dragged.connect(func(r, p): log.append("drag"))
	g.pinched.connect(func(f, c, pan): log.append("pinch"))
	g.finished.connect(func(): log.append("end"))
	g.press(0, Vector2(100, 100)); g.move(0, Vector2(104, 103)); g.release(0, Vector2(104, 103))
	check(log == ["tap", "end"], "a finger that stays inside the slop is a tap (%s)" % str(log))
	log.clear(); g.press(0, Vector2(100, 100)); g.move(0, Vector2(120, 100)); g.move(0, Vector2(140, 100)); g.release(0, Vector2(140, 100))
	check(log == ["drag", "drag", "end"], "past the slop it is a drag and never a tap (%s)" % str(log))
	log.clear(); g.press(0, Vector2(100, 100)); g.press(1, Vector2(200, 100))
	g.move(0, Vector2(80, 100)); g.move(1, Vector2(220, 100)); g.move(0, Vector2(60, 100)); g.move(1, Vector2(240, 100))
	check(g.lock == "zoom" and log.has("pinch") and not log.has("drag"), "two fingers moving apart are a zoom (%s)" % str(log))
	log.clear(); g.release(1, Vector2(240, 100)); g.move(0, Vector2(62, 101)); g.release(0, Vector2(62, 101))
	check(log == ["end"], "the finger that stays down after a pinch neither taps nor nudges (%s)" % str(log))
	log.clear(); g.press(0, Vector2(100, 100)); g.cancel()
	check(log == ["end"] and g.count() == 0, "a cancelled touch leaves no finger behind")

# ---------------------------------------------------------------------------------------------------- the safe-area arithmetic
func _safe_unit() -> void:
	_mode = "safe"
	var win := Vector2(2400, 1080); var view := Vector2(1066.7, 480.0); var k := win.x / view.x
	var corner := Vector4(10, 0, 10, 4)
	check(SpSafe.margins(win, view, Rect2(0, 0, 0, 0), corner) == corner, "an empty rectangle (the first frames) gives the corner minimum, not a huge inset")
	check(SpSafe.margins(win, view, Rect2(0, 96, 1080, 2208), corner) == corner, "the other orientation's rectangle (the phone is turning) is not used")
	check(SpSafe.margins(win, view, Rect2(-300, 0, 2400, 1080), corner) == corner, "a rectangle that starts off the window is not used")
	check(SpSafe.margins(win, view, Rect2(1500, 0, 900, 1080), corner) == corner, "an inset of more than 30% of a side is not used")
	var m := SpSafe.margins(win, view, Rect2(132, 0, 2400 - 132, 1080 - 48), corner)
	check(absf(m.x - 132.0 / k) < 0.01 and m.z == 10.0 and absf(m.w - 48.0 / k) < 0.01 and m.y == 0.0, "a notch on the left and a gesture bar, in interface pixels (%s)" % str(m))
	var t := SpSafe.margins(win, view, Rect2(0, 0, 2400 - 132, 1080), corner)
	check(absf(t.z - 132.0 / k) < 0.01 and t.x == 10.0, "the phone turned over: the notch is on the right (%s)" % str(t))
	for r in [Rect2(0, 0, 0, 0), Rect2(132, 0, 2268, 1032), Rect2(0, 96, 1080, 2208), Rect2(9999, 9999, 10, 10), Rect2(-50, -50, 5000, 5000)]:
		var v := SpSafe.margins(win, view, r, corner); var okv := true
		for i in 4:
			if v[i] < 0.0 or v[i] > (view.x if i % 2 == 0 else view.y) * SpSafe.MAX_FRAC + 0.01: okv = false
		check(okv, "no rectangle gives a negative inset or one over 30%% of a side (%s -> %s)" % [str(r), str(v)])

func _intro_words() -> void:
	_mode = "intro words"
	for touch in [true, false]:
		var pages := Intro.pages(touch); var all := ""
		check(pages.size() >= 4 and pages.size() <= 6, "the introduction is a handful of pages")
		for p in pages:
			var n := str(p[1]).split(" ", false).size(); all += str(p[1]).to_lower() + " "
			check(n <= Intro.MAX_WORDS, "no page over %d words (“%s”: %d)" % [Intro.MAX_WORDS, str(p[0]), n])
		for w in ["neuron", "spike", "nest", "sensor", "motor", "run", "check"]: check(all.contains(w), "the introduction says what a %s is" % w)
		check(all.contains("pinch") == touch and all.contains("wheel") != touch, "how to work the bench is told for the device in hand")

# ---------------------------------------------------------------------------------------------------- the bench
var ed: CircuitEditor
var hud: PanelContainer
var circ: Dictionary
var ids: Array = []
var sel_n := 0
var struct_n := 0

func _build_bench() -> void:
	var vr := root.get_visible_rect().size
	var stage := Control.new(); stage.name = "Stage"; stage.set_anchors_preset(Control.PRESET_FULL_RECT); stage.theme = Kit.make_theme(); root.add_child(stage)
	ed = CircuitEditor.new(); ed.name = "Bench"; stage.add_child(ed)
	hud = PanelContainer.new(); hud.name = "Hud"; hud.mouse_filter = Control.MOUSE_FILTER_STOP; stage.add_child(hud)   # the inspector's place: a bare panel
	if vr.x > vr.y:
		ed.position = Vector2(0, 40); ed.size = Vector2(vr.x * 0.68, vr.y - 40.0)
		hud.position = Vector2(vr.x * 0.68, 0); hud.size = Vector2(vr.x * 0.32, vr.y)
	else:
		ed.position = Vector2(0, 40); ed.size = Vector2(vr.x, vr.y * 0.55)
		hud.position = Vector2(0, 40.0 + vr.y * 0.55); hud.size = Vector2(vr.x, vr.y * 0.45 - 40.0)
	circ = Circuits.empty("touch test")
	circ["inputs"].append({"name": "touch", "kind": "poisson", "targets": [], "weight": 300, "value": 0})
	circ["outputs"].append({"name": "withdraw", "kind": "rate", "neurons": []})
	ids = [Circuits.add_neuron(circ, "iaf_psc_alpha", 0, Vector2(260, 160), "E"), Circuits.add_neuron(circ, "iaf_psc_alpha", 0, Vector2(520, 330), "E")]
	ed.structure_changed.connect(ed.edit_pending)
	ed.structure_changed.connect(func(): struct_n += 1)
	ed.selection_changed.connect(func(_s): sel_n += 1)
	ed.set_circuit(circ, null); ed._geo()

func gp(local: Vector2) -> Vector2: return ed.global_position + local
func cell(i: int) -> Vector2: return ed.pop_rect_by_id(str(ids[i])).get_center()
func model_at(local: Vector2) -> Vector2: return (local - ed.view_off) / ed.view_scale
func pos_of(i: int) -> Vector2:
	var q: Array = circ["populations"][Circuits.pop_index(circ, str(ids[i]))]["pos"][0]
	return Vector2(float(q[0]), float(q[1]))
## A point of the bench with nothing in a finger's reach, as near `want` (0..1 of the bench) as there is one.
func empty_at(want: Vector2) -> Vector2:
	var best := Vector2.INF; var bd := INF
	ed._in_finger = true
	for ix in range(1, 16):
		for iy in range(1, 12):
			var p := Vector2(ed.size.x * ix / 16.0, ed.size.y * iy / 12.0)
			if not ed._hit(p).is_empty() or ed._zoom_rect().grow(20.0).has_point(p) or ed._handle_hit(p): continue
			var d := p.distance_to(ed.size * want)
			if d < bd: bd = d; best = p
	ed._in_finger = false
	return best
func settle() -> void:
	ed._zoom_ms = -100000; ed._tap_ms = -100000; ed._geo()
	await frames(1)

func _bench() -> void:
	_build_bench(); await frames(3); await settle()
	var json0 := Circuits.to_json(circ)
	check(ed._gest != null and ed._gest.count() == 0, "the bench starts with no finger on it")

	# --- one tap is one tap
	sel_n = 0
	var c0 := cell(0)
	tap(gp(c0)); await settle()
	check(str(ed.sel.get("id", "")) == str(ids[0]), "a tap on a cell selects it")
	check(sel_n == 1, "a tap selects once: the mouse copy of the finger is not read as a second press (%d)" % sel_n)
	check(Circuits.to_json(circ) == json0 and not ed.can_undo(), "a tap changes nothing in the circuit")
	check(ed._drag.is_empty() and ed._gest.count() == 0, "nothing is left held after a tap")

	# --- a tap that wobbles is still a tap: the cell does not creep
	finger(0, gp(c0), true); slide(0, gp(c0), gp(c0 + Vector2(4, 3)), 3); finger(0, gp(c0 + Vector2(4, 3)), false); await settle()
	check(Circuits.to_json(circ) == json0 and not ed.can_undo(), "a finger that wobbles inside the slop moves no cell and leaves no undo step")

	# --- a tap on a cell's rim selects; it wires nothing
	ed._in_finger = true
	var rim := Vector2.INF
	for dx in range(0, 60):   # (on the left: the wire handle of the selected cell is on its right)
		var hh := ed._hit(c0 - Vector2(dx, 0))
		if not hh.is_empty() and str(hh.get("t", "")) == "pop" and bool(hh.get("rim", false)): rim = c0 - Vector2(dx, 0); break
	ed._in_finger = false
	check(rim != Vector2.INF, "a finger finds the cell's rim")
	if rim != Vector2.INF:
		tap(gp(rim)); await settle()
		check((circ["projections"] as Array).is_empty() and ed._connect_from.is_empty(), "a tap on a rim does not wire the cell to itself")

	# --- the reach of a finger: a cell is a 48 dp target however small it is drawn
	var off := Vector2(SpGesture.dp(20.0), 0.0)
	tap(gp(empty_at(Vector2(0.5, 0.9)))); await settle()
	check(ed.sel.is_empty(), "a tap on the empty bench clears the selection")
	tap(gp(cell(1) + off)); await settle()
	check(str(ed.sel.get("id", "")) == str(ids[1]), "a tap 20 dp from a cell's centre is that cell")

	# --- one finger on a cell moves the cell, not the view
	var sc := ed.view_scale; var vo := ed.view_off; var p0 := pos_of(0); var before := Circuits.to_json(circ)
	var a := cell(1); var other := cell(0); var by := (a - other).normalized() * 64.0; var b := a + by   # away from the other cell
	finger(0, gp(a), true); slide(0, gp(a), gp(b)); finger(0, gp(b), false); await settle()
	check(is_equal_approx(ed.view_scale, sc) and ed.view_off.distance_to(vo) < 0.01, "dragging a cell does not move or zoom the view")
	check(cell(1).distance_to(b) < 4.0, "the cell goes where the finger goes, the slop included (%s, finger at %s)" % [str(cell(1)), str(b)])
	check(cell(0).distance_to(other) < 1.0, "the other cell stays where it is drawn")
	check(ed.undo_depth() == 1, "the move is one undo step (%d)" % ed.undo_depth())
	ed.undo(); ed.commit_now(); await settle()
	check(Circuits.to_json(circ) == before and ed.undo_depth() == 0, "one undo takes the whole move back")
	p0 = pos_of(0)

	# --- one finger on the empty bench slides the view; the bench stays under the finger; it goes on across a panel
	var e0 := empty_at(Vector2(0.5, 0.85))
	check(e0 != Vector2.INF, "the test found an empty place")
	var m0 := model_at(e0); json0 = Circuits.to_json(circ)
	var e1 := e0 + Vector2(-90, -60)
	finger(0, gp(e0), true); slide(0, gp(e0), gp(e1)); await settle()
	check(model_at(e1).distance_to(m0) * ed.view_scale < 1.5, "the point under the finger stays under it (%s px off)" % str(model_at(e1).distance_to(m0) * ed.view_scale))
	check(is_equal_approx(ed.view_scale, sc), "a slide does not zoom")
	var over := hud.get_global_rect().get_center() - ed.global_position   # across the inspector's panel
	slide(0, gp(e1), gp(over), 12); await settle()
	check(model_at(over).distance_to(m0) * ed.view_scale < 1.5, "the slide does not stop where the finger crosses a panel")
	finger(0, gp(over), false); await settle()
	check(Circuits.to_json(circ) == json0 and ed._gest.count() == 0, "a slide changes nothing in the circuit")
	ed.fit(); await settle(); sc = ed.view_scale; vo = ed.view_off
	var fit_sc := sc

	# --- two fingers: zoom about the point between them
	var mid := ed.size * 0.5
	ed.zoom_at(mid, 0.4); await settle(); sc = ed.view_scale   # (room to zoom in: the fit may already be near the largest zoom)
	var mm := model_at(mid); var spread := Vector2(60, 0)
	json0 = Circuits.to_json(circ)
	finger(0, gp(mid - spread), true); finger(1, gp(mid + spread), true)
	slide2(gp(mid - spread), gp(mid - spread * 2.0), gp(mid + spread), gp(mid + spread * 2.0)); await settle()
	check(absf(ed.view_scale / sc - 2.0) < 0.08, "fingers twice as far apart: the bench twice as large (x%.2f)" % (ed.view_scale / sc))
	check(model_at(mid).distance_to(mm) * ed.view_scale < 3.0, "the point between the fingers stays there (%.1f px off)" % (model_at(mid).distance_to(mm) * ed.view_scale))
	# ... and carry the bench with them
	var z := ed.view_scale; var shift := Vector2(50, -36)
	slide2(gp(mid - spread * 2.0), gp(mid - spread * 2.0 + shift), gp(mid + spread * 2.0), gp(mid + spread * 2.0 + shift)); await settle()
	check(absf(ed.view_scale / z - 1.0) < 0.01, "two fingers moving together do not zoom (x%.3f)" % (ed.view_scale / z))
	check(model_at(mid + shift).distance_to(mm) * ed.view_scale < 3.0, "two fingers moving together carry the bench (%.1f px off)" % (model_at(mid + shift).distance_to(mm) * ed.view_scale))
	# one lifts: the other neither taps nor nudges
	var vo2 := ed.view_off
	finger(1, gp(mid + spread * 2.0 + shift), false)
	slide(0, gp(mid - spread * 2.0 + shift), gp(mid - spread * 2.0 + shift + Vector2(3, 2)), 2); finger(0, gp(mid - spread * 2.0 + shift + Vector2(3, 2)), false); await settle()
	check(ed.view_off.distance_to(vo2) < 0.01, "lifting the fingers one after the other does not nudge the view")
	check(Circuits.to_json(circ) == json0, "a pinch changes nothing in the circuit")
	check(ed._gest.count() == 0 and ed._drag.is_empty(), "no finger is left after the pinch")

	# --- a double tap on the empty bench shows the whole circuit again
	var et := empty_at(Vector2(0.5, 0.85))
	if et == Vector2.INF: et = empty_at(Vector2(0.5, 0.5))
	check(et != Vector2.INF and ed._view_user, "the view is the player's own after a pinch")
	if et != Vector2.INF:
		tap(gp(et)); tap(gp(et)); ed._zoom_ms = -100000; ed._geo(); await frames(1)
		check(not ed._view_user and absf(ed.view_scale - fit_sc) < 0.001 and ed.view_off.distance_to(vo) < 0.5, "a double tap on the empty bench fits the view (x%.3f, the fit is x%.3f)" % [ed.view_scale, fit_sc])
	await settle()

	# --- a pinch whose first finger is on a cell moves no cell
	p0 = pos_of(0); var cc := cell(0); json0 = Circuits.to_json(circ)
	finger(0, gp(cc), true); finger(1, gp(cc + Vector2(140, 0)), true)
	slide2(gp(cc), gp(cc - Vector2(40, 0)), gp(cc + Vector2(140, 0)), gp(cc + Vector2(180, 0)))
	finger(0, gp(cc - Vector2(40, 0)), false); finger(1, gp(cc + Vector2(180, 0)), false); await settle()
	check(Circuits.to_json(circ) == json0, "a pinch that starts on a cell moves no cell")
	check(ed.view_scale > sc * 1.2, "and it zooms")
	ed.fit(); await settle()

	# --- a pinch whose second finger lands on a bare panel is still a pinch
	sc = ed.view_scale
	var edge := Vector2(ed.size.x - 80.0, ed.size.y * 0.5) if hud.position.x > 10.0 else Vector2(ed.size.x * 0.5, ed.size.y - 60.0)
	var inhud := (hud.get_global_rect().position + (Vector2(60, hud.size.y * 0.5) if hud.position.x > 10.0 else Vector2(hud.size.x * 0.5, 60))) - ed.global_position
	var away := (inhud - edge).normalized()
	finger(0, gp(edge), true); finger(1, gp(inhud), true)
	slide2(gp(edge), gp(edge - away * 60.0), gp(inhud), gp(inhud + away * 60.0))
	finger(0, gp(edge - away * 60.0), false); finger(1, gp(inhud + away * 60.0), false); await settle()
	check(ed.view_scale > sc * 1.3, "the second finger on the inspector's panel joins the pinch (x%.2f)" % (ed.view_scale / sc))
	check(ed._gest.count() == 0, "both fingers are let go")
	ed.fit(); await settle()

	# --- the wire handle: a 48 dp knob on the selected cell; drag it onto the target
	tap(gp(cell(0))); await settle()
	var hr := ed.handle_rect()
	check(hr.size.x >= SpGesture.dp(48.0) - 0.5 and hr.size.y >= SpGesture.dp(48.0) - 0.5, "the selected cell has a wire handle 48 dp across (%s)" % str(hr.size))
	check(Rect2(Vector2.ZERO, ed.size).grow(1.0).encloses(hr), "the handle is on the bench (%s in %s)" % [str(hr), str(ed.size)])
	await _shot("bench-handle")
	struct_n = 0
	var h0 := hr.get_center(); var tgt := cell(1)
	finger(0, gp(h0), true); slide(0, gp(h0), gp(tgt), 10)
	check(str(ed._drag.get("mode", "")) == "connect", "a drag from the handle is a wire in hand")
	finger(0, gp(tgt), false); await settle()
	var pj: Array = circ["projections"]
	check(pj.size() == 1 and str(pj[0].get("pre", pj[0].get("src", ""))) == str(ids[0]) and str(pj[0].get("post", pj[0].get("dst", ""))) == str(ids[1]), "the wire runs from the selected cell to the cell the finger lifted on (%s)" % str(pj))
	check(struct_n == 1, "one wire, made once (%d)" % struct_n)
	check(pos_of(0).distance_to(p0) < 0.01, "wiring from the handle moves no cell")
	# tap the handle, then tap the target: the cell to the motor
	tap(gp(cell(1))); await settle()
	check(str(ed.sel.get("id", "")) == str(ids[1]), "the second cell is selected")
	tap(gp(ed.handle_rect().get_center())); await settle()
	check(not ed._connect_from.is_empty(), "a tap on the handle arms a wire")
	tap(gp(ed.card_rect("out:withdraw").get_center())); await settle()
	check(Circuits.to_json(circ).contains(str(ids[1])) and not (circ["outputs"][0]["neurons"] as Array).is_empty(), "a tap on the motor card completes it (%s)" % str(circ["outputs"][0]["neurons"]))
	check(ed._connect_from.is_empty(), "the armed wire is spent")
	# the sensor: tap it, drag its handle onto the first cell
	tap(gp(ed.card_rect("in:touch").get_center())); await settle()
	check(str(ed.sel.get("t", "")) == "in", "a tap on the sensor card selects it")
	var sh := ed.handle_rect()
	check(sh.size.x > 0.0, "the selected sensor has a wire handle")
	if sh.size.x > 0.0:
		finger(0, gp(sh.get_center()), true); slide(0, gp(sh.get_center()), gp(cell(0)), 10); finger(0, gp(cell(0)), false); await settle()
		check((circ["inputs"][0]["targets"] as Array).size() == 1, "the sensor's handle dragged onto a cell wires it (%s)" % str(circ["inputs"][0]["targets"]))

	# --- a real mouse still works (a tablet with a mouse, a desktop)
	tap(gp(empty_at(Vector2(0.5, 0.9)))); await settle(); sel_n = 0
	mouse_btn(gp(cell(0)), true); mouse_btn(gp(cell(0)), false); await settle()
	check(str(ed.sel.get("id", "")) == str(ids[0]) and sel_n == 1, "a mouse click selects, once")

	# --- every held finger has a way out
	var ee := empty_at(Vector2(0.5, 0.85))
	finger(0, gp(ee), true)
	check(ed._gest.count() == 1, "a finger is down")
	ed.notification(Node.NOTIFICATION_APPLICATION_FOCUS_OUT)
	check(ed._gest.count() == 0, "the app going to the background lets the finger go")
	finger(0, gp(ee), false); await settle()
	finger(0, gp(ee), true); ed.visible = false
	check(ed._gest.count() == 0, "hiding the bench lets the finger go")
	ed.visible = true; finger(0, gp(ee), false); await settle()
	var gate := [true]
	ed.blocked = func(): return gate[0]
	sel_n = 0; tap(gp(cell(1))); await settle()
	check(sel_n == 0, "a card over the bench: a tap on the bench does nothing")
	gate[0] = false
	root.get_node("Stage").free(); await frames(2)

# ---------------------------------------------------------------------------------------------------- lists: a control in a scrolling panel stays under the finger
func _scroll() -> void:
	var vr := root.get_visible_rect().size
	var stage := Control.new(); stage.name = "Stage2"; stage.set_anchors_preset(Control.PRESET_FULL_RECT); stage.theme = Kit.make_theme(); root.add_child(stage)
	var ts := TouchScroll.new(); stage.add_child(ts)
	var sc := ScrollContainer.new(); sc.position = Vector2(20, 20); sc.size = Vector2(minf(vr.x - 40.0, 420.0), minf(vr.y - 40.0, 380.0)); stage.add_child(sc)
	var v := VBoxContainer.new(); v.size_flags_horizontal = Control.SIZE_EXPAND_FILL; sc.add_child(v)
	var pressed := [0]; var picked := [0]
	var btn := Kit.btn("Add cell", func(): pressed[0] += 1, "panel", 18); v.add_child(btn)
	var sl := HSlider.new(); sl.min_value = 0.0; sl.max_value = 100.0; sl.value = 20.0; sl.custom_minimum_size = Vector2(300, Layout.tap()); v.add_child(sl)
	var card := PanelContainer.new(); card.custom_minimum_size = Vector2(300, 90); card.mouse_filter = Control.MOUSE_FILTER_STOP; v.add_child(card)
	card.gui_input.connect(func(e):   # a parts-bin card (ui/parts_bin.gd _card_input): picked on the lift, not by a finger that scrolled
		var mb := e as InputEventMouseButton
		if mb != null and mb.button_index == MOUSE_BUTTON_LEFT and not mb.pressed and not TouchScroll.is_busy() and Rect2(Vector2.ZERO, card.size).has_point(mb.position): picked[0] += 1)
	for i in 14: v.add_child(Kit.label("row %d" % i, 18)); (v.get_child(v.get_child_count() - 1) as Control).custom_minimum_size.y = 60.0
	await frames(4)
	check(btn.size.y >= Layout.tap() - 0.5 and Layout.tap() >= 48.0, "a button is a touch target (%.0f px high)" % btn.size.y)
	var bc := btn.get_global_rect().get_center()
	tap(bc); await frames(2)
	check(pressed[0] == 1, "a tap on a button presses it once (%d)" % pressed[0])
	finger(0, bc, true); slide(0, bc, bc + Vector2(0, -120), 10); finger(0, bc + Vector2(0, -120), false); await frames(2)
	check(sc.scroll_vertical >= 100, "a drag that starts on a button scrolls the list (%d)" % sc.scroll_vertical)
	check(pressed[0] == 1, "and does not press the button (%d)" % pressed[0])
	await create_timer(0.9).timeout   # (the glide ends)
	sc.scroll_vertical = 0; await frames(3)
	var s0 := sl.get_global_rect(); var from := Vector2(s0.position.x + s0.size.x * 0.2, s0.get_center().y); var to := from + Vector2(s0.size.x * 0.5, 30.0)
	finger(0, from, true); slide(0, from, to, 10); finger(0, to, false); await frames(2)
	check(sl.value > 55.0, "a finger on a slider moves the slider (%.0f)" % sl.value)
	check(sc.scroll_vertical == 0, "and the list does not scroll away under it (%d)" % sc.scroll_vertical)
	await create_timer(0.5).timeout
	var cc := card.get_global_rect().get_center()
	tap(cc); await frames(2)
	check(picked[0] == 1, "a tap on a card picks it once (%d)" % picked[0])
	finger(0, cc, true); slide(0, cc, cc + Vector2(0, -90), 8); finger(0, cc + Vector2(0, -90), false); await frames(2)
	check(picked[0] == 1 and sc.scroll_vertical > 60, "a finger that scrolls from a card picks nothing (%d, %d)" % [picked[0], sc.scroll_vertical])
	await create_timer(0.9).timeout
	stage.free(); await frames(2)

# ---------------------------------------------------------------------------------------------------- the safe area, read again while the game runs
func _safe_watch() -> void:
	var win := Vector2(root.size); var view := root.get_visible_rect().size
	var holder := Control.new(); holder.name = "Holder"; root.add_child(holder)
	SpSafe.test = {"win": win, "safe": Rect2()}   # the first frames: Android has no insets yet
	var w := SpSafe.Watch.new(); w.target = holder; w.every = 0.0; root.add_child(w)
	await frames(2)
	check(holder.get_global_rect().is_equal_approx(Rect2(Vector2.ZERO, view)), "with no insets yet the screens fill the window (%s)" % str(holder.get_global_rect()))
	var notch := 132.0; var bar := 48.0
	var land := win.x > win.y
	SpSafe.test = {"win": win, "safe": Rect2(notch, 0, win.x - notch, win.y - bar) if land else Rect2(0, notch, win.x, win.y - notch - bar)}
	await frames(3)
	var r := holder.get_global_rect()
	check(w.fixes == 1, "the insets arrived: the holder is laid out again, once (%d)" % w.fixes)
	if land: check(absf(r.position.x - notch / scale) < 0.6 and absf(r.end.x - view.x) < 0.6 and absf(r.end.y - (view.y - bar / scale)) < 0.6, "the screens start right of the notch and end above the bar (%s)" % str(r))
	else: check(absf(r.position.y - notch / scale) < 0.6 and absf(r.end.y - (view.y - bar / scale)) < 0.6 and absf(r.size.x - view.x) < 0.6, "the screens start under the notch and end above the bar (%s)" % str(r))
	SpSafe.test = {"win": win, "safe": Rect2(0, 0, win.x - notch, win.y - bar) if land else Rect2(0, bar, win.x, win.y - notch - bar)}   # turned over: no resize is sent
	await frames(3)
	r = holder.get_global_rect()
	if land: check(absf(r.position.x) < 0.6 and absf(r.end.x - (view.x - notch / scale)) < 0.6, "the phone turned over: the notch side moved with no resize (%s)" % str(r))
	else: check(absf(r.position.y - bar / scale) < 0.6 and absf(r.end.y - (view.y - notch / scale)) < 0.6, "the phone turned over: the insets swapped with no resize (%s)" % str(r))
	SpSafe.test = {"win": win, "safe": Rect2(0, 0, win.y, win.x)}   # the other orientation's rectangle, mid-turn
	await frames(3)
	r = holder.get_global_rect()
	check(Rect2(Vector2.ZERO, view).grow(0.5).encloses(r) and r.size.x > view.x * 0.9 and r.size.y > view.y * 0.9, "a stale rectangle never shifts the screens off the window (%s)" % str(r))
	w.free(); holder.free()
	await frames(1)

# ---------------------------------------------------------------------------------------------------- the introduction
func _intro() -> void:
	var win := Vector2(root.size); var land := win.x > win.y
	SpSafe.test = {"win": win, "safe": Rect2(132, 0, win.x - 132, win.y - 48) if land else Rect2(0, 132, win.x, win.y - 132 - 48)}
	Progress.meta_put("intro", "")
	check(not Intro.seen(), "a fresh save has not seen the introduction")
	var stage := Control.new(); stage.name = "Stage3"; stage.set_anchors_preset(Control.PRESET_FULL_RECT); stage.theme = Kit.make_theme(); root.add_child(stage)
	var under := [0]; var then := [0]
	var ub := Kit.btn("Play", func(): under[0] += 1, "amber", 22); ub.set_anchors_preset(Control.PRESET_FULL_RECT); stage.add_child(ub)   # the whole screen is a button
	var intro := Intro.open(stage, func(): then[0] += 1, true)
	await frames(3)
	var n := intro._pages.size(); var tapmin := Layout.tap() - 0.5   # (48 dp on a phone: Layout.tap(); the kit measures a dp only under a display)
	check(Layout.tap() >= 48.0, "the layout's touch target is 48 px or more (%.1f)" % Layout.tap())
	for i in n:
		await frames(2)
		check(intro.page == i, "page %d is up (%d)" % [i + 1, intro.page + 1])
		var room := intro.safe_rect()
		check(room.grow(0.5).encloses(intro.card.get_rect()), "page %d: the card is inside the safe area (%s in %s)" % [i + 1, str(intro.card.get_rect()), str(room)])
		for b in [intro.btn_skip, intro.btn_next] + ([intro.btn_back] if i > 0 else []):
			check((b as Button).size.y >= tapmin and (b as Button).size.x >= tapmin, "page %d: %s is a touch target (%s)" % [i + 1, (b as Button).text, str((b as Button).size)])
		check(intro._lbl_text.get_line_count() > 0 and (intro._lbl_text.label_settings.font_size as int) >= 14, "page %d: the text is set at a readable size" % (i + 1))
		await _shot("intro-%d" % (i + 1))
		if i == 1:   # Back goes one page back, once
			tap(intro.btn_back.get_global_rect().get_center()); await frames(2)
			check(intro.page == 0, "Back goes one page back")
			tap(intro.btn_next.get_global_rect().get_center()); await frames(2)
		tap(intro.card.get_global_rect().position + Vector2(-6, -6) if intro.card.position.x > 12.0 else Vector2(4, 4)); await frames(1)   # beside the card
		check(under[0] == 0, "a tap beside the card presses nothing under it")
		if i < n - 1:
			tap(intro.btn_next.get_global_rect().get_center()); await frames(2)   # one tap, one page: the finger and its mouse copy are one press
	check(intro.btn_next.text == "Begin", "the last page's key begins")
	tap(intro.btn_next.get_global_rect().get_center()); await frames(3)
	check(then[0] == 1, "Begin goes on to the first bench, once (%d)" % then[0])
	check(Intro.current(stage) == null and Intro.seen() and str(Progress.meta_get("intro", "")) == "done", "the introduction is gone and counts as seen")
	check(not Intro.owed() or OS.get_environment("SP_INTRO") == "1", "it is not owed a second time")
	tap(ub.get_global_rect().get_center()); await frames(2)
	check(under[0] == 1, "the screen under it takes taps again")
	# Skip, and Back / Esc through the tutorial's on_back
	Progress.meta_put("intro", "")
	intro = Intro.open(stage, func(): then[0] += 1, true); await frames(3)
	tap(intro.btn_skip.get_global_rect().get_center()); await frames(3)
	check(then[0] == 2 and str(Progress.meta_get("intro", "")) == "skipped", "Skip leaves at once and counts as seen")
	Progress.meta_put("intro", "")
	SpSafe.test = {}
	stage.free(); await frames(2)

func _shot(name: String) -> void:
	var pre := OS.get_environment("TOUCH_SHOTS")
	if pre == "" or DisplayServer.get_name() == "headless": return
	await frames(3)
	root.get_texture().get_image().save_png("%s%s-%s.png" % [pre, _mode, name])
