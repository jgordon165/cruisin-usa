/* Host test of the Xbox 360 controller mapping (src/platform/xbox360/pad_map.c). No xsdk: CI runs it on the PC and
 * as big-endian PowerPC under qemu (.github/workflows/xbox360.yml). Exit status 0 when every check holds. */
#include "../src/platform/xbox360/pad_map.h"
#include "vunit.h"

#include <math.h>
#include <stdio.h>

static int failures;

#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                   \
        }                                                                 \
    } while (0)

static int down(uint32_t word, uint32_t bit) { return (word & bit) == 0; }

static x360_cabinet step(x360_pad_state* s, const x360_pad_settings* settings, uint16_t buttons, int16_t lx, int racing) {
    x360_pad pad = { buttons, lx, 0, 0 };
    return x360_pad_map(s, settings, &pad, racing);
}

int main(void) {
    const x360_pad_settings linear = { 0.15f, 0, 0 };
    const x360_pad_settings smooth = { 0.15f, 1, 0 };
    x360_pad_state s;
    x360_cabinet c;

    /* At rest: every switch open, pedals up, wheel untouched. */
    x360_pad_init(&s);
    c = step(&s, &linear, 0, 0, 1);
    CHECK(c.switch1 == UINT32_MAX && c.switch2 == UINT32_MAX && c.switch3 == UINT32_MAX);
    CHECK(c.accelerator == 0 && c.brake == 0 && !c.analog_active && c.digital == 0 && !c.menu);

#ifdef CRUSN_X360_COIN_DOOR
    /* Back alone: a coin on release, held a few polls. */
    c = step(&s, &linear, X360_BACK, 0, 1);
    CHECK(!down(c.switch1, SW_COIN1));
    c = step(&s, &linear, 0, 0, 1);
    CHECK(down(c.switch1, SW_COIN1));
    for (int i = 0; i < 8; ++i) c = step(&s, &linear, 0, 0, 1);
    CHECK(!down(c.switch1, SW_COIN1));
    c = step(&s, &linear, X360_BACK | X360_Y, 0, 1);
    CHECK(down(c.switch1, SW_DIAG) && !down(c.switch3, SW_VIEW1_H));
    c = step(&s, &linear, 0, 0, 1);
    CHECK(!down(c.switch1, SW_COIN1) && !down(c.switch1, SW_DIAG));
    c = step(&s, &linear, X360_BACK | X360_X, 0, 1);
    CHECK(down(c.switch1, SW_COINSRV));
    step(&s, &linear, 0, 0, 1);
#else
    /* No coin door (pad_map.h): Back, Back + Y and Back + X reach nothing on the cabinet, on press or release; Back
       alone, let go, asks for the menu once, and a chord with Back doesn't. */
    for (int k = 0; k < 3; ++k) {
        const uint16_t chord = k == 0 ? X360_BACK : k == 1 ? (X360_BACK | X360_Y) : (X360_BACK | X360_X);
        c = step(&s, &linear, chord, 0, 1);
        CHECK(c.switch1 == UINT32_MAX && c.switch3 == UINT32_MAX && !c.menu);
        for (int i = 0; i < 6; ++i) {
            c = step(&s, &linear, 0, 0, 1);
            CHECK(c.switch1 == UINT32_MAX && c.switch2 == UINT32_MAX && c.switch3 == UINT32_MAX);
            CHECK(c.menu == (k == 0 && i == 0));
        }
    }
    /* Back held as the menu closes (x360_pad_hold): its release is no tap. */
    c = step(&s, &linear, X360_BACK, 0, 1);
    x360_pad_hold(&s, X360_BACK);
    c = step(&s, &linear, 0, 0, 1);
    CHECK(!c.menu);
#endif
    /* Back + Start: the menu, once, and nothing on the cabinet. */
    c = step(&s, &linear, X360_BACK | X360_START, 0, 1);
    CHECK(c.menu && !down(c.switch1, SW_START));
    c = step(&s, &linear, X360_BACK | X360_START, 0, 1);
    CHECK(!c.menu);
    c = step(&s, &linear, 0, 0, 1);
    CHECK(!down(c.switch1, SW_COIN1));

    /* Buttons. */
    c = step(&s, &linear, X360_START | X360_X | X360_Y | X360_B | X360_A, 0, 1);
    CHECK(down(c.switch1, SW_START) && down(c.switch3, SW_VIEW0_H) && down(c.switch3, SW_VIEW1_H) &&
          down(c.switch3, SW_VIEW2_H) && down(c.switch3, SW_RADIO_H));

    /* Gears: RB steps up to 4th and no further; each shift presses that gear's switch for a moment. */
    x360_pad_init(&s);
    c = step(&s, &linear, X360_RB, 0, 1);
    CHECK(down(c.switch1, SW_2ND) && !down(c.switch1, SW_1ST));
    c = step(&s, &linear, 0, 0, 1);
    c = step(&s, &linear, X360_RB, 0, 1);
    CHECK(down(c.switch1, SW_3RD));
    c = step(&s, &linear, 0, 0, 1);
    c = step(&s, &linear, X360_DPAD_UP, 0, 1);
    CHECK(down(c.switch1, SW_4TH));
    c = step(&s, &linear, 0, 0, 1);
    for (int i = 0; i < 8; ++i) c = step(&s, &linear, 0, 0, 1);
    CHECK(!down(c.switch1, SW_4TH));
    c = step(&s, &linear, X360_RB, 0, 1);
    CHECK(!down(c.switch1, SW_4TH) && !down(c.switch1, SW_3RD));
    c = step(&s, &linear, X360_LB, 0, 1);
    CHECK(down(c.switch1, SW_3RD));

    /* Pedals: full triggers are full travel, a resting trigger is none. */
    {
        x360_pad pad = { 0, 0, 255, 255 };
        c = x360_pad_map(&s, &linear, &pad, 1);
        CHECK(c.accelerator == 255 && c.brake == 255);
        pad.left_trigger = pad.right_trigger = 6;
        c = x360_pad_map(&s, &linear, &pad, 1);
        CHECK(c.accelerator == 0 && c.brake == 0);
    }

    /* Racing: the stick is the wheel's position, the dead zone respected, smooth gentler near the centre. */
    x360_pad_init(&s);
    c = step(&s, &linear, 0, 32767, 1);
    CHECK(c.analog_active && fabsf(c.analog_target - 255.0f) < 0.01f && c.detent == 0);
    c = step(&s, &linear, 0, -32768, 1);
    CHECK(c.analog_active && fabsf(c.analog_target - 1.0f) < 0.01f);
    c = step(&s, &linear, 0, 3000, 1);
    CHECK(!c.analog_active);
    CHECK(x360_pad_axis(16384, &smooth) < x360_pad_axis(16384, &linear));
    CHECK(fabsf(x360_pad_axis(32767, &smooth) - 1.0f) < 1e-6f);

    /* Outside the race: the stick is a key with one detent per push, and hysteresis. */
    x360_pad_init(&s);
    c = step(&s, &linear, 0, 20000, 0);
    CHECK(c.digital == 1 && c.detent == 1 && !c.analog_active);
    c = step(&s, &linear, 0, 14000, 0);
    CHECK(c.digital == 1 && c.detent == 0);
    c = step(&s, &linear, 0, 6000, 0);
    CHECK(c.digital == 0);
    c = step(&s, &linear, 0, -20000, 0);
    CHECK(c.digital == -1 && c.detent == -1);
    /* The D-pad: a key in either mode. */
    c = step(&s, &linear, X360_DPAD_RIGHT, 0, 1);
    CHECK(c.digital == 1 && c.detent == 1 && !c.analog_active);

    if (failures) {
        fprintf(stderr, "x360-pad-test: %d checks failed\n", failures);
        return 1;
    }
    puts("x360-pad-test: all checks passed");
    return 0;
}
