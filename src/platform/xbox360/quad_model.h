/* The quad pixel shader (shaders/quad.frag) in C, step for step, for the host test (tools/gpu_quad_test.c), which
 * compares it with the CPU rasterizer (src/portable/output.c) on random quads. Change the two together.
 *
 * The V-Unit doesn't split a quad into triangles: each row's span runs between the quad's left and right edges,
 * and the texel coordinates are interpolated along the edges, then linearly across the span (output.c). The GPU
 * draws the quad as two triangles for coverage only; every pixel works out its span from all four corners, so the
 * texels land where the board puts them, at any resolution.
 *
 * Coordinates are the board's, a pixel's centre at +0.5 (output.c adds 0.5 to the corners). Texel coordinates are
 * in texels, a corner's at its centre (+0.5). Wave RAM's texels are one 2048x2048 R8 texture: texel n at column
 * n mod 2048, row n / 2048 (two texels a word, the low byte first, as output.c reads them). */
#ifndef CRUSN_X360_QUAD_MODEL_H
#define CRUSN_X360_QUAD_MODEL_H

#include <math.h>
#include <stdint.h>

enum {
    X360_TEXELS_SIDE = 2048,
    X360_PALETTE_WIDTH = 256,
    X360_PALETTE_ROWS = 128, /* 32768 colour RAM entries */
};

/* The board fills a quad's right and bottom edges too (output.c, crusn_make_vertices_inclusive, after MAME's
   V-Unit): a corner on a right edge, or a bottom one, is nudged 0.001 out, so a pixel whose centre is on the edge
   is in. right[i] and bottom[i] say which corners; all 0 for a quad whose corners are all one point. The same
   classification as output.c, corner by corner (a corner equal to the next one takes the next's). */
static inline void x360_quad_inclusive(const float x[4], const float y[4], int right[4], int bottom[4]) {
    unsigned right_mask = 0, bottom_mask = 0, equal_mask = 0;
    for (int i = 0; i < 4; ++i) {
        const int j = (i + 1) & 3;
        if (x[j] == x[i] && y[j] == y[i]) equal_mask |= 1u << i;
        if (y[j] > y[i] || (y[j] == y[i] && x[j] < x[i])) right_mask |= 1u << i;
        if (x[j] < x[i] || (x[j] == x[i] && y[j] < y[i])) bottom_mask |= 1u << i;
    }
    for (int i = 0; i < 4; ++i) {
        int e = i;
        right[i] = bottom[i] = 0;
        if (equal_mask == 0x0fu) continue;
        while (equal_mask & (1u << e)) e = (e + 1) & 3;
        right[i] = (right_mask >> e) & 1u;
        bottom[i] = (bottom_mask >> e) & 1u;
    }
}

/* The quad the GPU draws, so it covers what the board does at any resolution. The board fills the pixels whose
   centres are in the quad, edges included (above). Along a horizontal or vertical edge every centre is on the
   edge, so the pixels it fills reach half a pixel past it; along a slanted one the staircase of filled pixels
   averages out on the edge itself. So each horizontal or vertical edge moves half a pixel out, slanted ones stay,
   and each corner is where its two edges now meet. cx, cy: the corners' centres (+0.5); gx, gy: drawn. */
static inline void x360_quad_draw_corners(const float cx[4], const float cy[4], float gx[4], float gy[4]) {
    float nx[4], ny[4], d[4], mx = 0.0f, my = 0.0f;
    for (int i = 0; i < 4; ++i) {
        mx += cx[i] * 0.25f;
        my += cy[i] * 0.25f;
    }
    for (int i = 0; i < 4; ++i) {
        const int j = (i + 1) & 3;
        const float ex = cx[j] - cx[i], ey = cy[j] - cy[i];
        const float length = sqrtf(ex * ex + ey * ey);
        nx[i] = ny[i] = d[i] = 0.0f;
        if (length < 0.0001f) continue;
        nx[i] = ey / length;
        ny[i] = -ex / length;
        /* Outward: away from the corners' centre. */
        if ((cx[i] + ex * 0.5f - mx) * nx[i] + (cy[i] + ey * 0.5f - my) * ny[i] < 0.0f) {
            nx[i] = -nx[i];
            ny[i] = -ny[i];
        }
        d[i] = (fabsf(ex) < 0.0001f || fabsf(ey) < 0.0001f) ? 0.5f : 0.0f;
    }
    for (int i = 0; i < 4; ++i) {
        /* The corner moves by w with w . n = d for the edge before it and the edge after it. */
        const int a = (i + 3) & 3, b = i;
        const float det = nx[a] * ny[b] - ny[a] * nx[b];
        float wx, wy;
        if (fabsf(det) > 0.001f) {
            wx = (d[a] * ny[b] - ny[a] * d[b]) / det;
            wy = (nx[a] * d[b] - d[a] * nx[b]) / det;
        } else {
            /* Parallel or missing edges (a corner repeated): each edge's own move. */
            wx = nx[a] * d[a] + nx[b] * d[b];
            wy = ny[a] * d[a] + ny[b] * d[b];
            if (d[a] > 0.0f && d[b] > 0.0f && nx[a] * nx[b] + ny[a] * ny[b] > 0.99f) {
                wx *= 0.5f;
                wy *= 0.5f;
            }
        }
        gx[i] = cx[i] + wx;
        gy[i] = cy[i] + wy;
    }
}
/* The corner as the shader's span works it out: the board's, nudged as output.c nudges it. */
static inline float x360_quad_span_x(float corner_x, int right) { return corner_x + (right ? 0.001f : 0.0f); }
static inline float x360_quad_span_y(float corner_y, int bottom) { return corner_y + (bottom ? 0.001f : 0.0f); }

