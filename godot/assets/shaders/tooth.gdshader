shader_type canvas_item;
render_mode blend_mul, unshaded;
// The sheet's tooth, laid over the whole screen and multiplied in: cards, plates and the ink on them all sit in one piece of rag paper
// (a fine grain, a few long fibres, a slow mottle). It only ever darkens, by a few percent. Logical px (`area`), so it keeps its scale.
uniform vec2 area = vec2(1920.0, 1080.0);
uniform float amount = 1.0;

float hash(vec2 p) { p = fract(p * vec2(123.34, 456.21) + 3.0); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float noise(vec2 p) {
	vec2 i = floor(p); vec2 f = fract(p); vec2 u = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), u.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), u.x), u.y);
}
void fragment() {
	vec2 p = UV * area;
	float grain = noise(p * 1.25) * 0.55 + noise(p * 0.52 + 9.1) * 0.45;          // the tooth
	float mottle = noise(p * 0.016 + 4.0) * 0.6 + noise(p * 0.043) * 0.4;         // slow, cloudy unevenness of the pulp
	float fa = noise(p * vec2(0.035, 0.9) + 31.0); float fb = noise(p * vec2(0.9, 0.05) + 57.0);
	float fibre = smoothstep(0.80, 0.93, fa) * noise(p * vec2(0.012, 0.02)) + smoothstep(0.86, 0.95, fb) * noise(p * vec2(0.02, 0.012) + 5.0) * 0.6;
	float d = (grain * 0.045 + mottle * 0.028 + fibre * 0.07) * amount;
	COLOR = vec4(1.0 - d, 1.0 - d * 1.08, 1.0 - d * 1.28, 1.0);                   // a warm darkening: the pulp is ochre, not grey
}
