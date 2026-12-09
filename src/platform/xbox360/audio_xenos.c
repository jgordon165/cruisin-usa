/* The DCS sound board through xsdk's audio driver (src/portable/audio.h), as src/platform/sdl_audio.c does through
 * SDL's: the board's 31,250 Hz output stepped linearly to the console's 48 kHz.
 *
 * The board runs on the audio thread, on its own core (hardware thread 4): the kernel takes a 256-frame block every
 * 5.33 ms and each is made as it is wanted, so there is no queue to keep in step with the game. The game's sound
 * commands reach the board under the same lock (SDL_LockAudioDevice on the desktop). */
#include "x360.h"

#include "../../portable/audio.h"
#include "../../portable/dcs_board.h"
#include "../../portable/trace.h"

#include <pthread.h>
#include <stdint.h>
#include <string.h>

#include "xsdk/audio.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/thread.h"

enum { AUDIO_HARDWARE_THREAD = 4, NEXT_FRAME_TIMEOUT_MS = 100 };

static struct {
    pthread_mutex_t lock;
    pthread_t thread;
    dcs_board* board;
    int open, thread_running;
    volatile int stopping;
    uint32_t source_step, source_phase;
    int source_a, source_b, primed;
    float gain;
} g_audio = { .lock = PTHREAD_MUTEX_INITIALIZER, .gain = 1.0f };

/* One block of the board's output at 48 kHz, as sdl_audio.c's mix_audio, under the lock. */
static void fill_block(float* left, float* right) {
    if (!g_audio.primed) {
        g_audio.source_a = dcs_board_next_sample(g_audio.board);
        g_audio.source_b = dcs_board_next_sample(g_audio.board);
        g_audio.primed = 1;
    }
    for (int i = 0; i < XSDK_AUDIO_FRAME_SAMPLES; ++i) {
        const int sample = g_audio.source_a +
            (int)(((int64_t)(g_audio.source_b - g_audio.source_a) * g_audio.source_phase) >> 16);
        float value = (float)sample * (g_audio.gain / 32768.0f);
        if (value > 1.0f) {
            value = 1.0f;
        } else if (value < -1.0f) {
            value = -1.0f;
        }
        left[i] = value;
        right[i] = value;
        g_audio.source_phase += g_audio.source_step;
        while (g_audio.source_phase >= 0x10000u) {
            g_audio.source_phase -= 0x10000u;
            g_audio.source_a = g_audio.source_b;
            g_audio.source_b = dcs_board_next_sample(g_audio.board);
        }
    }
}

/* What the audio thread is doing, for the hang watchdog (main.c). */
const char* volatile x360_audio_thread_phase = "not started";

static void* audio_thread(void* unused) {
    (void)unused;
    xsdk_thread_move(AUDIO_HARDWARE_THREAD);
    while (!g_audio.stopping) {
        float* frame = NULL;
        x360_audio_thread_phase = "waiting for the next audio frame";
        const NTSTATUS status = xsdk_audio_next_frame(NEXT_FRAME_TIMEOUT_MS, &frame);
        if (status == STATUS_IO_TIMEOUT) {
            continue;
        }
        if (!NT_SUCCESS(status) || frame == NULL) {
            break;
        }
        /* Six channels, a channel after another; all six each time, as slots are reused (xsdk/audio.h). */
        memset(frame, 0, sizeof(float) * XSDK_AUDIO_FRAME_FLOATS);
        x360_audio_thread_phase = "waiting for the sound board lock";
        pthread_mutex_lock(&g_audio.lock);
        x360_audio_thread_phase = "running the sound board (lock held)";
        fill_block(frame + XSDK_AUDIO_FRONT_LEFT * XSDK_AUDIO_FRAME_SAMPLES,
            frame + XSDK_AUDIO_FRONT_RIGHT * XSDK_AUDIO_FRAME_SAMPLES);
        pthread_mutex_unlock(&g_audio.lock);
        x360_audio_thread_phase = "queueing an audio frame";
        xsdk_audio_queue_frame();
    }
    x360_audio_thread_phase = "stopped";
    return NULL;
}

int portable_audio_init(const char* dcs_rom_zip) {
    char error[256];
    NTSTATUS status;

    portable_audio_shutdown();
    g_audio.board = dcs_board_create(dcs_rom_zip, error, sizeof error);
    if (g_audio.board == NULL) {
        xsdk_log_write("audio: DCS board startup failed: %s", error);
        return -1;
    }
    status = xsdk_audio_open(0);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("audio: xsdk_audio_open failed: 0x%08X", (unsigned)status);
        dcs_board_destroy(g_audio.board);
        g_audio.board = NULL;
        return -1;
    }
    g_audio.open = 1;
    g_audio.source_step = (uint32_t)(((uint64_t)DCS_BOARD_SAMPLE_RATE << 16) / XSDK_AUDIO_RATE_HZ);
    g_audio.source_phase = 0;
    g_audio.primed = 0;
    g_audio.stopping = 0;
    if (pthread_create(&g_audio.thread, NULL, audio_thread, NULL) != 0) {
        xsdk_log_write("audio: could not start the audio thread");
        portable_audio_shutdown();
        return -1;
    }
    g_audio.thread_running = 1;
    xsdk_log_write("audio: DCS board (ADSP-2105) at %d Hz, out at %d Hz", DCS_BOARD_SAMPLE_RATE, XSDK_AUDIO_RATE_HZ);
    return 0;
}

void portable_audio_shutdown(void) {
    g_audio.stopping = 1;
    if (g_audio.open) {
        xsdk_audio_close(); /* wakes the thread in xsdk_audio_next_frame */
        g_audio.open = 0;
    }
    if (g_audio.thread_running) {
        pthread_join(g_audio.thread, NULL);
        g_audio.thread_running = 0;
    }
    pthread_mutex_lock(&g_audio.lock);
    if (g_audio.board != NULL) {
        dcs_board_destroy(g_audio.board);
        g_audio.board = NULL;
    }
    pthread_mutex_unlock(&g_audio.lock);
}

void portable_audio_send_command(int sound_code) {
    const char* const phase = crusn_game_thread_phase;
    crusn_game_thread_phase = "waiting for the sound board lock (a sound command)";
    pthread_mutex_lock(&g_audio.lock);
    crusn_game_thread_phase = "sending a sound command to the sound board";
    if (g_audio.board != NULL) {
        dcs_board_send_command(g_audio.board, (uint16_t)sound_code);
    }
    pthread_mutex_unlock(&g_audio.lock);
    crusn_game_thread_phase = phase;
}

void x360_audio_set_gain(float gain) {
    pthread_mutex_lock(&g_audio.lock);
    g_audio.gain = gain < 0.0f ? 0.0f : gain > 1.0f ? 1.0f : gain;
    pthread_mutex_unlock(&g_audio.lock);
}

uint32_t x360_audio_silent_frames(void) {
    XsdkAudioStats stats = { 0 };
    if (!g_audio.open) {
        return 0;
    }
    xsdk_audio_stats(&stats);
    return stats.silent;
}
