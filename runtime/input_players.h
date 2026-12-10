#pragma once
#include <stdbool.h>
#include <stdint.h>
union SDL_Event;
#ifdef __cplusplus
extern "C" {
#endif
// SDL instance IDs are session-local. Requests are applied on the UI/event thread.
uint32_t input_primary_id(void);
uint32_t input_p2_id(void);
bool input_p2_assigned(void); // includes a disconnected controller awaiting reconnect
int input_p2_family(void);
void input_p2_assign(uint32_t id); // zero disconnects player two
void input_p2_service(uint32_t primary_id);
bool input_p2_event(const union SDL_Event *event);
bool input_p2_state(void *state, bool menu);
uint64_t input_p2_buttons_now(void);
void input_p2_rumble(float low, float high);
bool input_p2_test_device(uint32_t id); // only process-local test devices
bool input_p2_touchpad(float *dx, float *dy); // Captain Toad: player 2's touchpad movement since the last call
bool input_p2_cursor_aimable(void);           // player 2 has a gyro (Motion controls on) or a touchpad
uint32_t input_p2_candidate(void);            // the controller to assign if the game asks for two players
int input_p2_candidate_family(void);          // its family, as input_p2_family
#ifdef __cplusplus
}
#endif
