// Captain Toad: Treasure Tracker 1.4 (main build 8f75c9b8b7ff69d9): the runtime's hooks for it (main.c ct_boot).
// Found through the main module's own symbols, so nothing here is an address: a missing symbol leaves its hook off.
#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "../rt.h"
#include "../settings.h"
#include "../input_bind.h"
#include "renhdrum_ct.h"

// The mouse camera. The game's camera is CameraPoserKinopioBrigade: calcBaseAngle (called from its update, which is
// virtual) reads the right stick (kp::tryGetKinopioCameraInputStickDir) and turns ONE axis a frame - the larger one -
// by tilt x 1 (or 1.5) degrees: yaw +0xf4, pitch +0xf0 (kept so +0x100 + it stays within +0xe8 .. +0xec). The picture
// follows those targets by at most 1 (or 3) degrees a frame (convergeBaseAngle: yaw shown +0xfc, pitch shown +0xf8).
// The mouse through that stick was jerky: one axis at a time, a capped speed, a threshold. Here each camera update
// takes the mouse's movement since the last (input.c input_mouse_direct: speed, inversion, smoothing from Controls)
// as degrees and adds it to the targets and to what is shown alike, so the camera turns exactly as far as the mouse
// went, both axes together, at once. It does so only where the stick would turn the camera: the update before left
// +0x23c set (calcBaseAngle clears it while a player holds A, B, Y or ZR, as the game's stick rule), with a target.
// The game's own reversed axes (al::CameraFlagCtrl: H at +0, V at +1; the poser's +0x88 -> +0x18) and the poser's
// mirrored flag (+0x17d) apply as they do to the stick. CTOAD_MOUSE_DIRECT=0: the mouse is the right stick instead.
// CTOAD_LOG_CAMERA=1 logs the angles.
static GuestFn original_brigade_update;
static bool guest_ptr(uint64_t p, uint64_t size) { return p >= GUEST_LO && p < GUEST_HI - size; }
// The wheel's and the touchpad's two-finger zoom (input.c ct_wheel_turn, ct_scroll_turn; owner 2026-12-05: smooth and at
// once, like a document's), on the camera's field of view (al::CameraPoser +0x48, vertical, degrees: what the game's
// own zoom on X eases towards, CameraPoserKinopioBrigade::getFovyByZoomMode). Its range is the game's own, not one
// laid on top of X's: the tangent of the field of view from 0.3 to 1.3 times the game's widest one (zoomed out, mode
// +0x19c 0: noted while the game is there), 12% a notch, eased over ~60 ms. X (the game's zoom, a changed mode) hands
// the view back to the game: its steps are the game's, as they were. The wheel's view is laid over the game's value
// after each update and the game's put back before the next, so the game's easing goes on as it would. A new level's
// camera begins with the game's view. CTOAD_CT_WHEEL_ZOOM=0 turns it off.
static float zoom_target, zoom_shown = -1, zoom_game_fovy, zoom_out_tan;  // (target / shown: tangents over zoom_out_tan)
static bool zoom_laid, zoom_game = true;  // (zoom_game: the game's view, no wheel's)
static int zoom_mode = -1;
static uint64_t zoom_poser, zoom_ns;
static float zoom_wheel;  // (the turn taken before the update)
static void wheel_zoom_before(uint64_t self) {
    extern float input_ct_wheel_take(void);
    static int on = -1;
    if (on < 0) on = !getenv("CTOAD_CT_WHEEL_ZOOM") || atoi(getenv("CTOAD_CT_WHEEL_ZOOM")) != 0;
    float *fovy = (float *)(uintptr_t)(self + 0x48);
    if (zoom_laid && self == zoom_poser) *fovy = zoom_game_fovy;  // (the game's own value back)
    zoom_laid = false;
    if (self != zoom_poser) zoom_poser = self, zoom_game = true, zoom_out_tan = 0, zoom_mode = -1, zoom_ns = 0, zoom_shown = -1;
    zoom_wheel = on ? input_ct_wheel_take() : 0;
}
static void wheel_zoom_after(uint64_t self) {
    uint64_t now = plat_now_ns();
    float dt = zoom_ns ? (now - zoom_ns) / 1e9f : 0;
    zoom_ns = now;
    if (dt > 0.1f) dt = 0.1f;
    float *fovy = (float *)(uintptr_t)(self + 0x48), g = *fovy;
    int mode = *(int32_t *)(uintptr_t)(self + 0x19c);
    if (!(g > 1 && g < 170)) return;
    float tg = tanf(g * (float)M_PI / 360);
    if (mode == 0 && tg > zoom_out_tan) zoom_out_tan = tg;  // (zoomed out: the game's widest view)
    if (!zoom_out_tan) zoom_out_tan = tg;
    float game = tg / zoom_out_tan;  // (the game's view, in the same units)
    if (zoom_shown < 0) zoom_shown = zoom_target = game;  // (a new level's camera: the game's view)
    if (zoom_mode >= 0 && mode != zoom_mode) zoom_game = true, zoom_target = game;  // (X: the game's steps again)
    zoom_mode = mode;
    if (zoom_wheel) {
        if (zoom_game) zoom_game = false, zoom_target = zoom_shown = game;
        zoom_target *= powf(1.12f, -zoom_wheel);
        zoom_target = zoom_target < 0.3f ? 0.3f : zoom_target > 1.3f ? 1.3f : zoom_target;
    }
    if (zoom_game) zoom_target = game;
    if (zoom_game && !zoom_laid && fabsf(zoom_shown - game) < 0.0005f) { zoom_shown = game; return; }
    zoom_shown += (zoom_target - zoom_shown) * (1 - expf(-dt / 0.06f));
    if (fabsf(zoom_shown - zoom_target) < 0.0005f) zoom_shown = zoom_target;
    if (zoom_game && zoom_shown == game) return;  // (back on the game's view: left alone)
    zoom_game_fovy = g, zoom_laid = true;
    *fovy = 2 * atanf(zoom_shown * zoom_out_tan) * 180 / (float)M_PI;
    static int lg = -1;
    if (lg < 0) lg = getenv("CTOAD_LOG_CAMERA") != NULL;
    static unsigned n;
    if (lg && n++ % 30 == 0)
        LOG("[ct-camera] wheel zoom %.3f (to %.3f%s): fov %.2f -> %.2f\n", zoom_shown, zoom_target, zoom_game ? ", the game's" : "", g, *fovy);
}
static void brigade_update(Cpu *c) {
    uint64_t self = c->x[0];
    extern bool input_mouse_direct(float *dh, float *dv);
    float dh, dv;
    if (guest_ptr(self, 0x240) && input_mouse_direct(&dh, &dv) && (dh || dv)) {
        uint8_t *b = (uint8_t *)(uintptr_t)self;
        float *f = (float *)(uintptr_t)self;  // (index = offset / 4)
        bool can = b[0x23c] && *(uint64_t *)(b + 0x160);
        uint64_t holder = *(uint64_t *)(b + 0x88), flags = guest_ptr(holder, 0x20) ? *(uint64_t *)(uintptr_t)(holder + 0x18) : 0;
        if (can) {
            if (guest_ptr(flags, 2)) {
                const uint8_t *fl = (const uint8_t *)(uintptr_t)flags;
                if (fl[0]) dh = -dh;
                if (fl[1]) dv = -dv;
            }
            if (b[0x17d]) dh = -dh, dv = -dv;
            float yaw = f[0xf4 / 4] + dh, shown = f[0xfc / 4] + dh;
            yaw = fmodf(yaw, 360.0f);
            if (yaw < 0) yaw += 360.0f;
            while (shown - yaw > 180.0f) shown -= 360.0f;  // (the shown angle stays on the same turn as the target)
            while (shown - yaw < -180.0f) shown += 360.0f;
            f[0xf4 / 4] = yaw, f[0xfc / 4] = shown;
            float base = f[0x100 / 4], lo = f[0xe8 / 4] - base, hi = f[0xec / 4] - base, pitch = f[0xf0 / 4];
            float t = pitch + dv;
            if (dv < 0 && t < lo) t = pitch < lo ? pitch : lo;  // (never further out than it already is)
            if (dv > 0 && t > hi) t = pitch > hi ? pitch : hi;
            f[0xf8 / 4] += t - pitch;
            f[0xf0 / 4] = t;
        }
        static int lg = -1;
        if (lg < 0) lg = getenv("CTOAD_LOG_CAMERA") != NULL;
        static unsigned n;
        if (lg && n++ % 10 == 0)
            LOG("[ct-camera] mouse %.2f %.2f %s: yaw %.2f (shown %.2f), pitch %.2f (shown %.2f, range %.1f..%.1f)\n", dh,
                dv, can ? "turns" : "held back", f[0xf4 / 4], f[0xfc / 4], f[0xf0 / 4], f[0xf8 / 4],
                f[0xe8 / 4] - f[0x100 / 4], f[0xec / 4] - f[0x100 / 4]);
    }
    bool zoom = guest_ptr(self, 0x240);
    if (zoom) wheel_zoom_before(self);
    original_brigade_update(c);
    if (zoom) wheel_zoom_after(self);
}

