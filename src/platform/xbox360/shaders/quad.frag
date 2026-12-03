#version 450
// A V-Unit quad's pixel, as the board fills it (src/portable/output.c). Its C twin is quad_model.h, which
// tools/gpu_quad_test.c checks against output.c: change the two together.
//
// Each row's span runs between the quad's left and right edges; the texel coordinates are interpolated along the
// edges, then across the span. Wave RAM's texels are one 2048x2048 R8 texture (texel n at column n mod 2048, row
// n / 2048); colour RAM is a 256x128 A8R8G8B8 one. Both point sampled.
layout(location = 0) in vec4 v_board; // the pixel's centre in the board's coordinates
layout(location = 1) in vec4 v_xy01;
layout(location = 2) in vec4 v_xy23;
layout(location = 3) in vec4 v_uv01;
layout(location = 4) in vec4 v_uv23;
layout(location = 5) in vec4 v_params;
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_texels;
layout(set = 0, binding = 1) uniform sampler2D u_palette;

// One edge, a to b: where the row crosses it, kept if leftmost or rightmost so far.
void cross_edge(vec2 a, vec2 b, vec2 ta, vec2 tb, float py, inout float xl, inout float xr, inout vec2 tl, inout vec2 tr)
{
	const float dy = b.y - a.y;
	const bool in_range = py >= min(a.y, b.y) && py < max(a.y, b.y);
	const float t = (py - a.y) / (abs(dy) > 0.0001 ? dy : 1.0);
	const float x = a.x + t * (b.x - a.x);
	const vec2 uv = ta + t * (tb - ta);
	if (in_range && x < xl) { xl = x; tl = uv; }
	if (in_range && x > xr) { xr = x; tr = uv; }
}

void main()
{
	const float px = v_board.x;
	const float py = v_board.y;
	// The drawn quad reaches the pixels' edges (gpu_quads.c): past the corners' rows a pixel takes the nearest row
	// the board samples, and past the span's ends the span's end, as the board's edge pixels do.
	const float y_top = min(min(v_xy01.y, v_xy01.w), min(v_xy23.y, v_xy23.w));
	const float y_bottom = max(max(v_xy01.y, v_xy01.w), max(v_xy23.y, v_xy23.w));
	const float row_y = clamp(py, y_top, y_bottom - 0.0005);
	float xl = 1.0e9;
	float xr = -1.0e9;
	vec2 tl = vec2(0.0);
	vec2 tr = vec2(0.0);
	cross_edge(v_xy01.xy, v_xy01.zw, v_uv01.xy, v_uv01.zw, row_y, xl, xr, tl, tr);
	cross_edge(v_xy01.zw, v_xy23.xy, v_uv01.zw, v_uv23.xy, row_y, xl, xr, tl, tr);
	cross_edge(v_xy23.xy, v_xy23.zw, v_uv23.xy, v_uv23.zw, row_y, xl, xr, tl, tr);
	cross_edge(v_xy23.zw, v_xy01.xy, v_uv23.zw, v_uv01.xy, row_y, xl, xr, tl, tr);
	if (xr < xl) { xl = px; xr = px; tr = tl; }
	const float s = clamp((px - xl) / max(xr - xl, 0.0001), 0.0, 1.0);
	const vec2 uv = tl + s * (tr - tl);

	const float flags = v_params.z;
	const float textured = mod(flags, 2.0);
	const float zero_suppress = mod(floor(flags * 0.5), 2.0);
	const float nonzero_replace = mod(floor(flags * 0.25), 2.0);
	const float dither = floor(flags * 0.125);
	if (dither > 0.5 && mod(floor(px) + floor(py), 2.0) > 0.5)
		discard;

	float index = v_params.y + v_params.w;
	if (textured > 0.5) {
		const float column = floor(uv.x);
		const float row = mod(floor(uv.y), 256.0);
		const float n = (v_params.x + row) * 256.0 + column;
		const float tex_row = floor(n * (1.0 / 2048.0));
		const float tex_column = n - tex_row * 2048.0;
		float value = floor(textureLod(u_texels, (vec2(tex_column, tex_row) + 0.5) * (1.0 / 2048.0), 0.0).r * 255.0 + 0.5);
		if (tex_row >= 2048.0 || n < 0.0)
			value = 0.0;
		if (zero_suppress > 0.5 && value < 0.5)
			discard;
		if (!(nonzero_replace > 0.5 && value > 0.5))
			index = v_params.y + value;
	}
	const float palette_row = floor(index * (1.0 / 256.0));
	const float palette_column = index - palette_row * 256.0;
	vec3 color = textureLod(u_palette, (vec2(palette_column, palette_row) + 0.5) * vec2(1.0 / 256.0, 1.0 / 128.0), 0.0).rgb;
	if (palette_row >= 128.0)
		color = vec3(0.0);
	o_color = vec4(color, 1.0);
}
