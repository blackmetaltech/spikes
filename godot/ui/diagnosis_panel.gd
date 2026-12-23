class_name DiagnosisPanel
extends VBoxContainer
## The diagnosis case card (docs/DESIGN-0.3.md section 6): a working circuit with a hidden lesion and the patient's symptoms. The player probes it with the scopes
## and the lesion lab, forms a hypothesis from the candidate list, submits it, and gets the reveal with the explanation. The panel only draws; the lab keeps the
## state dictionary and the live view:
##   state = {picked: String, tries: int, probes: int, solved: bool, gave_up: bool, verdict: String, score: float}
## and answers the signals. `dx` is Task::diagnosis() ({circuit, symptoms, candidates, answer, labels, explain}: plain-language name and authored "why not" per candidate); `note` is Task::notebook() ({title, text, citation}), the reveal's explanation.
## SCORING (0.5): the case is scored on what it took: 100 minus a cost for every wrong guess and for every probe (a scope opened, a cut tried, a lesion re-run) beyond the first few, with a floor.
## A wrong pick says only that it is not that one: the reasons (`explain`) appear on the result card, once the case is solved or revealed.

signal picked(cand: String)
signal submit_pressed
## Wrong submissions before "Reveal answer" is offered (probing comes first; giving up is for after several misses).
const REVEAL_AFTER := 3
signal reveal_pressed
signal lesion_lab_pressed
var submit_row: Control = null   # the Submit / Reveal row: the inspector pins it below its scroll area, so it is never cut by the scroll edge

## No box: the text stands on the card itself.
static func _open_box() -> StyleBoxEmpty: return StyleBoxEmpty.new()

