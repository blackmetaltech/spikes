class_name TissueView
extends SubViewportContainer
## The circuit on the bench, seen through the microscope: Golgi-stained neurons in lamplight on the notebook's own sheet, every connection an axon with
## its boutons, and the impulses of the running simulation travelling along them as beads of wet colour. Pigment only, no glow. It reads the same circuit and the same spikes as the plate and changes
## nothing. Drag turns it, the wheel or two fingers bring it closer, a double press on the tissue frames it again.

const U := 0.1               ## tissue units per bench unit (10 bench µm)
const CELLS_MAX := 26        ## cells shown of one large group
const AXONS_MAX := 90
var editor: CircuitEditor
var _vp: SubViewport
var _root: Node3D
var _cam: Camera3D
var _cells: Array = []       # [{gi, mat, age, prev}]
var _axons: Array = []       # [{gi, mat, ring, k}] an axon and the cell it leaves (gi < 0: a sensor's fibre, fires with the cells it reaches)
var _rbc: MultiMesh
var _rbc_path := PackedVector3Array()
var _t := 0.0
var _names: Array = []       # [text, where, colour]
var _over: Control
var _key := 0
const YAW0 := 0.22
var _yaw := YAW0; var _pitch := 0.12; var _dist := 60.0; var _fit := 60.0; var _aim := Vector3.ZERO; var _idle := 0.0
var _drag := false; var _touch := {}; var _pinch := 0.0; var _tap := -1000
static var _shape := {}

static func low() -> bool: return Platform.mobile() or RenderingServer.get_current_rendering_method() == "gl_compatibility"

func _ready() -> void:
	stretch = true; mouse_filter = Control.MOUSE_FILTER_STOP; set_anchors_preset(Control.PRESET_FULL_RECT); set_meta("own_drag", true); tooltip_text = ""
	_vp = SubViewport.new(); _vp.own_world_3d = true; _vp.msaa_3d = Viewport.MSAA_2X if low() else Viewport.MSAA_4X; _vp.handle_input_locally = false; _vp.gui_disable_input = true; add_child(_vp)
	if Platform.mobile(): _vp.scaling_3d_scale = 0.9
	var e := Environment.new(); e.background_mode = Environment.BG_COLOR; e.background_color = Gfx.SHEET; e.tonemap_mode = Environment.TONE_MAPPER_LINEAR; e.set_meta("tissue", true)
	var we := WorldEnvironment.new(); we.environment = e; _vp.add_child(we)
	_cam = Camera3D.new(); _cam.fov = 38.0; _cam.near = 0.5; _cam.far = 600.0; _vp.add_child(_cam)
	var sheet := MeshInstance3D.new(); var sq := QuadMesh.new(); sq.size = Vector2(2400, 1200); sheet.mesh = sq; sheet.material_override = _mat("slide"); sheet.position.z = -590.0; _cam.add_child(sheet)
	_root = Node3D.new(); _vp.add_child(_root)
	var aged := Control.new(); aged.mouse_filter = Control.MOUSE_FILTER_IGNORE; aged.set_anchors_preset(Control.PRESET_FULL_RECT); add_child(aged); aged.draw.connect(func(): Gfx.aged_sheet(aged, Rect2(Vector2.ZERO, aged.size)))
	_over = Control.new(); _over.mouse_filter = Control.MOUSE_FILTER_IGNORE; _over.set_anchors_preset(Control.PRESET_FULL_RECT); add_child(_over); _over.draw.connect(_draw_names)

# ---------------------------------------------------------------------------------------------------- shapes

static func _rr(r: RandomNumberGenerator, a: float, b: float) -> float: return r.randf_range(a, b)