// The mouse in first person (the minecart): the mouse, held without a button while this camera runs (input.c
// ct_first_person: marked here each update), turns CameraPoserSubjective, whose
// update (virtual) reads the right stick (kp::tryGetKinopioCameraInputStickDir) as a yaw speed that grows while held
// (+0x170, -1 .. -3 degrees a frame) added to the yaw +0x158 (growing to the left, as the follow camera's), and a
// pitch +0x15c (the game's: from the base +0x14c, the sum kept within +0xd0 .. +0xd4, growing downwards) that the
// view's pitch +0x174 follows by at most 1.5 degrees a frame. Here each update takes the mouse's movement as degrees
// (input.c input_mouse_direct, as the follow camera: speed, inversion and smoothing from Controls) and adds it to yaw
// and pitch - to the view's pitch too, so it turns at once - with the game's minecart "reverse vertical" option
// (al::CameraFlagCtrl +4, the poser's +0x88 -> +0x18) as for the stick. The gyro (gyro_cameras) turns the view on top.
static GuestFn original_subjective_update;
// The touchpad turns it too (a finger's movement, as the mouse's: the view goes on from where it is, the gyro on top):
// a swipe across the whole touchpad turns it TOUCHPAD_FP_DEG degrees (times CTOAD_CT_TOUCHPAD_SPEED), up and down as
// far for the same distance on the touchpad (about half as tall as wide). ct_drc_diff_angle leaves the touchpad to it
// in first person.
#define TOUCHPAD_FP_DEG 120.0f
static float touchpad_speed(void) {
    static float k = 0;
    if (!k) { const char *e = getenv("CTOAD_CT_TOUCHPAD_SPEED"); k = e && atoi(e) > 0 ? atoi(e) / 100.0f : 1; }
    return k;
}
_Atomic uint64_t g_ct_first_person_ns;  // (input.c ct_first_person too) the last update of the first-person camera
static bool first_person_now(void) { return plat_now_ns() - atomic_load(&g_ct_first_person_ns) < 200000000ull; }
// The minecart aimed with the cursor (ct_is_multi; the owner's choice: always, no menu option - CTOAD_CT_TRUCK_CURSOR=0
// gives back the game's one-player first-person aiming, for tests): its camera's and its last updates; while both run
// the first-person camera is the minecart's, not a view to turn
static _Atomic uint64_t subjective_ns, truck_ns;
static bool truck_cursor_on(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("CTOAD_CT_TRUCK_CURSOR"); on = !e || atoi(e) != 0; }
    return on;
}
static bool truck_cursor_riding(void) {
    uint64_t now = plat_now_ns();
    return truck_cursor_on() && now - atomic_load(&truck_ns) < 200000000ull && now - atomic_load(&subjective_ns) < 200000000ull;
}
bool ct_truck_cursor_riding(void) { return truck_cursor_riding(); }  // (input.c: the left click throws there)
static void subjective_update(Cpu *c) {
    extern bool input_ct_touchpad(float *dx, float *dy);
    atomic_store(&subjective_ns, plat_now_ns());
    // (a minecart aimed with the cursor: the pointer and the touchpad aim the cursor, the mouse dragged with its right
    // button turns the camera - as in the levels)
    bool cursor = truck_cursor_riding();
    if (!cursor) atomic_store(&g_ct_first_person_ns, plat_now_ns());
    uint64_t self = c->x[0];
    extern bool input_mouse_direct(float *dh, float *dv);
    float dh = 0, dv = 0, tx = 0, ty = 0;
    if (!input_mouse_direct(&dh, &dv)) dh = dv = 0;
    if (!cursor) input_ct_touchpad(&tx, &ty);
    dh -= tx * TOUCHPAD_FP_DEG * touchpad_speed();  // (the yaw grows to the left)
    dv += ty * TOUCHPAD_FP_DEG * 0.5f * touchpad_speed();
    if (guest_ptr(self, 0x180) && (dh || dv)) {
        float *f = (float *)(uintptr_t)self;  // (index = offset / 4)
        uint64_t holder = *(uint64_t *)(uintptr_t)(self + 0x88), flags = guest_ptr(holder, 0x20) ? *(uint64_t *)(uintptr_t)(holder + 0x18) : 0;
        if (guest_ptr(flags, 5) && ((const uint8_t *)(uintptr_t)flags)[4]) dv = -dv;
        float yaw = fmodf(f[0x158 / 4] + dh, 360.0f);
        f[0x158 / 4] = yaw < 0 ? yaw + 360.0f : yaw;
        float base = f[0x14c / 4], lo = f[0xd0 / 4] - base, hi = f[0xd4 / 4] - base, pitch = f[0x15c / 4];
        float t = pitch + dv;
        if (dv < 0 && t < lo) t = pitch < lo ? pitch : lo;  // (never further out than it already is)
        if (dv > 0 && t > hi) t = pitch > hi ? pitch : hi;
        f[0x15c / 4] = t, f[0x174 / 4] += t - pitch;
        static int lg = -1;
        if (lg < 0) lg = getenv("CTOAD_LOG_CAMERA") != NULL;
        static unsigned n;
        if (lg && n++ % 10 == 0)
            LOG("[ct-camera] first person: mouse / touchpad %.2f %.2f: yaw %.2f, pitch %.2f (view %.2f, range %.1f..%.1f)\n", dh, dv,
                f[0x158 / 4], f[0x15c / 4], f[0x174 / 4], lo, hi);
    }
    original_subjective_update(c);
}