func setup(dx: Dictionary, state: Dictionary, note: Dictionary, lesion_lab_on: bool) -> DiagnosisPanel:
	for c in get_children(): remove_child(c); c.queue_free()
	if bool(dx.get("bet", false)): return _setup_bet(dx, state, note)   # a prediction bet (Atlas): the answer comes before the experiment
	Kit.ident(self, "DxPanel")
	add_theme_constant_override("separation", 6 if Layout.phone else 8)
	var fs := 17 if not Layout.phone else 15
	var done := bool(state.get("solved", false)) or bool(state.get("gave_up", false))
	# symptoms
	var sc := PanelContainer.new(); sc.add_theme_stylebox_override("panel", _open_box()); add_child(sc)
	var sv := VBoxContainer.new(); sv.add_theme_constant_override("separation", 2); sc.add_child(sv)
	var short := not Layout.phone and Kit.vh < 900.0   # a short window (1280x800): the probes and the tally share one row, the candidates are in two columns, the chip is a word in the text, so the options are on screen without scrolling
	if not short: sv.add_child(Kit.small_caps("Patient symptoms", 14, Kit.TEXT_SOFT))
	sv.add_child(Kit.label(("Patient symptoms: " if short else "") + str(dx.get("symptoms", "No symptoms recorded.")), fs - 1 if short else (fs + 2 if not Layout.phone else fs), Kit.TEXT, true))
	# probes
	var pr := HFlowContainer.new(); pr.add_theme_constant_override("h_separation", 8); pr.add_theme_constant_override("v_separation", 6); add_child(pr)
	var lb: Button = Kit.ident(Kit.btn("LEAVE LESION LAB" if lesion_lab_on else "LESION LAB", func(): lesion_lab_pressed.emit(), "amber" if lesion_lab_on else "line", 18), "BtnLesionLab"); pr.add_child(lb)
	if short: lb.tooltip_text = "Trace a group on the scopes, or cut a suspected connection in the lesion lab: a working one changes something, the dead one does not."
	if not short or done: pr.add_child(Kit.label("Scopes on the right; click a group to trace it." if Layout.phone else ("Trace a group on the scopes, or cut a connection in the lesion lab: the dead one changes nothing." if short else "Probes: every candidate connection is drawn, but one of them is dead. Watch which groups fire and which do not answer; or open the lesion lab and cut a suspected connection: a working one changes the symptoms or the activity downstream, the dead one changes nothing. Then name the lesion."), fs - 1, Kit.TEXT_SOFT, true))
	if not done:
		var pn := int(state.get("probes", 0)); var wn := int(state.get("tries", 0))
		var used := "Used so far: %d probe%s (the first 3 are free), %d wrong guess%s. Each wrong guess and each probe beyond the free ones lowers the score of the case." % [pn, "" if pn == 1 else "s", wn, "" if wn == 1 else "es"]
		if short: used = "Used so far: %d probe%s (3 free), %d wrong guess%s. Each wrong guess or extra probe lowers the score." % [pn, "" if pn == 1 else "s", wn, "" if wn == 1 else "es"]
		(pr if short else self).add_child(Kit.ident(Kit.label(used, fs - 1, Kit.TEXT_SOFT, true), "DxUsed"))   # soft ink: sienna is for strokes, never small text (docs/IDENTITY.md)
	if not done and bool(state.get("revealed", false)):
		add_child(Kit.ident(Kit.label("You have already seen the answer to this case, so it can earn one star at most.", fs - 1, Kit.TEXT_SOFT, true), "DxRevealedNote"))
	# candidates
	add_child(Kit.label("Which connection is missing or lesioned?", fs, Kit.TEXT))
	var answer := str(dx.get("answer", ""))
	var labels: Dictionary = dx.get("labels", {}); var explain: Dictionary = dx.get("explain", {})
	var cands: Container = self
	if short: var gc := GridContainer.new(); gc.columns = 2; gc.add_theme_constant_override("h_separation", 8); gc.add_theme_constant_override("v_separation", 6); gc.size_flags_horizontal = Control.SIZE_EXPAND_FILL; add_child(gc); cands = gc
	for cand in ordered(dx):
		var cs := str(cand)
		var row: Container = HBoxContainer.new(); row.add_theme_constant_override("separation", 8); row.size_flags_horizontal = Control.SIZE_EXPAND_FILL; cands.add_child(row)
		var is_pick := str(state.get("picked", "")) == cs
		var kind := "seg_off"   # a ruled line; the pick has the thick sienna rule, the right answer is the only filled one
		if done and cs == answer: kind = "green"
		elif is_pick: kind = "seg_on"
		var plain := str(labels.get(cs, ""))
		var b := Kit.btn(_cap(plain) if plain != "" else _cap(Circuits.candidate_text(cs)), func(): picked.emit(cs), kind, 17 if not short else 16); Kit.ident(b, "Cand_" + cs); b.size_flags_horizontal = Control.SIZE_EXPAND_FILL; b.disabled = done and cs != answer and not is_pick
		b.alignment = HORIZONTAL_ALIGNMENT_LEFT; row.add_child(b)
		if short: b.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART; b.custom_minimum_size.x = 120.0
	# submit and reveal
	if not done:
		var br := HFlowContainer.new(); br.add_theme_constant_override("h_separation", 8); add_child(br); submit_row = br
		var sb := Kit.btn("SUBMIT DIAGNOSIS", func(): state["last_submitted"] = str(state.get("picked", "")); submit_pressed.emit(), "amber", 20); sb.disabled = str(state.get("picked", "")) == ""; br.add_child(sb)
		if int(state.get("tries", 0)) >= REVEAL_AFTER: br.add_child(Kit.btn("REVEAL ANSWER", func(): reveal_pressed.emit(), "line", 18))   # not after the first wrong pick: probing comes first
		if int(state.get("tries", 0)) >= 1:
			add_child(Kit.label("Not that one (%d wrong so far)." % int(state.get("tries", 0)), fs, Kit.RED, true))
			add_child(Kit.label("Probe again: watch the groups at both ends of each candidate, or cut it in the lesion lab; a working connection changes something, the dead one does not.", fs - 1, Kit.TEXT_SOFT, true))
		return self
	var ok := bool(state.get("solved", false))
	var rc := PanelContainer.new(); rc.add_theme_stylebox_override("panel", Kit.sb(Kit.PANEL_HI, Kit.GREEN if ok else Kit.AMBER, 1, 10, 12, false)); add_child(rc)
	var rv := VBoxContainer.new(); rv.add_theme_constant_override("separation", 4); rc.add_child(rv)
	rv.add_child(Kit.shout("CORRECT" if ok else "THE ANSWER", 28 if not Layout.phone else 22, Kit.GREEN if ok else Kit.AMBER))
	rv.add_child(Kit.label("The lesion: %s." % (str(labels.get(answer, "")) if str(labels.get(answer, "")) != "" else Circuits.candidate_text(answer)), fs, Kit.TEXT, true))
	var pn := int(state.get("probes", 0)); var wn := int(state.get("tries", 0))
	var tally := "Used: %d probe%s (the first 3 are free), %d wrong guess%s." % [pn, "" if pn == 1 else "s", wn, "" if wn == 1 else "es"]
	if ok: tally = "Score %d of 100.  " % int(roundf(float(state.get("score", 0.0)))) + tally   # the engine's verdict says it in words (no digits); the numbers are shown here
	rv.add_child(Kit.ident(Kit.label(tally, fs, Kit.AMBER, true), "DxTally"))
	if str(state.get("verdict", "")) != "": rv.add_child(Kit.ident(Kit.label(str(state["verdict"]), fs, Kit.TEXT_SOFT, true), "DxResult"))
	if (not ok or str(state.get("verdict", "")) == "") and str(explain.get(answer, "")) != "": rv.add_child(Kit.label(str(explain[answer]), fs, Kit.TEXT_SOFT, true))
	# why each of the other candidates does not fit: shown only now, never after a wrong pick
	var others := []
	for cand in dx.get("candidates", []):
		if str(cand) != answer and str(explain.get(str(cand), "")) != "": others.append(str(cand))
	if not others.is_empty():
		rv.add_child(Kit.label("Why not the others", fs, Kit.TEXT))
		for cs in others:
			var pl := str(labels.get(cs, "")); var nm := _cap(pl) if pl != "" else _cap(Circuits.candidate_text(cs))
			rv.add_child(Kit.label("%s: %s" % [nm, str(explain[cs])], fs - 1, Kit.TEXT_SOFT, true))
	if str(note.get("text", "")) != "":
		rv.add_child(Kit.label(str(note.get("title", "")), fs, Kit.TEXT))
		rv.add_child(Kit.label(str(note["text"]), fs, Kit.TEXT_SOFT, true))
		if str(note.get("citation", "")) != "": rv.add_child(Kit.label(str(note["citation"]), fs - 1, Kit.TEXT_SOFT, true))
	return self

