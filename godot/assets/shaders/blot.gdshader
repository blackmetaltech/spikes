// The blot around a cell that fires: its colour bleeds into the wet paper, with an uneven edge, and dries away.
shader_type spatial;
render_mode unshaded, shadows_disabled, fog_disabled, blend_mul, depth_draw_never;
#include "res://assets/shaders/slide.gdshaderinc"
uniform vec3 hot = vec3(0.93, 0.24, 0.06);
uniform float fire = 0.0;
uniform float seed = 0.0;
void vertex() { MODELVIEW_MATRIX = VIEW_MATRIX * mat4(INV_VIEW_MATRIX[0], INV_VIEW_MATRIX[1], INV_VIEW_MATRIX[2], MODEL_MATRIX[3]); }
void fragment() {
	vec2 q = UV * 2.0 - 1.0; float t = atan(q.y, q.x); float r = length(q) * (1.0 + 0.07 * sin(t * 3.0 + seed) + 0.05 * sin(t * 7.0 + seed * 2.3)) / (0.62 + 0.28 * fire);
	float a = smoothstep(1.0, 0.80, r) * (0.55 + 0.45 * smoothstep(0.55, 0.92, r)) * 0.5 + 0.5 * exp(-r * r * 4.0) * step(r, 1.0);
	ALBEDO = shown(mix(vec3(1.0), lin(mix(hot, vec3(1.0), 0.30)), a * fire * 0.62), OUTPUT_IS_SRGB);
}
