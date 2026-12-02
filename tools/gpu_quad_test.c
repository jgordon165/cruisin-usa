/* The Xbox 360's quad shader, as its C twin (src/platform/xbox360/quad_model.h), against the CPU rasterizer
 * (src/portable/output.c), on random quads at the board's own resolution. No ROM and no GPU: random texels in wave
 * RAM, random quads with every combination of the control flags, the shader evaluated at each pixel's centre.
 *
 * Each quad goes through the display list too (src/portable/display_list.h), and the shader model draws it from
 * what was recorded, so the capture is checked with the drawing.
 *
 *   gpu-quad-test [quads]      default 3000; exit status 0 when the agreement is above the bar below
 *
 * Where output.c fills a pixel, the model must give the same colour RAM index. Where a pixel well inside a quad
 * is left alone by output.c (zero suppress, dither), the model must leave it too. The rasterizers step and round
 * differently at texel and span edges, so a small share may differ: the bar is 99.5% of pixels. */
#include "../src/platform/xbox360/quad_model.h"
#include "display_list.h"
#include "machine.h"
#include "output.h"
#include "vunit.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UNWRITTEN 0xFFFFFFFFu

static uint64_t rng = 0x243F6A8885A308D3ull;
static uint32_t next32(void) {
    rng ^= rng >> 12;
    rng ^= rng << 25;
    rng ^= rng >> 27;
    return (uint32_t)((rng * 0x2545F4914F6CDD1Dull) >> 32);
}
static int range(int lo, int hi) { return lo + (int)(next32() % (uint32_t)(hi - lo + 1)); }

static unsigned texel_at(void* context, int column, int row) {
    const size_t n = (size_t)row * X360_TEXELS_SIDE + (size_t)column;
    (void)context;
    if (n / 2 >= CRUSN_WAVERAM_WORDS) {
        return 0;
    }
    return (n & 1) ? ((uint32_t)crusn_waveram[n / 2] >> 8) & 0xffu : (uint32_t)crusn_waveram[n / 2] & 0xffu;
}

/* Inside the quad by at least margin pixels: every edge's side, for a convex quad either winding. */
static int well_inside(const crusn_dl_quad* q, float px, float py, float margin) {
    int sign = 0;
    for (int i = 0; i < 4; ++i) {
        const int j = (i + 1) & 3;
        const float ex = (float)(q->x[j] - q->x[i]), ey = (float)(q->y[j] - q->y[i]);
        const float length = sqrtf(ex * ex + ey * ey);
        const float d = (ex * (py - (q->y[i] + 0.5f)) - ey * (px - (q->x[i] + 0.5f))) / (length > 0 ? length : 1);
        const int s = d > margin ? 1 : d < -margin ? -1 : 0;
        if (s == 0 || (sign != 0 && s != sign)) return 0;
        sign = s;
    }
    return 1;
}

