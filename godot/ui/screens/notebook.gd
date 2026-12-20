class_name NotebookScreen
extends Screen
## The lab notebook (docs/DESIGN-0.3.md section 7): one entry per level, unlocked on its first pass, each a short true fact with its citation, grouped by
## chapter ("rotation"); plus the concept glossary built from every level's concepts_new, a concept being learned when the level that introduces it is passed.
## Entries come from Task::notebook() (Campaign.notebook); a level with no entry yet is simply absent. Scroll with the wheel, touch drag, or D-pad / stick.
## SP_NB_TAB=Notes|Concepts opens on a tab; SP_NB_SCROLL=<px> scrolls on open (screenshots).
const TABS := ["Notes", "Concepts"]
var tab := "Notes"
var scroll: ScrollContainer
var body: VBoxContainer
var tab_row: HBoxContainer
var head_count: Label
var back_btn: Button

func default_focus() -> Control: return back_btn

func build() -> void:
	var f := f(); var phone := Layout.phone
	if OS.get_environment("SP_NB_TAB") in TABS: tab = OS.get_environment("SP_NB_TAB")
	add_child(Kit.bench())
	var margin := MarginContainer.new(); margin.set_anchors_preset(Control.PRESET_FULL_RECT)
	var mx := int(Kit.f() * 120) if not phone else 24; var my := int(32 * f) if not phone else 10
	var wide := not phone and size.x >= 1500.0   # a wide page keeps a margin for a specimen, as Settings does
	if wide:
		var art := Kit.MarginCell.new().setup("basket", 3, Kit.inh(), "b"); art.anchor_left = 0.74; art.anchor_right = 0.99; art.anchor_top = 0.16; art.anchor_bottom = 0.62; add_child(art)
		var art2 := Kit.MarginCell.new().setup("pyramidal", 5, Kit.exc(), "a"); art2.anchor_left = 0.76; art2.anchor_right = 0.97; art2.anchor_top = 0.50; art2.anchor_bottom = 1.0; add_child(art2)
	margin.add_theme_constant_override("margin_left", mx); margin.add_theme_constant_override("margin_right", int(size.x * 0.27) if wide else mx)
	margin.add_theme_constant_override("margin_top", my); margin.add_theme_constant_override("margin_bottom", my); add_child(margin)
	var v := VBoxContainer.new(); v.add_theme_constant_override("separation", int(16 * f) if not phone else 6); margin.add_child(v)
	var hb := Kit.page_head("Lab notebook", func(): app.back(), phone); var head: HBoxContainer = hb[0]; back_btn = hb[1]; v.add_child(head)
	if phone:
		tab_row = Kit.tabs(TABS, tab, func(t): set_tab(t)); tab_row.size_flags_horizontal = Control.SIZE_EXPAND_FILL; tab_row.alignment = BoxContainer.ALIGNMENT_END; head.add_child(tab_row)
	else:
		head_count = Kit.italic("", 22, Kit.TEXT_SOFT); head_count.size_flags_horizontal = Control.SIZE_EXPAND_FILL; head_count.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT; head_count.size_flags_vertical = Control.SIZE_SHRINK_CENTER; head.add_child(head_count)
		tab_row = Kit.tabs(TABS, tab, func(t): set_tab(t)); v.add_child(tab_row)
	scroll = ScrollContainer.new(); scroll.size_flags_vertical = Control.SIZE_EXPAND_FILL; scroll.follow_focus = true
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED; v.add_child(scroll)
	var pad := MarginContainer.new(); pad.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	for side in ["right", "bottom"]: pad.add_theme_constant_override("margin_" + side, int(Kit.SHADOW) + 14)
	scroll.add_child(pad)
	body = VBoxContainer.new(); body.size_flags_horizontal = Control.SIZE_EXPAND_FILL; body.add_theme_constant_override("separation", int(18 * f) if not phone else 10); pad.add_child(body)
	_fill()
	if OS.get_environment("SP_NB_SCROLL") != "":
		var px := int(OS.get_environment("SP_NB_SCROLL"))
		get_tree().create_timer(0.3).timeout.connect(func(): if is_instance_valid(scroll): scroll.scroll_vertical = px)

func set_tab(t: String) -> void:
	tab = t; _open = "?"
	var old := tab_row; var idx := old.get_index(); var par := old.get_parent()
	par.remove_child(old); old.queue_free()
	tab_row = Kit.tabs(TABS, tab, func(x): set_tab(x)); par.add_child(tab_row); par.move_child(tab_row, idx)
	if Layout.phone: tab_row.size_flags_horizontal = Control.SIZE_EXPAND_FILL; tab_row.alignment = BoxContainer.ALIGNMENT_END
	_fill(); scroll.scroll_vertical = 0

