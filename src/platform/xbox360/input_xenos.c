/* The cabinet's inputs from controller 1 (src/portable/input.h), through XamInputGetState and pad_map.c.
 * The wheel follows the desktop's model (src/portable/input.c) for anything key-like (the D-pad, and the stick
 * outside the race): a spring-loaded wheel pushed toward the end stop, one detent per press. In the race the
 * stick is the wheel's position, eased toward it when STEERING is SMOOTH. */
#include "x360.h"

#include "../../portable/input.h"
#include "../../game/sys.h"
#include "../../game/vunit.h"
#include "pad_map.h"

#include "xsdk/kernel.h"

extern int _MODE;

#define STEERING_HALF_RANGE 127.0f
#define STEERING_PRESS_RATE 0.04f
#define STEERING_RETURN_RATE 0.5f
#define STEERING_EASE_RATE 0.35f

int input_frame_counter = 0;

static x360_pad_state g_pad_state;
static x360_cabinet g_cabinet = { UINT32_MAX, UINT32_MAX, UINT32_MAX, 0, 0, 0, 0, 0, 128.0f, 0 };
static float g_steering = PORT_STEERING_CENTER;
static int g_steering_detent;
static int g_menu_request;
static int g_connected;
static int g_paused = 1;

void x360_input_reset(void) {
    x360_pad_init(&g_pad_state);
    g_cabinet = (x360_cabinet){ UINT32_MAX, UINT32_MAX, UINT32_MAX, 0, 0, 0, 0, 0, 128.0f, 0 };
    g_steering = PORT_STEERING_CENTER;
    g_steering_detent = 0;
    g_menu_request = 0;
}

int x360_input_read_pad(x360_pad* pad) {
    INPUT_STATE state = { 0 };
    *pad = (x360_pad){ 0, 0, 0, 0 };
    if (XamInputGetState(0, 0, &state) != ERROR_SUCCESS) {
        return 0;
    }
    pad->buttons = state.gamepad.buttons;
    pad->lx = state.gamepad.thumb_lx;
    pad->left_trigger = state.gamepad.left_trigger;
    pad->right_trigger = state.gamepad.right_trigger;
    return 1;
}

int x360_input_connected(void) {
    return g_connected;
}

int x360_input_take_menu(void) {
    const int menu = g_menu_request;
    g_menu_request = 0;
    return menu;
}

/* While the menu is open (or the game hasn't started) the cabinet sees nothing pressed. */
void x360_input_set_paused(int paused) {
    g_paused = paused;
    if (paused) {
        g_cabinet = (x360_cabinet){ UINT32_MAX, UINT32_MAX, UINT32_MAX, 0, 0, 0, 0, 0, 128.0f, 0 };
    } else {
        /* The menu read the pad itself: what is still held as it closes (its Back, B or Start) is no new press. */
        x360_pad pad;
        x360_input_read_pad(&pad);
        x360_pad_hold(&g_pad_state, pad.buttons);
        g_menu_request = 0;
    }
}

void port_handle_input(void) {
    x360_pad pad;
    const x360_settings* settings = x360_settings_get();
    const x360_pad_settings pad_settings = {
        (float)settings->deadzone / 100.0f, settings->steer_smooth != 0, settings->steer_invert != 0
    };
    x360_cabinet cabinet;
    g_connected = x360_input_read_pad(&pad);
    /* Mapped even while paused, so a button held across the menu (its own chord) is not taken as a new press. */
    cabinet = x360_pad_map(&g_pad_state, &pad_settings, &pad, (_MODE & MMODE) == MGAME);
    if (g_paused) {
        cabinet = (x360_cabinet){ UINT32_MAX, UINT32_MAX, UINT32_MAX, 0, 0, 0, 0, 0, 128.0f, 0 };
    } else {
        /* A pulled controller reads as all released (x360_input_read_pad), as a player stepping off the cabinet. */
        if (cabinet.menu) {
            g_menu_request = 1;
        }
        if (cabinet.detent != 0) {
            g_steering_detent = cabinet.detent;
        }
    }
    g_cabinet = cabinet;
    input_frame_counter++;
}

u32 port_get_dipswitches(void) {
    /* MAME's default cabinet, as the desktop: linking off, this cabinet the master (CMDP_MASTER is active low). */
    return DIP_COMMP << 16;
}

u32 port_get_commpal(void) {
    return 4;
}

u32 port_get_switch1(void) {
    return g_cabinet.switch1;
}

u32 port_get_switch2(void) {
    return g_cabinet.switch2;
}

u32 port_get_switch3(void) {
    return g_cabinet.switch3;
}

void port_sample_steering(void) {
    /* Called from READIO at the emulated A/D sampling boundary, as on the desktop. */
    if (g_cabinet.analog_active) {
        if (x360_settings_get()->steer_smooth) {
            g_steering += (g_cabinet.analog_target - g_steering) * STEERING_EASE_RATE;
        } else {
            g_steering = g_cabinet.analog_target;
        }
    } else if (g_cabinet.digital != 0) {
        const float target = PORT_STEERING_CENTER + g_cabinet.digital * STEERING_HALF_RANGE;
        g_steering += (target - g_steering) * STEERING_PRESS_RATE;
    } else if ((_MODE & MMODE) == MGAME) {
        g_steering += (PORT_STEERING_CENTER - g_steering) * STEERING_RETURN_RATE;
    }
    if (g_steering < 0) {
        g_steering = 0;
    }
    if (g_steering > 255) {
        g_steering = 255;
    }
}

int port_get_steering(void) {
    return (int)(g_steering + 0.5f);
}

int port_get_accelerator(void) {
    return g_cabinet.accelerator;
}

int port_get_brake(void) {
    return g_cabinet.brake;
}

int port_take_steering_detent(void) {
    const int detent = g_steering_detent;
    g_steering_detent = 0;
    return detent;
}

void port_set_steering(int value) {
    g_steering = (float)(value < 0 ? 0 : value > 255 ? 255 : value);
}