int main(int argc, char** argv) {
    const int quads = argc > 1 ? atoi(argv[1]) : 3000;
    static crusn_machine machine;
    u32* page = malloc(CRUSN_SCREEN_WORDS * sizeof(u32));
    uint64_t compared = 0, same = 0, inside_empty = 0, inside_empty_same = 0;
    uint64_t by_flag_compared[16] = { 0 }, by_flag_same[16] = { 0 };

    memset(&machine, 0, sizeof machine);
    machine.render_width = CRUSN_SCREEN_WIDTH;
    machine.screen_page_words[0] = page;
    machine.screen_page_words[1] = page;
    g_crusn_machine = &machine;
    for (size_t i = 0; i < CRUSN_WAVERAM_WORDS; ++i) {
        /* A quarter of the texels zero, for zero suppress. */
        const uint32_t r = next32();
        const uint32_t lo = (r & 3) ? (r >> 8) & 0xff : 0, hi = (r & 12) ? (r >> 16) & 0xff : 0;
        crusn_waveram[i] = (s32)(lo | hi << 8);
    }

    for (int n = 0; n < quads; ++n) {
        /* A convex quad: four angles round a centre, in order, at random radii; now and then a sliver. */
        crusn_dl_quad q;
        const int cx = range(-40, 551), cy = range(-30, 429), radius = range(2, n % 7 == 0 ? 400 : 90);
        const float start = (float)(next32() % 6283) / 1000.0f;
        const int control = (next32() & 1 ? TM : 0) | (next32() & 1 ? ZS : 0) | (next32() & 1 ? NZR : 0) |
                            (next32() % 4 == 0 ? DITHER : 0) | (int)(next32() & COLOR);
        for (int i = 0; i < 4; ++i) {
            const float a = start + i * 1.5707963f + (float)range(-35, 35) / 100.0f;
            const float r = (float)radius * (0.6f + (float)(next32() % 400) / 1000.0f);
            q.x[i] = cx + (int)lrintf(r * cosf(a));
            q.y[i] = cy + (int)lrintf(r * sinf(a) * (n % 5 == 0 ? 0.2f : 1.0f));
            q.u[i] = (uint8_t)next32();
            q.v[i] = (uint8_t)next32();
        }
        q.texture_base = range(0, 0x3fff - 256);
        q.palette_base = range(0, 0x7f00);
        q.control = control;

        /* The CPU rasterizer. */
        for (size_t i = 0; i < CRUSN_SCREEN_WORDS; ++i) page[i] = UNWRITTEN;
        crusn_display_list_enable(0, 0);
        port_output_fpga(q.x[0], q.y[0], q.x[1], q.y[1], q.x[2], q.y[2], q.x[3], q.y[3],
            q.u[0] | q.v[0] << 8, q.u[1] | q.v[1] << 8, q.u[2] | q.v[2] << 8, q.u[3] | q.v[3] << 8,
            q.texture_base, q.palette_base, q.control);

        /* The same quad through the display list. */
        crusn_display_list_enable(1, CRUSN_SCREEN_WIDTH);
        crusn_display_list_clear(0, 0);
        port_output_fpga(q.x[0], q.y[0], q.x[1], q.y[1], q.x[2], q.y[2], q.x[3], q.y[3],
            q.u[0] | q.v[0] << 8, q.u[1] | q.v[1] << 8, q.u[2] | q.v[2] << 8, q.u[3] | q.v[3] << 8,
            q.texture_base, q.palette_base, q.control);
        const crusn_dl_page* list = crusn_display_list_page(0);
        if (list->quad_count != 1 || memcmp(&list->quads[0], &q, sizeof q) != 0) {
            fprintf(stderr, "gpu-quad-test: quad %d was not recorded as given\n", n);
            return 1;
        }
        const crusn_dl_quad* r = &list->quads[0];
        float vx[4], vy[4], vu[4], vv[4];
        int right[4], bottom[4];
        for (int i = 0; i < 4; ++i) {
            vx[i] = r->x[i] + 0.5f;
            vy[i] = r->y[i] + 0.5f;
            vu[i] = r->u[i] + 0.5f;
            vv[i] = r->v[i] + 0.5f;
        }
        /* The corners as gpu_quads.c gives them to the shader: nudged as output.c nudges them. */
        x360_quad_inclusive(vx, vy, right, bottom);
        for (int i = 0; i < 4; ++i) {
            vx[i] = x360_quad_span_x(vx[i], right[i]);
            vy[i] = x360_quad_span_y(vy[i], bottom[i]);
        }
        const float flags = x360_quad_flags(r->control & TM, r->control & ZS, r->control & NZR, r->control & DITHER);
        const int flag_index = (int)flags;

        for (int y = 0; y < CRUSN_SCREEN_HEIGHT; ++y) {
            for (int x = 0; x < CRUSN_SCREEN_WIDTH; ++x) {
                const u32 cpu = page[y * CRUSN_SCREEN_WIDTH + x];
                const float px = x + 0.5f, py = y + 0.5f;
                float gpu;
                if (cpu == UNWRITTEN && !well_inside(r, px, py, 1.5f)) continue;
                gpu = x360_quad_pixel(vx, vy, vu, vv, (float)r->texture_base, (float)r->palette_base, flags,
                    (float)(r->control & COLOR), px, py, texel_at, NULL);
                if (cpu != UNWRITTEN) {
                    compared++;
                    by_flag_compared[flag_index]++;
                    if (gpu >= 0.0f && (u32)gpu == cpu) {
                        same++;
                        by_flag_same[flag_index]++;
                    }
                } else {
                    inside_empty++;
                    inside_empty_same += gpu < 0.0f;
                }
            }
        }
    }
    crusn_display_list_enable(0, 0);

    const double agreement = compared ? (double)same / (double)compared : 0.0;
    const double empty_agreement = inside_empty ? (double)inside_empty_same / (double)inside_empty : 1.0;
    printf("gpu-quad-test: %d quads, %llu pixels filled by output.c: %.3f%% the same colour index\n", quads,
        (unsigned long long)compared, 100.0 * agreement);
    printf("gpu-quad-test: %llu pixels inside left alone by output.c: %.3f%% left alone by the shader too\n",
        (unsigned long long)inside_empty, 100.0 * empty_agreement);
    for (int f = 0; f < 16; ++f) {
        if (by_flag_compared[f]) {
            printf("  flags %2d (TM %d ZS %d NZR %d DITHER %d): %.3f%% of %llu\n", f, f & 1, (f >> 1) & 1, (f >> 2) & 1,
                (f >> 3) & 1, 100.0 * (double)by_flag_same[f] / (double)by_flag_compared[f],
                (unsigned long long)by_flag_compared[f]);
        }
    }
    if (agreement < 0.995 || empty_agreement < 0.995) {
        fprintf(stderr, "gpu-quad-test: below the 99.5%% bar\n");
        return 1;
    }
    return 0;
}
