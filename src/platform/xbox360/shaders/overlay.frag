#version 450
// The pixels the game wrote outside quads (the test screens' text and fills, src/portable/display_list.h), over the
// GPU's frame: alpha 0 where it wrote nothing (gpu_quads.c).
layout(location = 0) in vec2 v_texcoord;
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_texture;

void main()
{
	const vec4 texel = textureLod(u_texture, v_texcoord, 0.0);
	if (texel.a < 0.5)
		discard;
	o_color = vec4(texel.rgb, 1.0);
}
