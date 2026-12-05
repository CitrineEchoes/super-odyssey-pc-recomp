// Captain Toad: Treasure Tracker 1.4 (main build 8f75c9b8b7ff69d9): the runtime's hooks for it (main.c ct_boot).
// Found through the main module's own symbols, so nothing here is an address: a missing symbol leaves its hook off.
#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "../rt.h"
#include "../settings.h"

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
    original_brigade_update(c);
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
static GuestFn original_stage_play;
// The level tour (CTOAD_TOUR=1, or <first>:<count> - indexes in the game's level list): records the shaders and
// pipelines every level uses (phase 6, the pipeline seed) without a player. The game (retail 1.4) has no debug level
// select, so it goes through the book like a player: in the book the page is turned (left stick) until it shows the
// tour's next level (CourseBook::getShowPageCourseIndex, despite its name the course id of the page shown, < 1 on a
// page without one; the book: ProductSequence +0xe8 ProductStateCourseSelect -> +0x38 CourseSelectScene -> +0x110
// CourseSelectStateBook -> +0x30) and A starts it; each level is played for a few seconds
// by itself (the camera turned around, a walk, the cursor), then StageScene::retire (as "exit" in the pause menu) goes
// back to the book. Get to the book first (CTOAD_INPUT A presses from the title). The prologue, picture demos and
// game-over minigames are left out (their own paths); locked levels can't be reached (the book doesn't show them).
static uint64_t ct_main_base;  // (main's base)
static uint64_t fn_show_course, fn_retire, fn_is_nerve, fn_is_prologue, fn_is_picture, fn_is_minigame, start_param;
static GuestFn original_seq_stage, original_seq_course_select;
static int tour_on = -1, tour_first, tour_count, tour_n, *tour_courses, tour_at, tour_done;
static int tour_next;  // (the course the book is to start, 0: none)
static void seq_stage(Cpu *c) {  // ProductSequence::exeStage (through its nerve): its start parameter
    uint64_t seq = guest_ptr(c->x[1], 8) ? *(uint64_t *)(uintptr_t)c->x[1] : 0;
    if (guest_ptr(seq, 0xc0)) start_param = *(uint64_t *)(uintptr_t)(seq + 0xb8);
    original_seq_stage(c);
}
static int tour_call(Cpu *c, uint64_t fn, uint64_t a0, uint64_t a1, uint64_t a2) {
    uint64_t save[3] = {c->x[0], c->x[1], c->x[2]};
    c->x[0] = a0, c->x[1] = a1, c->x[2] = a2;
    guest_call(c, fn);
    uint64_t r = c->x[0];
    c->x[0] = save[0], c->x[1] = save[1], c->x[2] = save[2];
    return (int)r;
}
static bool tour_enabled(void) {
    if (tour_on < 0) {
        const char *e = getenv("CTOAD_TOUR");
        tour_on = e && *e && strcmp(e, "0") && fn_show_course && fn_retire && fn_is_nerve && original_seq_course_select;
        if (e && sscanf(e, "%d:%d", &tour_first, &tour_count) != 2) tour_first = 0, tour_count = 1 << 20;
        if (e && *e && strcmp(e, "0") && !tour_on) LOG("[tour] off: the game's functions were not found\n");
    }
    return tour_on;
}
// The game's level list, in book order (once): GameDataHolder +0x18 StageListHolder -> +0 SeasonInfoList {int seasons;
// 16-byte SeasonInfo[] at +8: +4 its level count, +8 its 64-byte StageInfo[], +8 in each the course id}
static void tour_list(Cpu *c, uint64_t holder) {
    if (tour_courses) return;
    tour_courses = calloc(1024, sizeof *tour_courses);
    int seasons = 0;
    uint64_t lh = guest_ptr(holder + 0x18, 8) ? *(uint64_t *)(uintptr_t)(holder + 0x18) : 0;
    uint64_t list = guest_ptr(lh, 8) ? *(uint64_t *)(uintptr_t)lh : 0;
    if (guest_ptr(list, 16)) {
        seasons = *(int32_t *)(uintptr_t)list;
        uint64_t si = *(uint64_t *)(uintptr_t)(list + 8);
        for (int s = 0; s < seasons && guest_ptr(si + 16 * (uint64_t)s, 16); s++) {
            int k = *(int32_t *)(uintptr_t)(si + 16 * s + 4);
            uint64_t st = *(uint64_t *)(uintptr_t)(si + 16 * s + 8);
            for (int i = 0; i < k && tour_n < 1024 && guest_ptr(st + 64 * (uint64_t)i, 64); i++) {
                int id = *(int32_t *)(uintptr_t)(st + 64 * i + 8);
                if (id < 1 || (fn_is_prologue && tour_call(c, fn_is_prologue, holder, (uint64_t)id, 0) & 1) ||
                    (fn_is_picture && tour_call(c, fn_is_picture, holder, (uint64_t)id, 0) & 1) ||
                    (fn_is_minigame && tour_call(c, fn_is_minigame, holder, (uint64_t)id, 0) & 1))
                    continue;
                tour_courses[tour_n++] = id;
            }
        }
    }
    if (tour_first > tour_n) tour_first = tour_n;
    if (tour_count > tour_n - tour_first) tour_count = tour_n - tour_first;
    LOG("[tour] %d seasons, %d levels in the tour (from %d, %d of them)\n", seasons, tour_n, tour_first, tour_count);
    tour_at = tour_first;
    if (tour_count > 0) tour_next = tour_courses[tour_at];
    else tour_done = 1;
}
static int tour_index(int course) {
    for (int i = 0; i < tour_n; i++)
        if (tour_courses[i] == course) return i;
    return -1;
}
// ProductSequence::exeCourseSelect (through its nerve), in the tour: the page turned to the tour's next level, then A
static void seq_course_select(Cpu *c) {
    extern void input_tour_set(uint64_t buttons, int32_t lx, int32_t ly, int32_t rx, int32_t ry);
    uint64_t nerve = c->x[0], seq = guest_ptr(c->x[1], 8) ? *(uint64_t *)(uintptr_t)c->x[1] : 0;
    uint64_t param = guest_ptr(seq, 0xf0) ? *(uint64_t *)(uintptr_t)(seq + 0xb8) : 0;
    uint64_t holder = guest_ptr(param, 16) ? *(uint64_t *)(uintptr_t)(param + 8) : 0;
    if (!tour_enabled() || tour_done || !guest_ptr(holder, 0x20)) { original_seq_course_select(c); return; }
    tour_list(c, holder);
    if (!tour_next) { original_seq_course_select(c); return; }
    static uint64_t t0;
    static int last_shown = -2, dir = 1, turns;
    uint64_t now = plat_now_ns();
    if (!t0) t0 = now, turns = 0;
    double t = (now - t0) / 1e9;
    uint64_t state = *(uint64_t *)(uintptr_t)(seq + 0xe8);
    uint64_t scene = guest_ptr(state, 0x40) ? *(uint64_t *)(uintptr_t)(state + 0x38) : 0;
    uint64_t book_state = guest_ptr(scene, 0x118) ? *(uint64_t *)(uintptr_t)(scene + 0x110) : 0;
    uint64_t book = guest_ptr(book_state, 0x38) ? *(uint64_t *)(uintptr_t)(book_state + 0x30) : 0;
    int shown = guest_ptr(book, 0x168) ? tour_call(c, fn_show_course, book, 0, 0) : -1;
    bool pulse = t > 3 && fmod(t, 1.0) < 0.1;  // (0.1 s in every second, after 3 s: a page turn takes about one)
    static bool was_pulse;
    if (shown != last_shown) LOG("[tour] the book shows course %d (the tour's next: %d)\n", shown, tour_next), last_shown = shown;
    static int presses;
    if (shown != tour_next) presses = 0;
    if (shown == tour_next && pulse && !was_pulse && ++presses > 3) {  // (A doesn't start it: a page that isn't played from the book)
        LOG("[tour] course %d doesn't start from the book: skipped\n", tour_next);
        presses = 0, turns = 0;
        if (++tour_at >= tour_first + tour_count) {
            LOG("[tour] done: %d levels\n", tour_count);
            tour_done = 1, tour_next = 0;
            input_tour_set(0, 0, 0, 0, 0);
            original_seq_course_select(c);
            return;
        }
        tour_next = tour_courses[tour_at];
    }
    if (shown == tour_next) input_tour_set(pulse ? 1ull << 0 : 0, 0, 0, 0, 0);
    else {
        int i = tour_index(shown);
        if (i >= 0) dir = i < tour_at ? 1 : -1;  // (off the list - a title page, a bonus page - : on the way it was going)
        if (pulse && !was_pulse && ++turns % 80 == 0) dir = -dir, LOG("[tour] course %d not found: turning the other way\n", tour_next);
        input_tour_set(0, pulse ? dir * 32767 : 0, 0, 0, 0);
    }
    was_pulse = pulse;
    original_seq_course_select(c);
    if (tour_call(c, fn_is_nerve, seq, nerve, 0) & 1) return;  // (still in the book)
    param = *(uint64_t *)(uintptr_t)(seq + 0xb8);
    int picked = guest_ptr(param, 16) ? *(int32_t *)(uintptr_t)param : -1;
    LOG("[tour] the book left for course %d%s\n", picked, picked == tour_next ? "" : " (not the tour's next)");
    input_tour_set(0, 0, 0, 0, 0);
    tour_next = 0, t0 = 0;
}
static void tour(Cpu *c, uint64_t scene) {
    extern void input_tour_set(uint64_t buttons, int32_t lx, int32_t ly, int32_t rx, int32_t ry);
    static uint64_t level_ns, last_course;
    if (!tour_enabled() || tour_done || tour_next || !guest_ptr(start_param, 16) || !guest_ptr(scene, 8)) return;
    uint64_t holder = *(uint64_t *)(uintptr_t)(start_param + 8);
    int32_t *course = (int32_t *)(uintptr_t)start_param;
    if (!tour_courses) {  // (started in a level: the tour begins after it)
        tour_list(c, holder);
        tour_at = tour_first - 1, tour_next = 0;
    }
    uint64_t now = plat_now_ns();
    if ((uint32_t)*course != last_course) {  // (a level begun: its own clock)
        last_course = (uint32_t)*course, level_ns = now;
        LOG("[tour] level %d of %d: course %d\n", tour_at - tour_first + 1, tour_count, *course);
    }
    double t = (now - level_ns) / 1e9;
    uint64_t b = 0;
    int32_t lx = 0, ly = 0, rx = 0, ry = 0;
    if (t < 4) rx = 32767;                                   // the camera turned all around
    else if (t < 5) ry = 20000;                              // up
    else if (t < 6) ry = -20000;                             // and down
    else if (t < 8) ly = 32767;                              // a walk
    else if (t < 10) ly = -32767, lx = 20000;                // and back
    else if (t < 11) b = 1ull << 9;                          // ZR: the cursor
    input_tour_set(b, lx, ly, rx, ry);  // (not the pause menu: this runs only while the level plays, it couldn't close it)
    if (t >= 12) {  // the next level, through the book
        input_tour_set(0, 0, 0, 0, 0);
        if (++tour_at >= tour_first + tour_count) {
            LOG("[tour] done: %d levels\n", tour_count);
            tour_done = 1;
            return;
        }
        tour_call(c, fn_retire, scene, 0, 0);
        tour_next = tour_courses[tour_at];
        last_course = 0;
        LOG("[tour] next: course %d, through the book\n", tour_next);
    }
}
static void stage_play(Cpu *c) {
    extern void input_game_playing(void);
    extern bool input_ct_cursor_aimable(void);
    input_game_playing();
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
        tour(c, scene);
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
static uint64_t fn_is_joy_dual, fn_shared_play;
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
static struct { uint64_t self; uint8_t base[48]; float off[2], shown[2]; bool mouse; } tps[2];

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
        tp->self = self, memcpy(tp->base, (const void *)(uintptr_t)(self + 0x6c), sizeof tp->base);
        tp->shown[0] = f[0], tp->shown[1] = f[1], tp->mouse = true;
        if (lg && n++ % 30 == 0) LOG("[ct] mouse cursor at %.3f %.3f: angles %.2f %.2f (span %.2f x %.2f)\n", u, v, f[0], f[1], s, t);
        return;
    }
    original(c);  // (the motion's angles)
    const uint8_t *base = (const uint8_t *)(uintptr_t)(self + 0x6c);
    if (tp->self != self || memcmp(tp->base, base, sizeof tp->base)) {
        tp->self = self, memcpy(tp->base, base, sizeof tp->base);
        tp->off[0] = tp->off[1] = 0;
        tp->mouse = false;
    }
    if (tp->mouse) {  // (the mouse used last: the cursor goes on from its place)
        tp->mouse = false;
        tp->off[0] = tp->shown[0] - f[0], tp->off[1] = tp->shown[1] - f[1];
        ((float *)(uintptr_t)(self + 0x60))[0] = ((float *)(uintptr_t)(self + 0x60))[1] = 0;
        if (lg) LOG("[ct] cursor: from the mouse to the controller at %.2f %.2f\n", tp->shown[0], tp->shown[1]);
    }
    float dx = 0, dy = 0;
    bool down = p2 ? input_p2_touchpad(&dx, &dy)
                   : !first_person_now() && input_ct_touchpad(&dx, &dy);  // (in first person the touchpad turns the view)
    if (down || dx || dy) {
        cursor_span(c, &s, &t);
        float ax = tp->shown[0] + dx * speed * s, ay = tp->shown[1] - dy * speed * 0.5f * (16.0f / 9.0f) * t;
        ax = fmaxf(-s / 2, fminf(s / 2, ax)), ay = fmaxf(-t / 2, fminf(t / 2, ay));
        tp->off[0] = ax - f[0], tp->off[1] = ay - f[1];
        if (lg && (dx || dy) && n++ % 10 == 0) LOG("[ct] player %d touchpad %+.3f %+.3f: cursor angles %.2f %.2f\n", p2 + 1, dx, dy, ax, ay);
    }
    f[0] += tp->off[0], f[1] += tp->off[1];
    tp->shown[0] = f[0], tp->shown[1] = f[1];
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
    g_settings.prompts = PROMPTS_SWITCH;   // (the game's own button icons: the other sheets are Odyssey's)
    g_settings.amiibo = 0;
    g_settings.hdr = false;                // (HDR and colour grading: Odyssey's composite pass, exec.c glow_comp)
    g_settings.grade_exposure = 100;
    g_settings.grade_highlights = g_settings.grade_shadows = g_settings.grade_contrast = 50;
    g_settings.grade_saturation = g_settings.grade_highlight_sat = g_settings.grade_bloom = 50;
    g_settings.grade_blowout = g_settings.grade_flare = 0;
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
    if (getenv("CTOAD_TOUR") && m) {  // (the level tour: its functions, and ProductSequence::exeStage's nerve - found as exePlay's)
        fn_is_prologue = loader_find_symbol("_ZN16GameDataFunction15isStagePrologueE22GameDataHolderAccessori");
        fn_is_picture = loader_find_symbol("_ZN16GameDataFunction18isStagePictureDemoE22GameDataHolderAccessori");
        fn_is_minigame = loader_find_symbol("_ZN16GameDataFunction23isStageGameOverMiniGameE22GameDataHolderAccessori");
        fn_show_course = loader_find_symbol("_ZNK10CourseBook22getShowPageCourseIndexEv");
        fn_retire = loader_find_symbol("_ZN10StageScene6retireEv");
        fn_is_nerve = loader_find_symbol("_ZN2al7isNerveEPKNS_9IUseNerveEPKNS_5NerveE");
        uint64_t exe = loader_find_symbol("_ZN15ProductSequence8exeStageEv"), thunk = 0;
        uint64_t exe_cs = loader_find_symbol("_ZN15ProductSequence15exeCourseSelectEv"), thunk_cs = 0;
        for (uint64_t a = m->base; a < m->base + 0xd00000 && (!thunk || !thunk_cs); a += 4) {
            const uint32_t *w = (const uint32_t *)(uintptr_t)a;
            if (w[0] != 0xf9400020u || (w[1] >> 26) != 0x05) continue;
            int32_t imm = (int32_t)(w[1] << 6) >> 6;
            uint64_t to = a + 4 + (int64_t)imm * 4;
            if (exe && to == exe) thunk = a;
            if (exe_cs && to == exe_cs) thunk_cs = a;
        }
        if (thunk && (original_seq_stage = dispatch_lookup(thunk))) hle_override(thunk, seq_stage, "Captain Toad: the level tour");
        if (thunk_cs && (original_seq_course_select = dispatch_lookup(thunk_cs)))
            hle_override(thunk_cs, seq_course_select, "Captain Toad: the level tour's book");
        LOG("[tour] hooks: sequence %s, book %s, level change %s\n", original_seq_stage ? "on" : "off",
            original_seq_course_select ? "on" : "off", fn_show_course && fn_retire ? "found" : "missing");
    }
    LOG("[ct] hooks: level play %s\n", original_stage_play ? "on" : "off (StageScene's play nerve not found)");
    if (m) ct_main_base = m->base;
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
