/* The GPU renderer (gpu_quads.h), after the Daytona USA port's Model 2 one (jgordon165/daytona-arcade-recomp,
 * platform/xbox360/gpu): the CPU only builds vertices; the GPU fills the quads.
 *
 * What the GPU holds:
 *   wave RAM's texels   one 2048x2048 R8 texture (texel n at column n mod 2048, row n / 2048). Rows are copied
 *                       when DECOMPRESS reports them (crusn_waveram_take_written) and, as a safety net, when a
 *                       rolling check finds them changed (CHECK_ROWS a frame, against a shadow of what was copied).
 *                       The game writes textures while loading, so a copy waits for the GPU to finish first.
 *   colour RAM          one 256x128 A8R8G8B8 texture per frame in flight, taking turns, converted when colour RAM
 *                       changes
 *   the quads           one vertex buffer per frame in flight, taking turns: four vertices a quad, each carrying
 *                       the whole quad (shaders/quad.vert); 16-bit indices, two triangles a quad, in chunks of
 *                       CHUNK_QUADS
 * With one per front buffer (X360_FRAMES_IN_FLIGHT, video_xenos.h) the frame that used a palette or vertex buffer
 * last is off screen by the time x360_video_begin returns (video_xenos.c), so the GPU is done with it. */
#include "gpu_quads.h"
#include "video_xenos.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../../game/vunit.h"
#include "quad_model.h"

#ifndef CRUSN_SHADERS_HEADER
#define CRUSN_SHADERS_HEADER "default_shaders.h"
#endif
#include CRUSN_SHADERS_HEADER
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/shader.h"
#include "xsdk/texture.h"

enum {
    TURNS = X360_FRAMES_IN_FLIGHT,
    VERTEX_FLOATS = 24, /* position 4, corners' x y 8, their u v 8, parameters 4 */
    VERTEX_BYTES = VERTEX_FLOATS * 4,
    MAX_QUADS = CRUSN_DL_MAX_QUADS + 1, /* and the clear */
    CHUNK_QUADS = 65535 / 6,            /* indices a draw takes */
    CHECK_ROWS = 32,                    /* the rolling check: a full pass every 64 frames */
    FENCE_TIMEOUT_MS = 2000,
    TEXELS = X360_TEXELS_SIDE * X360_TEXELS_SIDE,
};

static const XsdkVertexElement layout[] = {
    { XSDK_USAGE_POSITION, 0, XSDK_VERTEX_FLOAT4, 0, 0, { 0, 0, 0, 0 }, false },
    { XSDK_USAGE_TEXCOORD, 0, XSDK_VERTEX_FLOAT4, 0, 16, { 0, 0, 0, 0 }, false },
    { XSDK_USAGE_TEXCOORD, 1, XSDK_VERTEX_FLOAT4, 0, 32, { 0, 0, 0, 0 }, false },
    { XSDK_USAGE_TEXCOORD, 2, XSDK_VERTEX_FLOAT4, 0, 48, { 0, 0, 0, 0 }, false },
    { XSDK_USAGE_TEXCOORD, 3, XSDK_VERTEX_FLOAT4, 0, 64, { 0, 0, 0, 0 }, false },
    { XSDK_USAGE_TEXCOORD, 4, XSDK_VERTEX_FLOAT4, 0, 80, { 0, 0, 0, 0 }, false },
};

static struct {
    bool open, shaders;
    XsdkShader vertex, pixel;
    XsdkSamplerState point;
    XsdkTexture texels;
    XsdkTexture palettes[TURNS];
    uint32_t palette_version[TURNS];
    volatile uint32_t* vertices[TURNS];
    volatile uint32_t* indices;
    uint32_t turn;
    uint8_t* shadow;          /* the texels as copied to the GPU */
    uint8_t* row_staging;     /* one row of texels */
    uint32_t* palette_staging;
    u32* colorram_seen;       /* colour RAM as last converted */
    uint32_t colorram_version;
    bool all_texels_dirty;
    uint32_t check_row;
    x360_gpu_stats stats;
} g;