## A bent, tapering branch as rings joined into a skin. `d0`, `d1` = distance from the soma at its ends (the wave runs along it).
static func _branch(st: SurfaceTool, pts: PackedVector3Array, r0: float, r1: float, d0: float, d1: float, sides: int, flare := 0.0) -> void:
	var n := pts.size(); var prev: Array = []; var x := Vector3.ZERO
	for i in n:
		var tn := (pts[mini(i + 1, n - 1)] - pts[maxi(i - 1, 0)]).normalized()
		x = (x - tn * x.dot(tn)) if i > 0 else tn.cross(Vector3(0.31, 0.2, 0.93)); x = x.normalized(); var y := tn.cross(x)
		var t := float(i) / (n - 1); var rad := lerpf(r0, r1, pow(t, 0.7)) + flare * exp(-t * 9.0); var ring: Array = []
		for k in sides + 1: var a := TAU * k / sides; var nn := x * cos(a) + y * sin(a); ring.append([pts[i] + nn * rad, nn, Vector2(lerpf(d0, d1, t), 0.0), Vector2(rad, 0.0)])
		if i > 0:
			for k in sides:
				for v: Array in [prev[k], ring[k], prev[k + 1], prev[k + 1], ring[k], ring[k + 1]]: st.set_normal(v[1]); st.set_uv(v[2]); st.set_uv2(v[3]); st.add_vertex(v[0])
		prev = ring

static func _walk(r: RandomNumberGenerator, from: Vector3, dir: Vector3, length: float, wander: float, lift: Vector3, steps := 7) -> PackedVector3Array:
	var p := PackedVector3Array([from]); var d := dir.normalized(); var q := from
	for i in steps:
		d = (d + Vector3(_rr(r, -1, 1), _rr(r, -1, 1), _rr(r, -1, 1)) * wander + lift).normalized(); q += d * length / steps; p.append(q)
	return p

static func _arbor(st: SurfaceTool, r: RandomNumberGenerator, from: Vector3, dir: Vector3, length: float, rad: float, d0: float, span: float, depth: int, lift: Vector3, spines: bool) -> void:
	var pts := _walk(r, from, dir, length, 0.22, lift); var d1 := d0 + length / span
	_branch(st, pts, rad, rad * 0.55, d0, d1, 7 if rad > 0.12 else 5)
	if spines:
		for i in range(1, pts.size() - 1):   # dendritic spines: short stubs with a head
			for q in 3:
				var a := pts[i].lerp(pts[i + 1], _rr(r, 0, 1)); var o := Vector3(_rr(r, -1, 1), _rr(r, -1, 1), _rr(r, -1, 1)).normalized(); var L := rad + _rr(r, 0.13, 0.24)
				_branch(st, PackedVector3Array([a, a + o * L * 0.7, a + o * L]), 0.020, 0.058, d0, d1, 3)
	if depth <= 0: return
	var end := pts[pts.size() - 1]; var dd := (end - pts[pts.size() - 2]).normalized()
	for k in 2:
		var side := dd.cross(Vector3(_rr(r, -1, 1), _rr(r, -1, 1), _rr(r, -1, 1))).normalized()
		_arbor(st, r, end, dd + side * _rr(r, 0.45, 0.85) * (1.0 if k == 0 else -1.0), length * _rr(r, 0.55, 0.85), rad * 0.58, d1, span, depth - 1, lift, spines)

