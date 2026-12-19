class_name Platform
extends RefCounted
## Which engine path this build takes. Android and iOS forbid a game from starting its own helper process (iOS has no fork or exec at all; Android's
## app sandbox may run one but it is not shipped), so on a phone or tablet every headless score runs inside the game's own process (InProcCheck, as
## TEST x5 and the lesion lab already do). SP_INPROC=1 takes that path on a desktop (the tests do, and so can a developer); SP_INPROC=0 forces the child process.

static func inproc() -> bool:
	var e := OS.get_environment("SP_INPROC")
	if e == "0": return false
	if e != "": return true
	return OS.has_feature("mobile") or OS.has_feature("android") or OS.has_feature("ios")

## The kit's autoload, looked up at run time: a script that names `BM` does not compile when a test loads it from a SceneTree script's _init (the
## autoload names exist only once the tree runs), and the whole UI layer reaches Layout. Null there: every caller then takes the desktop answer.
static func bm() -> Node:
	var ml := Engine.get_main_loop()
	return (ml as SceneTree).root.get_node_or_null("BM") if ml is SceneTree else null

static func mobile() -> bool:
	var b := bm()
	return b != null and bool(b.call("is_mobile"))

static func form() -> String:
	var b := bm()
	return str(b.call("form")) if b != null else "desktop"

static func dp() -> float:
	var b := bm()
	return float(b.call("dp")) if b != null else 1.0

static func safe_margins() -> Dictionary:
	var b := bm()
	return b.call("safe_margins") if b != null else {"left": 0.0, "top": 0.0, "right": 0.0, "bottom": 0.0}

## The kit's saves sheet, loaded at run time for the same reason (bm_saves_panel.gd names BM, so a test that loads a script naming BmSavesPanel would not compile).
static func saves_panel() -> GDScript: return load("res://addons/blackmetal/bm_saves_panel.gd")

## Where a phone's exports go: the app's own Documents folder (a computer sees it over USB), not the shared one scoped storage refuses. "" when the kit is absent.
static func shared_dir() -> String:
	var s := saves_panel()
	return str(s.call("shared_dir")) if s != null else ""
