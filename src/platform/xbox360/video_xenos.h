/* The display through xsdk's GPU layer (video_xenos.c): the game's screen as one textured quad centred on the
 * 1280x720 display, and text over it (xsdk_text). Adapted from the Daytona USA port's frontend
 * (jgordon165/daytona-arcade-recomp, platform/xbox360). Called from the main thread only. */
#ifndef CRUSN_X360_VIDEO_H
#define CRUSN_X360_VIDEO_H

#include <stdbool.h>
#include <stdint.h>

/* Front buffers, and so the frames the GPU may still be reading: the screen textures (video_xenos.c), the palette
   textures and the vertex buffers (gpu_quads.c) take turns by this many. Three, not two: with two, starting a frame
   waited for the last one to be shown at a vblank, and a race frame of ~24 ms plus that wait was three 60 Hz
   vblanks, 20 fps; with three, the interrupt clock alone paces the game (28.5 fps), the display shows each frame
   for two or three vblanks. */
enum { X360_FRAMES_IN_FLIGHT = 3 };

/* Opens the GPU, the display and the text; false (with the reason in the log) if any of them failed. */
bool x360_video_open(uint32_t* width, uint32_t* height);
void x360_video_close(void);
/* Starts a frame: waits for a front buffer to come off screen (only when X360_FRAMES_IN_FLIGHT frames are queued). */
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
/* The same, but the next frame starts on this one: the GPU renderer's pages that the game draws on without a clear
   (gpu_quads.h), whose gaps between quads show the frame before, as the board's do. */
void x360_video_end_keeping(void);
/* Whether the frame now begun starts on the last one (x360_video_end_keeping), not a clear. */
bool x360_video_last_frame_kept(void);

#endif