// The minecart's sight in the third-person view: Truck::control (virtual) starts SightMark's layout action each frame,
// "Truck1" in first person, "Truck2" (SightMark::changeTruckTps) while the minecart's camera is in its third-person
// mode (kp::isCurrentDrcCameraSubjectiveTpsMode) - and Truck2 has no aiming circle: on a Switch in the hands the
// player touches where to throw. Here the turnips go where the view looks, as in first person (the mouse's cursor in
// the middle, the gyro turning the view), so after each control in that mode Truck1 is started again: the circle
// shows where Toad aims (owner's report: without it, hard to tell). The sight: Truck +0x180. CTOAD_CT_TPS_SIGHT=0: as the game.
// In third person the circle is smaller (owner: first person's size is too big there): its pane "Truck" (the one
// SightMark::tryHideAiming hides; the layout: SightMark +8) scaled with al::setPaneLocalScale, eased to
// CTOAD_CT_TPS_SIGHT_SCALE percent (70: the ring is a texture, its line thins with it - 50 was too thin) going in and back to 100% going out, over about 10 frames.
static GuestFn original_truck_control;
static uint64_t fn_tps_mode, fn_sight_subjective, fn_pane_scale, truck_pane_name;
static void sight_scale(Cpu *c, uint64_t sight, bool tps) {
    static float k = -1, cur = 1;
    if (k < 0) {
        const char *e = getenv("CTOAD_CT_TPS_SIGHT_SCALE");
        k = e && atoi(e) > 0 ? atoi(e) / 100.0f : 0.7f;
    }
    float want = tps ? k : 1.0f;
    if (cur == want && !tps) return;  // (first person at full size: the pane as the game has it)
    cur += (want - cur) * 0.25f;
    if (fabsf(want - cur) < 0.005f) cur = want;
    uint64_t sp = c->sp;
    c->sp -= 16;
    float *v = (float *)(uintptr_t)c->sp;
    v[0] = v[1] = cur;
    c->x[0] = sight + 8, c->x[1] = truck_pane_name, c->x[2] = c->sp;
    guest_call(c, fn_pane_scale);
    c->sp = sp;
}
static void truck_control(Cpu *c) {
    uint64_t self = c->x[0];
    atomic_store(&truck_ns, plat_now_ns());
    original_truck_control(c);
    if (truck_cursor_on()) return;  // (aimed with the cursor: the game's own two-player sight)
    uint64_t sight = guest_ptr(self, 0x188) ? *(uint64_t *)(uintptr_t)(self + 0x180) : 0;
    if (!guest_ptr(sight, 0x140)) return;
    c->x[0] = self + 0x30;
    guest_call(c, fn_tps_mode);
    bool tps = c->x[0] & 1;
    static int was = -1;
    if (tps != was) {
        was = tps;
        static int lg = -1;
        if (lg < 0) lg = getenv("CTOAD_LOG_CAMERA") != NULL;
        if (lg) LOG("[ct] minecart: %s\n", tps ? "third person (the first-person sight kept)" : "first person");
    }
    if (tps) {
        c->x[0] = sight;
        guest_call(c, fn_sight_subjective);
    }
    if (fn_pane_scale && truck_pane_name) sight_scale(c, sight, tps);
}

// The minecart aims with the gyro. The game turns its gyro cameras on in the handheld mode only (StageScene::control
// sets the camera flags each frame - al::CameraFlagCtrl +2 "gyro", the level's camera, and +3 "subjective gyro", the
// first-person views: the minecart's - both off unless al::isPadTypeHandheld). Here the game is always docked (the TV
// mode: services/am.c, owner 2026-12-05), so with a gyro (input.c input_ct_gyro: Motion controls on) the first-person
// one is turned on again, after control and before the play nerve updates the cameras: the minecart's view follows
// the controller's turns, as on a Switch held in the hands. The level's camera stays as the game has it, off (owner's
// choice: turning a level with the gyro is uncomfortable; the gyro aims the cursor there). The flags: StageScene +0x90
// (LiveActorKit) +0x28 +0x48. CTOAD_CT_GYRO_CAMERA=0: the minecart aims with the stick only.
static void gyro_cameras(uint64_t scene) {
    extern bool input_ct_gyro(void);
    static int on_env = -1;
    if (on_env < 0) { const char *e = getenv("CTOAD_CT_GYRO_CAMERA"); on_env = !e || atoi(e) != 0; }
    uint64_t k, d, f;
    if (!on_env || !guest_ptr(scene, 0x98) || !guest_ptr(k = *(uint64_t *)(uintptr_t)(scene + 0x90), 0x30) ||
        !guest_ptr(d = *(uint64_t *)(uintptr_t)(k + 0x28), 0x50) || !guest_ptr(f = *(uint64_t *)(uintptr_t)(d + 0x48), 4)) return;
    bool on = input_ct_gyro();
    static int was = -1;
    if (on != was) was = on, LOG("[ct] minecart's first-person view: %s\n", on ? "the gyro aims it" : "the stick only (no gyro)");
    if (on) ((uint8_t *)(uintptr_t)f)[3] = 1;
}

// Playing a level (StageScene::exePlay, its nerve's step, every frame while a level is played - not in the pause menu,
// the course select or the title): what tells the mouse it's in play rather than in a menu (input.c in_game_menu) -
// the pointer touches, the right button drags the camera. (The camera's update isn't that signal: the game runs it
// only while it is the active camera: at a level's start another holds the view until the right stick moves - the
// mouse is that stick until this camera runs, input.c mouse_stick.)
// No cursor without something to aim it. In the TV mode the game shows its gyro cursor always (kp::isGyroCursorAlwaysOn:
// a byte at main +0x1006e68, set when a level starts; the game never changes it) or while ZR is held. Each frame of play
// that flag follows input.c input_ct_cursor_aimable: on with the mouse or a controller whose gyro is on, off with a
// controller without a gyro (or with Motion controls off) - its cursor would stay in the middle of the screen.
// CTOAD_CT_CURSOR_ALWAYS=1 leaves the flag as the game has it.
static uint8_t *cursor_always_on;
static _Atomic int tp_holding;  // (something without pointer states of its own held - its R2 state, 0 none: ct_touch_trig)
static _Atomic uint64_t tp_state_ns;  // (the pointer's last state of its own: tp_hook*)
static void quiet_touch_check(void);
static GuestFn original_stage_play;
// The levels at the game's full resolution (owner 2026-12-07: "que se quede a la resolución que elijo en el menú"):
// StageScene::init turns its stress director's quality control on (al::GraphicsStressDirector::setQualityControlEnable),
// and with it on getBufferSizeX/Y cap the scene at 132 of 160 units when the level's stress parameters say so - each
// level drew at 1584x896 instead of the menus' 1920x1080. Wrapped by the generator (tools/gen.py
// ORIGINAL_WRAPPERS_BY_BUILD: StageScene::init calls it directly); the control always off: the scene keeps the size the
// window's resolution setting scales. CTOAD_CT_GAME_QUALITY=1: as the game asks.
void ct_quality_control(Cpu *c, GuestFn original) {
    static int game = -1;
    if (game < 0) { const char *e = getenv("CTOAD_CT_GAME_QUALITY"); game = e && atoi(e) != 0; }
    static int n;
    if (n++ < 4) LOG("[ct] the game's quality control: %s asked, %s\n", (c->x[1] & 1) ? "on" : "off",
                     game ? "as asked (CTOAD_CT_GAME_QUALITY)" : "kept off (full resolution)");
    if (!game) c->x[1] = 0;
    original(c);
}

