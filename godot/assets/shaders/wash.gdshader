// A pale watercolour wash laid over the sheet: it only takes light away, so washes deepen where they cross. The pigment gathers a little at the edge.
shader_type spatial;
render_mode unshaded, shadows_disabled, fog_disabled, blend_mul, depth_draw_never;
#include "res://assets/shaders/slide.gdshaderinc"
uniform vec3 tint = vec3(0.80, 0.55, 0.52);
uniform float body = 0.35;      // how much of the tint the middle takes
uniform float edge = 0.35;      // and the rim on top of it
uniform vec3 aim = vec3(0.0);
uniform float deep = 20.0;
void fragment() {
	float n = clamp(dot(normalize(NORMAL), normalize(VIEW)), 0.0, 1.0); float a = body + edge * smoothstep(0.62, 0.22, n); a *= smoothstep(0.0, 0.16, n);
	float haze = smoothstep(-0.5, 5.0, (-VERTEX.z - distance(CAMERA_POSITION_WORLD, aim)) / deep);
	ALBEDO = shown(mix(vec3(1.0), lin(tint), a * (1.0 - 0.85 * haze)), OUTPUT_IS_SRGB);
}