## One neuron: `kind` E (a pyramidal cell: a pear of a soma, one thick apical dendrite with a tuft, a skirt of basal ones) or I (a round soma, dendrites
## to every side). `v` picks one of a few individuals. The soma's radius is 1.
static func neuron(kind: String, v: int, fine: bool) -> ArrayMesh:
	var key := "%s%d%s" % [kind, v, fine]
	if _shape.has(key): return _shape[key]
	var r := RandomNumberGenerator.new(); r.seed = 40 + v * 17 + (900 if kind == "I" else 0); var st := SurfaceTool.new(); st.begin(Mesh.PRIMITIVE_TRIANGLES); var span := 15.0; var sp := fine
	# the soma: a sphere drawn out upwards in a pyramidal cell, softly lumpy
	var A := 28; var B := 18; var g: Array = []; var nz := FastNoiseLite.new(); nz.seed = v + 3; nz.frequency = 0.9
	for j in B + 1:
		var row: Array = []
		for i in A + 1:
			var th := PI * j / B; var ph := TAU * (i % A) / A; var n := Vector3(sin(th) * cos(ph), cos(th), sin(th) * sin(ph)); var k := 1.0 + 0.09 * nz.get_noise_3dv(n * 2.0)
			var p := n * k
			if kind == "E": var up := clampf(n.y, 0.0, 1.0); p = Vector3(n.x * (1.0 - 0.45 * up), n.y * (1.0 + 0.75 * up * up), n.z * (1.0 - 0.45 * up)) * k
			else: p *= 0.95
			row.append(p)
		g.append(row)
	for j in B:
		for i in A:
			for q: Array in [[j, i], [j + 1, i], [j, i + 1], [j, i + 1], [j + 1, i], [j + 1, i + 1]]:
				var p: Vector3 = g[q[0]][q[1]]; st.set_normal((p * Vector3(1, 0.62 if kind == "E" and p.y > 0 else 1.0, 1)).normalized()); st.set_uv(Vector2(0, 1)); st.set_uv2(Vector2.ONE); st.add_vertex(p)
	if kind == "E":
		var apex := Vector3(0, 0.75, 0); var tr := _walk(r, apex, Vector3(_rr(r, -0.1, 0.1), 1, _rr(r, -0.1, 0.1)), 7.05, 0.07, Vector3(0, 0.05, 0), 10); _branch(st, tr, 0.34, 0.17, 0.02, 0.42, 9, 0.30)
		for i in range(3, 10, 2): _arbor(st, r, tr[i], Vector3(_rr(r, -1, 1), _rr(r, 0.1, 0.5), _rr(r, -1, 1)), _rr(r, 1.6, 2.6), 0.085, 0.1 + 0.032 * i, span, 1, Vector3(0, 0.04, 0), sp)   # obliques
		for k in 4: var a := TAU * (k + _rr(r, 0, 0.6)) / 4.0; _arbor(st, r, tr[10], Vector3(cos(a) * 0.8, 0.8, sin(a) * 0.8), _rr(r, 1.8, 2.6), 0.11, 0.42, span, 2, Vector3(0, 0.05, 0), sp)   # the tuft
		for k in 5: var a := TAU * (k + _rr(r, -0.25, 0.25)) / 5.0; var d := Vector3(cos(a), -0.42, sin(a)).normalized(); _branch(st, PackedVector3Array([d * 0.55, d * 0.95, d * 1.35]), 0.42, 0.16, 0.0, 0.03, 8); _arbor(st, r, d * 1.3, d, _rr(r, 1.6, 2.3), 0.15, 0.03, span, 2, Vector3(0, -0.03, 0), sp)
	else:
		for k in 7:
			var y := 1.0 - 2.0 * (k + 0.5) / 7.0; var a := k * 2.399 + v; var d := Vector3(cos(a) * sqrt(1 - y * y), y, sin(a) * sqrt(1 - y * y)); _branch(st, PackedVector3Array([d * 0.5, d * 0.9, d * 1.3]), 0.36, 0.13, 0.0, 0.03, 8); _arbor(st, r, d * 1.25, d, _rr(r, 1.9, 2.9), 0.125, 0.03, span, 2, Vector3.ZERO, false)
	st.index(); var m := st.commit(); _shape[key] = m; return m

static func _bez(a: Vector3, b: Vector3, c: Vector3, d: Vector3, n: int) -> PackedVector3Array:
	var o := PackedVector3Array()
	for i in n + 1: o.append(a.bezier_interpolate(b, c, d, float(i) / n))
	return o

## Six small spheres in one mesh, one for each impulse an axon can carry at once; the shader sets them on the curve (UV.y = 2 + its number).
static func _beads() -> ArrayMesh:
	if _shape.has("beads"): return _shape["beads"]
	var st := SurfaceTool.new(); st.begin(Mesh.PRIMITIVE_TRIANGLES)
	for b in 6:
		for j in 8:
			for i in 12:
				for q: Vector2i in [Vector2i(j, i), Vector2i(j, i + 1), Vector2i(j + 1, i), Vector2i(j, i + 1), Vector2i(j + 1, i + 1), Vector2i(j + 1, i)]:
					var th := PI * q.x / 8.0; var ph := -TAU * q.y / 12.0; var n := Vector3(sin(th) * cos(ph), cos(th), sin(th) * sin(ph)); st.set_normal(n); st.set_uv(Vector2(0, 2 + b)); st.set_uv2(Vector2.ZERO); st.add_vertex(Vector3.ZERO)
	var m := st.commit(); _shape["beads"] = m; return m

