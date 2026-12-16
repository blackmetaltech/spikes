class_name Intro
extends Control
## The introduction: what a new player is told before the first bench (docs/ONBOARDING.md). Plate 0 (ui/tutorial.gd) teaches the controls one step at a time, but it
## starts on a bench with a sensor and a motor and no word on what any of it is. These pages come first, once: what a spiking neuron is, what runs the circuits
## (NEST), what the player builds and why, how the bench is worked (in the words of the device in hand: fingers or a mouse), and how a result is read.
## One card over a dimmed screen. It takes every press under it, stays inside the safe area (read again while it is up: the insets arrive late on a phone), has keys
## of touch size, and can always be left: Skip, Esc, the pad's B, Android's Back. A skipped introduction counts as seen. Shown by Title > Play on a fresh save, before
## Plate 0, and again by the map's Tutorial key. "Seen" is progress.cfg [meta] intro. Off in the test walks and captures (Settings.no_save, SP_SHOT) unless SP_INTRO=1.
signal closed(finished: bool)

const MAX_WORDS := 75   ## no page is longer (tests/test_touch.gd)

## The pages: [title, text]. `touch`: the bench is worked with fingers.
static func pages(touch: bool) -> Array:
	var how := "Tap “+ Excitatory” to add a cell. Tap a cell to select it and drag it to move it. A round handle appears beside the selected cell: drag it onto another cell or a motor to connect them, or tap the handle and then the target. Drag the empty bench to slide the view, pinch with two fingers to zoom, double-tap the bench to see the whole circuit." if touch \
		else "Press “+ Excitatory” to add a cell. Click a cell to select it and drag it to move it. Drag from a cell's rim onto another cell or a motor to connect them. The wheel zooms, a middle-button drag slides the view, F shows the whole circuit. Ctrl+Z takes a step back."
	return [
		["A game about spiking neurons", "A neuron is a cell that adds up the signals it receives. When the sum is high enough it fires: one short pulse, a spike, sent on to the cells it connects to. Then it rests and starts again. Nervous systems work with these pulses and their timing. In Spike you wire such cells into small circuits and watch them work."],
		["The simulator is real", "Your circuits run in NEST, the simulator neuroscientists use for networks of spiking neurons. Every cell follows the equations a research model would: its voltage rises with input, leaks away, and resets after a spike. Nothing on screen is scripted. What the plots show is what the model computed for the circuit you built."],
		["What you build", "Each level is a job for a small circuit: fire on a strong signal but not on a weak one, pace a heart, make the rhythm of a breath or a swimming body. Sensors on the left bring signals in. Motors on the right show what comes out. You put the cells in between, and decide which cell excites which, which one inhibits, and how strongly."],
		["How to work the bench", how],
		["Run, read, check", "Nothing runs until you press Run. The top plot marks every spike with a tick; the line under it is a cell's voltage. The score beside them says how close the circuit is to the job. Check tests it five times with different noise: a pass earns a star, and a small circuit earns more. Next comes a short guided first circuit."],
	]

static func seen() -> bool: return str(Progress.meta_get("intro", "")) != ""

## May the introduction be shown at all in this run? (Not in the walks and captures, which see the screens they always saw.)
static func enabled() -> bool:
	var e := OS.get_environment("SP_INTRO")
	if e == "0": return false
	if e != "": return true
	return not Settings.no_save and OS.get_environment("SP_SHOT") == "" and OS.get_environment("SP_TUTORIAL") == ""

## Owed before the first bench: enabled and never seen.
static func owed() -> bool: return enabled() and not seen()

## Open it over `parent` (a full-screen Control above the screens) and call `then` when it is left, however it is left.
static func open(parent: Control, then := Callable(), touch := Layout.touch) -> Intro:
	var old := parent.get_node_or_null("Intro")
	if old != null: old.name = "IntroOld"; old.queue_free()
	var i := Intro.new(); i._then = then; i._touch = touch; parent.add_child(i)
	return i

## The introduction that is up under `parent`, or null.
static func current(parent: Node) -> Intro:
	var n := parent.get_node_or_null("Intro") if parent != null else null
	return n as Intro if n != null and not n.is_queued_for_deletion() else null

var page := 0
var card: PanelContainer
var btn_back: Button
var btn_next: Button
var btn_skip: Button
var _then := Callable()
var _touch := false
var _pages: Array = []
var _lbl_n: Label
var _lbl_title: Label
var _lbl_text: Label
var _safe := {}
var _t := 0.0
var _view := Vector2.ZERO
var _fit_h := 0.0

func _ready() -> void:
	Kit.ident(self, "Intro"); set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT); mouse_filter = Control.MOUSE_FILTER_STOP; z_index = 60; focus_mode = Control.FOCUS_NONE
	_pages = Intro.pages(_touch)
	_build(); _show_page(); _place()
	if Kit.pad_mode: btn_next.call_deferred("grab_focus")

