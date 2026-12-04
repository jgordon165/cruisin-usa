/* Deterministic native/Wasm core smoke test. Host services are inert; this
   probes translated execution and framebuffer parity without SDL or a browser. */
#include "display_list.h"
#include "machine.h"
#include "input.h"
#include "audio.h"
#include "output.h"
#include "cusa.h"
#include "globals.h"
#include "cmos.h"
#include "hud.h"
#include "bonus.h"
#include "vunit.h"
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

extern void MAINLOOP(void);
extern int _MODE;
int input_frame_counter;
void port_handle_input(void) {}
void port_sample_steering(void) {}
int port_take_steering_detent(void) { return 0; }
void port_set_steering(int value) { (void)value; }
u32 port_get_dipswitches(void) { return 0; }
u32 port_get_commpal(void) { return 0; }
/* A played game, from the environment: PROBE_START="t1,t2,..." holds Start for 6 ticks from each tick, PROBE_GAS_FROM
   and PROBE_GAS_TO the gas pedal floored (PROBE_GAS, 0-255) between two ticks. */
static int g_probe_tick;
static int probe_in_list(const char* list, int tick, int length) {
    if (!list) return 0;
    for (const char* p = list; *p;) {
        const int at = atoi(p);
        if (tick >= at && tick < at + length) return 1;
        p = strchr(p, ',');
        if (!p) break;
        ++p;
    }
    return 0;
}
u32 port_get_switch1(void) {
    return probe_in_list(getenv("PROBE_START"), g_probe_tick, 6) ? ~(u32)SW_START : UINT32_MAX;
}
u32 port_get_switch2(void) { return UINT32_MAX; }
u32 port_get_switch3(void) { return UINT32_MAX; }
int port_get_steering(void) { return PORT_STEERING_CENTER; }
int port_get_accelerator(void) {
    const char* from = getenv("PROBE_GAS_FROM");
    const char* to = getenv("PROBE_GAS_TO");
    if (from && g_probe_tick >= atoi(from) && (!to || g_probe_tick < atoi(to)))
        return getenv("PROBE_GAS") ? atoi(getenv("PROBE_GAS")) : 255;
    return 0;
}
int port_get_brake(void) { return 0; }
void portable_audio_send_command(int code) { (void)code; }
void crusn_yield_display_interrupt(void) {}
int crusn_should_skip_boot_screen(void) { return 1; }
void crusn_measure_attract_start(void) {}
int crusn_measure_attract_end(void) { return 0; }

/* Exercise both hardware pages and the added margins before starting the game. */
static void check_render_pages(crusn_machine* machine) {
    const int width = crusn_render_width(machine);
    const int offset = crusn_render_x_offset(machine);
    u32* first = crusn_machine_render_page(machine, 0);
    u32* second = crusn_machine_render_page(machine, 1);
    const word_addr_t base = machine->memory.screen.base;
    SCREEN_FILL(base, 5, CRUSN_SCREEN_WORDS - 1);
    for (size_t i = 0; i < (size_t)width * CRUSN_SCREEN_HEIGHT; ++i) assert(first[i] == 5);
    assert(second[width * 100 + offset] == 0);
    SCREEN_FILL(base, 6, 0);
    assert(first[offset] == 6);
    if (offset != 0) assert(first[0] == 5);
    crusn_mem_wr32(base + CRUSN_SCREEN_WORDS + 100 * CRUSN_SCREEN_WIDTH + 10, 7);
    assert(second[width * 100 + offset + 10] == 7);
    assert(first[width * 100 + offset + 10] == 5);
    crusn_machine_set_screen_pages(machine, 0, 1);
    port_output_fpga(-offset, 0, CRUSN_SCREEN_WIDTH + offset - 1, 0,
        CRUSN_SCREEN_WIDTH + offset - 1, 399, -offset, 399,
        0, 0, 0, 0, 0, 0, 9);
    assert(second[width * 100] == 9);
    assert(second[width * 100 + width - 1] == 9);
    assert(first[width * 100] == 5);
    crusn_machine_set_screen_pages(machine, 1, 0);
    machine->colorram_words[9] = 0x7c00;
    u32* decoded = calloc((size_t)width * CRUSN_SCREEN_HEIGHT, sizeof(u32));
    assert(decoded != NULL);
    crusn_machine_decode_screen_argb8888(machine, decoded, width * sizeof(u32));
    assert(decoded[width * 100] == 0xffff0000u);
    assert(decoded[width * 100 + width - 1] == 0xffff0000u);
    free(decoded);
    crusn_machine_clear_screen_page(machine, 1);
    for (size_t i = 0; i < (size_t)width * CRUSN_SCREEN_HEIGHT; ++i) assert(second[i] == 0);
    puts("Render page, fill, pixel-write, rasterization, and decode checks passed");
}

