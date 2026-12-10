// A separately assigned second controller. SDL access stays on the event thread;
// guest HID reads consume atomic samples and cannot steal player one's pad.
#include <SDL3/SDL.h>
#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include "../input_players.h"
#include "../input_family.h"
#include "../input_bind.h"
#include "../settings.h"
#include "../rt.h"

static SDL_Gamepad *p2;
static atomic_uint connected, requested;
static atomic_bool request_pending;
static atomic_bool assigned;
static atomic_int family;
static atomic_uint_fast64_t buttons;
static atomic_int axes[4];
static char reconnect_path[1024], reconnect_serial[256];
static SDL_GUID reconnect_guid;
static bool reconnect;
static atomic_uint rumble_low, rumble_high;
static atomic_bool rumble_pending;
// Captain Toad: player 2's touchpad moves its cursor (captain_toad.c ct_drc_diff_angle) as player 1's: the first
// finger's movement summed until taken; pressing it in is ZR (unless the touchpad button is bound), and so is a tap -
// a touch under 200 ms that moved under 3% of it, without pressing it in - for 80 ms (input.c's thresholds).
static atomic_bool tp_down, tp_clicked, has_touchpad;
static atomic_int tp_acc_x, tp_acc_y;  // (1/65536 of the touchpad)
static atomic_uint_fast64_t tp_tap_until;
static float tp_last_x, tp_last_y, tp_start_x, tp_start_y, tp_moved;
static uint64_t tp_start_ns;
// The controller player 2 would get if the game asks for two players and none is assigned (input.c
// ShowControllerSupport): the first connected one that isn't player 1's (nor a sensor-only device)
static atomic_uint candidate;
static atomic_int candidate_family;
extern void input_p2_motion_reset(bool accel, bool gyro);
extern void input_p2_motion_event(const SDL_GamepadSensorEvent *e);
extern void input_p2_style_changed(void);
extern void input_p2_test_primary(uint32_t id);
extern uint64_t renderer_present_count(void);
static atomic_uint test_ids[2];
bool input_p2_test_device(uint32_t id) { return id && (id == test_ids[0] || id == test_ids[1]); }

