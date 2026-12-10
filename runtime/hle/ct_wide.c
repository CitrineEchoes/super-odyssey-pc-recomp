// The picture's shape (menu, Display > Aspect ratio; CTOAD_WIDE=<aspect / 16:9>[@frame] for tests). Wider than 16:9 the
// game shows more of its scene at the sides; narrower (16:10) it keeps the whole width and shows more above and below.
// The layouts keep their shape in the middle of it. The renderer allocates the screen's targets in the shape
// (nvn/output_scale.c, ct_wide_shape); here the game draws for it:
//
//   - its camera: sead::PerspectiveProjection::set (al::CameraPoseUpdater::update, every tick) gets the shape's aspect -
//     and, narrower, a taller field of view - so lights, shadows and what is culled follow;
//   - its layouts: al::initDrawInfo's projection, made once each, shows more than their 1280 x 720 (rescaled in place
//     when the shape changes), and the 2D effects' the same;
//   - what it places between the two. The game has two spaces of 1280 x 720. The screen's (al::calcScreenPos*, the
//     cursor, the touches): still the whole picture, whatever its shape, so the mouse, the gyro and what they hit need
//     nothing. The layouts' (al::calcLayoutPos*, calcTouchLayoutPos): now larger than 1280 x 720 - a position in it is
//     multiplied by the same factor (the number over a coin, the balloons, the cursor's own picture).
//
// The functions called directly are wrapped in the generated code (tools/gen.py ORIGINAL_WRAPPERS_BY_BUILD).
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../rt.h"
#include "../settings.h"

static bool ptr_ok(uint64_t p, uint64_t size) { return p >= GUEST_LO && p < GUEST_HI - size && !(p & 3); }
#define GF(a) ((float *)(uintptr_t)(a))

static _Atomic float want = 1.0f;  // (render thread) the shape the window and the setting ask for, / 16:9
static _Atomic float now = 1.0f;   // (game thread, between frames) the one in effect
void ct_wide_want(float k) { want = k >= 0.5f && k < 4.0f ? k : 1.0f; }
float ct_wide_shape(void) { return now; }
// the layouts' space over 1280 and over 720
static float lay_x(float k) { return k > 1 ? k : 1; }
static float lay_y(float k) { return k < 1 ? 1 / k : 1; }

// ---- the camera
void ct_wide_projection(Cpu *c, GuestFn original) {  // PerspectiveProjection::set(near, far, fovy, aspect)
    float k = now, *fovy = (float *)&c->v[2], *aspect = (float *)&c->v[3];
    if (k != 1 && fabsf(*aspect - 16.0f / 9) < 0.08f && *fovy > 0.01f && *fovy < 3.0f) {
        *aspect *= k;
        if (k < 1) *fovy = 2 * atanf(tanf(*fovy / 2) / k);
    }
    original(c);
}

// ---- the layouts' projections (nn::ui2d::DrawInfo +0x10, 4x4: by rows, or by columns)
static struct { uint64_t di; float m[16], k; } infos[64];
static int ninfos;
static void info_scale(float *m, float x, float y) {
    bool rows = m[14] == -1;  // (a perspective one: -1 in the last row's third)
    for (int i = 0; i < 4; i++) m[rows ? i : 4 * i] *= x, m[rows ? 4 + i : 4 * i + 1] *= y;
}
void ct_wide_drawinfo(Cpu *c, GuestFn original) {  // al::initDrawInfo(info, resource, rect)
    uint64_t di = c->x[0], rect = c->x[2];
    float w = 0, h = 0;
    if (ptr_ok(rect, 16)) w = fabsf(GF(rect)[2] - GF(rect)[0]), h = fabsf(GF(rect)[3] - GF(rect)[1]);
    original(c);
    if (fabsf(w - 1280) > 1 || fabsf(h - 720) > 1 || !ptr_ok(di, 0x50)) return;
    float *m = GF(di + 0x10), k = now;
    if (k != 1) info_scale(m, 1 / lay_x(k), 1 / lay_y(k));
    int i = 0;
    while (i < ninfos && infos[i].di != di) i++;
    if (i == 64) memmove(infos, infos + 1, 63 * sizeof infos[0]), i = 63;
    if (i == ninfos) ninfos++;
    infos[i].di = di, infos[i].k = k;
    memcpy(infos[i].m, m, sizeof infos[i].m);
}