#include "hud_layout_probe.h"

/* game-probe TICKS [options]: the game from roms/crusnusa.zip with no host, a screen hash every second.
 *   --widescreen            the 712x400 screen
 *   --every N               a hash every N ticks
 *   --objects A B           the cars' state every tick from A to B (where two hosts part, docs/xbox360.md)
 *   --quads A B             every quad of the frames drawn in ticks A to B, from the display list
 *   --gpu                   the display list on (the Xbox 360's GPU renderer's input)
 *   --page-at T FILE        the frame drawn at tick T as colour RAM indices: the CPU rasterizer's, or with --gpu
 *                           the GPU shader's C twin's (tools/compare_pages.py compares them)
 * PROBE_WAVERAM=1: wave RAM's writes per tick. With --gpu --page-at, PROBE_OWNERS=FILE writes the model's frame
 * with the quad on top of each pixel, and PROBE_REPLAY=FILE replays the list through the CPU rasterizer and says
 * how many pixels differ from FILE's with the same quad on top, and how many with another. */
#include "../src/platform/xbox360/quad_model.h"
#include "vunit.h"

static unsigned model_texel(void* context, int column, int row) {
    const size_t n = (size_t)row * X360_TEXELS_SIDE + (size_t)column;
    (void)context;
    if (n / 2 >= CRUSN_WAVERAM_WORDS) return 0;
    return (n & 1) ? ((uint32_t)crusn_waveram[n / 2] >> 8) & 0xffu : (uint32_t)crusn_waveram[n / 2] & 0xffu;
}

/* --page-at T FILE: the frame drawn at tick T as colour RAM indices (render width x 400 little-endian words).
   With --gpu, drawn from the display list by the Xbox 360 shader's C twin (quad_model.h) at the board's
   resolution, as the GPU would at 1:1; without, the CPU rasterizer's page. Compare the two files. */
