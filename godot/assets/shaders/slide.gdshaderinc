// The lamplit slide the tissue lies on: the plate's own sheet, a little brighter where the condenser throws its light and toned towards the edges.
// Everything in the picture fades towards this same function, so a far cell sinks into the paper and not into a fog.
const vec3 SHEET = vec3(0.924, 0.871, 0.760);   // Gfx.SHEET in linear light
const vec3 SHADE = vec3(0.730, 0.610, 0.420);   // the same paper in shadow
vec3 lin(vec3 c) { return mix(pow((c + 0.055) / 1.055, vec3(2.4)), c / 12.92, step(c, vec3(0.04045))); }
vec3 slide(vec2 uv, vec2 vp) {
	vec2 q = (uv - vec2(0.47, 0.46)) * vec2(min(vp.x / vp.y, 1.9) / 1.75, 1.0); float r = length(q);
	float m = sin(uv.x * 5.1 + 1.7 * sin(uv.y * 3.3)) * sin(uv.y * 4.3 + 1.3 * sin(uv.x * 4.1 + 2.0));   // the wash dried unevenly
	return mix(SHEET, SHADE, clamp(smoothstep(0.22, 0.95, r) * 0.52 + 0.035 * m + 0.015, 0.0, 1.0));
}
// Pigment of strength `a` over paper: a stain takes light away in proportion (Beer-Lambert), so half a stain is a clear tint and not a grey.
vec3 lay(vec3 paper, vec3 pig, float a) { return paper * pow(max(pig, vec3(0.002)) / paper, vec3(a)); }
// The OpenGL tier takes colours as they are shown, the others in linear light.
vec3 shown(vec3 c, bool srgb) { return srgb ? mix(1.055 * pow(max(c, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055, c * 12.92, step(c, vec3(0.0031308))) : c; }
