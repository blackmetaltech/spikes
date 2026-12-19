class_name SpGesture
extends RefCounted
## Fingers on a view (the bench), as one state machine (docs/TOUCH.md; taken as it is from EQUILIBRIUM's ui/eq_gesture.gd). Nothing here knows about the game or about core: feed it the screen touch and drag
## events of the fingers the view owns, and connect the signals.
##   one finger:  press -> (moves past the slop) -> `dragged` per event -> `finished`; lifted inside the slop and soon enough -> `tapped`
##   two fingers: nothing until they have moved past the slop, then the gesture LOCKS to one meaning until a finger lifts: "zoom" (`pinched`: spread
##                ratio, centre and centre motion per event, so the owner can zoom about the fingers and pan with them) or, where `twist_deg` > 0 and the
##                fingers turn about each other more than they spread or travel, "twist" (`twisted`: one quarter-turn request per `twist_deg`).
##                A pinch therefore never turns the view and a twist never zooms it.
##   after two:   the finger that stays down is a fresh press that cannot tap: it drags only after moving past the slop again (no jump when the
##                two fingers do not lift in the same frame).
## The emulated mouse (the engine's copy of finger 0 as a left button) is never fed here: owners ignore it (`SpGesture.emulated`).
signal pressed(index: int, pos: Vector2)                      ## a finger the view owns went down (the first one: grab a handle here, see `grab`)
signal tapped(pos: Vector2)
signal dragged(rel: Vector2, pos: Vector2)
signal pinched(factor: float, centre: Vector2, pan: Vector2)  ## factor > 1: the fingers moved apart
signal twisted(dir: int)                                      ## +1: the fingers turned clockwise on the screen
signal finished                                               ## the last finger lifted, or the gesture was cancelled

enum { IDLE, PRESS, DRAG, TWO }
var state := IDLE
var slop_dp := 8.0          ## finger travel before a touch is a drag (Android's own touch slop is 8 dp)
var tap_ms := 600           ## a finger that rests longer than this and lifts is not a tap
var twist_deg := 0.0        ## 0: two fingers never twist
var min_spread_dp := 24.0   ## two fingers closer than this give no zoom ratio (the ratio of two tiny distances is noise)
var lock := ""              ## "", "zoom" or "twist": what the two fingers down mean
var grab := false           ## set by the owner in `pressed`: this finger holds a handle (a wheel). Its drag starts at once (no slop) and it never taps.

var _pts := {}              # index -> position
var _order: Array[int] = [] # press order; the first two are the pair
var _start := Vector2.ZERO
var _last := Vector2.ZERO
var _t0 := 0
var _can_tap := false
var _d0 := 0.0; var _d := 0.0
var _c0 := Vector2.ZERO; var _c := Vector2.ZERO
var _a0 := 0.0
var _p0 := Vector2.ZERO; var _q0 := Vector2.ZERO   # where the pair stood when it formed

# ---- density: sizes in dp, events in the viewport's logical pixels ---------------------------------------------------------------------------------
static var dp_override := 0.0   ## logical px per dp; tests set it, 0 = measure the screen
## n dp in the root viewport's logical pixels: the screen's density (160 dpi = 1; never under 1, a desktop monitor reports 72 to 110) over the stretch
## the window applies (content scale: a phone layout that halves 1080 px to 540 logical px has stretch 2). A Pixel 9a (420 dpi, stretch 2): 48 dp = 63 px.
static func dp(n: float) -> float:
	if dp_override > 0.0: return n * dp_override
	var stretch := 1.0
	var tree := Engine.get_main_loop() as SceneTree
	if tree != null and tree.root != null:
		var vr := tree.root.get_visible_rect().size
		if vr.y > 0.0: stretch = maxf(0.05, float(tree.root.size.y) / vr.y)
	return n * maxf(1.0, DisplayServer.screen_get_dpi() / 160.0) / stretch

## True for the left-button copy the engine makes of finger 0. A control or view that reads the touch itself must skip these, or one tap acts twice.
static func emulated(e: InputEvent) -> bool: return e is InputEventMouse and e.device == InputEvent.DEVICE_ID_EMULATION

## The list scroller (TouchScroll) holds finger 0: a press that falls through a pass-through panel inside a list is the list's, not the view's.
static var scroll_holds := false