func _fibre(cv: Array, seg: int, rad: float, col: Color, gi: int, watch := -1) -> void:
	var pts := _bez(cv[0], cv[1], cv[2], cv[3], seg); var st := SurfaceTool.new(); st.begin(Mesh.PRIMITIVE_TRIANGLES); _branch(st, pts, rad, rad * 0.7, 0.0, 0.985, 6)
	var end := pts[pts.size() - 1]; var r := RandomNumberGenerator.new(); r.seed = int(end.x * 97.0 + end.y * 13.0)   # boutons: the axon ends in a few swellings on its target
	for k in 4:
		var o := end + Vector3(_rr(r, -0.7, 0.7), _rr(r, -0.7, 0.7), _rr(r, -0.7, 0.7)); var bp := PackedVector3Array()
		_branch(st, PackedVector3Array([end, end.lerp(o, 0.5) + Vector3(0, 0.08, 0), o]), rad * 0.55, rad * 0.45, 1.0, 1.0, 4)
		for q in 7: bp.append(o + Vector3(0, -0.2 + 0.4 * q / 6.0, 0))
		var pv: Array = []
		for q in 7:   # a small round bouton
			var th := PI * q / 6.0; var ring: Array = []
			for s in 8: var a := TAU * s / 7.0; var n := Vector3(sin(th) * cos(a), -cos(th), sin(th) * sin(a)); ring.append([o + n * 0.24, n])
			if q > 0:
				for s in 7: for vv: Array in [pv[s], ring[s], pv[s + 1], pv[s + 1], ring[s], ring[s + 1]]: st.set_normal(vv[1]); st.set_uv(Vector2(1, 1)); st.set_uv2(Vector2(0.24, 0)); st.add_vertex(vv[0])
			pv = ring
	var L := 0.0
	for i in pts.size() - 1: L += pts[i].distance_to(pts[i + 1])
	var m := _mat("fibre", col); m.set_shader_parameter("len", L); m.set_shader_parameter("dur", clampf(L / 34.0, 0.35, 1.3))
	st.append_from(_beads(), 0, Transform3D.IDENTITY)
	for k in 4: m.set_shader_parameter("c%d" % k, cv[k])
	var ring0 := PackedFloat32Array(); ring0.resize(6); ring0.fill(-99.0); m.set_shader_parameter("t0", ring0)
	var mi := MeshInstance3D.new(); mi.mesh = st.commit(); mi.material_override = m; _root.add_child(mi); _axons.append({"gi": gi, "watch": watch, "mat": m, "ring": ring0, "k": 0, "prev": 0.0, "next": 0.0})

static func _v(c: Color) -> Vector3: return Vector3(c.r, c.g, c.b)

## A pigment: the stain at rest, darkened with sepia ink where it is dense, and the same hue at full strength for an impulse.
static func _mat(sh: String, col := Color.BLACK) -> ShaderMaterial:
	var m := ShaderMaterial.new(); m.shader = load("res://assets/shaders/%s.gdshader" % sh); m.set_shader_parameter("stain", _v(col)); m.set_shader_parameter("ink", _v(Color("#2C1C15").lerp(col, 0.10 if col.r > col.b else 0.30)))
	m.set_shader_parameter("hot", _v(Color.from_hsv(col.h, minf(col.s * 1.12, 1.0), clampf(col.v * 1.45, 0.0, 0.93)))); return m

# ---------------------------------------------------------------------------------------------------- the tissue

func _stain(kind: String) -> Color: return Kit.inh() if kind == "I" else Kit.exc()

func _signature() -> int:
	var a: Array = []
	for p in editor._pops(): a.append([p["id"], p["n"], p["kind"], Vector2i((p["c"] as Vector2) / maxf(editor._g.get("scale", 1.0), 0.001))])
	for q: Dictionary in editor.circuit.get("projections", []): a.append([q.get("pre"), q.get("post")])
	return a.hash()

