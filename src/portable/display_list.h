/* The frame as a list, for a host that draws it on a GPU (the Xbox 360's, src/platform/xbox360/gpu_quads.c).
 *
 * The board's polygon chip fills each quad into the write page (output.c, port_output_fpga). With the display list
 * on, the quads are recorded in order instead, per page, with what else reaches the page:
 *   a full-page fill (the game's clear, util.c SCREEN_FILL)   the page's clear value; the list starts again
 *   any other screen write (text and fills of the test screens)  the overlay: that pixel's value, drawn on top
 * The pages' memory then holds only those other writes: crusn_machine_decode_screen_argb8888 no longer shows the
 * frame, the host draws it from the list. Off (the default) nothing changes: the desktop and web builds never turn
 * it on.
 *
 * Wave RAM, where the textures are: DECOMPRESS (comp.c) reports what it writes, and the host takes the written range
 * when it next copies the textures (crusn_waveram_take_written). */
#ifndef CRUSN_DISPLAY_LIST_H
#define CRUSN_DISPLAY_LIST_H

#include <stddef.h>
#include <stdint.h>

#include "port_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A quad as the game gave it to the chip: board coordinates (0..511, 0..399; past them clipped), each corner's
   texel (u, v: 0..255 in the texture page), the page's first row of 256 texels in wave RAM, the palette's first
   entry, and the control word (src/game/vunit.h: TM, ZS, NZR, DITHER, and the colour in COLOR). */
typedef struct crusn_dl_quad {
    int32_t x[4], y[4];
    uint8_t u[4], v[4];
    int32_t texture_base;
    int32_t palette_base;
    int32_t control;
} crusn_dl_quad;

enum { CRUSN_DL_MAX_QUADS = 16384 };

typedef struct crusn_dl_page {
    u32 clear_value;          /* the last full-page fill: a colour RAM index (or 0xAARRGGBB with any high bit) */
    crusn_dl_quad* quads;     /* in the order drawn */
    uint32_t quad_count;
    uint32_t dropped;         /* past CRUSN_DL_MAX_QUADS since the page was cleared: the oldest went */
    u32* overlay;             /* render width x 400, the pixels written outside quads; NULL until there is one */
    uint8_t* overlay_written; /* 1 where overlay holds a pixel */
    uint32_t overlay_pixels;  /* how many, since the page was cleared */
    int unerased;             /* the list started again without the game's clear (crusn_machine_restart_unerased_page):
                                 the page still holds its earlier frames under this one, so a renderer keeps the last
                                 frame it drew instead of filling with clear_value */
} crusn_dl_page;

/* On or off; off frees the lists. Takes the render width (crusn_render_width) for the overlay. */
int crusn_display_list_enable(int enabled, int render_width);
int crusn_display_list_active(void);
/* A page's list (0 or 1), for the host to draw: valid till the game next runs. */
const crusn_dl_page* crusn_display_list_page(int page_index);
/* Counters since the last call, for the host's log. */
void crusn_display_list_take_stats(uint32_t* quads, uint32_t* dropped, uint32_t* overlay_pixels);

/* Called by the machine when the list is on (output.c, machine.c, memory.c). */
void crusn_display_list_quad(int page_index, const crusn_dl_quad* quad);
void crusn_display_list_clear(int page_index, u32 value);
/* The list starts again without a clear: the page keeps clear_value and is marked unerased (crusn_dl_page). */
void crusn_display_list_restart_unerased(int page_index);
/* x in the render width's columns (the board's x plus crusn_render_x_offset), y 0..399. */
void crusn_display_list_pixel(int page_index, int x, int y, u32 value);

/* Wave RAM words [first, first + count) were written. */
void crusn_waveram_written(size_t first_word, size_t word_count);
/* The words written since the last call, as [*first, *end); 0 if none. */
int crusn_waveram_take_written(size_t* first, size_t* end);

#ifdef __cplusplus
}
#endif

#endif