static uint64_t now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}

static unsigned char expand_5_to_8(unsigned value) {
    return (unsigned char)((value << 3) | (value >> 2));
}

bool x360_gpu_is_open(void) {
    return g.open;
}

void x360_gpu_close(void) {
    if (g.open || g.shaders) {
        xsdk_gpu_wait(xsdk_gpu_fence(), FENCE_TIMEOUT_MS);
    }
    if (g.texels.texels) xsdk_texture_free(&g.texels);
    for (int i = 0; i < TURNS; ++i) {
        if (g.palettes[i].texels) xsdk_texture_free(&g.palettes[i]);
        if (g.vertices[i]) xsdk_gpu_free(g.vertices[i]);
    }
    if (g.indices) xsdk_gpu_free(g.indices);
    if (g.shaders) {
        xsdk_shader_free(&g.vertex);
        xsdk_shader_free(&g.pixel);
    }
    free(g.shadow);
    free(g.row_staging);
    free(g.palette_staging);
    free(g.colorram_seen);
    memset(&g, 0, sizeof g);
}

bool x360_gpu_open(void) {
    NTSTATUS status;
    x360_gpu_close();
    status = xsdk_shader_load(&g.vertex, quad_vert.container, quad_vert.container_bytes);
    if (NT_SUCCESS(status)) {
        status = xsdk_shader_load(&g.pixel, quad_frag.container, quad_frag.container_bytes);
    }
    if (NT_SUCCESS(status)) {
        status = xsdk_shader_set_vertex_layout(
            &g.vertex, layout, sizeof layout / sizeof layout[0], (const uint32_t[]){ VERTEX_BYTES });
    }
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("gpu: loading the quad shaders failed: 0x%08X", (unsigned)status);
        x360_gpu_close();
        return false;
    }
    g.shaders = true;
    const XsdkSampler point = { .mag_filter = XSDK_FILTER_POINT, .min_filter = XSDK_FILTER_POINT,
        .mip_filter = XSDK_FILTER_POINT, .address_u = XSDK_ADDRESS_CLAMP, .address_v = XSDK_ADDRESS_CLAMP };
    xsdk_texture_sampler_state(&g.point, &point);

    status = xsdk_texture_create(&g.texels, XSDK_FORMAT_R8, X360_TEXELS_SIDE, X360_TEXELS_SIDE, 1, true);
    for (int i = 0; NT_SUCCESS(status) && i < TURNS; ++i) {
        status = xsdk_texture_create(&g.palettes[i], XSDK_FORMAT_A8R8G8B8, X360_PALETTE_WIDTH, X360_PALETTE_ROWS, 1,
            true);
        g.palette_version[i] = UINT32_MAX;
    }
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("gpu: xsdk_texture_create failed: 0x%08X", (unsigned)status);
        x360_gpu_close();
        return false;
    }
    for (int i = 0; i < TURNS; ++i) {
        g.vertices[i] = xsdk_gpu_alloc((uint32_t)MAX_QUADS * 4u * VERTEX_BYTES);
    }
    g.indices = xsdk_gpu_alloc(CHUNK_QUADS * 6u * 2u);
    g.shadow = calloc(TEXELS, 1);
    g.row_staging = malloc(X360_TEXELS_SIDE);
    g.palette_staging = malloc(X360_PALETTE_WIDTH * X360_PALETTE_ROWS * 4u);
    g.colorram_seen = malloc(CRUSN_COLORRAM_WORDS * sizeof(u32));
    bool vertices_ok = true;
    for (int i = 0; i < TURNS; ++i) {
        vertices_ok = vertices_ok && g.vertices[i] != NULL;
    }
    if (!vertices_ok || !g.indices || !g.shadow || !g.row_staging || !g.palette_staging || !g.colorram_seen) {
        xsdk_log_write("gpu: out of memory");
        x360_gpu_close();
        return false;
    }
    /* Two triangles a quad, 0 1 2 and 0 2 3; big-endian 16-bit, as the GPU reads them. Written once. */
    for (uint32_t q = 0; q < CHUNK_QUADS; ++q) {
        const uint16_t v = (uint16_t)(q * 4);
        const uint16_t tri[6] = { v, (uint16_t)(v + 1), (uint16_t)(v + 2), v, (uint16_t)(v + 2), (uint16_t)(v + 3) };
        for (int k = 0; k < 6; k += 2) {
            g.indices[(q * 6 + (uint32_t)k) / 2] = (uint32_t)tri[k] << 16 | tri[k + 1];
        }
    }
    xsdk_gpu_invalidate(xsdk_gpu_address(g.indices), CHUNK_QUADS * 6u * 2u);
    g.all_texels_dirty = true;
    g.colorram_version = 1;
    g.open = true;
    xsdk_log_write("gpu: quad renderer open (up to %d quads a frame)", CRUSN_DL_MAX_QUADS);
    return true;
}

