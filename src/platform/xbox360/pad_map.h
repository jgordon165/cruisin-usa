/* Xbox 360 controller to the Cruis'n USA cabinet, without xsdk so the host test runs it on both byte orders
 * (tools/x360_pad_test.c). The pad is XamInputGetState's: the buttons its INPUT_GAMEPAD_* bits, the stick signed
 * 16 bits, the triggers 0 to 255. input_xenos.c reads the pad and serves the game through src/portable/input.h.
 *
 *   left stick          the wheel (racing: as the wheel's position; elsewhere, one zone per push)
 *   D-pad left/right    the wheel, as the desktop's arrow keys (a spring-loaded wheel, one detent per press)
 *   right / left trigger  gas / brake
 *   RB / LB, D-pad up / down  shift up / down (the four gears, as the desktop's 1-4 keys)
 *   X Y B               view 1, 2, 3       A  radio
 *   Start               start
 *   Back, Back + Start  the frontend's menu (Back alone only without a coin door; the Guide button is XAM's)
 *
 * The coin door (Back: coin, Back + Y: test switch, Back + X: service credit) is built only with
 * CRUSN_X360_COIN_DOOR: the port hasn't translated what they reach yet (COIN1, SERV_COIN in src/game/coin.c are
 * UNIMPL, and the game stops), so the frontend keeps the cabinet on free play. The desktop maps none of them.
 */
#ifndef CRUSN_X360_PAD_MAP_H
#define CRUSN_X360_PAD_MAP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* XamInputGetState's button bits (xsdk/kernel.h, INPUT_GAMEPAD_*). */
enum {
    X360_DPAD_UP = 0x0001, X360_DPAD_DOWN = 0x0002, X360_DPAD_LEFT = 0x0004, X360_DPAD_RIGHT = 0x0008,
    X360_START = 0x0010, X360_BACK = 0x0020, X360_LEFT_THUMB = 0x0040, X360_RIGHT_THUMB = 0x0080,
    X360_LB = 0x0100, X360_RB = 0x0200, X360_A = 0x1000, X360_B = 0x2000, X360_X = 0x4000, X360_Y = 0x8000,
};

typedef struct x360_pad {
    uint16_t buttons;
    int16_t lx;
    uint8_t left_trigger, right_trigger;
} x360_pad;

typedef struct x360_pad_settings {
    float deadzone;  /* fraction of the stick's travel, 0 to 0.5 */
    int smooth;      /* racing: a curve (fine control near the centre) and the wheel eased toward the stick */
    int invert;
} x360_pad_settings;

/* What the cabinet sees, and what the frontend does with the rest. Switch words are active low, as the game reads
   them (src/game/vunit.h: SW_* in switch 1, SW_*_H in switch 3). */
typedef struct x360_cabinet {
    uint32_t switch1, switch2, switch3;
    int accelerator, brake;  /* 0..255 */
    int digital;             /* -1, 0, 1: the wheel pushed as by a key (D-pad, or the stick outside the race) */
    int detent;              /* -1, 0, 1: a new push this frame (src/portable/input.h, port_take_steering_detent) */
    int analog_active;       /* racing with the stick off centre: analog_target is the wheel */
    float analog_target;     /* 0..255, 128 the centre */
    int menu;                /* the menu asked for this frame: Back + Start, or Back alone let go (no coin door) */
} x360_cabinet;

typedef struct x360_pad_state {
    uint16_t held;
    int back_chorded;   /* Back went with another button (or was held over the menu): its release is no tap */
    int coin_frames;    /* the coin switch held a few frames after Back's release */
    int gear;           /* 0..3: the gear the shoulder buttons step through */
    int shift_frames;   /* the gear's switch held a few frames after a shift */
    int stick_direction;/* the stick as a key outside the race, with hysteresis */
    int last_digital;
} x360_pad_state;

void x360_pad_init(x360_pad_state* state);
/* Buttons held as a pause (the menu) ends: none of them a new press, and Back's release not a tap. */
void x360_pad_hold(x360_pad_state* state, uint16_t buttons);
/* One sample per game input poll. racing: the game is in its race mode ((_MODE & MMODE) == MGAME). */
x360_cabinet x360_pad_map(x360_pad_state* state, const x360_pad_settings* settings, const x360_pad* pad, int racing);
/* The stick's axis to -1..1 past the dead zone, through the smooth curve when asked. */
float x360_pad_axis(int16_t value, const x360_pad_settings* settings);

#ifdef __cplusplus
}
#endif

#endif