// Opt-in gameplay fixture: process-local virtual pads, never a physical device.
// P2 moves at frames 4000-4300; disconnect/reconnect at 5500/5700.
static void test_frame(void) {
    static bool initialized, removed, restored;
    static SDL_Joystick *joystick;
    static SDL_VirtualJoystickDesc desc;
    static int enabled = -1;
    if (enabled < 0) enabled = getenv("CTOAD_P2_TEST") != NULL;
    // CTOAD_P2_VIRTUAL=1 (tests by hand, owner 2026-12-08): a virtual player 2, held still, for the game's two-player
    // modes - player 1 stays the player's own keyboard, mouse or controller
    static bool virtual_done;
    if (!enabled && !virtual_done && getenv("CTOAD_P2_VIRTUAL") && atoi(getenv("CTOAD_P2_VIRTUAL"))) {
        virtual_done = true;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.vendor_id = 0x1209; desc.product_id = 3;
        desc.naxes = 6; desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.axis_mask = 0x3f; desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
        desc.name = "Virtual player 2";
        test_ids[1] = SDL_AttachVirtualJoystick(&desc);
        joystick = test_ids[1] ? SDL_OpenJoystick(test_ids[1]) : NULL;
        if (test_ids[1]) input_p2_assign(test_ids[1]);
        LOG("[p2-test] virtual player 2: %u\n", (unsigned)test_ids[1]);
    }
    if (!enabled) return;
    if (!initialized) {
        initialized = true;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.vendor_id = 0x1209; desc.product_id = 1;
        desc.naxes = 6; desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.axis_mask = 0x3f; desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
        desc.name = "Private test player 1";
        test_ids[0] = SDL_AttachVirtualJoystick(&desc);
        if (test_ids[0]) SDL_OpenGamepad(test_ids[0]);
        input_p2_test_primary(test_ids[0]);
        desc.product_id = 2; desc.name = "Private test player 2";
        test_ids[1] = SDL_AttachVirtualJoystick(&desc);
        joystick = SDL_OpenJoystick(test_ids[1]);
        input_p2_assign(test_ids[1]);
        LOG("[p2-test] virtual controllers %u/%u\n", (unsigned)test_ids[0], (unsigned)test_ids[1]);
    }
    uint64_t frame = renderer_present_count();
    if (!removed && frame >= 5500) {
        removed = true;
        if (joystick) SDL_CloseJoystick(joystick);
        joystick = NULL;
        SDL_DetachVirtualJoystick(test_ids[1]);
        LOG("[p2-test] secondary disconnected, primary %u\n", input_primary_id());
    }
    if (!restored && frame >= 5700) {
        restored = true;
        test_ids[1] = SDL_AttachVirtualJoystick(&desc);
        joystick = SDL_OpenJoystick(test_ids[1]);
        LOG("[p2-test] secondary reattached as %u, primary %u\n", (unsigned)test_ids[1], input_primary_id());
    }
    if (joystick) {
        bool camera_test = getenv("CTOAD_P2_CAMERA_TEST") != NULL;
        if (camera_test) {
            SDL_Gamepad *p1 = SDL_GetGamepadFromID(test_ids[0]);
            SDL_Joystick *main_stick = p1 ? SDL_GetGamepadJoystick(p1) : NULL;
            if (main_stick) SDL_SetJoystickVirtualAxis(main_stick, SDL_GAMEPAD_AXIS_RIGHTX,
                frame >= 4500 && frame < 4700 ? 20000 : frame >= 3800 && frame < 5000 ? 500 : 0);
            SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHTX,
                frame >= 4000 && frame < 4200 ? 24000 : frame >= 4500 && frame < 4700 ? -24000 : 0);
            SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHTY,
                frame >= 4300 && frame < 4400 ? -24000 : 0);
        }
        SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX,
            !camera_test && ((frame >= 4000 && frame < 4300) || (frame >= 5800 && frame < 6000)) ? 24000 : 0);
        SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_EAST,
            (frame >= 4050 && frame < 4110) || (frame >= 5850 && frame < 5890));
    }
}

uint32_t input_p2_id(void) { return atomic_load(&connected); }
bool input_p2_assigned(void) { return atomic_load(&assigned); }
int input_p2_family(void) {
    static int forced = -2;
    if (forced == -2) {
        const char *test = getenv("CTOAD_P2_PAD_TYPE");
        forced = !test ? -1 : !strcmp(test, "playstation") ? 2 : !strcmp(test, "xbox") ? 1 : 0;
    }
    return forced < 0 ? atomic_load(&family) : forced;
}
void input_p2_assign(uint32_t id) { atomic_store(&requested, id); atomic_store(&request_pending, true); }

static void clear_sample(void) {
    atomic_store(&buttons, 0);
    atomic_store(&tp_down, false), atomic_store(&tp_acc_x, 0), atomic_store(&tp_acc_y, 0), atomic_store(&tp_tap_until, 0);
    atomic_store(&rumble_pending, false);
    for (int i = 0; i < 4; i++) atomic_store(&axes[i], 0);
}

static void disconnect(void) {
    atomic_store(&connected, 0);
    clear_sample();
    if (p2) { SDL_RumbleGamepad(p2, 0, 0, 0); SDL_CloseGamepad(p2); p2 = NULL; }
    atomic_store(&has_touchpad, false);
    input_p2_motion_reset(false, false);
    input_p2_style_changed();
}

