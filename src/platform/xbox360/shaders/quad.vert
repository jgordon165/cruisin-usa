#version 450
// The V-Unit's quads (gpu_quads.c): two triangles each, for coverage. Every vertex of a quad carries the whole quad,
// so each pixel can work out its span from all four corners (quad.frag).
layout(location = 0) in vec4 a_position; // x, y in clip space; the board's x, y here
layout(location = 2) in vec4 a_corners_xy01; // the board's corners, a pixel's centre at +0.5: x0 y0 x1 y1
layout(location = 3) in vec4 a_corners_xy23; // x2 y2 x3 y3
layout(location = 4) in vec4 a_corners_uv01; // their texels, a texel's centre at +0.5: u0 v0 u1 v1
layout(location = 5) in vec4 a_corners_uv23; // u2 v2 u3 v3
layout(location = 6) in vec4 a_params;       // texture page's first row, palette base, flags, flat colour
layout(location = 0) out vec4 v_board;
layout(location = 1) out vec4 v_xy01;
layout(location = 2) out vec4 v_xy23;
layout(location = 3) out vec4 v_uv01;
layout(location = 4) out vec4 v_uv23;
layout(location = 5) out vec4 v_params;

void main()
{
	gl_Position = vec4(a_position.xy, 0.0, 1.0);
	v_board = vec4(a_position.zw, 0.0, 0.0);
	v_xy01 = a_corners_xy01;
	v_xy23 = a_corners_xy23;
	v_uv01 = a_corners_uv01;
	v_uv23 = a_corners_uv23;
	v_params = a_params;
}