func _fill() -> void:
	_chap = 0
	for c in body.get_children():
		body.remove_child(c); c.queue_free()
	if tab == "Notes": _notes()
	else: _concepts()

func _process(dt: float) -> void:
	if scroll == null: return
	var dir := Input.get_axis("ui_up", "ui_down") + Input.get_axis("ui_page_up", "ui_page_down") * 3.0
	dir += Input.get_joy_axis(0, JOY_AXIS_RIGHT_Y) if absf(Input.get_joy_axis(0, JOY_AXIS_RIGHT_Y)) > 0.3 else 0.0
	if dir != 0.0:
		scroll.scroll_vertical = clampi(scroll.scroll_vertical + int(dir * 700.0 * dt), 0, int(scroll.get_v_scroll_bar().max_value))

func _count_line(a: int, b: int, what: String) -> void:
	var s := "%d of %d %s" % [a, b, what]
	if head_count != null: head_count.text = s
	else: body.add_child(Kit.label(s, 16, Kit.TEXT_SOFT))

func _cols() -> int: return 1 if Layout.phone or Kit.vh < 700.0 else 2

## Levels of a chapter that have a notebook entry, in play order (spine and diagnosis; variants are not levels).
func _levels_with_notes(ch: String) -> Array:
	var out := []
	for n in Campaign.nodes(ch):
		if n["installed"] and str(n["kind"]) != "variant" and str(Campaign.notebook(str(n["id"]))["title"]) != "": out.append(n)
	return out

var _open := "?"   # the one page that is open ("?" until the first written page is known)
func _notes() -> void:
	var total := 0; var got := 0
	for c in Campaign.CHAPTERS:
		for n in _levels_with_notes(c["id"]):
			total += 1; got += 1 if Campaign.passed(str(n["id"])) else 0
	_count_line(got, total, "entries unlocked")
	if total == 0:
		body.add_child(Kit.label("No notebook entries are installed yet. Each level adds one: a short, sourced fact about the nervous system, unlocked the first time you pass it.", 20, Kit.TEXT_SOFT, true)); return
	if got == 0: body.add_child(Kit.label("Pass a level to write its page.", 19, Kit.TEXT_SOFT, true))
	for c in Campaign.CHAPTERS:
		var ns := _levels_with_notes(c["id"])
		if ns.is_empty(): continue
		var k := 0
		for n in ns: k += 1 if Campaign.passed(str(n["id"])) else 0
		_chapter_head(str(c["title"]), "%d of %d" % [k, ns.size()])
		var blank := []
		for n in ns:
			var id := str(n["id"])
			if not Campaign.passed(id): blank.append(str(n["title"])); continue
			var e := Campaign.notebook(id)
			if _open == "?": _open = "n:" + id
			_line("Note_" + id, "n:" + id, str(n["title"]), str(e["title"]), [[str(e["text"]), false], [str(e["citation"]), true]])
		if not blank.is_empty(): _blank_line("%d not yet written: %s." % [blank.size(), ", ".join(blank)])

## One page of the notebook as ONE line (the level in small capitals, the page's title, a mark that it opens); the page itself is under it once clicked.
## Only one page is open at a time.
func _line(ident: String, key: String, kicker: String, title: String, parts: Array) -> void:
	var is_open := _open == key; var phone := Layout.phone
	var b := Button.new(); Kit.ident(b, ident); b.focus_mode = Kit.focus_mode(); b.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	b.custom_minimum_size.y = maxf(float(Kit.fs(22)) * 2.1, Layout.tap())
	var n := StyleBoxFlat.new(); n.bg_color = Color(Kit.PANEL_HI, 0.0); n.border_color = Kit.TEXT if is_open else Kit.LINE; n.border_width_bottom = 2 if is_open else 1
	var hv := n.duplicate() as StyleBoxFlat; hv.bg_color = Color(Kit.PANEL_HI, 0.7); hv.border_color = Kit.TEXT
	for st in ["normal", "disabled"]: b.add_theme_stylebox_override(st, n)
	for st in ["hover", "pressed"]: b.add_theme_stylebox_override(st, hv)
	b.add_theme_stylebox_override("focus", Kit.ring_sb())
	var row := HBoxContainer.new(); row.set_anchors_preset(Control.PRESET_FULL_RECT); row.mouse_filter = Control.MOUSE_FILTER_IGNORE; row.offset_left = 4; row.offset_right = -8
	row.add_theme_constant_override("separation", 16); b.add_child(row)
	if kicker != "" and not phone:
		var kl := Kit.small_caps(kicker, 15, Kit.TEXT_SOFT); kl.custom_minimum_size.x = 250; kl.clip_text = true; kl.size_flags_vertical = Control.SIZE_SHRINK_CENTER; kl.mouse_filter = Control.MOUSE_FILTER_IGNORE; row.add_child(kl)
	var tl := Kit.shout(title, 23 if not phone else 18, Kit.TEXT); tl.size_flags_horizontal = Control.SIZE_EXPAND_FILL; tl.clip_text = true; tl.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	tl.size_flags_vertical = Control.SIZE_SHRINK_CENTER; tl.mouse_filter = Control.MOUSE_FILTER_IGNORE; row.add_child(tl)
	var mk := Kit.italic("close" if is_open else "read", 18, Kit.TEXT_SOFT); mk.size_flags_vertical = Control.SIZE_SHRINK_CENTER; mk.mouse_filter = Control.MOUSE_FILTER_IGNORE; row.add_child(mk)
	b.pressed.connect(func():
		GameAudio.event("click"); _open = "" if _open == key else key
		var keep := scroll.scroll_vertical; _fill(); scroll.set_deferred("scroll_vertical", keep))
	body.add_child(b)
	if not is_open: return
	var m := MarginContainer.new(); m.add_theme_constant_override("margin_left", 270 if (kicker != "" and not phone) else 6); m.add_theme_constant_override("margin_right", 60 if not phone else 6); m.add_theme_constant_override("margin_bottom", 14)
	var v := VBoxContainer.new(); v.add_theme_constant_override("separation", 8); m.add_child(v); body.add_child(m)
	for part in parts:
		if str(part[0]) == "": continue
		v.add_child(Kit.italic(str(part[0]), 17, Kit.TEXT_SOFT, true) if bool(part[1]) else Kit.label(str(part[0]), 19, Kit.TEXT, true))