func rebuild() -> void:
	for c in _root.get_children(): c.free()
	_cells.clear(); _axons.clear(); _names.clear(); _t = 0.0; var pops := editor._pops(); var sc := maxf(float(editor._g.get("scale", 1.0)), 0.001); var fine := not low(); var where := {}; var box := AABB(); var first := true; var total := 0
	for p: Dictionary in pops: total += mini(int(p["n"]), CELLS_MAX)
	var few := total < 60
	var ctr := (editor._g.get("nbb", Rect2()) as Rect2).get_center() / sc
	for p: Dictionary in pops:
		var n: int = p["n"]; var m := mini(n, CELLS_MAX); var c: Vector2 = ((p["c"] as Vector2) / sc - ctr) * U * 0.92; var at: Array = []; var spread := 2.6 * sqrt(float(m)) + (0.0 if m == 1 else 1.4); var kind: String = p["kind"]
		for k in m:
			var a := k * 2.39996 + float(p["pi"]); var q := sqrt((k + 0.5) / m) * spread if m > 1 else 0.0
			var pos := Vector3(c.x + cos(a) * q * 0.62, -c.y + sin(k * 1.7 + p["pi"]) * q * 0.55, sin(a) * q + sin(float(p["pi"]) * 2.3) * 3.0)
			var gi: int = int(p["first"]) + int(float(k) * n / m); var mi := MeshInstance3D.new(); mi.mesh = neuron(kind, (k + int(p["pi"])) % 4, fine and few); mi.position = pos; mi.rotation = Vector3(sin(k * 3.1) * 0.12, k * 1.9 + p["pi"], cos(k * 2.3) * 0.12); mi.scale = Vector3.ONE * (1.15 if kind == "E" else 1.0)
			var mt := _mat("tissue", _stain(kind)); mi.material_override = mt; _root.add_child(mi)
			var bm := _mat("blot", _stain(kind)); bm.set_shader_parameter("seed", float(gi)); var bq := QuadMesh.new(); bq.size = Vector2(9, 9); var blot := MeshInstance3D.new(); blot.mesh = bq; blot.material_override = bm; blot.position = pos; blot.visible = false; _root.add_child(blot)
			_cells.append({"gi": gi, "mat": mt, "blot": blot, "age": 9.0, "prev": 0.0}); at.append([pos, gi])
			var bx := AABB(pos - Vector3(2.5, 5.2, 2.5), Vector3(5, 18.4 if kind == "E" else 9.5, 5)); box = bx if first else box.merge(bx); first = false
		where[p["id"]] = at; _label(str(p["id"]) + (" ×%d" % n if n > 1 else ""), Vector3(c.x, -c.y - spread * 0.55 - 4.8, 0), Kit.TEXT)
	var used := 0
	for pj: Dictionary in editor.circuit.get("projections", []):
		var a: Array = where.get(str(pj.get("pre", "")), []); var b: Array = where.get(str(pj.get("post", "")), [])
		if a.is_empty() or b.is_empty(): continue
		var kind := str(editor._g["kinds"].get(str(pj.get("pre", "")), "E"))
		for k in mini(3 if a.size() > 1 or b.size() > 1 else 1, maxi(a.size(), b.size())):
			if used >= AXONS_MAX: break
			var s: Array = a[k % a.size()]; var t: Array = b[(k * 2 + 1) % b.size()]
			if s == t and b.size() > 1: t = b[(k * 2 + 2) % b.size()]
			var p0: Vector3 = s[0] + Vector3(0, -0.9, 0); var p3: Vector3 = t[0] + Vector3(sin(k * 2.0 + used) * 1.1, 1.9 if k % 2 == 0 else -1.2, cos(k * 3.0 + used) * 1.1); var L := p0.distance_to(p3); var up := (5.0 + L * 0.16) * (1.0 if used % 2 == 0 else -1.0)
			var zz := sin(used * 1.9) * (4.0 + L * 0.12); _fibre([p0, p0 + Vector3((p3.x - p0.x) * 0.2, -3.0 + minf(up, 0.0), zz), p3 + Vector3((p0.x - p3.x) * 0.3, up, zz), p3], clampi(int(L), 20, 44), 0.085, _stain(kind), s[1]); used += 1
	_channels(where, box)
	if first: box = AABB(Vector3(-8, -8, -8), Vector3(16, 16, 16))
	_surroundings(box)
	_aim = box.get_center(); var deep := box.size.z * 0.5 + 8.0
	for c in _root.get_children():
		var sm := (c as GeometryInstance3D).material_override as ShaderMaterial if c is GeometryInstance3D else null
		if sm != null: sm.set_shader_parameter("aim", _aim); sm.set_shader_parameter("deep", deep)
	_fit = _fit_dist(box); _dist = _fit; _key = _signature()

