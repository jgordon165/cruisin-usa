/* The Xbox 360 frontend's own interfaces, between its files (main.c, input_xenos.c, audio_xenos.c, video_xenos.c).
 * The game reaches the frontend only through src/portable (input.h, audio.h, machine.h). */
#ifndef CRUSN_X360_H
#define CRUSN_X360_H

#include <stdint.h>

#include "pad_map.h"

/* The frontend's settings: one byte each, in this order, in save/xbox360.bin beside default.xex. New ones go at the
   end: a shorter file from an older build sets the ones it has, the rest keep their defaults. */
typedef struct x360_settings {
    uint8_t muted;          /* 0 sound on */
    uint8_t volume;         /* percent */
    uint8_t sharp;          /* 0 smooth (bilinear), 1 sharp */
    uint8_t aspect;         /* 0 the arcade monitor's 4:3, 1 square pixels (as the desktop's window) */
    uint8_t widescreen;     /* 712x400 with scenery at the sides (docs/widescreen.md); applies from the next start */
    uint8_t free_play;      /* unused: free play is always on until the port has coins (main.c) */
    uint8_t steer_smooth;   /* race steering: 1 curve and easing, 0 the stick as the wheel */
    uint8_t steer_invert;
    uint8_t deadzone;       /* percent of the stick's travel */
    uint8_t skip_boot;      /* skip the boot screens, as the desktop's default */
    uint8_t software;       /* 0 the GPU renderer (gpu_quads.c), 1 the CPU's (src/portable/output.c) */
} x360_settings;

const x360_settings* x360_settings_get(void);

/* input_xenos.c */
void x360_input_reset(void);
int x360_input_read_pad(x360_pad* pad);
int x360_input_connected(void);
int x360_input_take_menu(void);
void x360_input_set_paused(int paused);

/* audio_xenos.c (with src/portable/audio.h's portable_audio_init/shutdown/send_command) */
void x360_audio_set_gain(float gain);
/* What the audio thread is doing (audio_xenos.c), for the hang watchdog (main.c). */
extern const char* volatile x360_audio_thread_phase;
/* Frames the kernel played silent because the board fell behind, since the audio opened. */
uint32_t x360_audio_silent_frames(void);

#endif
