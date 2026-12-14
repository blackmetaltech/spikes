class_name Layout
extends RefCounted
## Device classes. The same game runs on three layouts:
##   desktop  - monitors, laptops, TVs and consoles: roomy menus, full HUD.
##   handheld - Steam Deck and other 7-8 inch screens (and small laptop windows): chunkier controls, tighter spacing.
##   phone    - touch phones and narrow windows (landscape): big touch targets, single column menus, thumb controls.
## `kind` is picked automatically from the platform, the screen's physical size and the window shape; Settings ▸ Display can force one.

static var kind := "desktop"
static var portrait := false
const KINDS := ["desktop", "handheld", "phone"]

## Logical short side (px) each class is designed for. The window is scaled so the short side lands here, which keeps text a readable physical size.
const TARGET_SHORT := {"desktop": 1080.0, "handheld": 800.0, "phone": 480.0}

## The smallest window each class is checked at (short side, physical px): text must still be Kit.MIN_FONT physical px there.
## Phones go down to 390 (an 844x390 landscape phone), so phone text is drawn at 480 / 390 times its design size or more.
const REF_SHORT := {"desktop": 1080.0, "handheld": 800.0, "phone": 390.0}

## Desktop and handheld both stretch at least up to their target; phones may shrink below 1.0 (the target is a logical short side).

## A phone or tablet: Android or iOS, or a desktop imitating one (BM_FORCE_MOBILE=1|phone|tablet, the kit's switch, to look at the layouts without a device).
static func is_mobile() -> bool: return Platform.mobile()

static func detect(win: Window) -> String:
	var forced := OS.get_environment("SP_LAYOUT") if OS.has_environment("SP_LAYOUT") else Settings.layout
	if forced in KINDS: return forced
	var sz := Vector2(win.size); var short := minf(sz.x, sz.y); var long_ := maxf(sz.x, sz.y)
	if is_mobile():   # the kit's form(): a phone below 600 dp on its shorter side, else a tablet (laid out as handheld: bigger targets, two columns)
		return "phone" if Platform.form() == "phone" else "handheld"
	if Settings.deck: return "handheld"
	if short < 600.0 or sz.x < 820.0 or sz.y > sz.x * 1.3: return "phone"
	if long_ < 1500.0 and short < 900.0: return "handheld"
	return "desktop"

## Total pixels per logical pixel for this window and class (stretch scale times content scale factor).
static func total_scale(win: Window, k := kind) -> float:
	var short := float(minf(win.size.x, win.size.y))
	if k == "desktop": return maxf(1.0, minf(win.size.x / 1920.0, win.size.y / 1080.0))
	var t := short / float(TARGET_SHORT[k])
	return t if k == "phone" else maxf(1.0, t)

## Physical px per logical px that text must survive in this class: the reference window's scale, or the real window's if that is smaller.
static func text_scale(win: Window = null, k := kind) -> float:
	var ref := minf(1.0, float(REF_SHORT[k]) / float(TARGET_SHORT[k]))
	if win == null: return ref
	return minf(ref, total_scale(win, k))

## Refresh `kind` and `portrait` from the window; returns true when the class changed.
static func update(win: Window) -> bool:
	var old := kind
	kind = detect(win); portrait = win.size.y > win.size.x * 1.05
	return kind != old

static var phone: bool:
	get: return kind == "phone"
static var handheld: bool:
	get: return kind == "handheld"
static var compact: bool:
	get: return kind != "desktop"
static var touch: bool:
	get: return is_mobile() or kind == "phone" or DisplayServer.is_touchscreen_available()

## Minimum touch target in logical px (about 7 mm).
## On a phone or tablet at least 48 dp, in logical px (Platform.dp() is the logical px of one dp through the stretch).
static func tap() -> float:
	var base := 52.0 if kind == "phone" else (46.0 if kind == "handheld" else 0.0)
	return maxf(base, 48.0 * Platform.dp()) if is_mobile() else base

## What the notch, rounded corners and system bars cover: {left, top, right, bottom} in logical px (all 0 on a desktop and when the kit cannot tell).
static func safe() -> Dictionary: return Platform.safe_margins() if is_mobile() else {"left": 0.0, "top": 0.0, "right": 0.0, "bottom": 0.0}

## Keep a full-rect container inside the safe area: its offsets are the insets. Backgrounds painted by the window itself (the clear colour) run under the cutouts.
static func inset(c: Control) -> void:
	var m := safe()
	c.set_anchors_preset(Control.PRESET_FULL_RECT)
	c.offset_left = float(m["left"]); c.offset_top = float(m["top"]); c.offset_right = -float(m["right"]); c.offset_bottom = -float(m["bottom"])

## Clamp a design width (px at 1080p) to the visible logical width.
static func fit(w: float, root: Node) -> float:
	var vw := root.get_viewport().get_visible_rect().size.x
	return minf(w, vw - 24.0)