void x360_gpu_reset_textures(void) {
    g.all_texels_dirty = true;
}

void x360_gpu_take_stats(x360_gpu_stats* stats) {
    *stats = g.stats;
    memset(&g.stats, 0, sizeof g.stats);
}

/* --- Wave RAM ---------------------------------------------------------------------------------------------- */

static uint8_t texel_at(size_t n) {
    const size_t word = n >> 1;
    if (word >= CRUSN_WAVERAM_WORDS) {
        return 0;
    }
    return (n & 1) ? (uint8_t)((uint32_t)crusn_waveram[word] >> 8) : (uint8_t)crusn_waveram[word];
}

/* Fills the staging row with texture row `row`; true if it differs from what the GPU has. */
static bool stage_row(uint32_t row) {
    const size_t first = (size_t)row * X360_TEXELS_SIDE;
    for (uint32_t i = 0; i < X360_TEXELS_SIDE; ++i) {
        g.row_staging[i] = texel_at(first + i);
    }
    return memcmp(g.row_staging, g.shadow + first, X360_TEXELS_SIDE) != 0;
}

static bool g_waited;

static void copy_row(uint32_t row) {
    if (!g_waited) {
        /* The GPU may still be reading the texture for the frames queued: let it finish (a load, not a race). */
        xsdk_gpu_wait(xsdk_gpu_fence(), FENCE_TIMEOUT_MS);
        g_waited = true;
    }
    memcpy(g.shadow + (size_t)row * X360_TEXELS_SIDE, g.row_staging, X360_TEXELS_SIDE);
    xsdk_texture_upload_rows(&g.texels, 0, row, 1, g.row_staging, X360_TEXELS_SIDE);
    g.stats.texel_rows++;
}

static void update_texels(void) {
    size_t first, end;
    g_waited = false;
    if (g.all_texels_dirty) {
        for (uint32_t row = 0; row < X360_TEXELS_SIDE; ++row) {
            stage_row(row);
            copy_row(row);
        }
        g.all_texels_dirty = false;
        crusn_waveram_take_written(&first, &end); /* all copied */
    } else if (crusn_waveram_take_written(&first, &end)) {
        const uint32_t row0 = (uint32_t)(first * 2 / X360_TEXELS_SIDE);
        const uint32_t row1 = (uint32_t)((end * 2 + X360_TEXELS_SIDE - 1) / X360_TEXELS_SIDE);
        for (uint32_t row = row0; row < row1 && row < X360_TEXELS_SIDE; ++row) {
            if (stage_row(row)) copy_row(row);
        }
    }
    /* The safety net: anything else that wrote wave RAM is found within 64 frames. */
    for (uint32_t i = 0; i < CHECK_ROWS; ++i) {
        const uint32_t row = g.check_row;
        g.check_row = (g.check_row + 1) % X360_TEXELS_SIDE;
        if (stage_row(row)) {
            g.stats.check_differences++;
            copy_row(row);
        }
    }
    if (g_waited) {
        xsdk_gpu_invalidate(g.texels.address, g.texels.size_bytes);
    }
}

/* --- Colour RAM -------------------------------------------------------------------------------------------- */

