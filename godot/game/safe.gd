class_name SpSafe
extends RefCounted
## The safe area on a phone, worked out by the game and read again while it runs (docs/TOUCH.md). EQUILIBRIUM's first phone build drew its whole interface shifted
## right and cut off; the cause was a formula that trusted the rectangle Android reports. What Godot 4.7 returns there (DisplayServer.get_display_safe_area):
##  - a rectangle in window pixels: (inset left, inset top, width - left - right, height - top - bottom);
##  - (0, 0, 0, 0) until the window has its insets (the first frames of a launch);
##  - the rectangle of the OTHER orientation while the phone turns (a portrait rectangle in a landscape window);
##  - no resize signal when a landscape phone is turned over: only the rectangle moves (the notch is now on the right).
## So: a rectangle that cannot be this window's counts as "not known" (the rounded-corner minimum alone), no inset is ever negative or more than MAX_FRAC of a
## side, and `Watch` reads the answer four times a second and lays the screens' holder out again when it changes. (After equilibrium's godot/ui/eq_safe.gd.)

const MAX_FRAC := 0.3                            ## no notch or bar takes more than this share of a side
const CORNER_DP := Vector4(10.0, 0.0, 10.0, 4.0) ## rounded screen corners and the gesture bar on a real phone (left, top, right, bottom; dp)
const NONE := {"left": 0.0, "top": 0.0, "right": 0.0, "bottom": 0.0}

## Tests: {"win": Vector2, "safe": Rect2} stands in for the device's answer ({} = ask the device).
static var test := {}

## The insets (interface pixels: left, top, right, bottom) of a window of `win` pixels that shows `view` interface pixels, from the safe rectangle `safe`
## (window pixels). A rectangle that is not this window's gives `corner` alone.
static func margins(win: Vector2, view: Vector2, safe: Rect2, corner := Vector4.ZERO) -> Vector4:
	if win.x < 1.0 or win.y < 1.0 or view.x < 1.0 or view.y < 1.0: return corner
	if not usable(win, safe): return corner
	var k := win / view   # window pixels in one interface pixel
	var v := Vector4(safe.position.x / k.x, safe.position.y / k.y, (win.x - safe.end.x) / k.x, (win.y - safe.end.y) / k.y)
	return Vector4(maxf(maxf(0.0, v.x), corner.x), maxf(maxf(0.0, v.y), corner.y), maxf(maxf(0.0, v.z), corner.z), maxf(maxf(0.0, v.w), corner.w))

## Is `safe` a safe rectangle a window `win` pixels large can have?
static func usable(win: Vector2, safe: Rect2) -> bool:
	if safe.size.x <= 0.0 or safe.size.y <= 0.0: return false
	if safe.position.x < -1.0 or safe.position.y < -1.0 or safe.end.x > win.x + 1.0 or safe.end.y > win.y + 1.0: return false
	if safe.size.x < win.x * (1.0 - 2.0 * MAX_FRAC) or safe.size.y < win.y * (1.0 - 2.0 * MAX_FRAC): return false
	if safe.position.x > win.x * MAX_FRAC or safe.position.y > win.y * MAX_FRAC or win.x - safe.end.x > win.x * MAX_FRAC or win.y - safe.end.y > win.y * MAX_FRAC: return false
	return true

## What the device says now: {win, safe, known, real}. SP_SAFE_AREA or BM_SAFE_AREA = "left,top,right,bottom" (window pixels) imitates a notch on a desktop;
## SP_SAFE_RECT = "x,y,w,h" imitates a raw rectangle (an empty or a stale one). `known` is false on a desktop that imitates nothing.
static func device() -> Dictionary:
	var win := Vector2(DisplayServer.window_get_size())
	if not test.is_empty(): return {"win": test.get("win", win), "safe": test.get("safe", Rect2()), "known": true, "real": bool(test.get("real", false))}
	for key in ["SP_SAFE_AREA", "BM_SAFE_AREA"]:
		var fake := OS.get_environment(key).split_floats(",", false)
		if fake.size() == 4: return {"win": win, "safe": Rect2(fake[0], fake[1], win.x - fake[0] - fake[2], win.y - fake[1] - fake[3]), "known": true, "real": false}
	var raw := OS.get_environment("SP_SAFE_RECT").split_floats(",", false)
	if raw.size() == 4: return {"win": win, "safe": Rect2(raw[0], raw[1], raw[2], raw[3]), "known": true, "real": false}
	if OS.has_feature("android") or OS.has_feature("ios"): return {"win": win, "safe": Rect2(DisplayServer.get_display_safe_area()), "known": true, "real": true}
	return {"win": win, "safe": Rect2(Vector2.ZERO, win), "known": false, "real": false}

## The insets to lay the screens out by, now: {left, top, right, bottom} in interface pixels. Zeros where the device says nothing.
static func now() -> Dictionary:
	var d := device()
	if not bool(d["known"]): return NONE.duplicate()
	var tree := Engine.get_main_loop() as SceneTree
	if tree == null or tree.root == null: return NONE.duplicate()
	var view := tree.root.get_visible_rect().size
	var corner := CORNER_DP * Platform.dp() if bool(d["real"]) else Vector4.ZERO
	var v := margins(d["win"], view, d["safe"], corner)
	return {"left": v.x, "top": v.y, "right": v.z, "bottom": v.w}

## Lay a full-rect container out inside the insets `m`. An inset the viewport cannot have (the holder would be under half the screen) is not applied.
static func apply(c: Control, m: Dictionary) -> void:
	var view := c.get_viewport().get_visible_rect().size if c.is_inside_tree() else Vector2.ZERO
	var l := float(m["left"]); var t := float(m["top"]); var r := float(m["right"]); var b := float(m["bottom"])
	if view.x >= 1.0 and (l < 0.0 or r < 0.0 or l + r > view.x * 2.0 * MAX_FRAC): l = 0.0; r = 0.0
	if view.y >= 1.0 and (t < 0.0 or b < 0.0 or t + b > view.y * 2.0 * MAX_FRAC): t = 0.0; b = 0.0
	c.set_anchors_preset(Control.PRESET_FULL_RECT)
	c.offset_left = l; c.offset_top = t; c.offset_right = -r; c.offset_bottom = -b

## Reads the insets again while the game runs and lays `target` out when they change: the insets arrive some frames after the launch, and a phone turned
## over in landscape sends no resize. `changed` lets the owner move what it placed by hand (banners).
class Watch extends Node:
	signal changed(m: Dictionary)
	var target: Control
	var last := {}
	var every := 0.25
	var fixes := 0
	var _t := 0.0
	func _ready() -> void: check()
	func _process(dt: float) -> void:
		_t += dt
		if _t >= every: _t = 0.0; check()
	func check() -> void:
		var m := Layout.safe()
		if m == last: return
		var first := last.is_empty()
		last = m
		if target != null and is_instance_valid(target): SpSafe.apply(target, m)
		if not first:
			fixes += 1
			if OS.has_feature("debug"): print("SP_SAFE insets now %s (window %s)" % [str(m), str(DisplayServer.window_get_size())])
			changed.emit(m)