static void connect_pad(SDL_JoystickID id) {
    SDL_Gamepad *p = SDL_OpenGamepad(id);
    if (!p) return;
    p2 = p;
    atomic_store(&family, input_controller_family(p));
    clear_sample();
    reconnect_guid = SDL_GetGamepadGUIDForID(id);
    const char *path = SDL_GetGamepadPath(p), *serial = SDL_GetGamepadSerial(p);
    snprintf(reconnect_path, sizeof reconnect_path, "%s", path ? path : "");
    snprintf(reconnect_serial, sizeof reconnect_serial, "%s", serial ? serial : "");
    reconnect = true;
    atomic_store(&assigned, true);
    atomic_store(&connected, id);
    SDL_SetGamepadPlayerIndex(p, 1);
    LOG("[p2] controller assigned: %s (SDL %u)\n", SDL_GetGamepadName(p), id);
    bool a = SDL_GamepadHasSensor(p, SDL_SENSOR_ACCEL) && SDL_SetGamepadSensorEnabled(p, SDL_SENSOR_ACCEL, true);
    bool g = SDL_GamepadHasSensor(p, SDL_SENSOR_GYRO) && SDL_SetGamepadSensorEnabled(p, SDL_SENSOR_GYRO, true);
    input_p2_motion_reset(a, g);
    atomic_store(&has_touchpad, SDL_GetNumGamepadTouchpads(p) > 0);
    input_p2_style_changed();
}