func _build() -> void:
	var phone := Layout.phone; var f := Kit.f()
	card = PanelContainer.new(); Kit.ident(card, "IntroCard"); card.add_theme_stylebox_override("panel", Kit.plate_sb(Kit.PANEL, 24 if not phone else 12)); add_child(card)
	var v := VBoxContainer.new(); v.add_theme_constant_override("separation", 10 if not phone else 6); card.add_child(v)
	_lbl_n = Kit.small_caps("", 14 if not phone else 11, Kit.TEXT_SOFT); v.add_child(_lbl_n)
	_lbl_title = Kit.shout("", int(40 * f) if not phone else 22, Kit.TEXT); _lbl_title.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART; v.add_child(_lbl_title)
	_lbl_text = Kit.label("", int(22 * f) if not phone else 15, Kit.TEXT, true); Kit.ident(_lbl_text, "IntroText"); v.add_child(_lbl_text)
	var row := HBoxContainer.new(); row.add_theme_constant_override("separation", 10); v.add_child(row)
	var bs := int(22 * f) if not phone else 16; var bw := 150.0 * f if not phone else 96.0
	btn_skip = Kit.ident(Kit.btn("Skip", func(): finish(false), "ghost", bs, Vector2(bw, 0)), "IntroSkip"); row.add_child(btn_skip)
	var sp := Control.new(); sp.size_flags_horizontal = Control.SIZE_EXPAND_FILL; sp.mouse_filter = Control.MOUSE_FILTER_IGNORE; row.add_child(sp)
	btn_back = Kit.ident(Kit.btn("Back", func(): go(page - 1), "panel", bs, Vector2(bw, 0)), "IntroBack"); row.add_child(btn_back)
	btn_next = Kit.ident(Kit.btn("Next", func(): go(page + 1), "amber", bs, Vector2(bw, 0)), "IntroNext"); row.add_child(btn_next)

func go(n: int) -> void:
	if n >= _pages.size(): finish(true); return
	page = clampi(n, 0, _pages.size() - 1); _show_page(); _place()

func _show_page() -> void:
	_lbl_n.text = "Before you start  ·  %d of %d" % [page + 1, _pages.size()]
	_lbl_title.text = str(_pages[page][0]); _lbl_text.text = str(_pages[page][1])
	btn_back.visible = page > 0
	btn_next.text = "Next" if page < _pages.size() - 1 else "Begin"

## The card: centred in the safe rectangle, as wide as the text reads well, never larger than the rectangle.
func _place() -> void:
	if card == null: return
	var view := get_viewport_rect().size; var sm := Layout.safe(); var phone := Layout.phone
	_safe = sm; _view = view
	var room := safe_rect()
	var m := 8.0 if phone else 24.0
	var w := minf(room.size.x - 2.0 * m, 820.0 * Kit.f() if not phone else 620.0)
	_lbl_text.custom_minimum_size.x = maxf(w - 60.0, 120.0); _lbl_title.custom_minimum_size.x = maxf(w - 60.0, 120.0)
	_lbl_text.size.x = maxf(w - 60.0, 120.0); _lbl_title.size.x = _lbl_text.size.x   # (a wrapped label's height follows its width: give it the width before the card is measured)
	card.custom_minimum_size.x = w; card.size = Vector2(w, 0.0); card.reset_size()
	card.position = (room.position + (room.size - card.size) * 0.5).round()
	_fit_h = card.get_combined_minimum_size().y

## The rectangle the card must stay in (this control's own pixels).
func safe_rect() -> Rect2:
	var view := get_viewport_rect().size; var sm := Layout.safe()
	return Rect2(Vector2(float(sm["left"]), float(sm["top"])), (view - Vector2(float(sm["left"]) + float(sm["right"]), float(sm["top"]) + float(sm["bottom"]))).max(Vector2.ONE))

func _process(dt: float) -> void:
	_t += dt
	if card != null and absf(card.get_combined_minimum_size().y - _fit_h) > 0.5: _place()   # the text was laid out: the card takes its real height
	if _t < 0.25: return
	_t = 0.0
	if Layout.safe() != _safe or get_viewport_rect().size != _view: _place()   # the insets came late, the phone was turned over

func _draw() -> void: draw_rect(Rect2(Vector2.ZERO, size), Color(Kit.BENCH, 0.78))

func _gui_input(e: InputEvent) -> void:
	if e is InputEventMouseButton or e is InputEventScreenTouch or e is InputEventScreenDrag: accept_event()   # nothing under the card is pressed

func _unhandled_key_input(e: InputEvent) -> void:
	var k := e as InputEventKey
	if k == null or not k.pressed or k.echo: return
	if k.keycode == KEY_RIGHT or k.keycode == KEY_ENTER or k.keycode == KEY_SPACE: go(page + 1); get_viewport().set_input_as_handled()
	elif k.keycode == KEY_LEFT: go(page - 1); get_viewport().set_input_as_handled()

## Leave: the introduction counts as seen whether it was read to the end or skipped.
func finish(done: bool) -> void:
	if is_queued_for_deletion(): return
	Progress.meta_put("intro", "done" if done else "skipped")
	Playlog.event("intro", {"what": "done" if done else "skipped", "page": page + 1})
	name = "IntroGone"; queue_free()
	closed.emit(done)
	if _then.is_valid(): _then.call()
