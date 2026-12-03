/* The host services the game calls, as do-nothing stubs, for tools that link the whole core without a host
 * (tools/gpu_quad_test.c). The same set as tools/game_probe.c's. */
#include "machine.h"
#include "input.h"
#include "audio.h"
#include "output.h"
#include "cusa.h"
#include "globals.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

int input_frame_counter;
void port_handle_input(void) {}
void port_sample_steering(void) {}
int port_take_steering_detent(void) { return 0; }
void port_set_steering(int value) { (void)value; }
u32 port_get_dipswitches(void) { return 0; }
u32 port_get_commpal(void) { return 0; }
u32 port_get_switch1(void) { return UINT32_MAX; }
u32 port_get_switch2(void) { return UINT32_MAX; }
u32 port_get_switch3(void) { return UINT32_MAX; }
int port_get_steering(void) { return PORT_STEERING_CENTER; }
int port_get_accelerator(void) { return 0; }
int port_get_brake(void) { return 0; }
void portable_audio_send_command(int code) { (void)code; }
void crusn_yield_display_interrupt(void) {}
int crusn_should_skip_boot_screen(void) { return 1; }
void crusn_measure_attract_start(void) {}
int crusn_measure_attract_end(void) { return 0; }