static int32_t* g_model_owner;
static int write_page(crusn_machine* machine, int gpu, const char* path) {
    const int width = crusn_render_width(machine);
    const int offset = crusn_render_x_offset(machine);
    const size_t count = (size_t)width * CRUSN_SCREEN_HEIGHT;
    u32* out = malloc(count * sizeof(u32));
    FILE* file;
    if (!out) return -1;
    if (!gpu) {
        memcpy(out, crusn_machine_render_page(machine, machine->write_page_index), count * sizeof(u32));
    } else {
        const crusn_dl_page* page = crusn_display_list_page(machine->write_page_index);
        for (size_t i = 0; i < count; ++i) out[i] = page->clear_value;
        g_model_owner = malloc(count * sizeof(int32_t));
        for (size_t i = 0; i < count; ++i) g_model_owner[i] = -1;
        for (uint32_t q = 0; q < page->quad_count; ++q) {
            const crusn_dl_quad* d = &page->quads[q];
            float cx[4], cy[4], vx[4], vy[4], gx[4], gy[4], vu[4], vv[4];
            int right[4], bottom[4];
            int y0 = 100000, y1 = -100000, x0 = 100000, x1 = -100000;
            for (int c = 0; c < 4; ++c) {
                cx[c] = d->x[c] + 0.5f; cy[c] = d->y[c] + 0.5f; vu[c] = d->u[c] + 0.5f; vv[c] = d->v[c] + 0.5f;
                if (d->y[c] < y0) y0 = d->y[c]; if (d->y[c] > y1) y1 = d->y[c];
                if (d->x[c] < x0) x0 = d->x[c]; if (d->x[c] > x1) x1 = d->x[c];
            }
            /* As the GPU gets it (gpu_quads.c): the corners for the span, and the drawn geometry. */
            x360_quad_inclusive(cx, cy, right, bottom);
            for (int c = 0; c < 4; ++c) {
                vx[c] = x360_quad_span_x(cx[c], right[c]); vy[c] = x360_quad_span_y(cy[c], bottom[c]);
            }
            x360_quad_draw_corners(cx, cy, gx, gy);
            const float flags = x360_quad_flags(d->control & TM, d->control & ZS, d->control & NZR, d->control & DITHER);
            for (int y = y0 < 0 ? 0 : y0; y <= y1 + 1 && y < CRUSN_SCREEN_HEIGHT; ++y) {
                for (int x = x0 < -offset ? -offset : x0; x <= x1 + 1 && x < CRUSN_SCREEN_WIDTH + offset; ++x) {
                    /* Coverage as the GPU's fill rule (and the board's): the pixel's centre in [left, right) of
                       its row's span, rows whose centre is in [top, bottom). Exact for convex quads, which are
                       nearly all the game draws. */
                    const float px = x + 0.5f, py = y + 0.5f;
                    float xl = 1.0e9f, xr = -1.0e9f;
                    for (int e = 0; e < 4; ++e) {
                        const int f = (e + 1) & 3;
                        if (!(py >= fminf(gy[e], gy[f]) && py < fmaxf(gy[e], gy[f]))) continue;
                        const float xc = gx[e] + (py - gy[e]) / (gy[f] - gy[e]) * (gx[f] - gx[e]);
                        if (xc < xl) xl = xc;
                        if (xc > xr) xr = xc;
                    }
                    const int inside = px >= xl && px < xr;
                    if (!inside) continue;
                    const float index = x360_quad_pixel(vx, vy, vu, vv, (float)d->texture_base, (float)d->palette_base,
                        flags, (float)(d->control & COLOR), px, py, model_texel, NULL);
                    if (index >= 0.0f) {
                        out[(size_t)y * width + (size_t)(x + offset)] = (u32)index;
                        g_model_owner[(size_t)y * width + (size_t)(x + offset)] = (int32_t)q;
                    }
                }
            }
        }
        if (page->overlay_pixels) {
            for (size_t i = 0; i < count; ++i) if (page->overlay_written[i]) out[i] = page->overlay[i];
        }
        {
            /* The pixels no quad (or overlay pixel) covers: they show the clear, or on a page drawn without one
               (unerased) the frame before. */
            size_t uncovered = 0;
            for (size_t i = 0; i < count; ++i) {
                if (g_model_owner[i] < 0 && !(page->overlay_pixels && page->overlay_written[i])) uncovered++;
            }
            fprintf(stderr, "page-at: %zu pixels uncovered, unerased=%d\n", uncovered, page->unerased);
        }
    }
    if (gpu && getenv("PROBE_REPLAY")) {
        /* The recorded list through the CPU rasterizer instead of the model (the run ends after this). */
        const crusn_dl_page* page = crusn_display_list_page(machine->write_page_index);
        const uint32_t count_quads = page->quad_count;
        const u32 clear = page->clear_value;
        crusn_dl_quad* copy = malloc(sizeof(crusn_dl_quad) * (count_quads ? count_quads : 1));
        u32* target = crusn_machine_render_page(machine, machine->write_page_index);
        memcpy(copy, page->quads, sizeof(crusn_dl_quad) * count_quads);
        crusn_display_list_enable(0, 0);
        for (size_t i = 0; i < count; ++i) target[i] = clear;
        int32_t* owner = malloc(count * sizeof(int32_t));
        u32* before = malloc(count * sizeof(u32));
        for (size_t i = 0; i < count; ++i) owner[i] = -1;
        for (uint32_t q = 0; q < count_quads; ++q) {
            const crusn_dl_quad* d = &copy[q];
            memcpy(before, target, count * sizeof(u32));
            port_output_fpga(d->x[0], d->y[0], d->x[1], d->y[1], d->x[2], d->y[2], d->x[3], d->y[3],
                d->u[0] | d->v[0] << 8, d->u[1] | d->v[1] << 8, d->u[2] | d->v[2] << 8, d->u[3] | d->v[3] << 8,
                d->texture_base, d->palette_base, d->control);
            for (size_t i = 0; i < count; ++i) if (target[i] != before[i]) owner[i] = (int32_t)q;
        }
        {
            /* Against the model's frame (in out): the same quad on top, or another. */
            FILE* mf = fopen(getenv("PROBE_REPLAY"), "rb");
            size_t same_owner = 0, other_owner = 0;
            if (mf) {
                int32_t* mo = malloc(count * sizeof(int32_t));
                u32* mv = malloc(count * sizeof(u32));
                if (fread(mv, sizeof(u32), count, mf) == count && fread(mo, sizeof(int32_t), count, mf) == count) {
                    for (size_t i = 0; i < count; ++i) {
                        if (mv[i] == target[i]) continue;
                        if (mo[i] == owner[i]) same_owner++; else other_owner++;
                    }
                    printf("mismatches: %zu same quad on top (texel), %zu another quad on top (coverage)\n", same_owner, other_owner);
                }
                fclose(mf);
            }
        }
        memcpy(out, target, count * sizeof(u32));
        free(copy);
    }
    if (gpu && g_model_owner && getenv("PROBE_OWNERS")) {
        FILE* of = fopen(getenv("PROBE_OWNERS"), "wb");
        if (of) { fwrite(out, sizeof(u32), count, of); fwrite(g_model_owner, sizeof(int32_t), count, of); fclose(of); }
    }
    file = fopen(path, "wb");
    if (!file) { free(out); return -1; }
    for (size_t i = 0; i < count; ++i) {
        const unsigned char b[4] = { (unsigned char)out[i], (unsigned char)(out[i] >> 8), (unsigned char)(out[i] >> 16),
            (unsigned char)(out[i] >> 24) };
        fwrite(b, 1, 4, file);
    }
    fclose(file);
    free(out);
    return 0;
}

