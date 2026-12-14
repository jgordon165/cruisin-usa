/* Xbox 360 controller to the Cruis'n USA cabinet (pad_map.h). Pure C, no xsdk: tools/x360_pad_test.c runs it. */
#include "pad_map.h"

#include <math.h>
#include <string.h>

#include "../../game/vunit.h"

enum {
    COIN_FRAMES = 4,   /* the coin switch held this many polls: the game samples it on its own interrupt */
    SHIFT_FRAMES = 6,  /* a gear's switch held this many polls after a shift, as a key press would be */
    GEARS = 4,
};

/* Outside the race the stick acts as a key: pushed past STICK_ON, released below STICK_OFF. */
static const float STICK_ON = 0.5f;
static const float STICK_OFF = 0.3f;

static const uint32_t GEAR_SWITCHES[GEARS] = { SW_1ST, SW_2ND, SW_3RD, SW_4TH };

void x360_pad_init(x360_pad_state* state) {
    memset(state, 0, sizeof *state);
}

float x360_pad_axis(int16_t value, const x360_pad_settings* settings) {
    const float x = value < 0 ? (float)value / 32768.0f : (float)value / 32767.0f;
    const float magnitude = fabsf(x);
    float out;
    if (magnitude <= settings->deadzone) {
        return 0.0f;
    }
    out = (magnitude - settings->deadzone) / (1.0f - settings->deadzone);
    if (out > 1.0f) {
        out = 1.0f;
    }
    if (settings->smooth) {
        /* Half linear, half cubic: small pushes turn little, the end of the travel is still full lock. */
        out = 0.5f * out + 0.5f * out * out * out;
    }
    if (settings->invert) {
        out = -out;
    }
    return x < 0 ? -out : out;
}

static int stick_as_key(x360_pad_state* state, float axis) {
    const float magnitude = fabsf(axis);
    const int direction = axis < 0 ? -1 : 1;
    if (state->stick_direction != 0 && (magnitude < STICK_OFF || direction != state->stick_direction)) {
        state->stick_direction = 0;
    }
    if (state->stick_direction == 0 && magnitude >= STICK_ON) {
        state->stick_direction = direction;
    }
    return state->stick_direction;
}

void x360_pad_hold(x360_pad_state* state, uint16_t buttons) {
    state->held = buttons;
    state->back_chorded = 1;
}

x360_cabinet x360_pad_map(x360_pad_state* state, const x360_pad_settings* settings, const x360_pad* pad, int racing) {
    x360_cabinet out;
    const uint16_t buttons = pad->buttons;
    const uint16_t pressed = (uint16_t)(buttons & ~state->held);
    const uint16_t released = (uint16_t)(state->held & ~buttons);
    const int back = (buttons & X360_BACK) != 0;
    float axis;
    int digital;

    memset(&out, 0, sizeof out);
    out.switch1 = UINT32_MAX;
    out.switch2 = UINT32_MAX;
    out.switch3 = UINT32_MAX;
    state->held = buttons;

    if (pressed & X360_BACK) {
        state->back_chorded = 0;
    }
    if (back && (buttons & ~X360_BACK)) {
        state->back_chorded = 1;
    }
    if ((buttons & (X360_BACK | X360_START)) == (X360_BACK | X360_START) && (pressed & (X360_BACK | X360_START))) {
        out.menu = 1;
    }
#ifdef CRUSN_X360_COIN_DOOR
    if ((released & X360_BACK) && !state->back_chorded) {
        state->coin_frames = COIN_FRAMES;
    }
    if (state->coin_frames > 0) {
        state->coin_frames--;
        out.switch1 &= ~(uint32_t)SW_COIN1;
    }

#else
    /* Back alone, let go without another button: the menu (with no coin door, Back is nothing else). */
    if ((released & X360_BACK) && !state->back_chorded) {
        out.menu = 1;
    }
#endif
    if (back) {
        /* Back is a modifier (the menu's, and the coin door's); nothing else reaches the game while it's held. */
#ifdef CRUSN_X360_COIN_DOOR
        if (buttons & X360_Y) {
            out.switch1 &= ~(uint32_t)SW_DIAG;
        }
        if (buttons & X360_X) {
            out.switch1 &= ~(uint32_t)SW_COINSRV;
        }
#endif
        state->stick_direction = 0;
        state->last_digital = 0;
        return out;
    }

    if (buttons & X360_START) {
        out.switch1 &= ~(uint32_t)SW_START;
    }
    if (buttons & X360_X) {
        out.switch3 &= ~(uint32_t)SW_VIEW0_H;
    }
    if (buttons & X360_Y) {
        out.switch3 &= ~(uint32_t)SW_VIEW1_H;
    }
    if (buttons & X360_B) {
        out.switch3 &= ~(uint32_t)SW_VIEW2_H;
    }
    if (buttons & X360_A) {
        out.switch3 &= ~(uint32_t)SW_RADIO_H;
    }

    /* Gears: a shift presses the new gear's switch for a moment, as the desktop's 1-4 keys do. */
    if ((pressed & (X360_RB | X360_DPAD_UP)) && state->gear < GEARS - 1) {
        state->gear++;
        state->shift_frames = SHIFT_FRAMES;
    }
    if ((pressed & (X360_LB | X360_DPAD_DOWN)) && state->gear > 0) {
        state->gear--;
        state->shift_frames = SHIFT_FRAMES;
    }
    if (state->shift_frames > 0) {
        state->shift_frames--;
        out.switch1 &= ~GEAR_SWITCHES[state->gear];
    }

    out.accelerator = pad->right_trigger <= 8 ? 0 : (pad->right_trigger - 8) * 255 / (255 - 8);
    out.brake = pad->left_trigger <= 8 ? 0 : (pad->left_trigger - 8) * 255 / (255 - 8);

    /* The wheel. The D-pad is always a key. The stick is the wheel's position in the race, and a key elsewhere
       (car and track selection place the wheel zone by zone, src/game/intro.c). */
    axis = x360_pad_axis(pad->lx, settings);
    digital = ((buttons & X360_DPAD_RIGHT) != 0) - ((buttons & X360_DPAD_LEFT) != 0);
    if (racing) {
        state->stick_direction = 0;
        if (digital == 0 && axis != 0.0f) {
            out.analog_active = 1;
            out.analog_target = 128.0f + axis * 127.0f;
        }
    } else if (digital == 0) {
        digital = stick_as_key(state, axis);
    }
    out.digital = digital;
    if (digital != 0 && digital != state->last_digital) {
        out.detent = digital;
    }
    state->last_digital = digital;
    return out;
}