static void read_pad(void) {
    if (!p2) return;
    uint32_t host = 0;
    for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; i++)
        if (SDL_GetGamepadButton(p2, (SDL_GamepadButton)i)) host |= 1u << i;
    if (SDL_GetGamepadAxis(p2, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 16000) host |= 1u << PADB_LTRIGGER;
    if (SDL_GetGamepadAxis(p2, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000) host |= 1u << PADB_RTRIGGER;
    uint64_t b = 0;
    bool tp_bound = false;
    for (int i = 0; i < BIND_PAD_COUNT; i++) {
        if (g_bind_pad[i] >= 0 && g_bind_pad[i] < PADB_HOST_COUNT && (host >> g_bind_pad[i] & 1)) b |= 1ull << i;
        tp_bound |= g_bind_pad[i] == SDL_GAMEPAD_BUTTON_TOUCHPAD;
    }
    if (host >> SDL_GAMEPAD_BUTTON_TOUCHPAD & 1) {  // (pressed in: ZR, the touch at its cursor)
        atomic_store(&tp_clicked, true);
        if (game_is_captain_toad() && g_settings.touchpad_cursor && !tp_bound) b |= 1ull << BIND_ZR;
    }
    {   // (Back and Start held back for the menu's shortcut: runtime/ui/menu.mm)
        extern uint64_t menu_middle_buttons(int player, uint64_t b, uint64_t back, uint64_t start);
        uint64_t back = 0, start = 0;
        for (int i = 0; i < BIND_PAD_COUNT; i++)
            back |= (uint64_t)(g_bind_pad[i] == SDL_GAMEPAD_BUTTON_BACK) << i,
            start |= (uint64_t)(g_bind_pad[i] == SDL_GAMEPAD_BUTTON_START) << i;
        b = menu_middle_buttons(1, b, back, start);
    }
    atomic_store(&buttons, b);
    for (int pair = 0; pair < 2; pair++) {
        float x = SDL_GetGamepadAxis(p2, (SDL_GamepadAxis)(pair * 2)) / 32767.0f;
        float y = -SDL_GetGamepadAxis(p2, (SDL_GamepadAxis)(pair * 2 + 1)) / 32767.0f;
        stick_shape(&x, &y, pair == 1);
        atomic_store(&axes[pair * 2], (int)lroundf(fmaxf(-1, fminf(x, 1)) * 32767));
        atomic_store(&axes[pair * 2 + 1], (int)lroundf(fmaxf(-1, fminf(y, 1)) * 32767));
    }
}

void input_p2_service(uint32_t primary) {
    test_frame();
    {   // (the candidate, at most 4 times a second)
        static uint64_t last;
        uint64_t now = plat_now_ns();
        if (now - last > 250000000ull) {
            last = now;
            uint32_t cand = 0;
            if (!atomic_load(&assigned)) {
                int n = 0;
                SDL_JoystickID *ids = SDL_GetGamepads(&n);
                for (int i = 0; i < n && !cand; i++)
                    if (ids[i] != primary && !input_p2_test_device(ids[i])) cand = ids[i];
                SDL_free(ids);
            }
            if (cand != atomic_load(&candidate)) atomic_store(&candidate_family, cand ? input_family_of_id(cand) : 0);
            atomic_store(&candidate, cand);
        }
    }
    if (atomic_exchange(&request_pending, false)) {
        uint32_t id = atomic_load(&requested);
        if (!id || id != primary) {
            atomic_store(&assigned, false);
            reconnect = false;
            disconnect();
            if (id) connect_pad(id);
        }
    }
    if (p2 && !SDL_GamepadConnected(p2)) disconnect();
    if (!p2 && reconnect) {
        int n = 0;
        SDL_JoystickID *ids = SDL_GetGamepads(&n);
        SDL_JoystickID match = 0;
        for (int i = 0; i < n; i++) {
            if (ids[i] == primary) continue;
            SDL_GUID guid = SDL_GetGamepadGUIDForID(ids[i]);
            if (memcmp(&guid, &reconnect_guid, sizeof guid)) continue;
            SDL_Gamepad *p = SDL_GetGamepadFromID(ids[i]);
            const char *serial = p ? SDL_GetGamepadSerial(p) : NULL;
            const char *path = SDL_GetGamepadPathForID(ids[i]);
            if (reconnect_serial[0] ? (!serial || strcmp(serial, reconnect_serial)) :
                (reconnect_path[0] && (!path || strcmp(path, reconnect_path)))) continue;
            if (match) { match = 0; break; } // ambiguous: let the player choose again
            match = ids[i];
        }
        SDL_free(ids);
        if (match) connect_pad(match);
    }
    read_pad();
    if (p2 && atomic_exchange(&rumble_pending, false))
        SDL_RumbleGamepad(p2, (Uint16)atomic_load(&rumble_low), (Uint16)atomic_load(&rumble_high), 250);
}

static void touchpad_event(const SDL_Event *e) {
    if (!g_settings.touchpad_cursor) { atomic_store(&tp_down, false); return; }
    if (e->gtouchpad.touchpad != 0 || e->gtouchpad.finger != 0) return;
    float x = e->gtouchpad.x, y = e->gtouchpad.y;
    if (atomic_load(&tp_down)) tp_moved = fmaxf(tp_moved, fmaxf(fabsf(x - tp_start_x), fabsf(y - tp_start_y)));
    if (e->type == SDL_EVENT_GAMEPAD_TOUCHPAD_UP) {
        uint64_t now = plat_now_ns();
        if (atomic_exchange(&tp_down, false) && !atomic_load(&tp_clicked) && tp_moved < 0.03f && now - tp_start_ns < 200000000ull &&
            game_is_captain_toad())
            atomic_store(&tp_tap_until, now + 80000000ull);
        return;
    }
    if (e->type == SDL_EVENT_GAMEPAD_TOUCHPAD_MOTION && atomic_load(&tp_down)) {
        atomic_fetch_add(&tp_acc_x, (int)lroundf((x - tp_last_x) * 65536));
        atomic_fetch_add(&tp_acc_y, (int)lroundf((y - tp_last_y) * 65536));
    }
    if (e->type == SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN) {
        atomic_store(&tp_down, true);
        tp_start_x = x, tp_start_y = y, tp_moved = 0, tp_start_ns = plat_now_ns();
        atomic_store(&tp_clicked, p2 && SDL_GetGamepadButton(p2, SDL_GAMEPAD_BUTTON_TOUCHPAD));
    }
    tp_last_x = x, tp_last_y = y;
}
// Player 2's touchpad: the movement since the last call (its width / height) and whether a finger is on it
bool input_p2_touchpad(float *dx, float *dy) {
    *dx = atomic_exchange(&tp_acc_x, 0) / 65536.0f, *dy = atomic_exchange(&tp_acc_y, 0) / 65536.0f;
    return atomic_load(&tp_down);
}
// Player 2 has something to aim its cursor with: a gyro (Motion controls on) or a touchpad
bool input_p2_cursor_aimable(void) {
    extern bool input_p2_gyro(void);
    return input_p2_id() && (input_p2_gyro() || (g_settings.touchpad_cursor && atomic_load(&has_touchpad)));
}
uint32_t input_p2_candidate(void) { return atomic_load(&candidate); }
int input_p2_candidate_family(void) { return atomic_load(&candidate_family); }

bool input_p2_event(const SDL_Event *e) {
    uint32_t id = atomic_load(&connected);
    if (!id) return false;
    if (e->type == SDL_EVENT_GAMEPAD_SENSOR_UPDATE && e->gsensor.which == id) { input_p2_motion_event(&e->gsensor); return true; }
    if ((e->type == SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN || e->type == SDL_EVENT_GAMEPAD_TOUCHPAD_MOTION ||
         e->type == SDL_EVENT_GAMEPAD_TOUCHPAD_UP) && e->gtouchpad.which == id) { touchpad_event(e); return true; }
    bool ours = (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e->type == SDL_EVENT_GAMEPAD_BUTTON_UP) ? e->gbutton.which == id :
                e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION ? e->gaxis.which == id : false;
    if (ours) read_pad();
    return ours;
}


uint64_t input_p2_buttons_now(void) {  // (its game buttons held: captain_toad.c held_feel)
    uint64_t tap = atomic_load(&tp_tap_until);
    return !input_p2_id() ? 0 : atomic_load(&buttons) | (tap && plat_now_ns() < tap ? 1ull << BIND_ZR : 0);
}
bool input_p2_state(void *state, bool menu) {
    if (!input_p2_id()) return false;
    uint8_t *s = state;
    uint64_t b = menu ? 0 : atomic_load(&buttons);
    uint64_t tap = atomic_load(&tp_tap_until);
    if (!menu && tap && plat_now_ns() < tap) b |= 1ull << BIND_ZR;  // (a tap on its touchpad)
    for (int i = 0; i < 4; i++) {
        int value = menu ? 0 : atomic_load(&axes[i]);
        memcpy(s + 16 + i * 4, &value, 4);
    }
    // nn::hid direction bits are L: left/up/right/down, R: left/up/right/down.
    for (int pair = 0; pair < 2; pair++) {
        int x = menu ? 0 : atomic_load(&axes[pair * 2]), y = menu ? 0 : atomic_load(&axes[pair * 2 + 1]);
        if (x < -16000) b |= 1ull << (16 + pair * 4);
        if (y > 16000) b |= 1ull << (17 + pair * 4);
        if (x > 16000) b |= 1ull << (18 + pair * 4);
        if (y < -16000) b |= 1ull << (19 + pair * 4);
    }
    memcpy(s + 8, &b, 8);
    uint32_t attr = 1;
    memcpy(s + 32, &attr, 4);
    if (getenv("CTOAD_P2_TRACE")) {
        static uint64_t last;
        if (b != last) LOG("[p2] HID buttons %#llx, left %d %d, menu %d\n", (unsigned long long)b,
            menu ? 0 : atomic_load(&axes[0]), menu ? 0 : atomic_load(&axes[1]), menu);
        last = b;
    }
    return true;
}

void input_p2_rumble(float low, float high) {
    atomic_store(&rumble_low, (unsigned)lroundf(fminf(fmaxf(low, 0), 1) * 65535));
    atomic_store(&rumble_high, (unsigned)lroundf(fminf(fmaxf(high, 0), 1) * 65535));
    atomic_store(&rumble_pending, true);
}
