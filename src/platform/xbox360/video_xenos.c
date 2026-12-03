/* The display through xsdk's GPU layer (video_xenos.h), from the Daytona USA port's video_xenos.c. One frame:
 *   xsdk_present_begin (waits for a front buffer to come off screen)
 *   the screen texture's quad, then the text, into eDRAM
 *   xsdk_gpu_resolve into the front buffer (eDRAM cleared for the next frame, or kept: x360_video_end_keeping)
 *   xsdk_present_end (shown at a vblank)
 * as xsdk's samples do (xsdk docs/GUIDE.md, "A title's life"). The screen textures take turns, one per front buffer
 * (X360_FRAMES_IN_FLIGHT): the frame that last drew a texture is off screen, so the GPU is done with it when
 * xsdk_present_begin returns and the CPU may write it again (docs/GUIDE.md, "Memory the GPU reads"). */
#include "video_xenos.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* xsdk_add_shaders' header, named after the CMake target (CMakeLists.txt). */
#ifndef CRUSN_SHADERS_HEADER
#define CRUSN_SHADERS_HEADER "default_shaders.h"
#endif
#include CRUSN_SHADERS_HEADER
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/shader.h"
#include "xsdk/text.h"
#include "xsdk/texture.h"

enum {
    BUFFERS = X360_FRAMES_IN_FLIGHT,
    SWAP_INTERVAL = 1,
    /* The Guide's first opening held a frame up 2.7 s (xsdk docs/HARDWARE.md, "The Guide, milestone 37"). */
    BEGIN_TIMEOUT_MS = 5000,
    TEXTURES = X360_FRAMES_IN_FLIGHT, /* taking turns */
    VERTEX_FLOATS = 4, /* x, y, u, v */
    VERTICES = 4,      /* a triangle strip */
    STRIDE_BYTES = VERTEX_FLOATS * 4,
    UV_OFFSET_BYTES = 8,
    QUAD_BYTES = VERTICES * STRIDE_BYTES,
    /* The screen textures: the original 512x400 screen and the widescreen 712x400 one both fit. */
    TEXTURE_WIDTH = 1024,
    TEXTURE_HEIGHT = 512,
    FENCE_TIMEOUT_MS = 1000,
};

static const XsdkVertexElement layout[] = {
    { .usage = XSDK_USAGE_POSITION, .format = XSDK_VERTEX_FLOAT2, .offset_bytes = 0 },
    { .usage = XSDK_USAGE_TEXCOORD, .format = XSDK_VERTEX_FLOAT2, .offset_bytes = UV_OFFSET_BYTES },
};

static struct {
    bool gpu, present, text, shaders;
    uint32_t width, height, address;
    XsdkShader vertex, pixel, overlay;
    XsdkSamplerState smooth, sharp;
    XsdkTexture textures[TEXTURES];
    uint32_t next, quad_width, quad_height;
    float quad_aspect;
    volatile uint32_t* quads;
    uint32_t* staging; /* TEXTURE_WIDTH x TEXTURE_HEIGHT, CPU memory */
    bool kept; /* the last frame stayed in eDRAM for the next (x360_video_end_keeping) */
} v;

/* GPU memory takes 32-bit stores (xsdk docs/PITFALLS.md, "Plain stores to GPU memory"). */
static void write_gpu(volatile uint32_t* memory, const float* data, uint32_t count) {
    for (uint32_t i = 0; i < count; i++) {
        uint32_t word;
        memcpy(&word, &data[i], 4);
        memory[i] = word;
    }
    xsdk_gpu_invalidate(xsdk_gpu_address(memory), count * 4);
}

