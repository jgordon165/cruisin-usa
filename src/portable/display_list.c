/* The frame as a list (display_list.h). */
#include "display_list.h"
#include "machine.h"

#include <stdlib.h>
#include <string.h>

static struct {
    int active;
    int render_width;
    crusn_dl_page pages[CRUSN_SCREEN_PAGES];
    uint32_t stat_quads, stat_dropped, stat_overlay;
} g_dl;

static struct {
    size_t first, end;
} g_waveram_written;

static void free_pages(void) {
    for (int i = 0; i < CRUSN_SCREEN_PAGES; ++i) {
        free(g_dl.pages[i].quads);
        free(g_dl.pages[i].overlay);
        free(g_dl.pages[i].overlay_written);
    }
    memset(g_dl.pages, 0, sizeof g_dl.pages);
}

int crusn_display_list_enable(int enabled, int render_width) {
    free_pages();
    g_dl.active = 0;
    if (!enabled) {
        return 0;
    }
    g_dl.render_width = render_width > 0 ? render_width : CRUSN_SCREEN_WIDTH;
    for (int i = 0; i < CRUSN_SCREEN_PAGES; ++i) {
        g_dl.pages[i].quads = malloc(sizeof(crusn_dl_quad) * CRUSN_DL_MAX_QUADS);
        if (g_dl.pages[i].quads == NULL) {
            free_pages();
            return -1;
        }
    }
    g_dl.active = 1;
    return 0;
}

int crusn_display_list_active(void) {
    return g_dl.active;
}

static crusn_dl_page* page_at(int page_index) {
    return &g_dl.pages[page_index > 0 ? 1 : 0];
}

const crusn_dl_page* crusn_display_list_page(int page_index) {
    return g_dl.active ? page_at(page_index) : NULL;
}

void crusn_display_list_take_stats(uint32_t* quads, uint32_t* dropped, uint32_t* overlay_pixels) {
    *quads = g_dl.stat_quads;
    *dropped = g_dl.stat_dropped;
    *overlay_pixels = g_dl.stat_overlay;
    g_dl.stat_quads = g_dl.stat_dropped = g_dl.stat_overlay = 0;
}

void crusn_display_list_quad(int page_index, const crusn_dl_quad* quad) {
    crusn_dl_page* page = page_at(page_index);
    if (page->quad_count == CRUSN_DL_MAX_QUADS) {
        /* A page drawn on without a clear (the game's NOSWAP): later quads cover earlier ones, so the oldest half
           goes rather than the newest. */
        const uint32_t keep = CRUSN_DL_MAX_QUADS / 2;
        memmove(page->quads, page->quads + (CRUSN_DL_MAX_QUADS - keep), sizeof(crusn_dl_quad) * keep);
        page->dropped += CRUSN_DL_MAX_QUADS - keep;
        g_dl.stat_dropped += CRUSN_DL_MAX_QUADS - keep;
        page->quad_count = keep;
    }
    page->quads[page->quad_count++] = *quad;
    g_dl.stat_quads++;
}

void crusn_display_list_clear(int page_index, u32 value) {
    crusn_dl_page* page = page_at(page_index);
    page->clear_value = value;
    page->unerased = 0;
    page->quad_count = 0;
    page->dropped = 0;
    if (page->overlay_pixels) {
        memset(page->overlay_written, 0, (size_t)g_dl.render_width * CRUSN_SCREEN_HEIGHT);
        page->overlay_pixels = 0;
    }
}

void crusn_display_list_restart_unerased(int page_index) {
    crusn_dl_page* page = page_at(page_index);
    crusn_display_list_clear(page_index, page->clear_value);
    page->unerased = 1;
}

void crusn_display_list_pixel(int page_index, int x, int y, u32 value) {
    crusn_dl_page* page = page_at(page_index);
    size_t at;
    if (x < 0 || x >= g_dl.render_width || y < 0 || y >= CRUSN_SCREEN_HEIGHT) {
        return; /* the page's rows past the visible 400, or its columns past the render width */
    }
    if (page->overlay == NULL) {
        const size_t pixels = (size_t)g_dl.render_width * CRUSN_SCREEN_HEIGHT;
        page->overlay = malloc(pixels * sizeof(u32));
        page->overlay_written = calloc(pixels, 1);
        if (page->overlay == NULL || page->overlay_written == NULL) {
            free(page->overlay);
            free(page->overlay_written);
            page->overlay = NULL;
            page->overlay_written = NULL;
            return;
        }
    }
    at = (size_t)y * (size_t)g_dl.render_width + (size_t)x;
    page->overlay[at] = value;
    if (!page->overlay_written[at]) {
        page->overlay_written[at] = 1;
        page->overlay_pixels++;
        g_dl.stat_overlay++;
    }
}

void crusn_waveram_written(size_t first_word, size_t word_count) {
    const size_t end = first_word + word_count;
    if (word_count == 0) {
        return;
    }
    if (g_waveram_written.end == 0) {
        g_waveram_written.first = first_word;
        g_waveram_written.end = end;
        return;
    }
    if (first_word < g_waveram_written.first) g_waveram_written.first = first_word;
    if (end > g_waveram_written.end) g_waveram_written.end = end;
}

int crusn_waveram_take_written(size_t* first, size_t* end) {
    if (g_waveram_written.end == 0) {
        return 0;
    }
    *first = g_waveram_written.first;
    *end = g_waveram_written.end > CRUSN_WAVERAM_WORDS ? CRUSN_WAVERAM_WORDS : g_waveram_written.end;
    g_waveram_written.first = g_waveram_written.end = 0;
    return 1;
}
