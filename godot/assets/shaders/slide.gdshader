// The empty slide behind the tissue.
shader_type spatial;
render_mode unshaded, shadows_disabled, fog_disabled, cull_disabled;
#include "res://assets/shaders/slide.gdshaderinc"
void fragment() { ALBEDO = shown(slide(SCREEN_UV, VIEWPORT_SIZE), OUTPUT_IS_SRGB); }