static void stage_play(Cpu *c) {
    extern void input_game_playing(void);
    extern bool input_ct_cursor_aimable(void);
    input_game_playing();
    if (atomic_load(&tp_holding)) {  // (R2's feel while it is held: ct_touch_trig; ZR let go ends it)
        extern uint64_t input_buttons_now(void);
        // (a pointer state of its own running - within 0.1 s - comes first: the piranha plant stroked after ZR landed
        // on the scenery behind it felt as scenery, owner 2026-12-07; its end gives the feel back)
        if (!(input_buttons_now() >> BIND_ZR & 1)) atomic_store(&tp_holding, 0);
        else if (plat_now_ns() - atomic_load(&tp_state_ns) > 100000000ull) renhdrum_ct_pointer(atomic_load(&tp_holding));
    }
    quiet_touch_check();
    if (cursor_always_on) {
        uint8_t want = input_ct_cursor_aimable();
        if (*cursor_always_on != want) {
            *cursor_always_on = want;
            static int lg = -1;
            if (lg < 0) lg = getenv("CTOAD_LOG_CURSOR") != NULL;
            if (lg) LOG("[ct] gyro cursor %s\n", want ? "on (mouse or gyro)" : "off (no gyro to aim it)");
        }
    }
    static bool once;
    if (!once) once = true, LOG("[ct] a level is played (StageScene::exePlay)\n");
    {   // (the minecart aims with the gyro: gyro_cameras)
        uint64_t scene = guest_ptr(c->x[1], 8) ? *(uint64_t *)(uintptr_t)c->x[1] : 0;
        gyro_cameras(scene);
    }
    original_stage_play(c);
}

// No VR Mode (the owner's choice: no headset; nothing on a PC plays Labo VR's split picture) and no eShop button (it
// opens the console's shop: here the game hung, no frame after the touch): the title menu (SeasonSelect) has its "VR"
// and "eShop" buttons hidden - with the game's own ButtonSquareIconParts::hide, as it does itself in
// SeasonSelect::appear - and not valid (+0x129, isValid), so the cursor, a click or a touch can't take it. Done after
// each SeasonSelect::appear (virtual). The buttons' group: SeasonSelect +0x148. CTOAD_CT_VR=1 leaves VR's.
static GuestFn original_season_appear;
static uint64_t hidden_names[2], get_button, button_hide;  // (guest strings: main's own "VR" / "eShop"; 0: kept)
static void season_appear(Cpu *c) {
    uint64_t self = c->x[0];
    original_season_appear(c);
    uint64_t group = guest_ptr(self, 0x150) ? *(uint64_t *)(uintptr_t)(self + 0x148) : 0;
    if (!guest_ptr(group, 8)) return;
    for (int i = 0; i < 2; i++) {
        if (!hidden_names[i]) continue;
        c->x[0] = group, c->x[1] = hidden_names[i];
        guest_call(c, get_button);
        uint64_t btn = c->x[0];
        const char *name = (const char *)(uintptr_t)hidden_names[i];
        if (!guest_ptr(btn, 0x130)) { LOG("[ct] title menu: no %s button found\n", name); continue; }
        c->x[0] = btn;
        guest_call(c, button_hide);
        *(uint8_t *)(uintptr_t)(btn + 0x129) = 0;
        static int nlog;
        if (nlog++ < 6) LOG("[ct] title menu: %s button hidden\n", name);
    }
}

// The gyro cursor with the mouse. In the TV mode the game aims a cursor with the controller's motion (shown while ZR is
// held): DrcAssistDirector::update calls calcJoyConDiffAngle, which turns the controller's pose into two angles (+0xa8
// across, +0xac up; +0xb0 the roll), and puts the cursor at x = W (s/2 + across) / s, y = H (t/2 - up) / t (W x H the
// layout display, s and t the angles the screen spans: main +0xd16b58 / +0xd16d60 for a pair of Joy-Cons or shared play,
// else +0xd16d80 / +0xd16eb0). With the keyboard and mouse in use (input.c input_ct_mouse_cursor) the angles are the
// ones that put the cursor under the mouse pointer instead; with a controller its motion aims, as on a Switch.
// calcJoyConDiffAngle is called directly, not through a vtable: the generator wraps it (tools/gen.py
// ORIGINAL_WRAPPERS_BY_BUILD), so this needs the game code generated since. CTOAD_CT_MOUSE_CURSOR=0: the gyro only.
static uint64_t ct_main_base, fn_is_joy_dual, fn_shared_play;
// The angles the screen spans (s across, t up) for this controller
static void cursor_span(Cpu *c, float *s, float *t) {
    c->x[0] = 0xffffffffu;
    guest_call(c, fn_is_joy_dual);
    bool alt = c->x[0] & 1;
    if (!alt) {
        guest_call(c, fn_shared_play);
        alt = c->x[0] & 1;
    }
    *s = *(const float *)(uintptr_t)(ct_main_base + (alt ? 0xd16b58 : 0xd16d80));
    *t = *(const float *)(uintptr_t)(ct_main_base + (alt ? 0xd16d60 : 0xd16eb0));
}
// With a controller the touchpad moves the cursor too, like a laptop's (input.c input_ct_touchpad): while a finger is
// on it the cursor follows the finger alone, and the motion goes on from where the finger left it - an offset added to
// the motion's angles, kept until the game re-centres the cursor (its base pose, +0x6c .. +0x9c, changes: calcJoyConBaseAngle).
// A swipe across the whole touchpad moves the cursor across the screen; up and down as far for the same distance on
// the touchpad (about half as tall as wide). CTOAD_CT_TOUCHPAD_SPEED=<percent> (100).
// Going from the mouse to the controller the cursor stays where the mouse left it, as the motion goes on from where the
// touchpad left it: the same offset, set at the first controller frame (and the game's edge push cleared then).
// Two players (the game's two-player modes): each has its cursor - a DrcAssistDirector whose controller port is +0xd4.
// Player 1's (the main controller port, al::getMainControllerPort) takes the mouse and player 1's touchpad; player 2's
// takes player 2's touchpad (input_players.c input_p2_touchpad) and its own controller's motion (the game reads it
// itself: input.c player 2's six-axis states). The state below is kept per player.
static uint64_t fn_main_port, fn_shared_port;
static bool shared_ok;  // (SharedPlayDirector::get checked at boot)
// The assist mode (the game's "shared play": player 1 moves Toad, player 2 aims the cursor and throws turnips; on a
// Switch one Joy-Con each): SharedPlayDirector's state (its singleton: the pointer at main +0x10694b0, as
// SharedPlayDirector::get loads it; the state its first int, 1: on - kp::isEnableSharedPlay). input.c reports a
// Joy-Con (L) for player 1 and a Joy-Con (R) for player 2 while it is on: the game checks for single Joy-Cons
// (ControllerConnectChecker: al::isPadTypeJoySingle) and, with two Pro Controllers, kept asking - a blank screen.
bool ct_shared_play(void) {
    if (!shared_ok || !ct_main_base) return false;
    uint64_t var = *(uint64_t *)(uintptr_t)(ct_main_base + 0x10694b0);
    if (!guest_ptr(var, 8)) return false;
    uint64_t inst = *(uint64_t *)(uintptr_t)var;
    return guest_ptr(inst, 4) && *(int32_t *)(uintptr_t)inst == 1;
}
static struct { uint64_t self; uint8_t base[52]; float off[2], shown[2]; bool mouse, from_mouse; } tps[2];
// The base pose kept (+0x6c .. +0xa0) to see the game re-centre. Without a gyro feeding it (Motion controls off) the
// pose never changes and a re-centre wrote the same bytes: the touchpad's / stick's offset stayed and the cursor went
// back at once (owner 2026-12-06). So the base's first angle (+0x9c, from calcJoyConBaseAngle) gets its lowest bit
// flipped here - a millionth of a degree - and any re-centre, writing it again, differs from the copy.
// The cursor where the mouse left it, nothing having moved it since, no gyro aiming it (input.c drops the game's
// re-centre button then)
bool ct_cursor_mouse_placed(void) {
    extern bool input_ct_gyro(void);
    return tps[0].from_mouse && !input_ct_gyro();
}
static void keep_base(__typeof__(tps[0]) *tp, uint64_t self) {
    uint32_t *a = (uint32_t *)(uintptr_t)(self + 0x9c);
    *a ^= 1;
    memcpy(tp->base, (const void *)(uintptr_t)(self + 0x6c), sizeof tp->base);
}