# ---- what is under a finger ----------------------------------------------------------------------------------------------------------------------
## The control the GUI would hand a press at p to (the topmost visible one that does not ignore the pointer), or null. An approximation of the engine's
## own search (which is not exposed): canvas layers from the top one down, children last drawn first, clipped subtrees skipped; no rotation, no sub-windows.
static func control_at(vp: Viewport, p: Vector2) -> Control:
	var layers: Array = [[0, 0, vp]]; var n := 0
	for cl in vp.find_children("*", "CanvasLayer", true, false):
		n += 1
		if (cl as CanvasLayer).visible: layers.append([(cl as CanvasLayer).layer, n, cl])
	layers.sort_custom(func(a, b): return a[0] > b[0] or (a[0] == b[0] and a[1] > b[1]))
	for l in layers:
		var c := _under(l[2], p, true)
		if c != null: return c
	return null

static func _under(node: Node, p: Vector2, top: bool) -> Control:
	if not top and (node is CanvasLayer or node is Viewport): return null   # its own layer (searched on its own) or its own world
	if node is CanvasItem and not (node as CanvasItem).visible: return null
	var ctl := node as Control
	if ctl != null and ctl.clip_contents and not ctl.get_global_rect().has_point(p): return null
	for i in range(node.get_child_count() - 1, -1, -1):
		var r := _under(node.get_child(i), p, false)
		if r != null: return r
	if ctl != null and ctl.mouse_filter != Control.MOUSE_FILTER_IGNORE and ctl.get_global_rect().has_point(p): return ctl
	return null

## True when a press at p lands on a control that does something with it: a button, a slider, a text field, anything marked "own_drag", or a control that
## reads its own input (a script with `_gui_input`, or a listener on `gui_input`). A bare panel, label or picture stops the press and does nothing with it.
static func wants_finger(vp: Viewport, p: Vector2) -> bool:
	var c := control_at(vp, p)
	while c != null:
		if c is BaseButton or c is Range or c is LineEdit or c is TextEdit or c.has_meta("own_drag") or c.has_method("_gui_input") or not c.gui_input.get_connections().is_empty(): return true
		if c.mouse_filter == Control.MOUSE_FILTER_STOP: return false   # the press stops here, at a control that has no use for it
		c = c.get_parent() as Control
	return false

# ---- feeding ------------------------------------------------------------------------------------------------------------------------------------
func owns(index: int) -> bool: return _pts.has(index)
func count() -> int: return _pts.size()
func slop() -> float: return SpGesture.dp(slop_dp)

## A screen touch or drag event of this view. Returns true when the event belonged to a finger the gesture owns (or now owns).
func feed(e: InputEvent) -> bool:
	if e is InputEventScreenTouch:
		var t := e as InputEventScreenTouch
		if t.pressed: press(t.index, t.position); return true
		if not owns(t.index): return false
		if t.canceled: cancel()
		else: release(t.index, t.position)
		return true
	if e is InputEventScreenDrag:
		var d := e as InputEventScreenDrag
		if not owns(d.index): return false
		move(d.index, d.position); return true
	return false

## From the owner's `_input` (before the GUI): a finger the view owns stays the view's wherever it goes. The GUI hands each drag to whatever control the
## finger is over at that moment, so a pan that crossed a panel stopped dead and a pinch whose second finger landed on the HUD was a one-finger pan.
## While the view holds a finger, a further finger joins its gesture wherever it lands, unless it lands on a control that works by touch (`wants_finger`:
## with `vp` given, a knob under the second finger still turns while a thumb rests on the plot). Finger 0's mouse copy is swallowed (no hover on the
## HUD it crosses). Returns true when the event is the view's: the owner marks it handled.
func take(e: InputEvent, vp: Viewport = null) -> bool:
	if _pts.is_empty(): return false
	if e is InputEventScreenDrag: return feed(e)
	if e is InputEventScreenTouch:
		var t := e as InputEventScreenTouch
		if not owns(t.index):
			if not t.pressed: return false
			if vp != null and SpGesture.wants_finger(vp, t.position): return false
		feed(e); return true
	return e is InputEventMouseMotion and SpGesture.emulated(e) and owns(0)