## The candidates in the order the engine gives them (the task now makes that order answer-neutral). Should one still arrive with the answer on top (the
## first button was right in 10 of 13 cases), they are put in a fixed order by a hash of task and candidate, so the order is the same on every visit but says nothing.
static func ordered(dx: Dictionary) -> Array:
	var cands: Array = (dx.get("candidates", []) as Array).duplicate()
	var answer := str(dx.get("answer", ""))
	if cands.size() < 2 or answer == "" or str(cands[0]) != answer: return cands
	var tid := str(dx.get("task_id", ""))
	cands.sort_custom(func(a, b): return (tid + "|" + str(a)).hash() < (tid + "|" + str(b)).hash())
	if str(cands[0]) == answer: cands.push_back(cands.pop_front())
	return cands

static func _cap(s: String) -> String: return s.substr(0, 1).to_upper() + s.substr(1)


## The bet panel of a prediction bet (Task::diagnosis().bet: a_motif, a_predict). The situation, the instruments and what they cost, the candidates, "Commit the bet";
## no lesion probes are offered. Committing sends the answer with a new run; the verdict is the engine's, in words, once the run has ended. A wrong bet can be followed
## by another (each costs WRONG_COST points), up to REVEAL_AFTER wrong ones, after which the answer can be revealed. state adds {running: bool, committed: String}.
const WRONG_COST := 15
const READ_COST := 3
func _setup_bet(dx: Dictionary, state: Dictionary, note: Dictionary) -> DiagnosisPanel:
	Kit.ident(self, "DxPanel")
	add_theme_constant_override("separation", 6 if Layout.phone else 8)
	var fs := 17 if not Layout.phone else 15
	var solved := bool(state.get("solved", false)); var done := solved or bool(state.get("gave_up", false))
	var running := bool(state.get("running", false))
	var tries := int(state.get("tries", 0)); var reads := int(state.get("probes", 0)); var budget := int(dx.get("budget", 3))
	var answer := str(dx.get("answer", "")); var labels: Dictionary = dx.get("labels", {}); var explain: Dictionary = dx.get("explain", {})
	var wrong: Array = state.get("wrong", [])
	var sc := PanelContainer.new(); sc.add_theme_stylebox_override("panel", _open_box()); add_child(sc)
	var sv := VBoxContainer.new(); sv.add_theme_constant_override("separation", 2); sc.add_child(sv)
	sv.add_child(Kit.chip("PREDICTION BET", Kit.AMBER, 14))
	sv.add_child(Kit.label(str(dx.get("symptoms", "")), fs, Kit.TEXT, true))
	if not done:
		add_child(Kit.ident(Kit.label("Instruments: the scopes, and Analysis in the More menu. Reads so far: %d of %d free; each read beyond that costs %d points. Each wrong bet costs %d points (wrong so far: %d)." % [reads, budget, READ_COST, WRONG_COST, tries], fs - 1, Kit.TEXT_SOFT, true), "DxUsed"))
		if bool(state.get("revealed", false)):
			add_child(Kit.ident(Kit.label("You have already seen the answer to this level, so it can earn one star at most.", fs - 1, Kit.TEXT_SOFT, true), "DxRevealedNote"))
		add_child(Kit.label("Commit to one answer. The run then shows whether you were right." if tries == 0 else "Not that one. Commit to another answer, or look at the wiring again first.", fs, Kit.TEXT, true))
	for cand in ordered(dx):
		var cs := str(cand)
		var row := HBoxContainer.new(); row.add_theme_constant_override("separation", 8); add_child(row)
		var is_pick := str(state.get("picked", "")) == cs
		var kind := "seg_off"   # a ruled line; the pick has the thick sienna rule, the right answer is the only filled one
		if done and cs == answer: kind = "green"
		elif is_pick: kind = "seg_on"
		var plain := str(labels.get(cs, ""))
		var b := Kit.btn(_cap(plain) if plain != "" else _cap(Circuits.candidate_text(cs)), func(): picked.emit(cs), kind, 17); Kit.ident(b, "Cand_" + cs); b.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		b.disabled = running or (done and cs != answer and not is_pick) or (not done and wrong.has(cs))
		b.alignment = HORIZONTAL_ALIGNMENT_LEFT; row.add_child(b)
	if not done:
		var br := HFlowContainer.new(); br.add_theme_constant_override("h_separation", 8); add_child(br); submit_row = br
		var cb := Kit.btn("Commit the bet", func(): state["last_submitted"] = str(state.get("picked", "")); submit_pressed.emit(), "green", 20)
		cb.disabled = running or str(state.get("picked", "")) == ""; br.add_child(cb)
		if tries >= REVEAL_AFTER and not running: br.add_child(Kit.btn("REVEAL ANSWER", func(): reveal_pressed.emit(), "line", 18))
		if running: add_child(Kit.ident(Kit.label("The experiment is running. Watch the bench; the verdict comes when it ends.", fs, Kit.TEXT_SOFT, true), "DxRunning"))
		elif tries >= 1 and str(state.get("verdict", "")) != "": add_child(Kit.ident(Kit.label(str(state["verdict"]), fs, Kit.RED, true), "DxResult"))
		return self
	var rc := PanelContainer.new(); rc.add_theme_stylebox_override("panel", Kit.sb(Kit.PANEL_HI, Kit.GREEN if solved else Kit.AMBER, 1, 10, 12, false)); add_child(rc)
	var rv := VBoxContainer.new(); rv.add_theme_constant_override("separation", 4); rc.add_child(rv)
	rv.add_child(Kit.shout("CORRECT" if solved else "THE ANSWER", 28 if not Layout.phone else 22, Kit.GREEN if solved else Kit.AMBER))
	rv.add_child(Kit.label("The answer: %s." % (str(labels.get(answer, "")) if str(labels.get(answer, "")) != "" else Circuits.candidate_text(answer)), fs, Kit.TEXT, true))
	var tally := "Reads: %d (%d free), wrong bets: %d." % [reads, budget, tries]
	if solved: tally = "Score %d of 100.  " % int(roundf(float(state.get("score", 0.0)))) + tally
	rv.add_child(Kit.ident(Kit.label(tally, fs, Kit.AMBER, true), "DxTally"))
	if str(state.get("verdict", "")) != "": rv.add_child(Kit.ident(Kit.label(str(state["verdict"]), fs, Kit.TEXT_SOFT, true), "DxResult"))
	if str(explain.get(answer, "")) != "" and (not solved or str(state.get("verdict", "")) == ""): rv.add_child(Kit.label(str(explain[answer]), fs, Kit.TEXT_SOFT, true))
	var others := []
	for cand in dx.get("candidates", []):
		if str(cand) != answer and str(explain.get(str(cand), "")) != "": others.append(str(cand))
	if not others.is_empty():
		rv.add_child(Kit.label("The other answers", fs, Kit.TEXT))
		for cs in others:
			var pl := str(labels.get(cs, "")); var nm := _cap(pl) if pl != "" else _cap(Circuits.candidate_text(cs))
			rv.add_child(Kit.label("%s: %s" % [nm, str(explain[cs])], fs - 1, Kit.TEXT_SOFT, true))
	if str(note.get("text", "")) != "":
		rv.add_child(Kit.label(str(note.get("title", "")), fs, Kit.TEXT))
		rv.add_child(Kit.label(str(note["text"]), fs, Kit.TEXT_SOFT, true))
		if str(note.get("citation", "")) != "": rv.add_child(Kit.label(str(note["citation"]), fs - 1, Kit.TEXT_SOFT, true))
	return self
