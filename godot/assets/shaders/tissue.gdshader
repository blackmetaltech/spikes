// A stained living cell in cleared tissue, as a confocal microscope shows it: the membrane glows at its rim, and when the cell fires a bright
// wave leaves the soma and runs out along every branch. UV.x = distance from the soma along the branch (0..1), UV.y = 1 on the soma.
shader_type spatial;
render_mode unshaded, shadows_disabled;
uniform vec3 stain = vec3(1.0, 0.45, 0.15);
uniform float fire = 0.0;       // the cell's flash, 1 at a spike and falling
uniform float age = 9.0;        // seconds since its last spike
uniform float dim = 1.0;        // silenced or far cells
varying float yy;
void vertex() { yy = VERTEX.y; }
void fragment() {
	float n = clamp(dot(normalize(NORMAL), normalize(VIEW)), 0.0, 1.0); float rim = pow(1.0 - n, 1.6);
	float d = UV.x; float body = UV.y;
	vec3 deep = stain * stain * 0.55; vec3 c = mix(deep * 0.30, stain * 0.95, rim) * mix(0.55, 1.0, exp(-d * 1.2));
	c += stain * 0.10 * (0.5 + 0.5 * n);
	float wave = exp(-pow((d - age * 2.6) * 6.0, 2.0)) * step(age, 1.2) * exp(-age * 1.5);
	vec3 hot = mix(stain, vec3(1.0, 0.95, 0.85), 0.55);
	c += hot * (fire * mix(0.22 * exp(-d * 3.0), 0.75, body) + wave * 1.3);
	ALBEDO = c * dim;
}