static uint32_t fbits(c3x_f32_t f) {
    uint32_t bits;
    memcpy(&bits, &f.value, sizeof bits);
    return bits;
}

/* --objects A B: each car's (DRIVE_LIST, CAR_LIST) position, velocity and turn, as bits, every tick from A to B. */
static void print_objects(int tick, const char* name, OBJ* list) {
    int n = 0;
    for (OBJ* o = list; o != NULL && n < 64; o = o->link, ++n) {
        printf("tick=%d %s[%d] id=%x pos=%08x,%08x,%08x vel=%08x,%08x,%08x rad=%08x,%08x,%08x\n", tick, name, n,
            (unsigned)o->id, fbits(o->pos.X), fbits(o->pos.Y), fbits(o->pos.Z), fbits(o->vel_x), fbits(o->vel_y),
            fbits(o->vel_z), fbits(o->radx), fbits(o->rady), fbits(o->radz));
    }
}

int main(int argc, char** argv) {
    crusn_machine machine;
    const char* dump_path = NULL;
    int check_render = 0;
    int check_hud = 0;
    /* --every N: a screen hash every N ticks (default a second). --quads A B: every quad of the frames drawn in
       ticks A to B, from the display list (display_list.h), to find where two hosts first draw differently. */
    int every = TIKS_PER_SECOND;
    int quads_from = 0, quads_to = -1;
    int objects_from = 0, objects_to = -1;
    int gpu = 0, page_at = -1;
    const char* page_path = NULL;
    for (int i = 2; i < argc; ++i) {
        if (strcmp(argv[i], "--widescreen") == 0) crusn_set_widescreen(1);
        else if (strcmp(argv[i], "--check-hud") == 0) { check_hud = 1; crusn_set_widescreen(1); }
        else if (strcmp(argv[i], "--check-render") == 0) check_render = 1;
        else if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) dump_path = argv[++i];
        else if (strcmp(argv[i], "--every") == 0 && i + 1 < argc) every = atoi(argv[++i]);
        else if (strcmp(argv[i], "--gpu") == 0) gpu = 1;
        else if (strcmp(argv[i], "--page-at") == 0 && i + 2 < argc) {
            page_at = atoi(argv[++i]);
            page_path = argv[++i];
        }
        else if (strcmp(argv[i], "--objects") == 0 && i + 2 < argc) {
            objects_from = atoi(argv[++i]);
            objects_to = atoi(argv[++i]);
        }
        else if (strcmp(argv[i], "--quads") == 0 && i + 2 < argc) {
            quads_from = atoi(argv[++i]);
            quads_to = atoi(argv[++i]);
        }
        else return 2;
    }
    int ticks = argc > 1 ? atoi(argv[1]) : 285;
    if (crusn_machine_init(&machine) != 0) return 1;
    if (check_render) {
        check_render_pages(&machine);
        crusn_machine_shutdown(&machine);
        return 0;
    }
    const int width = crusn_render_width(&machine);
    const size_t pixel_count = (size_t)width * CRUSN_SCREEN_HEIGHT;
    u32* pixels = calloc(pixel_count, sizeof(*pixels));
    if (pixels == NULL) { crusn_machine_shutdown(&machine); return 1; }
    if (every < 1) every = 1;
    int frames_since = 0;
    if ((gpu || quads_to >= quads_from) && crusn_display_list_enable(1, width) != 0) return 1;
    _c_int00();
    if (getenv("PROBE_FREE_PLAY")) ADJUSTMENT_WRITE(ADJ_FREE_PLAY, 1);
    /* PROBE_SHOTS=dir: the shown page as dir/<tick>.bmp at each hash line (--every). */
    const char* shots = getenv("PROBE_SHOTS");
    for (int tick = 1; tick <= ticks; ++tick) {
        g_probe_tick = tick;
        /* PROBE_FIRST: the player held in 1st place with time on the clock, to reach what a win shows (the trophy
           girl, the free race). */
        /* PROBE_WAVE=n from PROBE_WAVE_FROM to PROBE_WAVE_TO: the leg counter (set at each leg's finish line) held at
           n, e.g. 14 after the first race to reach the finale. */
        if (getenv("PROBE_WAVE") && getenv("PROBE_WAVE_FROM") && tick >= atoi(getenv("PROBE_WAVE_FROM"))
            && (!getenv("PROBE_WAVE_TO") || tick < atoi(getenv("PROBE_WAVE_TO"))))
            BONUS_WAVE = atoi(getenv("PROBE_WAVE"));
        /* PROBE_RACE=n (0 Golden Gate Park .. 13 Washington DC) from PROBE_RACE_FROM to PROBE_RACE_TO: the track
           select's choice held at n, so the first race is that leg, as when a player picks it (TRACKSEL). */
        if (getenv("PROBE_RACE") && getenv("PROBE_RACE_FROM") && tick >= atoi(getenv("PROBE_RACE_FROM"))
            && (!getenv("PROBE_RACE_TO") || tick < atoi(getenv("PROBE_RACE_TO")))) {
            extern int CHOSEN_RACE;
            CHOSEN_RACE = atoi(getenv("PROBE_RACE"));
            /* PROBE_USA=1: coast to coast from that leg, as a player buying into a game under way (TRACKSEL's
               BOUGHRAU), so the next legs load at each finish line as they do from Golden Gate Park. */
            if (getenv("PROBE_USA")) {
                extern int RACE_MODE;
                RACE_MODE = RM_USA;
            }
        }
        if (getenv("PROBE_FIRST")) {
            POSITION = 1;
            if (_countdown > 0 && _countdown < 20) _countdown = 20;
        }
        INT0();
        if (INFRAMES >= FRAMRATE + 1 && CLEARRDY == 0) {
            MAINLOOP();
            frames_since++;
            if (tick == page_at && write_page(&machine, crusn_display_list_active(), page_path) != 0) return 1;
            if (tick >= quads_from && tick <= quads_to) {
                const crusn_dl_page* page = crusn_display_list_page(machine.write_page_index);
                for (uint32_t q = 0; q < page->quad_count; ++q) {
                    const crusn_dl_quad* d = &page->quads[q];
                    printf("tick=%d quad=%u xy=%d,%d %d,%d %d,%d %d,%d uv=%u,%u %u,%u %u,%u %u,%u tex=%d pal=%d ctl=%x\n",
                        tick, q, d->x[0], d->y[0], d->x[1], d->y[1], d->x[2], d->y[2], d->x[3], d->y[3], d->u[0], d->v[0],
                        d->u[1], d->v[1], d->u[2], d->v[2], d->u[3], d->v[3], d->texture_base, d->palette_base, d->control);
                }
            }
        }
        if (getenv("PROBE_WAVERAM")) {
            size_t first, end;
            if (crusn_waveram_take_written(&first, &end))
                printf("tick=%d waveram written words %zx-%zx (%zu)\n", tick, first, end, end - first);
        }
        if (tick >= objects_from && tick <= objects_to) {
            print_objects(tick, "drive", DRIVE_LIST);
            print_objects(tick, "car", CAR_LIST);
        }
        if (quads_to < quads_from && objects_to < objects_from && tick % every == 0) {
            crusn_machine_decode_screen_argb8888(&machine, pixels, width * sizeof(*pixels));
            u32 hash = 2166136261u;
            for (size_t index = 0; index < pixel_count; ++index) {
                hash = (hash ^ pixels[index]) * 16777619u;
            }
            printf("tick=%d mode=%x screen=%08x frames=%d", tick, _MODE, hash, frames_since);
            /* PROBE_QUADS: the shown page's display-list length (a page that piles up quads shows here) */
            if (getenv("PROBE_QUADS") && crusn_display_list_active())
                printf(" quads=%u noaerase=%d", (unsigned)crusn_display_list_page(machine.display_page_index)->quad_count, NOAERASE);
            printf("\n");
            if (shots) {
                char shot[512];
                snprintf(shot, sizeof shot, "%s/%06d.bmp", shots, tick);
                crusn_machine_dump_screen_bmp(&machine, crusn_machine_screen_page(&machine, machine.display_page_index),
                    machine.colorram_words, shot);
            }
            frames_since = 0;
        }
    }
    if (check_hud) check_hud_layout(&machine);
    if (dump_path != NULL && crusn_machine_dump_screen_bmp(&machine,
            crusn_machine_screen_page(&machine, machine.display_page_index),
            machine.colorram_words, dump_path) != 0) {
        free(pixels); crusn_machine_shutdown(&machine); return 1;
    }
    free(pixels);
    crusn_machine_shutdown(&machine);
    return 0;
}