## How far back the camera stands so that the whole block is in the picture from the opening angle, near corners included.
func _fit_dist(box: AABB) -> float:
	var asp := maxf(size.x / maxf(size.y, 1.0), 0.4); var tf := tan(deg_to_rad(_cam.fov * 0.5)); var b := Basis(Vector3.UP, YAW0) * Basis(Vector3.RIGHT, -0.12); var d := 12.0
	for k in 8:
		var q := b.inverse() * (box.get_endpoint(k) + Vector3((-7.0 if k < 4 else 7.0), 0, 0) - _aim); d = maxf(d, q.z + maxf(absf(q.y) / tf, absf(q.x) / (tf * asp)))
	return d * 0.94

func _label(text: String, at: Vector3, col: Color) -> void: _names.append([text, at, col])

## The names are set in ink over the picture, not in the tissue: always sharp, never through the lens blur, and never over each other.
func _draw_names() -> void:
	var fz := Kit.fs(16); var font := Gfx.serif_italic(); var taken: Array = []; var k := Vector2(_over.size) / Vector2(_vp.size)
	for e: Array in _names:
		if _cam.is_position_behind(e[1]): continue
		var w := font.get_string_size(e[0], HORIZONTAL_ALIGNMENT_LEFT, -1, fz).x; var p := _cam.unproject_position(e[1]) * k; var r := Rect2(p - Vector2(w * 0.5 + 4.0, fz), Vector2(w + 8.0, fz + 8.0)); r.position.x = clampf(r.position.x, 4.0, _over.size.x - r.size.x - 4.0)
		for t in 6:
			var hit := false
			for o: Rect2 in taken: if o.intersects(r): r.position.y = o.end.y + 1.0; hit = true
			if not hit: break
		r.position.y = clampf(r.position.y, 4.0, _over.size.y - r.size.y - 4.0); taken.append(r); _over.draw_string_outline(font, r.position + Vector2(4.0, fz), e[0], HORIZONTAL_ALIGNMENT_LEFT, -1, fz, 8, Color(Gfx.SHEET, 0.92)); _over.draw_string(font, r.position + Vector2(4.0, fz), e[0], HORIZONTAL_ALIGNMENT_LEFT, -1, fz, e[2])

## Sensors come in from the left as green fibres, motor nerves leave to the right.
func _channels(where: Dictionary, box: AABB) -> void:
	for side: String in ["inputs", "outputs"]:
		var l: Array = editor.circuit.get(side, []); var is_in := side == "inputs"; var x := box.position.x - 9.0 if is_in else box.end.x + 9.0; var n := mini(l.size(), 12); var col := Kit.SENSOR if is_in else Kit.MOTOR
		for i in n:
			var ch: Dictionary = l[i * l.size() / n]; var y := box.get_center().y + ((n - 1) * 0.5 - i) * minf(5.0, box.size.y * 1.2 / n); var pids := {}
			for q in ch.get("targets" if is_in else "neurons", []): pids[str(Circuits.proj_pop(q))] = true
			for pid in pids:
				var at: Array = where.get(pid, [])
				for k in mini(2, at.size()):
					var c: Vector3 = at[(k * 3) % at.size()][0]; var e := Vector3(x, y, sin(i * 2.0 + k) * 2.0); var mid := (e.x + c.x) * 0.5
					if is_in: _fibre([e, Vector3(mid, y, e.z), Vector3(mid, c.y - 2.0, c.z), c + Vector3(-1.1, -0.5, 0.4)], 30, 0.075, col, -1, at[(k * 3) % at.size()][1])
					else: _fibre([c + Vector3(0.2, -0.9, 0), Vector3(mid, c.y - 5.0, c.z), Vector3(mid, y, e.z), e], 30, 0.075, col, at[(k * 3) % at.size()][1])
			if n <= 8: _label(str(ch.get("name", "")), Vector3(x + (-1.0 if is_in else 1.0), y + 1.6, 0), col.darkened(0.25))

