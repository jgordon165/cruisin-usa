/* Cruis'n USA on the Xbox 360: the translated game (src/game) on the portable machine (src/portable), with this
 * frontend as its host (docs/xbox360.md). It is src/platform/sdl_main.c's loop on xsdk instead of SDL:
 *
 *   the board's 57 Hz interrupt (INT0) driven by the clock, MAINLOOP when the game has a frame ready, the frame
 *   shown at the next vblank (video_xenos.c); the DCS sound board on its own core (audio_xenos.c); controller 1 as
 *   the cabinet's controls (input_xenos.c, pad_map.c); Back (or Back + Start) for the menu, and from it QUIT TO
 *   DASHBOARD.
 *
 * Files are beside default.xex, in game:\ (the folder it was started from, and the current directory):
 *   roms/crusnusa.zip   your 4.5 ROM set (the desktop's path)
 *   save/cmos.bin       the cabinet's CMOS: adjustments, audits, high scores
 *   save/xbox360.bin    the menu's settings
 *   dashboard.txt       optional: the .xex QUIT TO DASHBOARD starts; without it, the default dashboard
 *   default.log         the log (xsdk_log_write, stdout and stderr) */
#include "x360.h"
#include "gpu_quads.h"
#include "video_xenos.h"

#include "../../portable/audio.h"
#include "../../portable/dcs_board.h"
#include "../../portable/display_list.h"
#include "../../portable/input.h"
#include "../../portable/machine.h"
#include "../../portable/rom.h"
#include "../../portable/trace.h"
#include "../../game/cmos.h"
#include "../../game/cusa.h"
#include "../../game/globals.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/thread.h"
#include "xsdk/xam.h"

#ifndef CRUSN_X360_VERSION
#define CRUSN_X360_VERSION "dev"
#endif

extern void MAINLOOP(void);

enum {
    MAIN_HARDWARE_THREAD = 0,
    LOG_INTERVAL_US = 2000000,
    /* The audits change every second of play; a save cut short loses no more than this of them. */
    /* How long the "Back: menu" hint shows once the game runs. */
    HINT_US = 20000000,
    CMOS_SAVE_INTERVAL_US = 30000000,
    /* The CMOS writer's (cmos_writer): off the game's (MAIN_HARDWARE_THREAD) and the sound board's (audio_xenos.c). */
    SAVE_HARDWARE_THREAD = 2,
    /* The hang watchdog's (hang_watchdog), and how long the game's loop may stop before it reports. */
    WATCHDOG_HARDWARE_THREAD = 3,
    WATCHDOG_REPORT_AFTER_MS = 3000,
    WATCHDOG_REPORT_EVERY_MS = 10000,
    WATCHDOG_REPORTS = 5,
    /* A stall (the Guide, a slow frame) runs at most this many interrupts at once, rather than seconds of them. */
    MAX_CATCH_UP_TICKS = TIKS_PER_SECOND / 4,
    MENU_REPEAT_DELAY_US = 350000,
    MENU_REPEAT_US = 90000,
};

static const uint32_t WHITE = 0xFFEBEBEB, GOLD = 0xFFFFC846, GREY = 0xFF9A9AA0, BLACK = 0xFF000000;
static const uint32_t MENU_BACKGROUND = 0xFF10121A;
static const char* const SAVE_DIR = "save";
static const char* const SETTINGS_PATH = "save/xbox360.bin";
static const char* const CMOS_PATH = "save/cmos.bin";

static x360_settings g_settings = {
    .muted = 0, .volume = 100, .sharp = 0, .aspect = 0, .widescreen = 0, .free_play = 1,
    .steer_smooth = 1, .steer_invert = 0, .deadzone = 15, .skip_boot = 1, .software = 0,
};

static struct {
    crusn_machine machine;
    uint32_t display_width, display_height;
    u32* pixels;          /* the decoded screen, render width x 400 */
    int widescreen;       /* as the machine was started: the setting applies from the next start */
    int audio;
    int quit;
    char status[160];
    uint64_t hint_until_us; /* the "Back: menu" hint shown over the game until then (run) */
    u32* cmos_saved;      /* what save/cmos.bin holds */
    uint64_t cmos_checked_us;
} g;

static struct {
    uint64_t frames, presents, mainloop_us, int0_us, decode_us, present_us, ticks, dropped_ticks, held_ticks;
    uint64_t since_us;
} g_perf;

const x360_settings* x360_settings_get(void) {
    return &g_settings;
}

static uint64_t now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}

static void sleep_ms(long ms) {
    const struct timespec t = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&t, NULL);
}

