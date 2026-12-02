/* The display through xsdk's GPU layer (video_xenos.c): the game's screen as one textured quad centred on the
 * 1280x720 display, and text over it (xsdk_text). Adapted from the Daytona USA port's frontend
 * (jgordon165/daytona-arcade-recomp, platform/xbox360). Called from the main thread only. */
#ifndef CRUSN_X360_VIDEO_H
#define CRUSN_X360_VIDEO_H

#include <stdbool.h>
#include <stdint.h>

/* Opens the GPU, the display and the text; false (with the reason in the log) if any of them failed. */
bool x360_video_open(uint32_t* width, uint32_t* height);
void x360_video_close(void);
/* Starts a frame: waits for a front buffer to come off screen (that paces the loop to the display). */
bool x360_video_begin(void);
/* Copies the screen (width x height 0xAARRGGBB words, stride words apart) into the next screen texture and draws
   it, filtered or sharp, as tall as the display at the given width:height (4:3, or the screen's own for square
   pixels). */
void x360_video_screen(const uint32_t* pixels, uint32_t width, uint32_t height, uint32_t stride, bool smooth,
    float aspect);
/* The same, sharp, over what is drawn already: pixels with alpha 0 are left alone (the GPU renderer's overlay). */
void x360_video_overlay(const uint32_t* pixels, uint32_t width, uint32_t height, uint32_t stride, float aspect);
void x360_video_text(int32_t x, int32_t y, uint32_t scale, uint32_t argb, const char* utf8);
/* Ends the frame: shows it at the next vblank; the next frame starts on clear_argb. */
void x360_video_end(uint32_t clear_argb);

#endif