static XsdkTexture* update_palette(const crusn_machine* machine) {
    const size_t count = machine->colorram_word_count < CRUSN_COLORRAM_WORDS ? machine->colorram_word_count
                                                                               : CRUSN_COLORRAM_WORDS;
    XsdkTexture* texture = &g.palettes[g.turn];
    if (memcmp(g.colorram_seen, machine->colorram_words, count * sizeof(u32)) != 0) {
        memcpy(g.colorram_seen, machine->colorram_words, count * sizeof(u32));
        g.colorram_version++;
    }
    if (g.palette_version[g.turn] == g.colorram_version) {
        return texture;
    }
    /* As crusn_machine_decode_screen_argb8888: RGB555, each 5 bits widened to 8. */
    for (size_t i = 0; i < (size_t)X360_PALETTE_WIDTH * X360_PALETTE_ROWS; ++i) {
        const u32 rgb555 = i < count ? machine->colorram_words[i] & 0x7FFFu : 0;
        g.palette_staging[i] = 0xFF000000u | (u32)expand_5_to_8((rgb555 >> 10) & 0x1Fu) << 16 |
            (u32)expand_5_to_8((rgb555 >> 5) & 0x1Fu) << 8 | expand_5_to_8(rgb555 & 0x1Fu);
    }
    xsdk_texture_upload_rows(texture, 0, 0, X360_PALETTE_ROWS, g.palette_staging, X360_PALETTE_WIDTH * 4u);
    xsdk_gpu_invalidate(texture->address, texture->size_bytes);
    g.palette_version[g.turn] = g.colorram_version;
    g.stats.palette_uploads++;
    return texture;
}

/* --- Vertices ---------------------------------------------------------------------------------------------- */

typedef struct {
    float scale_x, offset_x; /* the board's x to clip space */
    float x_offset;          /* the board's x to the render width's (crusn_render_x_offset) */
} board_to_clip;

static volatile uint32_t* put_float(volatile uint32_t* out, float value) {
    uint32_t word;
    memcpy(&word, &value, 4);
    *out = word;
    return out + 1;
}

/* One quad's four vertices: drawn at gx, gy (board coordinates), each carrying the corners x, y and texels u, v as
   the shader's span wants them (quad_model.h). */
static volatile uint32_t* put_quad(volatile uint32_t* out, const board_to_clip* m, const float gx[4],
    const float gy[4], const float x[4], const float y[4], const float u[4], const float v[4], float texture_base,
    float palette_base, float flags, float flat) {
    for (int c = 0; c < 4; ++c) {
        out = put_float(out, gx[c] * m->scale_x + m->offset_x);
        out = put_float(out, 1.0f - gy[c] * (2.0f / CRUSN_SCREEN_HEIGHT));
        out = put_float(out, gx[c]);
        out = put_float(out, gy[c]);
        for (int k = 0; k < 4; ++k) {
            out = put_float(out, x[k]);
            out = put_float(out, y[k]);
        }
        for (int k = 0; k < 4; ++k) {
            out = put_float(out, u[k]);
            out = put_float(out, v[k]);
        }
        out = put_float(out, texture_base);
        out = put_float(out, palette_base);
        out = put_float(out, flags);
        out = put_float(out, flat);
    }
    return out;
}