bool x360_video_open(uint32_t* width, uint32_t* height) {
    NTSTATUS status = xsdk_gpu_open();
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("video: xsdk_gpu_open failed: 0x%08X", (unsigned)status);
        return false;
    }
    v.gpu = true;
    status = xsdk_present_open(XSDK_DISPLAY_720P, BUFFERS, SWAP_INTERVAL, &v.width, &v.height);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("video: xsdk_present_open failed: 0x%08X", (unsigned)status);
        return false;
    }
    v.present = true;
    status = xsdk_text_open();
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("video: xsdk_text_open failed: 0x%08X", (unsigned)status);
        return false;
    }
    v.text = true;
    status = xsdk_shader_load(&v.vertex, blit_vert.container, blit_vert.container_bytes);
    if (NT_SUCCESS(status)) {
        status = xsdk_shader_load(&v.pixel, blit_frag.container, blit_frag.container_bytes);
    }
    if (NT_SUCCESS(status)) {
        status = xsdk_shader_load(&v.overlay, overlay_frag.container, overlay_frag.container_bytes);
    }
    if (NT_SUCCESS(status)) {
        status = xsdk_shader_set_vertex_layout(
            &v.vertex, layout, sizeof layout / sizeof layout[0], (const uint32_t[]){ STRIDE_BYTES });
    }
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("video: loading the shaders failed: 0x%08X", (unsigned)status);
        return false;
    }
    v.shaders = true;
    const XsdkSampler smooth = { .mag_filter = XSDK_FILTER_LINEAR, .min_filter = XSDK_FILTER_LINEAR,
        .mip_filter = XSDK_FILTER_POINT, .address_u = XSDK_ADDRESS_CLAMP, .address_v = XSDK_ADDRESS_CLAMP };
    const XsdkSampler sharp = { .mag_filter = XSDK_FILTER_POINT, .min_filter = XSDK_FILTER_POINT,
        .mip_filter = XSDK_FILTER_POINT, .address_u = XSDK_ADDRESS_CLAMP, .address_v = XSDK_ADDRESS_CLAMP };
    xsdk_texture_sampler_state(&v.smooth, &smooth);
    xsdk_texture_sampler_state(&v.sharp, &sharp);
    v.quads = xsdk_gpu_alloc(QUAD_BYTES);
    v.staging = calloc((size_t)TEXTURE_WIDTH * TEXTURE_HEIGHT, 4);
    if (!v.quads || !v.staging) {
        xsdk_log_write("video: out of memory for the screen");
        return false;
    }
    for (uint32_t i = 0; i < TEXTURES; i++) {
        status = xsdk_texture_create(&v.textures[i], XSDK_FORMAT_A8R8G8B8, TEXTURE_WIDTH, TEXTURE_HEIGHT, 1, true);
        if (!NT_SUCCESS(status)) {
            xsdk_log_write("video: xsdk_texture_create failed: 0x%08X", (unsigned)status);
            return false;
        }
    }
    xsdk_log_write("video: the display is %ux%u", (unsigned)v.width, (unsigned)v.height);
    *width = v.width;
    *height = v.height;
    return true;
}

void x360_video_close(void) {
    if (v.present) {
        xsdk_present_close(); /* waits for the queued frames, so nothing still reads what is freed below */
    }
    for (uint32_t i = 0; i < TEXTURES; i++) {
        if (v.textures[i].texels) {
            xsdk_texture_free(&v.textures[i]);
        }
    }
    free(v.staging);
    if (v.quads) {
        xsdk_gpu_free(v.quads);
    }
    if (v.shaders) {
        xsdk_shader_free(&v.vertex);
        xsdk_shader_free(&v.pixel);
        xsdk_shader_free(&v.overlay);
    }
    if (v.text) {
        xsdk_text_close();
    }
    if (v.gpu) {
        xsdk_gpu_close();
    }
    memset(&v, 0, sizeof v);
}

bool x360_video_begin(void) {
    const NTSTATUS status = xsdk_present_begin(&v.address, BEGIN_TIMEOUT_MS);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("video: xsdk_present_begin failed: 0x%08X", (unsigned)status);
        return false;
    }
    xsdk_gpu_set_target(v.width, v.height);
    return true;
}

/* The quad for a screen of this size at this width:height, as tall as the display, centred. Written only when they
   change, before the frame's draw reads it: the frames before that read the same words. */