// Between frames (ct_fps.c): the shape asked for takes effect, so all of a frame agrees
void ct_wide_frame(void) {
    float k = want, old = now;
    if (k == old) return;
    LOG("[ct] picture shape %.3f -> %.3f (of 16:9)\n", old, k);
    for (int i = 0; i < ninfos; i++) {
        float *m = GF(infos[i].di + 0x10);
        if (memcmp(m, infos[i].m, sizeof infos[i].m)) { infos[i--] = infos[--ninfos]; continue; }  // (its scene gone)
        info_scale(m, lay_x(old) / lay_x(k), lay_y(old) / lay_y(k));
        memcpy(infos[i].m, m, sizeof infos[i].m), infos[i].k = k;
    }
    now = k;
}

// ---- the 2D effects' projections
static _Thread_local int effects_2d;
void ct_wide_effect_2d(Cpu *c, GuestFn original) { effects_2d++; original(c); effects_2d--; }  // drawEffect2D
void ct_wide_effect_draw(Cpu *c, GuestFn original) {  // EffectSystem::drawEffectWithRenderPath(projection, ...)
    float k = now;
    uint64_t p = c->x[1];
    if (!effects_2d || k == 1 || !ptr_ok(p, 64)) { original(c); return; }
    float keep[16], *m = GF(p);
    memcpy(keep, m, sizeof keep);
    for (int i = 0; i < 4; i++) m[i] /= lay_x(k), m[4 + i] /= lay_y(k);
    original(c);
    memcpy(m, keep, sizeof keep);
}
static GuestFn original_layout_effects, original_ortho;
static void layout_effects(Cpu *c) { effects_2d++; original_layout_effects(c); effects_2d--; }  // al::EffectLayoutDrawer::draw
static void ortho_matrix(Cpu *c) {  // sead::OrthoProjection::doUpdateMatrix(out)
    uint64_t out = c->x[1];
    original_ortho(c);
    float k = now;
    if (!effects_2d || k == 1 || !ptr_ok(out, 64)) return;
    for (int i = 0; i < 4; i++) GF(out)[i] /= lay_x(k), GF(out)[4 + i] /= lay_y(k);
}

// ---- positions in the layouts' space
static void to_layouts(uint64_t p) {
    float k = now;
    if (k != 1 && ptr_ok(p, 8)) GF(p)[0] *= lay_x(k), GF(p)[1] *= lay_y(k);
}
void ct_wide_layout_pos(Cpu *c, GuestFn original) {  // al::calcLayoutPosFromWorldPos..., calcTouchLayoutPos (out, ...)
    uint64_t out = c->x[0];
    original(c);
    to_layouts(out);
}
// The cursor's picture (TouchEffect::tryShowEffect(its place on the screen, ...), captain_toad.c ct_touch_effect_show)
void ct_wide_cursor(Cpu *c, GuestFn original) {
    float k = now;
    uint64_t p = c->x[1];
    if (k == 1 || !ptr_ok(p, 8)) { original(c); return; }
    float keep[2] = {GF(p)[0], GF(p)[1]};
    GF(p)[0] = 640 + (keep[0] - 640) * lay_x(k), GF(p)[1] = 360 + (keep[1] - 360) * lay_y(k);
    original(c);
    GF(p)[0] = keep[0], GF(p)[1] = keep[1];
}

void ct_wide_boot(void) {
    ninfos = 0;
    uint64_t e = loader_find_symbol("_ZNK2al18EffectLayoutDrawer4drawEv"), o = loader_find_symbol("_ZNK4sead15OrthoProjection14doUpdateMatrixEPNS_8Matrix44IfEE");
    if (e && o && (original_layout_effects = dispatch_lookup(e)) && (original_ortho = dispatch_lookup(o))) {
        hle_override(e, layout_effects, "Captain Toad picture shape: the layouts' effects");
        hle_override(o, ortho_matrix, "Captain Toad picture shape: their projection");
    } else LOG("[ct] picture shape: the layouts' effects not found\n");
}
