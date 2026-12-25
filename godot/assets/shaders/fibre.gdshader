// An axon: a fine ink line, and the impulses running along it as beads of wet colour, each with a rim of ink and a stained wake.
// UV.x = 0 at the soma, 1 at the synapse; UV.y = 1 on a bouton. UV2.x = the line's radius.
shader_type spatial;
render_mode unshaded, shadows_disabled, fog_disabled;
#include "res://assets/shaders/slide.gdshaderinc"
uniform vec3 stain = vec3(0.72, 0.27, 0.11);
uniform vec3 hot = vec3(0.93, 0.24, 0.06);
uniform vec3 ink = vec3(0.17, 0.10, 0.07);
uniform float t0[6];            // when the last impulses left (seconds)
uniform float now = 0.0;
uniform float dur = 0.7;        // seconds from soma to synapse
uniform float len = 20.0;
uniform vec3 aim = vec3(0.0);
uniform float deep = 20.0;
uniform vec3 c0; uniform vec3 c1; uniform vec3 c2; uniform vec3 c3;   // the axon's curve
varying float thin;
varying float bead;
void vertex() {
	bead = step(1.5, UV.y); thin = 1.0;
	if (UV.y > 1.5) {
		float a = now - t0[int(UV.y - 1.5)]; float t = a / dur; float m = 1.0 - t; vec3 n = NORMAL;
		if (a < 0.0 || t > 1.0) VERTEX = c0;
		else {
			vec3 tn = normalize(3.0 * m * m * (c1 - c0) + 6.0 * m * t * (c2 - c1) + 3.0 * t * t * (c3 - c2) + vec3(1e-5));
			float along = dot(n, tn); float r = 0.46 * smoothstep(0.0, 0.06, t);
			VERTEX = m * m * m * c0 + 3.0 * m * m * t * c1 + 3.0 * m * t * t * c2 + t * t * t * c3 + (n + tn * along * (along > 0.0 ? 0.35 : 1.3)) * r;   // a drop, drawn out behind
		}
	} else {
		float z = -(MODELVIEW_MATRIX * vec4(VERTEX, 1.0)).z; float px = 2.0 * z / (abs(PROJECTION_MATRIX[1][1]) * VIEWPORT_SIZE.y); float want = max(UV2.x, 0.62 * px); thin = UV2.x / want;
		float b = 0.0;
		for (int i = 0; i < 6; i++) { float a = now - t0[i]; if (a >= 0.0 && a < dur + 0.6) b = max(b, UV.y * exp(-pow((a - dur) * 6.0, 2.0))); }
		VERTEX += NORMAL * (want - UV2.x + b * 0.16);
	}
}
void fragment() {
	float n = clamp(dot(normalize(NORMAL), normalize(VIEW)), 0.0, 1.0); float w = 0.0; float end = step(0.5, UV.y) * (1.0 - bead); float e = 0.0;
	for (int i = 0; i < 6; i++) {
		float a = now - t0[i]; if (a < 0.0 || a > dur + 0.6) continue; float x = (UV.x - a / dur) * len;
		w = max(w, exp(-max(-x, 0.0) * 0.22) * step(x, 0.0) * exp(-max(a - dur, 0.0) * 6.0)); e = max(e, end * exp(-pow((a - dur) * 5.0, 2.0)));
	}
	vec3 paper = slide(SCREEN_UV, VIEWPORT_SIZE); vec3 s = lin(stain); vec3 k = lin(ink); vec3 h = lin(hot);
	vec3 pig = mix(mix(s, k, 0.35), k, end * 0.5 * n); float a = mix(0.85, 0.80, end) * mix(0.55, 1.0, thin);
	pig = mix(pig, h, w * 0.9 * (1.0 - bead)); a = mix(a, 1.0, w);
	pig = mix(pig, h, e); a = mix(a, 1.0, e);
	float rimmed = smoothstep(0.34, 0.56, n); pig = mix(pig, mix(mix(k, h, 0.12), h * mix(0.9, 1.25, smoothstep(0.75, 1.0, n)), rimmed), bead); a = mix(a, 1.0, bead);
	float haze = smoothstep(-0.2, 2.2, (-VERTEX.z - distance(CAMERA_POSITION_WORLD, aim)) / deep);
	ALBEDO = shown(lay(paper, pig, a * (1.0 - 0.78 * haze * (1.0 - max(e, bead)))), OUTPUT_IS_SRGB);
}