static void fit_quad(uint32_t width, uint32_t height, float aspect) {
    if (width == v.quad_width && height == v.quad_height && aspect == v.quad_aspect) {
        return;
    }
    const float shown_width = (float)v.height * aspect;
    const float x = shown_width >= (float)v.width ? 1.0f : shown_width / (float)v.width;
    const float u = (float)width / (float)TEXTURE_WIDTH, vv = (float)height / (float)TEXTURE_HEIGHT;
    /* Clip space is y up; texture v = 0 is the first row (docs/GUIDE.md, "Textures, render targets and resolves"). */
    const float quad[VERTICES * VERTEX_FLOATS] = {
        -x, 1.0f, 0.0f, 0.0f,
        x, 1.0f, u, 0.0f,
        -x, -1.0f, 0.0f, vv,
        x, -1.0f, u, vv,
    };
    /* The frames still queued may read the old quad: wait for them (a change is rare: at start, or the menu). */
    xsdk_gpu_wait(xsdk_gpu_fence(), FENCE_TIMEOUT_MS);
    write_gpu(v.quads, quad, VERTICES * VERTEX_FLOATS);
    v.quad_width = width;
    v.quad_height = height;
    v.quad_aspect = aspect;
}

static void draw_screen(const uint32_t* pixels, uint32_t width, uint32_t height, uint32_t stride, bool smooth,
    float aspect, bool overlay) {
    if (!width || !height || width > TEXTURE_WIDTH || height > TEXTURE_HEIGHT) {
        return;
    }
    fit_quad(width, height, aspect);
    XsdkTexture* const texture = &v.textures[v.next];
    v.next = (v.next + 1) % TEXTURES;
    for (uint32_t y = 0; y < height; y++) {
        memcpy(&v.staging[(size_t)y * TEXTURE_WIDTH], &pixels[(size_t)y * stride], (size_t)width * 4);
    }
    xsdk_texture_upload_rows(texture, 0, 0, height, v.staging, TEXTURE_WIDTH * 4);
    xsdk_gpu_invalidate(texture->address, texture->size_bytes);
    xsdk_gpu_set_shaders(&v.vertex, overlay ? &v.overlay : &v.pixel);
    xsdk_built_shader_set_literals(&blit_vert);
    if (overlay) {
        xsdk_built_shader_set_literals(&overlay_frag);
        xsdk_gpu_set_texture(OVERLAY_FRAG_SAMPLER_0_0, texture, &v.sharp);
    } else {
        xsdk_built_shader_set_literals(&blit_frag);
        xsdk_gpu_set_texture(BLIT_FRAG_SAMPLER_0_0, texture, smooth ? &v.smooth : &v.sharp);
    }
    xsdk_gpu_set_vertices(0, xsdk_gpu_address(v.quads), QUAD_BYTES);
    xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_STRIP, VERTICES);
}

void x360_video_screen(const uint32_t* pixels, uint32_t width, uint32_t height, uint32_t stride, bool smooth,
    float aspect) {
    draw_screen(pixels, width, height, stride, smooth, aspect, false);
}

void x360_video_overlay(const uint32_t* pixels, uint32_t width, uint32_t height, uint32_t stride, float aspect) {
    draw_screen(pixels, width, height, stride, false, aspect, true);
}

void x360_video_text(int32_t x, int32_t y, uint32_t scale, uint32_t argb, const char* utf8) {
    xsdk_text_draw(x, y, scale, argb, utf8);
}

void x360_video_end(uint32_t clear_argb) {
    xsdk_gpu_resolve(v.address, v.width, v.height, clear_argb);
    xsdk_present_end();
    v.kept = false;
}

void x360_video_end_keeping(void) {
    /* eDRAM is the one target (x360_video_begin), so what the resolve leaves there is where the next frame starts. */
    xsdk_gpu_set_resolve_clears(false, true);
    xsdk_gpu_resolve(v.address, v.width, v.height, 0);
    xsdk_gpu_set_resolve_clears(true, true);
    xsdk_present_end();
    v.kept = true;
}

bool x360_video_last_frame_kept(void) {
    return v.kept;
}