// The minecart aimed with the cursor in one-player games (always: truck_cursor_on). In two-player
// mode the game rides it differently: the camera stays free and each player throws turnips where their cursor points
// (Truck::launchBullet: kp::activateTurnipLauncher per player, the sight hidden). kp::isMultiPlayerMode is wrapped by
// the generator (tools/gen.py ORIGINAL_WRAPPERS_BY_BUILD) and answers yes to the calls that decide that - the
// minecart's own (Truck), and, while one is ridden, its camera's stick (CameraPoserSubjective::update) and player 1's
// cursor (DrcAssistDirector::update) - and nothing else: the rest of the game stays one-player. Not:
// - the camera's other call: two players are kept in first person there (+0x1b1 cleared), one switches with X;
// - Truck::control's 90 frames after getting on: one player gets X's view switch then (validateChangeTps), two don't;
// - another port's cursor: two players turn on every port's, and player 2's would show for a moment.
static const uint32_t truck_multi_calls[] = {  // (return addresses: main offsets after the bl)
    0x1aa830, 0x1aa884, 0x1aa8ac, 0x1ab068, 0x1ab198, 0x1aba2c, 0x1abe88};  // Truck::*
static const uint32_t ride_multi_calls[] = {0x239a0};  // CameraPoserSubjective::update
static const uint32_t cursor_multi_calls[] = {          // DrcAssistDirector::update (x19 the director)
    0x127a6c, 0x127a8c, 0x127c08, 0x127c84, 0x127d14, 0x127d58, 0x1286a8, 0x1286e0};
void ct_is_multi(Cpu *c, GuestFn original) {
    uint64_t ret = c->x[30];
    original(c);
    if ((c->x[0] & 1) || !truck_cursor_on() || !ct_main_base) return;
    uint64_t off = ret - ct_main_base;
    for (unsigned i = 0; i < sizeof truck_multi_calls / sizeof *truck_multi_calls; i++)
        if (off == truck_multi_calls[i]) { c->x[0] = 1; return; }
    if (!truck_cursor_riding()) return;
    for (unsigned i = 0; i < sizeof ride_multi_calls / sizeof *ride_multi_calls; i++)
        if (off == ride_multi_calls[i]) { c->x[0] = 1; return; }
    for (unsigned i = 0; i < sizeof cursor_multi_calls / sizeof *cursor_multi_calls; i++)
        if (off == cursor_multi_calls[i]) {
            uint64_t dir = c->x[19];
            if (!fn_main_port || !guest_ptr(dir, 0xd8)) return;
            guest_call(c, fn_main_port);  // (only player 1's cursor)
            c->x[0] = *(int32_t *)(uintptr_t)(dir + 0xd4) == (int32_t)c->x[0];
            return;
        }
}
void ct_drc_diff_angle(Cpu *c, GuestFn original) {
    extern bool input_ct_mouse_cursor(float *u, float *v);
    extern bool input_ct_touchpad(float *dx, float *dy);
    extern bool input_p2_touchpad(float *dx, float *dy);
    static int on = -1;
    float speed = touchpad_speed();
    if (on < 0) {
        const char *e = getenv("CTOAD_CT_MOUSE_CURSOR");
        on = (!e || atoi(e) != 0) && ct_main_base && fn_is_joy_dual && fn_shared_play;
        LOG("[ct] gyro cursor: %s\n", on ? "the mouse aims it with the keyboard and mouse, the touchpad moves it" :
                                           "the controller's motion only");
    }
    uint64_t self = c->x[0];
    if (!on || !guest_ptr(self, 0xd8)) { original(c); return; }
    int port = *(int32_t *)(uintptr_t)(self + 0xd4), main_port = 0;
    if (fn_main_port) { guest_call(c, fn_main_port); main_port = (int32_t)c->x[0]; c->x[0] = self; }
    // (the assist mode: the cursor reads the shared play port's controller, as calcJoyConDiffAngle does)
    if (fn_shared_port && ct_shared_play()) { guest_call(c, fn_shared_port); port = (int32_t)c->x[0]; c->x[0] = self; }
    bool p2 = port >= 0 && port != main_port;  // (player 2's cursor)
    __typeof__(tps[0]) *tp = &tps[p2];
    static int lg = -1;
    if (lg < 0) lg = getenv("CTOAD_LOG_CURSOR") != NULL;
    static unsigned n;
    float *f = (float *)(uintptr_t)(self + 0xa8), s, t, u, v;
    if (!p2 && input_ct_mouse_cursor(&u, &v)) {
        cursor_span(c, &s, &t);
        f[0] = (u - 0.5f) * s, f[1] = (0.5f - v) * t, f[2] = 0;
        // (and none of the edge push: when the motion pushes the cursor past the screen's edge the game keeps the excess
        // (+0x60 / +0x64, updateZeroPushAmount) and takes it off the cursor's place until the next re-centring, so the
        // cursor leaves the edge as soon as the controller turns back. Left from a controller's turn, it put the mouse's
        // cursor that far off the pointer.)
        ((float *)(uintptr_t)(self + 0x60))[0] = ((float *)(uintptr_t)(self + 0x60))[1] = 0;
        tp->self = self, keep_base(tp, self);
        tp->shown[0] = f[0], tp->shown[1] = f[1], tp->mouse = tp->from_mouse = true;
        if (lg && n++ % 30 == 0) LOG("[ct] mouse cursor at %.3f %.3f: angles %.2f %.2f (span %.2f x %.2f)\n", u, v, f[0], f[1], s, t);
        return;
    }
    original(c);  // (the motion's angles)
    // (player 1 aiming with the stick or the touchpad - input.c input_ct_aim, owner 2026-12-07: one way at a time - the
    // gyro left out: the cursor is only the offset below)
    extern int input_ct_aim(void);
    if (!p2 && input_ct_aim() != 0) {
        f[0] = f[1] = f[2] = 0;
        ((float *)(uintptr_t)(self + 0x60))[0] = ((float *)(uintptr_t)(self + 0x60))[1] = 0;
    }
    const uint8_t *base = (const uint8_t *)(uintptr_t)(self + 0x6c);
    // (the cursor where the mouse left it, nothing else having moved it since, and no gyro: the game's re-centre - Plus,
    // the right stick's click - is ignored; with the mouse the cursor isn't re-centred: owner 2026-12-06)
    extern bool input_ct_gyro(void);
    bool keep = tp->self == self && tp->from_mouse && !input_ct_gyro();
    if (tp->self != self || memcmp(tp->base, base, sizeof tp->base)) {
        if (lg && tp->self == self && (tp->off[0] || tp->off[1] || tp->mouse))
            LOG("[ct] cursor: re-centred by the game%s\n", keep ? " - ignored, the mouse placed it" : "");
        tp->self = self, keep_base(tp, self);
        if (!keep) tp->off[0] = tp->off[1] = 0, tp->mouse = tp->from_mouse = false;
    }
    if (tp->mouse) {  // (the mouse used last: the cursor goes on from its place)
        tp->mouse = false;
        tp->off[0] = tp->shown[0] - f[0], tp->off[1] = tp->shown[1] - f[1];
        ((float *)(uintptr_t)(self + 0x60))[0] = ((float *)(uintptr_t)(self + 0x60))[1] = 0;
        if (lg) LOG("[ct] cursor: from the mouse to the controller at %.2f %.2f\n", tp->shown[0], tp->shown[1]);
    }
    float dx = 0, dy = 0;
    // (the right stick, ZL held - input.c input_ct_stick_cursor)
    extern bool input_ct_stick_cursor(float *dx, float *dy);
    if (!p2 && !first_person_now() && input_ct_stick_cursor(&dx, &dy) && (dx || dy)) {
        cursor_span(c, &s, &t);
        float ax = fmaxf(-s / 2, fminf(s / 2, tp->shown[0] + dx * s)), ay = fmaxf(-t / 2, fminf(t / 2, tp->shown[1] + dy * t));
        tp->off[0] = ax - f[0], tp->off[1] = ay - f[1];
        tp->shown[0] = ax, tp->shown[1] = ay;  // (the touchpad below goes on from there)
        tp->from_mouse = false;
        if (lg && n++ % 10 == 0) LOG("[ct] stick cursor %+.3f %+.3f: cursor angles %.2f %.2f\n", dx, dy, ax, ay);
    }
    dx = dy = 0;
    bool down = p2 ? input_p2_touchpad(&dx, &dy)
                   : !first_person_now() && input_ct_touchpad(&dx, &dy);  // (in first person the touchpad turns the view)
    if (!p2 && input_ct_aim() != 2) down = false, dx = dy = 0;  // (player 1: the touchpad aims only when chosen)
    if (down || dx || dy) {
        cursor_span(c, &s, &t);
        float ax = tp->shown[0] + dx * speed * s, ay = tp->shown[1] - dy * speed * 0.5f * (16.0f / 9.0f) * t;
        ax = fmaxf(-s / 2, fminf(s / 2, ax)), ay = fmaxf(-t / 2, fminf(t / 2, ay));
        tp->off[0] = ax - f[0], tp->off[1] = ay - f[1];
        if (dx || dy) tp->from_mouse = false;
        if (lg && (dx || dy) && n++ % 10 == 0) LOG("[ct] player %d touchpad %+.3f %+.3f: cursor angles %.2f %.2f\n", p2 + 1, dx, dy, ax, ay);
    }
    f[0] += tp->off[0], f[1] += tp->off[1];
    tp->shown[0] = f[0], tp->shown[1] = f[1];
}