## What is not written yet, as one dim line (not a wall of empty cards).
func _blank_line(t: String) -> void:
	var l := Kit.italic(t, 18, Kit.TEXT_SOFT, true); body.add_child(l)

## A chapter's running head: its name in Fraunces, a rule to the right edge, the count in italic.
var _chap := 0
func _chapter_head(title: String, count: String) -> void:
	_chap += 1
	var h := HBoxContainer.new(); h.add_theme_constant_override("separation", 14); body.add_child(h)
	var num := Kit.italic("%s." % _roman(_chap), 22, Kit.TEXT_SOFT); num.size_flags_vertical = Control.SIZE_SHRINK_CENTER; h.add_child(num)
	var t := Kit.display(title, 28, Kit.TEXT); t.size_flags_vertical = Control.SIZE_SHRINK_CENTER; h.add_child(t)
	var lead := Kit.Leader.new(); lead.size_flags_horizontal = Control.SIZE_EXPAND_FILL; h.add_child(lead)
	if count != "": var cnt := Kit.italic(count, 20, Kit.TEXT_SOFT); cnt.size_flags_vertical = Control.SIZE_SHRINK_CENTER; h.add_child(cnt)

static func _roman(n: int) -> String:
	var vals := [[10, "X"], [9, "IX"], [5, "V"], [4, "IV"], [1, "I"]]; var out := ""
	for v in vals:
		while n >= int(v[0]): out += str(v[1]); n -= int(v[0])
	return out

func _concepts() -> void:
	var idx := Campaign.concept_index(); var total := idx.size(); var got := 0
	for c in idx: got += 1 if Campaign.passed(str(idx[c]["level"])) else 0
	_count_line(got, total, "concepts learned")
	if total == 0:
		body.add_child(Kit.label("No concepts are installed yet. Every level introduces one idea; they collect here as you pass the levels.", 20, Kit.TEXT_SOFT, true)); return
	var by_ch := {}
	for c in idx:
		var ch := Campaign.chapter_of(str(idx[c]["level"]))
		if not by_ch.has(ch): by_ch[ch] = []
		(by_ch[ch] as Array).append(c)
	for ch in Campaign.CHAPTERS:
		if not by_ch.has(ch["id"]): continue
		_chapter_head(str(ch["title"]), "")
		var blank := 0
		for c in by_ch[ch["id"]]:
			var ix: Dictionary = idx[c]; var lvl := str(ix["level"]); var title := str(Campaign.info(lvl)["title"])
			if not Campaign.passed(lvl): blank += 1; continue
			if _open == "?": _open = "c:" + str(c)
			var used := []
			for u in ix["used_by"]:
				if Campaign.passed(str(u)): used.append(str(Campaign.info(str(u))["title"]))
			var tail := "Introduced in %s." % title + ((" Used again in %s." % ", ".join(used)) if not used.is_empty() else "")
			_line("Concept_" + Kit.slug(str(c)), "c:" + str(c), "", Campaign.concept_title(str(c)), [[Campaign.concept_blurb(str(c)), false], [Campaign.concept_citation(str(c)), true], [tail, true]])
		if blank > 0: _blank_line("%d not yet observed. Each is learned by passing its level." % blank)
