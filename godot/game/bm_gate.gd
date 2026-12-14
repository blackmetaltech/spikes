extends Node
## Autoload that runs just before BM (the BLACKMETAL kit): BM's own test-run list (CB_*, SP_NOAUTOSAVE, SP_SMOKE) is shorter than the game's, so
## any run where SaveIO.enabled() is false (an SP_* dev hook, Settings.no_save) tells BM to stay quiet too: no heal, no snapshot into user://bm,
## no launch screen over a screenshot. BM_FORCE=1 still overrides. Real play is untouched.
func _init() -> void:
	if not SaveIO.enabled() and not OS.has_environment("BM_NOSAVE"): OS.set_environment("BM_NOSAVE", "1")