func press(index: int, pos: Vector2) -> void:
	if _pts.has(index): release(index, _pts[index])   # a lift that never arrived (the app lost focus mid-touch): the finger starts again
	_pts[index] = pos; _order.append(index)
	if _pts.size() == 1:
		state = PRESS; _start = pos; _last = pos; _t0 = Time.get_ticks_msec(); _can_tap = true; grab = false; lock = ""
		pressed.emit(index, pos)
		if grab: _can_tap = false; state = DRAG
	elif _pts.size() == 2:
		state = TWO; _can_tap = false; grab = false; _pair_reset()
		pressed.emit(index, pos)
	# a third finger is held (its lift must not end the gesture) but takes no part

func move(index: int, pos: Vector2) -> void:
	if not _pts.has(index): return
	_pts[index] = pos
	match state:
		PRESS:
			if _order[0] == index and pos.distance_to(_start) > slop():
				state = DRAG; _can_tap = false
				dragged.emit(pos - _last, pos); _last = pos   # everything since the press: the ground stays under the finger
		DRAG:
			if _order[0] == index: dragged.emit(pos - _last, pos); _last = pos
		TWO:
			if index == _order[0] or index == _order[1]: _two(index == _order[1])

func release(index: int, pos: Vector2) -> void:
	if not _pts.has(index): return
	var was := state; var first := _order[0] == index
	_pts.erase(index); _order.erase(index)
	if _pts.is_empty():
		state = IDLE; lock = ""
		if was == PRESS and first and _can_tap and Time.get_ticks_msec() - _t0 <= tap_ms and pos.distance_to(_start) <= slop(): tapped.emit(pos)
		grab = false
		finished.emit(); return
	if _pts.size() == 1:   # one of two lifted: the other is a new press that cannot tap
		state = PRESS; _can_tap = false; lock = ""; _start = _pts[_order[0]]; _last = _start
	elif was == TWO: _pair_reset()   # three were down and one of the pair lifted: the pair is new, nothing jumps

## Drop every finger without a tap (a dialog opened, the view was hidden, the app went to the background).
func cancel() -> void:
	var was := state
	_pts.clear(); _order.clear(); state = IDLE; lock = ""; _can_tap = false; grab = false
	if was != IDLE: finished.emit()

func _pair_reset() -> void:
	var p: Vector2 = _pts[_order[0]]; var q: Vector2 = _pts[_order[1]]
	_d0 = p.distance_to(q); _d = _d0; _c0 = (p + q) * 0.5; _c = _c0; _a0 = (q - p).angle(); lock = ""; _p0 = p; _q0 = q

func _two(second: bool) -> void:
	var p: Vector2 = _pts[_order[0]]; var q: Vector2 = _pts[_order[1]]
	var nd := p.distance_to(q); var nc := (p + q) * 0.5; var na := (q - p).angle()
	var turn := wrapf(na - _a0, -PI, PI)
	if lock == "":
		# The engine reports the fingers one at a time, so between the two events of one frame the pair is in a state no hand made: two fingers moving
		# down together look, for one event, like a turn about the second. The meaning is therefore decided only on the event that completes the picture:
		# the other finger has moved too, or it is plainly resting (this one went well past the slop alone).
		var sl := slop()
		var other_moved := (p.distance_to(_p0) if second else q.distance_to(_q0)) > 0.5
		var alone := (q.distance_to(_q0) if second else p.distance_to(_p0)) > 2.5 * sl
		if not other_moved and not alone: return
		# what the fingers have done since both were down, each as a distance on the glass: spread apart, travelled together, turned about each other
		var spread := absf(nd - _d0); var travel := nc.distance_to(_c0); var arc := absf(turn) * _d0
		if maxf(maxf(spread, travel), arc) <= sl: return
		lock = "twist" if twist_deg > 0.0 and arc >= 1.3 * maxf(spread, travel) else "zoom"
	if lock == "twist":
		if absf(rad_to_deg(turn)) >= twist_deg: _a0 = na; twisted.emit(1 if turn > 0.0 else -1)
		return
	var floor_d := SpGesture.dp(min_spread_dp)
	var f := nd / _d if _d >= floor_d and nd >= floor_d else 1.0
	var pan := nc - _c
	_d = nd; _c = nc
	if f != 1.0 or pan != Vector2.ZERO: pinched.emit(f, nc, pan)