/* GLSL's mod: x - y floor(x / y), unlike C's fmodf for negative x. */
static inline float x360_glsl_mod(float x, float y) {
    return x - y * floorf(x / y);
}

/* The flags as one number (the shader has no bitwise operations): textured 1, zero suppress 2, non-zero
   replacement 4, dither 8. */
static inline float x360_quad_flags(int textured, int zero_suppress, int nonzero_replace, int dither) {
    return (float)((textured ? 1 : 0) + (zero_suppress ? 2 : 0) + (nonzero_replace ? 4 : 0) + (dither ? 8 : 0));
}

/* The colour RAM index of the pixel whose centre is (px, py), or -1 where the quad leaves it alone. texel(column,
   row) reads the texture (0 past its end). */
static inline float x360_quad_pixel(const float vx[4], const float vy[4], const float vu[4], const float vv[4],
    float texture_base, float palette_base, float flags, float flat_color, float px, float py,
    unsigned (*texel)(void* context, int column, int row), void* context) {
    float xl = 1.0e9f, xr = -1.0e9f, ul = 0.0f, vl = 0.0f, ur = 0.0f, vr = 0.0f;
    /* A pixel the GPU covers past the corners' rows (the drawn quad reaches the pixels' edges) takes the nearest
       row the board samples; one past the span's ends, the span's end, as the board's edge pixel does. */
    const float y_top = fminf(fminf(vy[0], vy[1]), fminf(vy[2], vy[3]));
    const float y_bottom = fmaxf(fmaxf(vy[0], vy[1]), fmaxf(vy[2], vy[3]));
    const float row_y = fminf(fmaxf(py, y_top), y_bottom - 0.0005f);
    for (int i = 0; i < 4; ++i) {
        const int j = (i + 1) & 3;
        const float dy = vy[j] - vy[i];
        const int in_range = row_y >= fminf(vy[i], vy[j]) && row_y < fmaxf(vy[i], vy[j]);
        const float t = (row_y - vy[i]) / (fabsf(dy) > 0.0001f ? dy : 1.0f);
        const float x = vx[i] + t * (vx[j] - vx[i]);
        const float u = vu[i] + t * (vu[j] - vu[i]);
        const float v = vv[i] + t * (vv[j] - vv[i]);
        if (in_range && x < xl) { xl = x; ul = u; vl = v; }
        if (in_range && x > xr) { xr = x; ur = u; vr = v; }
    }
    if (xr < xl) { /* a pixel the triangles cover that no edge crosses (the quad's very top or bottom) */
        xr = xl = px; ur = ul; vr = vl;
    }
    const float s = fminf(fmaxf((px - xl) / fmaxf(xr - xl, 0.0001f), 0.0f), 1.0f);
    const float u = ul + s * (ur - ul);
    const float v = vl + s * (vr - vl);

    const float textured = x360_glsl_mod(flags, 2.0f);
    const float zero_suppress = x360_glsl_mod(floorf(flags * 0.5f), 2.0f);
    const float nonzero_replace = x360_glsl_mod(floorf(flags * 0.25f), 2.0f);
    const float dither = floorf(flags * 0.125f);
    if (dither > 0.5f && x360_glsl_mod(floorf(px) + floorf(py), 2.0f) > 0.5f) {
        return -1.0f;
    }
    if (textured < 0.5f) {
        return palette_base + flat_color;
    }
    /* output.c: column u >> 16, not wrapped; row (v >> 16) & 0xff, in the page that starts texture_base rows in. */
    const float column = floorf(u);
    const float row = x360_glsl_mod(floorf(v), 256.0f);
    const float n = (texture_base + row) * 256.0f + column;
    const float tex_row = floorf(n * (1.0f / X360_TEXELS_SIDE));
    const float tex_column = n - tex_row * X360_TEXELS_SIDE;
    const float value = tex_row < X360_TEXELS_SIDE && n >= 0.0f ? (float)texel(context, (int)tex_column, (int)tex_row)
                                                                : 0.0f;
    if (zero_suppress > 0.5f && value < 0.5f) {
        return -1.0f;
    }
    if (nonzero_replace > 0.5f && value > 0.5f) {
        return palette_base + flat_color;
    }
    return palette_base + value;
}

#endif