## What else is in the block, laid in as washes: the nuclei of glia and a capillary with red cells rolling through it.
func _surroundings(box: AABB) -> void:
	var r := RandomNumberGenerator.new(); r.seed = 5; var c := box.get_center(); var ext := box.size.length() * 0.5 + 14.0; var sm := SphereMesh.new(); sm.radius = 0.5; sm.height = 1.0; sm.radial_segments = 20; sm.rings = 12
	var mm := MultiMesh.new(); mm.transform_format = MultiMesh.TRANSFORM_3D; mm.mesh = sm; mm.instance_count = 60 if low() else 90
	for i in mm.instance_count:
		var p := c + Vector3(r.randf_range(-1.6, 1.6) * ext, r.randf_range(-1.0, 1.0) * ext, -4.0 - pow(r.randf(), 0.7) * ext * 1.9); var s := r.randf_range(1.3, 2.6); mm.set_instance_transform(i, Transform3D(Basis.from_euler(Vector3(r.randf() * 6, r.randf() * 6, 0)).scaled(Vector3(s, s * r.randf_range(0.6, 1.0), s)), p))
	var mi := MultiMeshInstance3D.new(); mi.multimesh = mm; mi.material_override = _wash(Color("#7F92CC"), 0.26, 0.26); _root.add_child(mi)
	# the vessel
	var y0 := c.y - box.size.y * 0.15; var z := box.position.z - 9.0; _rbc_path = _bez(Vector3(c.x - ext * 2.2, y0 - ext * 0.5, z - 8), Vector3(c.x - ext * 0.6, y0 + ext * 0.5, z + 2), Vector3(c.x + ext * 0.5, y0 - ext * 0.55, z - 2), Vector3(c.x + ext * 2.2, y0 + ext * 0.55, z - 10), 60)
	var st := SurfaceTool.new(); st.begin(Mesh.PRIMITIVE_TRIANGLES); _branch(st, _rbc_path, 2.5, 2.2, 0.0, 0.0, 22);
	var vi := MeshInstance3D.new(); vi.mesh = st.commit(); vi.material_override = _wash(Color("#D98F86"), 0.27, 0.36); _root.add_child(vi)
	var disc := SphereMesh.new(); disc.radius = 0.85; disc.height = 0.55; disc.radial_segments = 16; disc.rings = 8; _rbc = MultiMesh.new(); _rbc.transform_format = MultiMesh.TRANSFORM_3D; _rbc.mesh = disc; _rbc.instance_count = 70
	var ri := MultiMeshInstance3D.new(); ri.multimesh = _rbc; ri.material_override = _wash(Color("#BE4A3C"), 0.50, 0.25); _root.add_child(ri); _flow()

static func _wash(tint: Color, body: float, edge: float) -> ShaderMaterial:
	var m := _mat("wash"); m.set_shader_parameter("tint", _v(tint)); m.set_shader_parameter("body", body); m.set_shader_parameter("edge", edge); return m

func _flow() -> void:
	if _rbc == null: return
	var n := _rbc_path.size() - 1
	for i in _rbc.instance_count:
		var u := fposmod(float(i) / _rbc.instance_count + _t * 0.012 + 0.004 * sin(i * 5.0), 1.0) * n; var k := mini(int(u), n - 1); var p := _rbc_path[k].lerp(_rbc_path[k + 1], u - k); var a := i * 2.4
		_rbc.set_instance_transform(i, Transform3D(Basis.from_euler(Vector3(i * 1.3 + _t * 0.7, i * 2.1, _t * 0.5 + i)), p + Vector3(0, cos(a), sin(a)) * (0.5 + 0.85 * fposmod(i * 0.618, 1.0))))

