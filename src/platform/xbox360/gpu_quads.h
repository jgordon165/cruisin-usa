/* The GPU renderer: the frame's display list (src/portable/display_list.h) drawn on Xenos at the display's
 * resolution, between x360_video_begin and x360_video_end (video_xenos.h). Called from the main thread only, with
 * the GPU open. */
#ifndef CRUSN_X360_GPU_QUADS_H
#define CRUSN_X360_GPU_QUADS_H

#include <stdbool.h>
#include <stdint.h>

#include "../../portable/display_list.h"
#include "../../portable/machine.h"

typedef struct x360_gpu_stats {
    uint64_t build_us;          /* the CPU's time: textures, palette and vertices */
    uint32_t quads, frames;     /* drawn */
    uint32_t texel_rows;        /* wave RAM rows of 2048 texels copied to the GPU */
    uint32_t check_differences; /* rows the rolling check found changed that nothing had reported */
    uint32_t palette_uploads;
} x360_gpu_stats;

bool x360_gpu_open(void);
void x360_gpu_close(void);
bool x360_gpu_is_open(void);
/* Draws the page's list: its clear, then its quads in order, filling the game's rectangle (width:height aspect,
   as tall as the display) of a display_width x display_height target. over_last_frame: the target holds the last
   frame (x360_video_last_frame_kept) and the page was started again without the game's clear (page->unerased), so
   the clear is left out and the gaps between quads keep the last frame, as on the board. */
void x360_gpu_draw(const crusn_machine* machine, const crusn_dl_page* page, uint32_t display_width,
    uint32_t display_height, float aspect, bool over_last_frame);
/* Copies all of wave RAM again on the next draw (a new game, or the renderer just switched on). */
void x360_gpu_reset_textures(void);
/* The counts since the last call. */
void x360_gpu_take_stats(x360_gpu_stats* stats);

#endif