void x360_gpu_draw(const crusn_machine* machine, const crusn_dl_page* page, uint32_t display_width,
    uint32_t display_height, float aspect, bool over_last_frame) {
    const uint64_t start = now_us();
    const int render_width = crusn_render_width(machine);
    const float x_offset = (float)crusn_render_x_offset(machine);
    float shown_width = (float)display_height * aspect;
    if (shown_width > (float)display_width) shown_width = (float)display_width;
    const float left = ((float)display_width - shown_width) * 0.5f;
    board_to_clip m;
    volatile uint32_t* const base = g.vertices[g.turn];
    volatile uint32_t* out = base;
    uint32_t quads = 0;

    if (!g.open || page == NULL) {
        return;
    }
    update_texels();
    XsdkTexture* const palette = update_palette(machine);

    /* Board x -> render column (x + x_offset) -> display pixel -> clip space. */
    m.x_offset = x_offset;
    m.scale_x = shown_width / (float)render_width * 2.0f / (float)display_width;
    m.offset_x = (left + x_offset * shown_width / (float)render_width) * 2.0f / (float)display_width - 1.0f;

    if (!over_last_frame) {
        /* The clear: the whole game rectangle, the page's fill colour. */
        const float x0 = -x_offset, x1 = (float)CRUSN_SCREEN_WIDTH + x_offset;
        const float x[4] = { x0, x1, x1, x0 }, y[4] = { 0.0f, 0.0f, (float)CRUSN_SCREEN_HEIGHT, (float)CRUSN_SCREEN_HEIGHT };
        const float uv[4] = { 0, 0, 0, 0 };
        /* A fill with high bits set would be a direct colour (as the decoder shows it); the game clears with 0. */
        out = put_quad(out, &m, x, y, x, y, uv, uv, 0.0f, (float)(page->clear_value & 0x7FFFu), 0.0f, 0.0f);
        quads++;
    }
    for (uint32_t i = 0; i < page->quad_count; ++i) {
        const crusn_dl_quad* q = &page->quads[i];
        float cx[4], cy[4], x[4], y[4], gx[4], gy[4], u[4], v[4];
        int right[4], bottom[4];
        for (int c = 0; c < 4; ++c) {
            cx[c] = (float)q->x[c] + 0.5f;
            cy[c] = (float)q->y[c] + 0.5f;
            u[c] = (float)q->u[c] + 0.5f;
            v[c] = (float)q->v[c] + 0.5f;
        }
        /* The board's inclusive right and bottom edges: corners nudged for the span, geometry to the pixels' edges
           (quad_model.h, checked against output.c by tools/gpu_quad_test.c and game-probe --page-at). */
        x360_quad_inclusive(cx, cy, right, bottom);
        for (int c = 0; c < 4; ++c) {
            x[c] = x360_quad_span_x(cx[c], right[c]);
            y[c] = x360_quad_span_y(cy[c], bottom[c]);
        }
        x360_quad_draw_corners(cx, cy, gx, gy);
        out = put_quad(out, &m, gx, gy, x, y, u, v, (float)q->texture_base, (float)q->palette_base,
            x360_quad_flags(q->control & TM, q->control & ZS, q->control & NZR, q->control & DITHER),
            (float)(q->control & COLOR));
        quads++;
    }
    xsdk_gpu_invalidate(xsdk_gpu_address(base), quads * 4u * VERTEX_BYTES);

    /* Only the game's rectangle: quads reach past the screen, and the board clips them (output.c). */
    xsdk_gpu_set_scissor((uint32_t)(left + 0.5f), 0, (uint32_t)(shown_width + 0.5f), display_height);
    xsdk_gpu_set_shaders(&g.vertex, &g.pixel);
    xsdk_built_shader_set_literals(&quad_vert);
    xsdk_built_shader_set_literals(&quad_frag);
    xsdk_gpu_set_texture(QUAD_FRAG_SAMPLER_0_0, &g.texels, &g.point);
    xsdk_gpu_set_texture(QUAD_FRAG_SAMPLER_0_1, palette, &g.point);
    for (uint32_t done = 0; done < quads; done += CHUNK_QUADS) {
        const uint32_t n = quads - done < CHUNK_QUADS ? quads - done : CHUNK_QUADS;
        xsdk_gpu_set_vertices(0, xsdk_gpu_address(base) + done * 4u * VERTEX_BYTES, n * 4u * VERTEX_BYTES);
        xsdk_gpu_draw_indexed(XSDK_PRIMITIVE_TRIANGLE_LIST, xsdk_gpu_address(g.indices), n * 6u, false);
    }
    xsdk_gpu_set_scissor(0, 0, display_width, display_height);

    g.turn = (g.turn + 1) % TURNS;
    g.stats.quads += quads;
    g.stats.frames++;
    g.stats.build_us += now_us() - start;
}