# ---------------------------------------------------------------------------------------------------- the view

func _process(dt: float) -> void:
	if not is_visible_in_tree() or editor == null or editor.circuit.is_empty(): return
	if _key != _signature(): rebuild()
	_t += dt; _idle += dt
	for c: Dictionary in _cells:
		var f := editor._flash(c.gi); c.age = 0.0 if f > float(c.prev) + 0.2 else float(c.age) + dt; c.prev = f; (c.mat as ShaderMaterial).set_shader_parameter("fire", f); (c.mat as ShaderMaterial).set_shader_parameter("age", c.age)
		var blot: MeshInstance3D = c.blot; blot.visible = f > 0.02
		if blot.visible: (blot.material_override as ShaderMaterial).set_shader_parameter("fire", f)
	for a: Dictionary in _axons:
		var gi: int = a.gi if int(a.gi) >= 0 else a.watch; var f := editor._flash(gi)
		if f > float(a.prev) + 0.2 and _t >= float(a.next): a.ring[int(a.k) % 6] = _t; a.k = int(a.k) + 1; a.next = _t + 0.10; (a.mat as ShaderMaterial).set_shader_parameter("t0", a.ring)
		a.prev = f; (a.mat as ShaderMaterial).set_shader_parameter("now", _t)
	_flow()
	if _idle > 2.5 and not Settings.reduced_motion: _yaw += dt * 0.045 * cos(_t * 0.12)
	var off := Vector3(sin(_yaw) * cos(_pitch), sin(_pitch), cos(_yaw) * cos(_pitch)) * _dist; _cam.position = _aim + off; _cam.look_at(_aim)
	_over.queue_redraw()

func _turn(d: Vector2) -> void: _yaw -= d.x * 0.006; _pitch = clampf(_pitch + d.y * 0.005, -1.35, 1.35); _idle = 0.0
func _zoom(k: float) -> void: _dist = clampf(_dist * k, 9.0, _fit * 1.8); _idle = 0.0

func _press_at() -> void:
	var now := Time.get_ticks_msec()
	if now - _tap < 350: _yaw = YAW0; _pitch = 0.12; _dist = _fit
	_tap = now

func _gui_input(e: InputEvent) -> void:
	if e is InputEventMouseButton:
		var b := e as InputEventMouseButton
		if b.button_index == MOUSE_BUTTON_WHEEL_UP and b.pressed: _zoom(0.9)
		elif b.button_index == MOUSE_BUTTON_WHEEL_DOWN and b.pressed: _zoom(1.0 / 0.9)
		elif b.button_index in [MOUSE_BUTTON_LEFT, MOUSE_BUTTON_RIGHT, MOUSE_BUTTON_MIDDLE] and _touch.is_empty():
			_drag = b.pressed
			if b.pressed: _press_at()
		accept_event()
	elif e is InputEventMouseMotion and _drag and _touch.is_empty(): _turn((e as InputEventMouseMotion).relative); accept_event()
	elif e is InputEventScreenTouch:
		var s := e as InputEventScreenTouch
		if s.pressed: _touch[s.index] = s.position; (_press_at() if _touch.size() == 1 else null)
		else: _touch.erase(s.index)
		_pinch = 0.0; _drag = false; accept_event()
	elif e is InputEventScreenDrag:
		var d := e as InputEventScreenDrag; _touch[d.index] = d.position
		if _touch.size() == 1: _turn(d.relative * 0.8)
		elif _touch.size() >= 2:
			var v := _touch.values(); var L: float = (v[0] as Vector2).distance_to(v[1])
			if _pinch > 0.0 and L > 1.0: _zoom(_pinch / L)
			_pinch = L
		accept_event()
	elif e is InputEventMagnifyGesture: _zoom(1.0 / maxf((e as InputEventMagnifyGesture).factor, 0.1)); accept_event()
