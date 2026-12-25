// A Golgi-stained cell in transmitted light: the stain is dense where the cell is thick and lets the lamp through at the rim and in thin branches,
// where its own colour shows. When the cell fires, saturated pigment floods the soma and runs out along every branch.
// UV.x = distance from the soma along the branch (0..1), UV.y = 1 on the soma. UV2.x = the branch's radius.
shader_type spatial;
render_mode unshaded, shadows_disabled, fog_disabled;
#include "res://assets/shaders/slide.gdshaderinc"
uniform vec3 stain = vec3(0.72, 0.27, 0.11);
uniform vec3 hot = vec3(0.93, 0.24, 0.06);
uniform vec3 ink = vec3(0.17, 0.10, 0.07);
uniform float fire = 0.0;       // the cell's flash, 1 at a spike and falling
uniform float age = 9.0;        // seconds since its last spike
uniform vec3 aim = vec3(0.0);   // the middle of the block, and how deep the block is: what lies behind it pales
uniform float deep = 20.0;
varying float thin;
void vertex() {   // a branch never gets thinner than a hairline: it pales instead, so it does not break into dots
	float z = -(MODELVIEW_MATRIX * vec4(VERTEX, 1.0)).z; float px = 2.0 * z / (abs(PROJECTION_MATRIX[1][1]) * VIEWPORT_SIZE.y); float want = max(UV2.x, 0.62 * px);
	VERTEX += NORMAL * (want - UV2.x); thin = UV2.x / want;
}
void fragment() {
	float n = clamp(dot(normalize(NORMAL), normalize(VIEW)), 0.0, 1.0); float d = UV.x; float body = UV.y;
	float thick = mix(0.90 * exp(-d * 0.45), 1.0, body); float a = thick * mix(0.62, 0.97, smoothstep(0.0, 0.75, n)) * mix(0.40, 1.0, thin);
	vec3 paper = slide(SCREEN_UV, VIEWPORT_SIZE); vec3 s = lin(stain); vec3 k = lin(ink);
	vec3 pig = mix(mix(s, k, mix(0.84, 0.42, body)), k, smoothstep(0.05, 0.80, n) * 0.92);
	float wave = exp(-pow((d - age * 2.6) * 5.0, 2.0)) * step(age, 1.2) * exp(-age * 1.8);
	float f = clamp(pow(fire, 1.4) * mix(0.35 * exp(-d * 2.2), 1.0, body) + wave * 1.2, 0.0, 1.0);
	pig = mix(pig, lin(hot) * mix(0.62, 1.12, n), f); a = mix(a, 0.97, f);
	float haze = smoothstep(-0.2, 2.2, (-VERTEX.z - distance(CAMERA_POSITION_WORLD, aim)) / deep);
	ALBEDO = shown(lay(paper, pig, a * (1.0 - 0.85 * haze)), OUTPUT_IS_SRGB);
}
