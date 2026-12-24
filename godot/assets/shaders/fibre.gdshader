// An axon: a faint fibre, and the impulses running along it. UV.x = 0 at the soma, 1 at the synapse.
shader_type spatial;
render_mode unshaded, shadows_disabled;
uniform vec3 stain = vec3(1.0, 0.45, 0.15);
uniform float t0[6];            // when the last impulses left (seconds)
uniform float now = 0.0;
uniform float dur = 0.7;        // seconds from soma to synapse
uniform float len = 20.0;
uniform float dim = 1.0;
void fragment() {
	float n = clamp(dot(normalize(NORMAL), normalize(VIEW)), 0.0, 1.0); float rim = 1.0 - n;
	vec3 c = stain * (0.20 + 0.45 * rim); float e = 0.0; float end = smoothstep(0.985, 1.0, UV.x);
	for (int i = 0; i < 6; i++) { float a = now - t0[i]; if (a < 0.0 || a > dur + 0.5) continue; float x = (UV.x - a / dur) * len; e += exp(-x * x * 1.1) + 0.35 * exp(-max(-x, 0.0) * 0.8) * step(x, 0.0) * step(a, dur); e += end * exp(-pow((a - dur) * 7.0, 2.0)) * 1.4; }
	ALBEDO = (c + mix(stain, vec3(1.0, 0.95, 0.85), 0.6) * min(e, 1.8) * 1.15 + stain * end * 0.35) * dim;
}