static int file_exists(const char* path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

/* --- Saves -------------------------------------------------------------------------------------------------- */

static size_t load_bytes(const char* path, uint8_t* data, size_t size) {
    FILE* file = fopen(path, "rb");
    size_t got;
    if (!file) {
        return 0;
    }
    got = fread(data, 1, size, file);
    fclose(file);
    return got;
}

/* Written beside, then moved over the old file, which is kept as .bak until then: Xbox Home ends the title without
   warning (xsdk docs/GUIDE.md, "A title's life"), and a file being written is lost with it. An open file can't be
   renamed or removed (docs/PITFALLS.md), so each is closed first. As the Daytona USA port saves. */
static int write_file(const char* path, const uint8_t* data, size_t size) {
    FILE* file = fopen(path, "wb");
    int ok;
    if (!file) {
        return 0;
    }
    ok = fwrite(data, 1, size, file) == size;
    ok = fflush(file) == 0 && ok;
    ok = fclose(file) == 0 && ok;
    return ok;
}

/* Written beside, then renamed over the old file, which is kept as .bak until then, so a save cut short (the
 * console turned off, Xbox Home) leaves one whole copy. A USB stick's FAT32 driver can't rename: the console's first
 * log had the .tmp written and then not found by the rename (0xC0000034, xsdk's rename has only been tried on the hard
 * drive). There the file is written in place instead, after the old copy went to .bak where it could, and from then
 * on straight away. */
static int save_bytes(const char* path, const uint8_t* data, size_t size) {
    static int renames_work = 1; /* until one fails: then in place, without xsdk logging each failed rename */
    char temporary[96], backup[96];
    snprintf(temporary, sizeof temporary, "%s.tmp", path);
    snprintf(backup, sizeof backup, "%s.bak", path);
    if (renames_work && write_file(temporary, data, size)) {
        int moved_old = 1;
        if (file_exists(path)) {
            remove(backup);
            moved_old = rename(path, backup) == 0;
        }
        if (moved_old && rename(temporary, path) == 0) {
            return 1;
        }
        remove(temporary);
        renames_work = 0;
        xsdk_log_write("save: this drive can't rename, so saves are written in place");
    }
    return write_file(path, data, size);
}

static void load_settings(void) {
    uint8_t bytes[sizeof(x360_settings)];
    size_t got = load_bytes(SETTINGS_PATH, bytes, sizeof bytes);
    char backup[64];
    if (got == 0) {
        snprintf(backup, sizeof backup, "%s.bak", SETTINGS_PATH);
        got = load_bytes(backup, bytes, sizeof bytes);
    }
    memcpy(&g_settings, bytes, got); /* a shorter file, from an older build: the rest keep their defaults */
    if (g_settings.volume > 100) g_settings.volume = 100;
    if (g_settings.deadzone > 50) g_settings.deadzone = 50;
    g_settings.muted = g_settings.muted != 0;
    g_settings.sharp = g_settings.sharp != 0;
    g_settings.aspect = g_settings.aspect != 0;
    g_settings.widescreen = g_settings.widescreen != 0;
    g_settings.free_play = g_settings.free_play != 0;
    g_settings.steer_smooth = g_settings.steer_smooth != 0;
    g_settings.steer_invert = g_settings.steer_invert != 0;
    g_settings.skip_boot = g_settings.skip_boot != 0;
    g_settings.software = g_settings.software != 0;
}

/* save/cmos.bin is written on a thread of its own: a write to a USB stick, in place (save_bytes), took over a frame and
 * the game's thread stalled for it every save, a dropped frame every few seconds of a race (the audits change every
 * second). The game's thread copies the words (cmos_bytes) and hands them over; a newer copy replaces one not yet
 * written. Settings saves and the last save wait for it first, so save_bytes never runs on two threads at once. */
static struct {
    pthread_mutex_t lock;
    pthread_cond_t changed;
    pthread_t thread;
    uint8_t* pending; /* the next copy to write, or NULL */
    int writing, quit, started;
} g_saver = { .lock = PTHREAD_MUTEX_INITIALIZER, .changed = PTHREAD_COND_INITIALIZER };

static void* cmos_writer(void* unused) {
    (void)unused;
    xsdk_thread_move(SAVE_HARDWARE_THREAD);
    pthread_mutex_lock(&g_saver.lock);
    for (;;) {
        while (!g_saver.pending && !g_saver.quit) {
            pthread_cond_wait(&g_saver.changed, &g_saver.lock);
        }
        if (!g_saver.pending) {
            break;
        }
        uint8_t* const bytes = g_saver.pending;
        g_saver.pending = NULL;
        g_saver.writing = 1;
        pthread_mutex_unlock(&g_saver.lock);
        if (!save_bytes(CMOS_PATH, bytes, CRUSN_CMOS_WORDS * 4u)) {
            xsdk_log_write("save: could not write %s", CMOS_PATH);
        }
        free(bytes);
        pthread_mutex_lock(&g_saver.lock);
        g_saver.writing = 0;
        pthread_cond_broadcast(&g_saver.changed);
    }
    pthread_mutex_unlock(&g_saver.lock);
    return NULL;
}

/* Until the CMOS writer has written what it was given. */
static void wait_for_cmos_writer(void) {
    pthread_mutex_lock(&g_saver.lock);
    while (g_saver.started && (g_saver.pending || g_saver.writing)) {
        pthread_cond_wait(&g_saver.changed, &g_saver.lock);
    }
    pthread_mutex_unlock(&g_saver.lock);
}

static void save_settings(void) {
    wait_for_cmos_writer();
    if (!save_bytes(SETTINGS_PATH, (const uint8_t*)&g_settings, sizeof g_settings)) {
        snprintf(g.status, sizeof g.status, "Could not save the settings in save/.");
    }
}

/* CMOS words as little-endian bytes, so the file means the same on any host. */
static int load_cmos(u32* words) {
    const size_t bytes_size = CRUSN_CMOS_WORDS * 4u;
    uint8_t* bytes = malloc(bytes_size);
    char backup[64];
    size_t got;
    if (!bytes) {
        return 0;
    }
    got = load_bytes(CMOS_PATH, bytes, bytes_size);
    if (got != bytes_size) {
        snprintf(backup, sizeof backup, "%s.bak", CMOS_PATH);
        got = load_bytes(backup, bytes, bytes_size);
    }
    if (got == bytes_size) {
        for (size_t i = 0; i < CRUSN_CMOS_WORDS; ++i) {
            words[i] = (u32)bytes[4 * i] | (u32)bytes[4 * i + 1] << 8 | (u32)bytes[4 * i + 2] << 16 |
                (u32)bytes[4 * i + 3] << 24;
        }
    }
    free(bytes);
    return got == bytes_size;
}

static void save_cmos_if_changed(int force) {
    const size_t size = CRUSN_CMOS_WORDS * sizeof(u32);
    uint8_t* bytes;
    if (!g.machine.cmos_words || !g.cmos_saved) {
        return;
    }
    if (!force && now_us() - g.cmos_checked_us < CMOS_SAVE_INTERVAL_US) {
        return;
    }
    g.cmos_checked_us = now_us();
    if (memcmp(g.cmos_saved, g.machine.cmos_words, size) == 0) {
        return;
    }
    bytes = malloc(CRUSN_CMOS_WORDS * 4u);
    if (!bytes) {
        return;
    }
    for (size_t i = 0; i < CRUSN_CMOS_WORDS; ++i) {
        const u32 w = g.machine.cmos_words[i];
        bytes[4 * i] = (uint8_t)w;
        bytes[4 * i + 1] = (uint8_t)(w >> 8);
        bytes[4 * i + 2] = (uint8_t)(w >> 16);
        bytes[4 * i + 3] = (uint8_t)(w >> 24);
    }
    memcpy(g.cmos_saved, g.machine.cmos_words, size);
    pthread_mutex_lock(&g_saver.lock);
    if (!g_saver.started) {
        g_saver.started = pthread_create(&g_saver.thread, NULL, cmos_writer, NULL) == 0;
    }
    if (g_saver.started) {
        free(g_saver.pending);
        g_saver.pending = bytes;
        pthread_cond_broadcast(&g_saver.changed);
        bytes = NULL;
    }
    pthread_mutex_unlock(&g_saver.lock);
    if (bytes) {
        /* No thread: written here, as before. */
        if (!save_bytes(CMOS_PATH, bytes, CRUSN_CMOS_WORDS * 4u)) {
            xsdk_log_write("save: could not write %s", CMOS_PATH);
        }
        free(bytes);
    }
    if (force) {
        wait_for_cmos_writer();
    }
}

/* The last save written, and the writer gone. */
static void stop_cmos_writer(void) {
    pthread_mutex_lock(&g_saver.lock);
    const int started = g_saver.started;
    g_saver.quit = 1;
    pthread_cond_broadcast(&g_saver.changed);
    pthread_mutex_unlock(&g_saver.lock);
    if (started) {
        pthread_join(g_saver.thread, NULL);
        g_saver.started = 0;
    }
}

/* --- Host services the game calls (src/portable/machine.h) --------------------------------------------------- */

static float screen_aspect(void) {
    const int width = crusn_render_width(&g.machine);
    if (g_settings.aspect || g.widescreen) {
        return (float)width / (float)CRUSN_SCREEN_HEIGHT; /* square pixels; widescreen is 16:9 near enough */
    }
    return 4.0f / 3.0f; /* the arcade's monitor */
}

static u32 colorram_argb(u32 value) {
    u32 rgb555;
    if ((value & 0xFFFF0000u) != 0u) {
        return value | 0xFF000000u; /* a direct colour, as the decoder shows it */
    }
    if ((value & 0xFFFFu) >= g.machine.colorram_word_count) {
        return 0xFF000000u;
    }
    rgb555 = g.machine.colorram_words[value & 0xFFFFu] & 0x7FFFu;
    return 0xFF000000u | (((rgb555 >> 10) & 0x1Fu) << 19 | ((rgb555 >> 12) & 0x7u) << 16) |
        (((rgb555 >> 5) & 0x1Fu) << 11 | ((rgb555 >> 7) & 0x7u) << 8) | ((rgb555 & 0x1Fu) << 3 | (rgb555 >> 2 & 0x7u));
}

/* The pixels the game wrote outside quads, over the GPU's frame: alpha 0 where it wrote none. */
static void draw_overlay(const crusn_dl_page* page) {
    const int width = crusn_render_width(&g.machine);
    const size_t pixels = (size_t)width * CRUSN_SCREEN_HEIGHT;
    for (size_t i = 0; i < pixels; ++i) {
        g.pixels[i] = page->overlay_written[i] ? colorram_argb(page->overlay[i]) : 0u;
    }
    x360_video_overlay(g.pixels, (uint32_t)width, CRUSN_SCREEN_HEIGHT, (uint32_t)width, screen_aspect());
}

static void draw_game_screen(void) {
    const int width = crusn_render_width(&g.machine);
    const uint64_t start = now_us();
    if (crusn_display_list_active()) {
        const crusn_dl_page* page = crusn_display_list_page(g.machine.display_page_index);
        /* At the board's size, then scaled up (video_xenos.h): drawn at the display's, the slivers between
           neighbouring quads showed as seams. */
        const bool kept = x360_video_native_begin((uint32_t)width, CRUSN_SCREEN_HEIGHT);
        x360_gpu_draw(&g.machine, page, (uint32_t)width, CRUSN_SCREEN_HEIGHT, (float)width / CRUSN_SCREEN_HEIGHT,
            page->unerased && kept);
        x360_video_native_end(!g_settings.sharp, screen_aspect());
        if (page->overlay_pixels) {
            draw_overlay(page);
        }
    } else {
        crusn_machine_decode_screen_argb8888(&g.machine, g.pixels, (size_t)width * sizeof(u32));
        x360_video_screen(g.pixels, (uint32_t)width, CRUSN_SCREEN_HEIGHT, (uint32_t)width, !g_settings.sharp,
            screen_aspect());
    }
    g_perf.decode_us += now_us() - start;
}

/* The GPU renderer on (the display list, gpu_quads.c) or the CPU's; back to the CPU's if the GPU's can't open. */
static void apply_renderer(void) {
    if (!g_settings.software && (x360_gpu_is_open() || x360_gpu_open())) {
        if (!crusn_display_list_active()) {
            if (crusn_display_list_enable(1, crusn_render_width(&g.machine)) != 0) {
                snprintf(g.status, sizeof g.status, "The GPU renderer is out of memory: using the CPU's.");
                return;
            }
            x360_gpu_reset_textures();
        }
        return;
    }
    if (!g_settings.software) {
        snprintf(g.status, sizeof g.status, "The GPU renderer could not start (see the log): using the CPU's.");
    }
    crusn_display_list_enable(0, 0);
}

/* After each MAINLOOP, as on the desktop: the game's frame goes to the display. The interrupt clock paces the game
   (57 Hz); with a front buffer per frame in flight (video_xenos.h) this rarely waits for the display. */
void crusn_yield_display_interrupt(void) {
    uint64_t start = now_us();
    if (!x360_video_begin()) {
        return;
    }
    g_perf.present_us += now_us() - start;
    draw_game_screen();
    if (!x360_input_connected()) {
        x360_video_text(40, 660, 1, GOLD, "Connect controller 1 to continue.");
    } else if (now_us() < g.hint_until_us) {
        x360_video_text(40, 660, 1, GOLD, "Back: menu, settings and quit to dashboard");
    }
    x360_video_end(BLACK);
    g_perf.presents++;
}

int crusn_should_skip_boot_screen(void) {
    return g_settings.skip_boot;
}

void crusn_measure_attract_start(void) {
}

int crusn_measure_attract_end(void) {
    return 0;
}

/* --- The menu (Back, or Back + Start) ----------------------------------------------------------------------- */

enum { ITEM_RESUME, ITEM_RENDERER, ITEM_SOUND, ITEM_VOLUME, ITEM_PICTURE, ITEM_ASPECT, ITEM_WIDESCREEN,
       ITEM_STEERING, ITEM_INVERT, ITEM_DEADZONE, ITEM_BOOT, ITEM_QUIT, ITEM_COUNT };

static void apply_settings(void) {
    x360_audio_set_gain(g_settings.muted ? 0.0f : (float)g_settings.volume / 100.0f);
}

static void menu_change(int item, int direction) {
    switch (item) {
    case ITEM_RENDERER:
        g_settings.software ^= 1;
        apply_renderer();
        break;
    case ITEM_SOUND: g_settings.muted ^= 1; break;
    case ITEM_VOLUME: {
        int volume = g_settings.volume + direction * 10;
        g_settings.volume = (uint8_t)(volume < 0 ? 0 : volume > 100 ? 100 : volume);
        break;
    }
    case ITEM_PICTURE: g_settings.sharp ^= 1; break;
    case ITEM_ASPECT: g_settings.aspect ^= 1; break;
    case ITEM_WIDESCREEN: g_settings.widescreen ^= 1; break;
    case ITEM_STEERING: g_settings.steer_smooth ^= 1; break;
    case ITEM_INVERT: g_settings.steer_invert ^= 1; break;
    case ITEM_DEADZONE: {
        int deadzone = g_settings.deadzone + direction * 5;
        g_settings.deadzone = (uint8_t)(deadzone < 0 ? 0 : deadzone > 50 ? 50 : deadzone);
        break;
    }
    case ITEM_BOOT: g_settings.skip_boot ^= 1; break;
    default: break;
    }
    apply_settings();
}

static void draw_menu(int selection, int confirm_quit) {
    char lines[ITEM_COUNT][64];
    const int left = 330;
    snprintf(lines[ITEM_RESUME], 64, "RESUME");
    snprintf(lines[ITEM_RENDERER], 64, "RENDERER: %s", crusn_display_list_active() ? "GPU" : "CPU");
    snprintf(lines[ITEM_SOUND], 64, "SOUND: %s", g_settings.muted ? "OFF" : "ON");
    snprintf(lines[ITEM_VOLUME], 64, "VOLUME: %d%%", g_settings.volume);
    snprintf(lines[ITEM_PICTURE], 64, "PICTURE: %s", g_settings.sharp ? "SHARP" : "SMOOTH");
    snprintf(lines[ITEM_ASPECT], 64, "SHAPE: %s", g_settings.aspect ? "SQUARE PIXELS" : "ARCADE 4:3");
    snprintf(lines[ITEM_WIDESCREEN], 64, "WIDESCREEN: %s%s", g_settings.widescreen ? "ON" : "OFF",
        g_settings.widescreen != g.widescreen ? " (NEXT START)" : "");
    snprintf(lines[ITEM_STEERING], 64, "STEERING: %s", g_settings.steer_smooth ? "SMOOTH" : "DIRECT");
    snprintf(lines[ITEM_INVERT], 64, "STEERING INVERTED: %s", g_settings.steer_invert ? "YES" : "NO");
    snprintf(lines[ITEM_DEADZONE], 64, "STICK DEAD ZONE: %d%%", g_settings.deadzone);
    snprintf(lines[ITEM_BOOT], 64, "BOOT SCREENS: %s (NEXT START)", g_settings.skip_boot ? "SKIP" : "SHOW");
    snprintf(lines[ITEM_QUIT], 64, "%s", confirm_quit ? "QUIT: PRESS A AGAIN (SAVES FIRST)" : "QUIT TO DASHBOARD");

    x360_video_text(left, 70, 3, GOLD, "CRUIS'N USA");
    x360_video_text(left, 112, 1, GREY, "Xbox 360 " CRUSN_X360_VERSION);
    for (int i = 0; i < ITEM_COUNT; ++i) {
        char line[72];
        snprintf(line, sizeof line, "%s%.63s", i == selection ? "> " : "  ", lines[i]);
        x360_video_text(left, 146 + i * 30, 2, i == selection ? GOLD : WHITE, line);
    }
    x360_video_text(left, 626, 1, WHITE, g.status);
    x360_video_text(left, 656, 1, GREY, "D-pad: choose   left/right or A: change   B, Back or Start: back to the game");
}

/* Runs the menu until it is closed; the game and its interrupt clock wait. */
static void run_menu(void) {
    int selection = ITEM_RESUME, confirm_quit = 0;
    uint16_t held = X360_BACK | X360_START; /* what opened it (Back, or Back + Start), until released */
    uint64_t repeat_at = 0;
    x360_input_set_paused(1);
    for (;;) {
        x360_pad pad;
        uint16_t pressed;
        const uint64_t now = now_us();
        x360_input_read_pad(&pad);
        pressed = (uint16_t)(pad.buttons & ~held);
        if ((pad.buttons & (X360_DPAD_UP | X360_DPAD_DOWN | X360_DPAD_LEFT | X360_DPAD_RIGHT)) && now >= repeat_at &&
            repeat_at != 0) {
            pressed |= pad.buttons & (X360_DPAD_UP | X360_DPAD_DOWN | X360_DPAD_LEFT | X360_DPAD_RIGHT);
            repeat_at = now + MENU_REPEAT_US;
        } else if (pressed & (X360_DPAD_UP | X360_DPAD_DOWN | X360_DPAD_LEFT | X360_DPAD_RIGHT)) {
            repeat_at = now + MENU_REPEAT_DELAY_US;
        }
        held = pad.buttons;
        if (pressed & ~X360_A) confirm_quit = 0; /* a quit asks for A twice in a row */
        if (pressed & X360_DPAD_UP) selection = (selection + ITEM_COUNT - 1) % ITEM_COUNT;
        if (pressed & X360_DPAD_DOWN) selection = (selection + 1) % ITEM_COUNT;
        if (pressed & X360_DPAD_LEFT) menu_change(selection, -1);
        if (pressed & X360_DPAD_RIGHT) menu_change(selection, 1);
        if (pressed & X360_A) {
            if (selection == ITEM_RESUME) break;
            if (selection == ITEM_QUIT) {
                if (confirm_quit) {
                    g.quit = 1;
                    break;
                }
                confirm_quit = 1;
            } else {
                menu_change(selection, 1);
            }
        }
        if (pressed & (X360_B | X360_BACK | X360_START)) break;

        if (x360_video_begin()) {
            draw_menu(selection, confirm_quit);
            x360_video_end(MENU_BACKGROUND);
        } else {
            sleep_ms(16);
        }
    }
    save_settings();
    save_cmos_if_changed(1);
    x360_input_set_paused(0);
}

/* --- Start ------------------------------------------------------------------------------------------------- */

/* Shows why the game can't start until A is pressed (try again) or Back + Start (quit); 1 to try again. */
static int wait_for_rom(const char* problem) {
    uint16_t held = 0xffff;
    xsdk_log_write("start: %s", problem);
    for (;;) {
        x360_pad pad;
        uint16_t pressed;
        x360_input_read_pad(&pad);
        pressed = (uint16_t)(pad.buttons & ~held);
        held = pad.buttons;
        if ((pad.buttons & (X360_BACK | X360_START)) == (X360_BACK | X360_START)) return 0;
        if (pressed & X360_A) return 1;
        if (x360_video_begin()) {
            x360_video_text(120, 220, 3, GOLD, "CRUIS'N USA");
            x360_video_text(120, 290, 2, WHITE, problem);
            x360_video_text(120, 340, 1, WHITE, "Put your MAME ROM set, version 4.5, at roms/crusnusa.zip beside default.xex.");
            x360_video_text(120, 366, 1, WHITE, "The game ROMs and the DCS sound ROMs are checked by name, size and CRC.");
            x360_video_text(120, 440, 2, GREY, "A: try again      Back + Start: quit");
            x360_video_end(MENU_BACKGROUND);
        } else {
            sleep_ms(16);
        }
    }
}

static int start_game(void) {
    char error[256];
    int sound_roms;
    for (;;) {
        if (!file_exists(PORTABLE_ROM_PATH)) {
            if (!wait_for_rom("No roms/crusnusa.zip found.")) return -1;
            continue;
        }
        if (portable_rom_load(PORTABLE_ROM_PATH, NULL, 0) != 0) {
            if (!wait_for_rom("roms/crusnusa.zip is not the 4.5 set.")) return -1;
            continue;
        }
        break;
    }
    sound_roms = dcs_board_validate_roms(PORTABLE_ROM_PATH, error, sizeof error) == 0;
    if (!sound_roms) {
        xsdk_log_write("start: no sound: %s", error);
        snprintf(g.status, sizeof g.status, "No sound: %.140s", error);
    }

    g.widescreen = g_settings.widescreen;
    crusn_set_widescreen(g.widescreen);
    if (crusn_machine_init(&g.machine) != 0) {
        xsdk_log_write("start: crusn_machine_init failed");
        return -1;
    }
    g.pixels = calloc((size_t)crusn_render_width(&g.machine) * CRUSN_SCREEN_HEIGHT, sizeof(u32));
    g.cmos_saved = calloc(CRUSN_CMOS_WORDS, sizeof(u32));
    if (!g.pixels || !g.cmos_saved) {
        xsdk_log_write("start: out of memory");
        return -1;
    }
    /* The cabinet's battery-backed CMOS, before the boot code checks it (its checksums, else the factory settings). */
    mkdir(SAVE_DIR, 0777);
    if (load_cmos(g.machine.cmos_words)) {
        memcpy(g.cmos_saved, g.machine.cmos_words, CRUSN_CMOS_WORDS * sizeof(u32));
        xsdk_log_write("start: CMOS from %s", CMOS_PATH);
    }
    if (sound_roms) {
        g.audio = portable_audio_init(PORTABLE_ROM_PATH) == 0;
        if (!g.audio) snprintf(g.status, sizeof g.status, "No sound: the audio could not be started (see the log).");
    }
    apply_settings();
    apply_renderer();

    _c_int00();
    /* Free play, always: the port hasn't translated the coin routines (COIN1, SERV_COIN are UNIMPL), so the pad has
       no coin door (pad_map.h) and a cabinet set to coins could never start. */
    ADJUSTMENT_WRITE(ADJ_FREE_PLAY, 1);
    x360_input_reset();
    x360_input_set_paused(0);
    xsdk_log_write("start: running, %s, %dx%d, %s renderer", g.widescreen ? "widescreen" : "original",
        crusn_render_width(&g.machine), CRUSN_SCREEN_HEIGHT, crusn_display_list_active() ? "GPU" : "CPU");
    return 0;
}

/* --- The loop ---------------------------------------------------------------------------------------------- */

static void log_perf(uint64_t now) {
    const double seconds = (double)(now - g_perf.since_us) / 1e6;
    const double frames = g_perf.frames ? (double)g_perf.frames : 1.0;
    xsdk_log_write("perf: %.1f game frames/s, %.1f shown/s, %.1f ticks/s (%llu dropped, %llu held for a slow frame); "
                   "ms per game frame: MAINLOOP %.2f, INT0 %.2f, screen %.2f, display wait %.2f; silent audio frames %u",
        (double)g_perf.frames / seconds, (double)g_perf.presents / seconds, (double)g_perf.ticks / seconds,
        (unsigned long long)g_perf.dropped_ticks, (unsigned long long)g_perf.held_ticks, (double)g_perf.mainloop_us / 1000.0 / frames,
        (double)g_perf.int0_us / 1000.0 / frames, (double)g_perf.decode_us / 1000.0 / frames,
        (double)g_perf.present_us / 1000.0 / frames, (unsigned)x360_audio_silent_frames());
    if (crusn_display_list_active()) {
        x360_gpu_stats gpu;
        uint32_t listed, dropped, overlay;
        x360_gpu_take_stats(&gpu);
        crusn_display_list_take_stats(&listed, &dropped, &overlay);
        xsdk_log_write("gpu: %.0f quads a shown frame, %.2f ms CPU each; %u quads listed, %u dropped; %u overlay "
                       "pixels; %u texel rows copied (%u found by the check); %u palette uploads",
            gpu.frames ? (double)gpu.quads / gpu.frames : 0.0,
            gpu.frames ? (double)gpu.build_us / 1000.0 / gpu.frames : 0.0, (unsigned)listed, (unsigned)dropped,
            (unsigned)overlay, (unsigned)gpu.texel_rows, (unsigned)gpu.check_differences,
            (unsigned)gpu.palette_uploads);
    }
    memset(&g_perf, 0, sizeof g_perf);
    g_perf.since_us = now;
}

/* The game's loop, counted each time round, for the hang watchdog. */
static volatile uint32_t g_loop_progress;

/* When the game's thread stops (a freeze with nothing in the log), what it and the audio thread were doing and the
 * last translated functions the game entered (crusn_breadcrumbs, trace.h): the breadcrumb count still rising is a
 * loop in the game, not rising a wait. xsdk can't read another thread's registers, so this is the trail instead. */
static void* hang_watchdog(void* unused) {
    (void)unused;
    xsdk_thread_move(WATCHDOG_HARDWARE_THREAD);
    uint32_t seen = g_loop_progress, reports = 0;
    uint64_t still_since = now_us(), reported_at = 0;
    while (!g.quit) {
        sleep_ms(250);
        const uint32_t progress = g_loop_progress;
        const uint64_t now = now_us();
        if (progress != seen || crusn_game_thread_phase == NULL ||
            strcmp((const char*)crusn_game_thread_phase, "in the menu") == 0) {
            seen = progress;
            still_since = now;
            reports = 0;
            continue;
        }
        const uint64_t still_ms = (now - still_since) / 1000u;
        if (still_ms < WATCHDOG_REPORT_AFTER_MS || reports >= WATCHDOG_REPORTS ||
            (reports && (now - reported_at) / 1000u < WATCHDOG_REPORT_EVERY_MS)) {
            continue;
        }
        reports++;
        reported_at = now;
        const uint32_t next = crusn_breadcrumb_next;
        xsdk_log_write("hang: the game's loop has not moved for %u ms; game thread: %s; audio thread: %s; "
                       "%u game functions entered so far", (unsigned)still_ms, (const char*)crusn_game_thread_phase,
            (const char*)x360_audio_thread_phase, (unsigned)next);
        char line[512];
        size_t used = 0;
        line[0] = '\0';
        for (uint32_t i = next >= CRUSN_BREADCRUMB_COUNT ? next - CRUSN_BREADCRUMB_COUNT : 0; i < next; ++i) {
            const char* const name = crusn_breadcrumbs[i % CRUSN_BREADCRUMB_COUNT];
            const int wrote = snprintf(line + used, sizeof line - used, "%s%s", used ? " " : "", name ? name : "?");
            if (wrote < 0 || (size_t)wrote >= sizeof line - used) {
                xsdk_log_write("hang: last functions: %s", line);
                used = 0;
                line[0] = '\0';
                snprintf(line, sizeof line, "%s", name ? name : "?");
                used = strlen(line);
            } else {
                used += (size_t)wrote;
            }
        }
        if (used) {
            xsdk_log_write("hang: last functions: %s", line);
        }
    }
    return NULL;
}

static void run(void) {
    uint64_t previous = now_us();
    uint64_t accumulator = 0; /* microseconds x TIKS_PER_SECOND: an INT0 per million */
    g_perf.since_us = previous;
    g.hint_until_us = previous + HINT_US;
    pthread_t watchdog;
    const int watching = pthread_create(&watchdog, NULL, hang_watchdog, NULL) == 0;
    while (!g.quit) {
        uint64_t now;
        g_loop_progress++;
        crusn_game_thread_phase = "reading input";
        port_handle_input();
        if (x360_input_take_menu()) {
            crusn_game_thread_phase = "in the menu";
            run_menu();
            previous = now_us();
            accumulator = 0;
            continue;
        }
        now = now_us();
        /* The Guide or one of XAM's dialogs over the title, or no controller: the game waits (xsdk docs/GUIDE.md,
           "Saves, the user and XAM's dialogs"). */
        if (xsdk_system_ui_open() || !x360_input_connected()) {
            previous = now;
            accumulator = 0;
            if (!x360_input_connected()) {
                crusn_yield_display_interrupt();
            } else {
                sleep_ms(16);
            }
            continue;
        }
        accumulator += (now - previous) * TIKS_PER_SECOND;
        previous = now;
        if (accumulator > (uint64_t)MAX_CATCH_UP_TICKS * 1000000u) {
            g_perf.dropped_ticks += accumulator / 1000000u - MAX_CATCH_UP_TICKS;
            accumulator = (uint64_t)MAX_CATCH_UP_TICKS * 1000000u;
        }
        if (accumulator >= 1000000u) {
            const uint64_t start = now_us();
            crusn_game_thread_phase = "INT0 (the game's interrupt)";
            while (accumulator >= 1000000u) {
                /* No interrupt past a frame that's due: the board's game time, its race clock (STOPWATCH and the
                   checkpoint timer count INT0s) and its cars (moved by NFRAMES a frame) then slow together when a
                   frame runs long, as on the board, rather than the clock running on while the cars wait. */
                if (INFRAMES >= FRAMRATE + 1 && CLEARRDY == 0) {
                    g_perf.held_ticks += accumulator / 1000000u;
                    accumulator %= 1000000u;
                    break;
                }
                INT0();
                accumulator -= 1000000u;
                g_perf.ticks++;
            }
            g_perf.int0_us += now_us() - start;
        }
        /* ZSORTWT raises CLEARRDY and the original MAINLOOP waits for INT0 to clear it before dispatching processes
           for another frame (sdl_main.c). */
        if (INFRAMES >= FRAMRATE + 1 && CLEARRDY == 0) {
            const uint64_t start = now_us();
            crusn_game_thread_phase = "MAINLOOP (the game's processes)";
            MAINLOOP();
            g_perf.mainloop_us += now_us() - start;
            g_perf.frames++;
            crusn_game_thread_phase = "drawing and presenting the frame";
            crusn_yield_display_interrupt();
        } else {
            crusn_game_thread_phase = "waiting for the next tick";
            sleep_ms(1);
        }
        crusn_game_thread_phase = "saving and logging";
        save_cmos_if_changed(0);
        if (now - g_perf.since_us >= LOG_INTERVAL_US) {
            log_perf(now);
        }
    }
    if (watching) {
        pthread_join(watchdog, NULL);
    }
}

static int read_dashboard(char* path, size_t size) {
    FILE* file = fopen("dashboard.txt", "rb");
    size_t length;
    if (!file) {
        return 0;
    }
    if (!fgets(path, (int)size, file)) {
        path[0] = '\0';
    }
    fclose(file);
    length = strlen(path);
    while (length > 0 && (path[length - 1] == '\n' || path[length - 1] == '\r' || path[length - 1] == ' ')) {
        path[--length] = '\0';
    }
    return length > 0;
}

int main(void) {
    char dashboard[512];
    xsdk_thread_move(MAIN_HARDWARE_THREAD);
    xsdk_log_write("crusn: Xbox 360 %s, built %s", CRUSN_X360_VERSION, __DATE__);
    mkdir(SAVE_DIR, 0777);
    load_settings();
    if (!x360_video_open(&g.display_width, &g.display_height)) {
        x360_video_close();
        return 1;
    }
    if (start_game() == 0) {
        run();
    }
    save_settings();
    save_cmos_if_changed(1);
    stop_cmos_writer();
    if (g.audio) {
        portable_audio_shutdown();
    }
    x360_gpu_close();
    x360_video_close();
    /* No machine shutdown: the title ends here, and the kernel takes its memory back. */
    if (read_dashboard(dashboard, sizeof dashboard)) {
        xsdk_log_write("crusn: back to %s", dashboard);
        xsdk_launch(dashboard, NULL, 0); /* returns only if it can't: then the default dashboard */
        xsdk_log_write("crusn: could not launch %s", dashboard);
    }
    return 0;
}