// al::sendMsgTouchAssistTrig(receiver, sender): ZR pressed on something (the touch pointer's checkTouchFlag sends it),
// wrapped by the generator (tools/gen.py ORIGINAL_WRAPPERS_BY_BUILD). Some things the cursor holds have no pointer
// state of their own - KyoroHei, the wall-like Shy Guy (owner 2026-12-06: R2 felt nothing there): the pointer just
// waits while ZR stays held. So the press knocks R2, and from then until ZR is let go R2 feels as the thing's class
// says (stage_play reports it each frame) - owner 2026-12-07; the pointer's own states meanwhile come first but don't
// end it (NukkunHole: its ~0.6 s stroke as it came out left R2 quiet after):
// - KyoroHei, and NukkunHole (the enemy hiding in a hole, as a plant: its stroke state lasts ~0.6 s when it comes out,
//   R2 went quiet while it was held hidden - owner 2026-12-07): a stroked Shy Guy (owner: "the same as the Shy Guy");
// - al::FixedMapParts, the level's fixed scenery: a light, steady feel (RH_TP_SCENERY), some feedback;
// - anything else (switches, panels, gates, moving parts...): the knock only.
// A Shy Guy itself has none of these: its knock / stroke states are its own. CTOAD_LOG_TRIGGER=1 logs what was
// pressed on (the receiving sensor's host, +0x40: its vtable as a main offset - tools/sym.py names it).
static void actor_class(uint64_t host, char *out, size_t n);
void ct_touch_trig(Cpu *c, GuestFn original) {
    uint64_t host = guest_ptr(c->x[0], 0x48) ? *(uint64_t *)(uintptr_t)(c->x[0] + 0x40) : 0;
    original(c);
    if (!host) return;
    char cls[64];
    actor_class(host, cls, sizeof cls);
    bool enemy = !strcmp(cls, "KyoroHei") || !strcmp(cls, "NukkunHole");
    atomic_store(&tp_holding, enemy ? RH_TP_STROKE : !strcmp(cls, "al::FixedMapParts") ? RH_TP_SCENERY : 0);
    renhdrum_ct_pointer(RH_TP_TOUCH);
    extern void ct_quiet_touch(uint64_t host);
    ct_quiet_touch(host);
    static int lg = -1;
    if (lg < 0) lg = getenv("CTOAD_LOG_TRIGGER") != NULL;
    uint64_t vt = guest_ptr(host, 8) ? *(uint64_t *)(uintptr_t)host : 0;
    if (lg && ct_main_base)
        LOG("[trigger] ZR on actor %llx: %s (vtable main+%llx)\n", (unsigned long long)host, cls,
            (unsigned long long)(vt ? vt - ct_main_base : 0));
}

// Things touched (ZR, ct_touch_trig) whose pointer then ran none of its own states within 0.3 s - as KyoroHei, the
// wall-like Shy Guy: R2 feels them by their class there, the knock for any other (owner 2026-12-07: find the others
// in normal play, not each enemy by hand). Logged once per class, always: "[trigger] no pointer state: <class>" - the
// class from its vtable's symbol (loader_object_at).
// Things the pointer touches without that message don't show here.
static _Atomic uint64_t quiet_host, quiet_ns;
void ct_quiet_touch(uint64_t host) { atomic_store(&quiet_ns, plat_now_ns()), atomic_store(&quiet_host, host); }
static void actor_class(uint64_t host, char *out, size_t n) {
    snprintf(out, n, "?");
    uint64_t vt = guest_ptr(host, 8) ? *(uint64_t *)(uintptr_t)host : 0;
    const char *nm = vt ? loader_object_at(vt, NULL) : NULL;  // ("_ZTV" + the class, mangled: 8KyoroHei, N2al13FixedMapPartsE)
    if (!nm || strncmp(nm, "_ZTV", 4)) return;
    const char *q = nm + 4;
    bool nested = *q == 'N';
    if (nested) q++;
    size_t o = 0;
    while (*q >= '0' && *q <= '9' && o + 1 < n) {
        int l = atoi(q);
        while (*q >= '0' && *q <= '9') q++;
        o += snprintf(out + o, n - o, "%s%.*s", o ? "::" : "", l, q);
        q += l;
        if (!nested || o >= n) break;
    }
}
static void quiet_touch_check(void) {
    uint64_t host = atomic_load(&quiet_host), t = atomic_load(&quiet_ns), now = plat_now_ns();
    if (!host || now - t < 300000000ull) return;
    atomic_store(&quiet_host, 0);
    if (atomic_load(&tp_state_ns) >= t) return;  // (a state of its own: the pointer's effect)
    uint64_t vt = guest_ptr(host, 8) ? *(uint64_t *)(uintptr_t)host : 0;
    static uint64_t seen[64];
    static int nseen;
    for (int i = 0; i < nseen; i++) if (seen[i] == vt) return;
    if (nseen < 64) seen[nseen++] = vt;
    char cls[64];
    actor_class(host, cls, sizeof cls);
    LOG("[trigger] no pointer state: %s (vtable main+%llx)\n", cls,
        (unsigned long long)(vt && ct_main_base ? vt - ct_main_base : 0));
}

// The settings Captain Toad's menu doesn't show (runtime/ui/menu.mm: Odyssey's own code, or effects found by how
// Odyssey draws them) kept at the Switch's, whatever a settings file says: none of them is tested on this game.
void ct_settings(void) {  // (also after the menu's Restore defaults)
    g_settings.temporal_off = 1;           // (DLSS, FSR 2-4, XeSS: they need the camera Odyssey's code hands over)
    g_settings.frame_gen = FG_OFF;
    g_settings.ambient_occlusion = 0;      // (the same camera)
#ifndef __APPLE__
    if (g_settings.upscaler != UPSCALE_FSR1) g_settings.upscaler = UPSCALE_BILINEAR;
#endif
    g_settings.aspect = ASPECT_16_9;
    g_settings.bloom_quality = 0;
    g_settings.motion_blur = true;
    g_settings.shadow_soft = 0;
    g_settings.hud_quality = 0;
    g_settings.fast_arrival = false;
    g_settings.frame_rate = FPS_60;
    // (button icons: the Accessibility page's Button prompts, nvn/kbprompts.c.) CTOAD_PROMPTS=switch|xbox|playstation|
    // keyboard: one of them always, whatever the setting (tests)
    if (getenv("CTOAD_PROMPTS")) {
        const char *e = getenv("CTOAD_PROMPTS");
        g_settings.prompts = !strcmp(e, "switch") ? PROMPTS_SWITCH : !strcmp(e, "xbox") ? PROMPTS_XBOX :
                             !strcmp(e, "playstation") ? PROMPTS_PLAYSTATION : !strcmp(e, "keyboard") ? PROMPTS_KEYBOARD : PROMPTS_AUTO;
    }
    g_settings.amiibo = 0;
    g_settings.hdr = false;                // (HDR and colour grading: Odyssey's composite pass, exec.c glow_comp)
    g_settings.grade_exposure = 100;
    g_settings.grade_highlights = g_settings.grade_shadows = g_settings.grade_contrast = 50;
    g_settings.grade_saturation = g_settings.grade_highlight_sat = g_settings.grade_bloom = 50;
    g_settings.grade_blowout = g_settings.grade_flare = 0;
    // (owner 2026-12-06: not in the menu - Discord, and the Performance tab's experimental options, at their defaults)
    g_settings.discord_presence = false;
    g_settings.early_fences = 1;           // (Early frame hand-off: always on)
    g_settings.memory = MEMORY_NORMAL;     // (Memory use: Normal)
    g_settings.low_gpu_memory = false;
    g_settings.warmup = WARMUP_AUTO;       // (Warm-up at start: Short)
    g_settings.record_thread = -1;         // (Auto: off - exec.c dq_enabled)
    g_settings.shader_known_only = false;
    g_settings.shader_preload = false;
}

// The touch pointer's states on the DualSense's R2 trigger (renhdrum.c triggers_frame): DrcTouchPointer's nerves, as
// the game calls them (their execute: virtual, no name - `ldr x0, [x1]; b exeX`, or the state inlined after
// `str x19, [sp, #-0x20]!; ...; ldr x19, [x1]`, each starting its own action: "Throw", "Stroke", "BurnLoop", "Hold"),
// each checked in place. Each reports its state, then runs as before. Also a coin spun with the pointer (owner
// 2026-12-07: it shows, it is held with ZR and spins on): ItemStateAssistRotate's spinning nerve (exeSpin; the
// pointer meanwhile knocks each frame). Its slowing (exeLerp) left out: owner, no slowing feel.
static const struct { uint32_t off; const char *exe; int state; } tp_nerves[] = {
    {0x131090, "_ZN15DrcTouchPointer8exeKnockEv", RH_TP_KNOCK},
    {0x1310a0, "_ZN15DrcTouchPointer16exeGrabItemStartEv", RH_TP_GRAB_START},
    {0x131080, "_ZN15DrcTouchPointer11exeGrabItemEv", RH_TP_GRAB},
    {0x130c80, NULL, RH_TP_THROW},
    {0x130cf0, NULL, RH_TP_STROKE},
    {0x130d50, NULL, RH_TP_BURN},
    {0x130db0, NULL, RH_TP_HOLD},
    {0x14c370, "_ZN21ItemStateAssistRotate7exeSpinEv", RH_TP_SPIN},
};
#define TP_N (int)(sizeof tp_nerves / sizeof tp_nerves[0])
static GuestFn tp_original[TP_N];
#define TP_HOOK(i) \
    static void tp_hook##i(Cpu *c) { \
        atomic_store(&tp_state_ns, plat_now_ns()); \
        renhdrum_ct_pointer(tp_nerves[i].state); tp_original[i](c); \
    }
TP_HOOK(0) TP_HOOK(1) TP_HOOK(2) TP_HOOK(3) TP_HOOK(4) TP_HOOK(5) TP_HOOK(6) TP_HOOK(7)
static void (*const tp_hooks[TP_N])(Cpu *) = {tp_hook0, tp_hook1, tp_hook2, tp_hook3, tp_hook4, tp_hook5, tp_hook6,
                                              tp_hook7};
static void tp_install(Module *m) {
    int n = 0;
    for (int i = 0; m && i < TP_N; i++) {
        uint64_t a = m->base + tp_nerves[i].off;
        const uint32_t *w = (const uint32_t *)(uintptr_t)a;
        bool ok;
        if (tp_nerves[i].exe) {
            uint64_t exe = loader_find_symbol(tp_nerves[i].exe);
            int32_t imm = (int32_t)(w[1] << 6) >> 6;
            ok = exe && w[0] == 0xf9400020u && (w[1] >> 26) == 0x05 && a + 4 + (int64_t)imm * 4 == exe;
        } else
            ok = w[0] == 0xf81e0ff3u && w[3] == 0xf9400033u;
        if (ok && (tp_original[i] = dispatch_lookup(a))) hle_override(a, tp_hooks[i], "Captain Toad: the touch pointer on R2"), n++;
    }
    LOG("[ct] hooks: touch pointer states for the R2 trigger: %d of %d\n", n, TP_N);
}

void ct_boot(void) {
    ct_settings();
    {   // (the names and the "VR" string checked: another build leaves the menu as it is)
        Module *mm = loader_module("main");
        uint64_t app = loader_find_symbol("_ZN12SeasonSelect6appearEv");
        get_button = loader_find_symbol("_ZNK11ButtonGroup9getButtonEPKc");
        button_hide = loader_find_symbol("_ZN21ButtonSquareIconParts4hideEv");
        const char *keep = getenv("CTOAD_CT_VR");
        uint64_t vr = mm ? mm->base + 0xd0303e : 0, shop = mm ? mm->base + 0xcec41c : 0;
        if (vr && !memcmp((const void *)(uintptr_t)vr, "VR", 3) && !(keep && atoi(keep))) hidden_names[0] = vr;
        if (shop && !memcmp((const void *)(uintptr_t)shop, "eShop", 6)) hidden_names[1] = shop;
        if (app && get_button && button_hide && (hidden_names[0] || hidden_names[1]) &&
            (original_season_appear = dispatch_lookup(app)))
            hle_override(app, season_appear, "Captain Toad: no VR Mode / eShop buttons");
        LOG("[ct] hooks: title menu VR Mode button %s, eShop button %s\n",
            original_season_appear && hidden_names[0] ? "hidden" : "kept", original_season_appear && hidden_names[1] ? "hidden" : "kept");
    }
    // (exePlay is reached from its nerve's execute - a virtual function without a name: `ldr x0, [x1]; b exePlay` at
    // main + 0x250550 - which is what the game calls through its vtable; checked against exePlay's own address)
    uint64_t play = loader_find_symbol("_ZN10StageScene7exePlayEv"), nrv = 0;
    Module *m = loader_module("main");
    if (play && m) {
        uint64_t a = m->base + 0x250550;
        const uint32_t *w = (const uint32_t *)(uintptr_t)a;
        int32_t imm = (int32_t)(w[1] << 6) >> 6;
        if (w[0] == 0xf9400020u && (w[1] >> 26) == 0x05 && a + 4 + (int64_t)imm * 4 == play) nrv = a;
    }
    if (nrv && (original_stage_play = dispatch_lookup(nrv))) hle_override(nrv, stage_play, "Captain Toad: a level is played");
    LOG("[ct] hooks: level play %s\n", original_stage_play ? "on" : "off (StageScene's play nerve not found)");
    if (m) ct_main_base = m->base;
    tp_install(m);
    fn_is_joy_dual = loader_find_symbol("_ZN2al16isPadTypeJoyDualEi");
    fn_shared_play = loader_find_symbol("_ZN2kp18isEnableSharedPlayEv");
    fn_main_port = loader_find_symbol("_ZN2al21getMainControllerPortEv");
    fn_shared_port = loader_find_symbol("_ZN2kp27getSharedPlayControllerPortEv");
    {   // (the assist mode's state: SharedPlayDirector::get's own load checked - adrp x8, ...; ldr x8, [x8, #0x4b0])
        uint64_t g = loader_find_symbol("_ZN18SharedPlayDirector3getEv");
        const uint32_t *w = g ? (const uint32_t *)(uintptr_t)g : NULL;
        shared_ok = w && m && g - m->base == 0x2a4db0 && (w[0] & 0x9f00001fu) == 0x90000008u &&
                    (w[1] & 0xffc003ffu) == 0xf9400108u && ((w[1] >> 10) & 0xfff) * 8 == 0x4b0;
        LOG("[ct] hooks: assist mode %s\n", shared_ok ? "Joy-Con styles on" : "not found (SharedPlayDirector differs)");
    }
    {   // (the flag's place checked in kp::isGyroCursorAlwaysOn itself: adrp x8, ...; ldrb w0, [x8, #0xe68])
        uint64_t f = loader_find_symbol("_ZN2kp20isGyroCursorAlwaysOnEv");
        const uint32_t *w = f ? (const uint32_t *)(uintptr_t)f : NULL;
        const char *e = getenv("CTOAD_CT_CURSOR_ALWAYS");
        if (m && w && (w[0] & 0x9f00001fu) == 0x90000008u && (w[1] & 0xffc003ffu) == 0x39400100u &&
            ((w[1] >> 10) & 0xfff) == 0xe68 && f - m->base == 0x27dd90 && !(e && atoi(e)))
            cursor_always_on = (uint8_t *)(uintptr_t)(m->base + 0x1006e68);
        LOG("[ct] hooks: gyro cursor %s\n", cursor_always_on ? "hidden without a gyro or the mouse" : "as the game has it");
    }
    const char *e = getenv("CTOAD_MOUSE_DIRECT");
    uint64_t upd = loader_find_symbol("_ZN25CameraPoserKinopioBrigade6updateEv");
    if ((!e || atoi(e) != 0) && upd && (original_brigade_update = dispatch_lookup(upd)))
        hle_override(upd, brigade_update, "Captain Toad camera: the mouse turns it directly");
    else
        LOG("[ct] mouse camera hook off (%s)\n", e && !atoi(e) ? "CTOAD_MOUSE_DIRECT=0" : "CameraPoserKinopioBrigade::update not found");
    uint64_t sub = loader_find_symbol("_ZN21CameraPoserSubjective6updateEv");
    if ((!e || atoi(e) != 0) && sub && (original_subjective_update = dispatch_lookup(sub)))
        hle_override(sub, subjective_update, "Captain Toad first-person camera: the mouse turns it directly");
    else
        LOG("[ct] first-person mouse camera hook off\n");
    {
        const char *t = getenv("CTOAD_CT_TPS_SIGHT");
        uint64_t ctl = loader_find_symbol("_ZN5Truck7controlEv");
        fn_tps_mode = loader_find_symbol("_ZN2kp35isCurrentDrcCameraSubjectiveTpsModeEPKN2al10IUseCameraE");
        fn_sight_subjective = loader_find_symbol("_ZN9SightMark21changeTruckSubjectiveEv");
        fn_pane_scale = loader_find_symbol("_ZN2al17setPaneLocalScaleEPNS_10IUseLayoutEPKcRKN4sead7Vector2IfEE");
        // (the pane's name: main's own "Truck", as SightMark::tryHideAiming passes it)
        Module *mm = loader_module("main");
        uint64_t nm = mm ? mm->base + 0xce7950 : 0;
        if (nm && !memcmp((const void *)(uintptr_t)nm, "Truck", 6)) truck_pane_name = nm;
        if (!(t && !atoi(t)) && ctl && fn_tps_mode && fn_sight_subjective && (original_truck_control = dispatch_lookup(ctl)))
            hle_override(ctl, truck_control, "Captain Toad minecart: the sight in third person too");
        else
            LOG("[ct] minecart third-person sight hook off\n");
    }
}
