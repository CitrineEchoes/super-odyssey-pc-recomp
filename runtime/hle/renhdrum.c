// The game's HD rumble on a DualSense's voice-coil actuators, through RenHDrum (github.com/trzz1214/RenHDrum, MIT OR
// Apache-2.0; tools/fetch_renhdrum.sh puts the author's release library next to the program; header and licences in
// third_party/renhdrum). The library turns the Switch's vibration values - each side's low and high band, amplitude
// and frequency, as the game sends them (input.c input_vibration) - into the actuators' waveform, much as a Joy-Con
// plays them, where SDL's rumble has only two plain motors. Loaded at run time: without the library, a version of
// another ABI, another controller or player 2, the vibration is SDL's as before.
// - Bluetooth: a thread of its own sends the library's HID output report 0x32 (motors only) every 10.67 ms
//   (RENHDRUM_DS5_BT_PERIOD_NS) to the controller's HID path (SDL_GetGamepadPath, SDL_hid_open_path), while it
//   vibrates and 2 s after.
// - USB: the controller's own 4-channel 48 kHz audio device (channels 2 and 3 are the actuators), fed by the library
//   from SDL's audio thread; looked for again every 2 s while it hasn't appeared (it comes up after the HID device).
// As on the Switch (goal G2): the motors only - not the library's "HD Haptics+" (the controller's speaker and the
// adaptive triggers: speaker 0, no trigger blocks, the plain 0x32 report). Strength: Controls > Vibration strength
// (the library's volume); Vibration off sends nothing. SDL's rumble is stopped on the controller while the library
// drives it. CTOAD_RENHDRUM=0 turns it off; CTOAD_LOG_RUMBLE=1 logs what it does.
#include <SDL3/SDL.h>
#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "../../third_party/renhdrum/renhdrum.h"
#include "../rt.h"
#include "../settings.h"

uint32_t input_primary_id(void);

static struct {
    uint32_t (*version)(void);
    RenHdcDualSenseDsp *(*create)(int32_t volume_percent, bool crisp_notes);
    void (*destroy)(RenHdcDualSenseDsp *dsp);
    int32_t (*half_target)(RenHdcDualSenseDsp *dsp, bool is_right, float al, float fl, float ah, float fh);
    int32_t (*speaker)(RenHdcDualSenseDsp *dsp, int32_t percent);
    int32_t (*fill)(RenHdcDualSenseDsp *dsp, float *out_interleaved_4ch, size_t frame_count);
    int32_t (*bt_report)(RenHdcDualSenseDsp *dsp, uint8_t buffer_length, uint8_t *out_report142);
} rh;
static int loaded = -1;  // (-1 not tried yet, 0 missing, 1 loaded)

static SDL_Mutex *lock;               // (the DSP: created / destroyed on the event thread, fed by the game's, read by the
static RenHdcDualSenseDsp *dsp;       //  Bluetooth thread or the audio callback)
static _Atomic uint32_t driven_id;    // the controller the library drives (0: none): input_vibration skips SDL's rumble
static int volume;                    // (the DSP's volume)
static bool wired;
static SDL_hid_device *hid;           // Bluetooth: the controller's HID device, and the thread writing to it
static SDL_Thread *bt_thread;
static _Atomic bool bt_stop;
static _Atomic uint64_t last_active_ns;  // (the last value with an amplitude: Bluetooth sends 2 s after it)
static SDL_AudioStream *stream;       // USB: the controller's audio device
static uint64_t audio_tried_ns;
static int log_on = -1;

static bool load(void) {
    if (loaded >= 0) return loaded;
    loaded = 0;
    const char *e = getenv("CTOAD_RENHDRUM");
    if (e && !atoi(e)) return false;
#ifdef _WIN32
    const char *name = "renhdrum.dll";
#else
    const char *name = "librenhdrum.so";
#endif
    char path[1024];
    const char *base = SDL_GetBasePath();
    SDL_snprintf(path, sizeof path, "%s%s", base ? base : "", name);
    SDL_SharedObject *so = SDL_LoadObject(path);
    if (!so) { LOG("[rumble] RenHDrum: no %s (the controllers' rumble is SDL's)\n", name); return false; }
#define SYM(f, n) (*(void **)&rh.f = (void *)SDL_LoadFunction(so, n))
    SYM(version, "renhdrum_version");
    SYM(create, "renhdrum_dualsense_dsp_create");
    SYM(destroy, "renhdrum_dualsense_dsp_destroy");
    SYM(half_target, "renhdrum_dualsense_dsp_set_half_target");
    SYM(speaker, "renhdrum_dualsense_dsp_set_speaker");
    SYM(fill, "renhdrum_dualsense_dsp_fill_f32");
    SYM(bt_report, "renhdrum_dualsense_dsp_build_bt_report");
#undef SYM
    uint32_t v = rh.version ? rh.version() : 0;
    if (!rh.create || !rh.destroy || !rh.half_target || !rh.speaker || !rh.fill || !rh.bt_report || !RENHDRUM_ABI_COMPATIBLE(v)) {
        LOG("[rumble] RenHDrum %u.%u.%u: not usable (this program was built for %u.%u.x)\n", v >> 16, (v >> 8) & 0xff,
            v & 0xff, RENHDRUM_VERSION >> 16, (RENHDRUM_VERSION >> 8) & 0xff);
        SDL_UnloadObject(so);
        return false;
    }
    lock = SDL_CreateMutex();
    LOG("[rumble] RenHDrum %u.%u.%u loaded\n", v >> 16, (v >> 8) & 0xff, v & 0xff);
    return loaded = 1;
}

static int strength(void) {
    int s = g_settings.rumble_strength > 0 && g_settings.rumble_strength <= 100 ? g_settings.rumble_strength : 100;
    return s < 10 ? 10 : s;
}

// Bluetooth: one report every RENHDRUM_DS5_BT_PERIOD_NS while it vibrates and 2 s after; on a failed write, a short
// wait and on (the controller gone: the event thread stops this)
static int SDLCALL bt_main(void *arg) {
    (void)arg;
    uint8_t rep[RENHDRUM_DS5_BT_REPORT_SIZE];
    uint64_t next = SDL_GetTicksNS();
    unsigned fails = 0;
    while (!atomic_load(&bt_stop)) {
        uint64_t now = SDL_GetTicksNS();
        if (now < next) SDL_DelayPrecise(next - now);
        next += RENHDRUM_DS5_BT_PERIOD_NS;
        if (SDL_GetTicksNS() > next + 50000000ull) next = SDL_GetTicksNS();  // (fell behind: from now on)
        if (plat_now_ns() - atomic_load(&last_active_ns) > 2000000000ull) continue;  // (quiet: the radio stays idle)
        SDL_LockMutex(lock);
        int32_t r = dsp ? rh.bt_report(dsp, RENHDRUM_DS5_BT_BUFFER_LENGTH_DEFAULT, rep) : -1;
        SDL_UnlockMutex(lock);
        if (r < 0) continue;
        if (SDL_hid_write(hid, rep, sizeof rep) < 0) {
            if (fails++ % 200 == 0) LOG("[rumble] RenHDrum: the Bluetooth write failed (%s)\n", SDL_GetError());
            SDL_Delay(100);
        } else fails = 0;
    }
    return 0;
}

// USB: SDL's audio thread asks for frames: the library's (silence on an error)
static void SDLCALL audio_cb(void *ud, SDL_AudioStream *s, int additional, int total) {
    (void)ud, (void)total;
    float chunk[256 * 4];
    int frames = additional / (int)(4 * sizeof(float));
    while (frames > 0) {
        int n = frames < 256 ? frames : 256;
        SDL_LockMutex(lock);
        if (!dsp || rh.fill(dsp, chunk, (size_t)n) < 0) memset(chunk, 0, sizeof chunk);
        SDL_UnlockMutex(lock);
        SDL_PutAudioStreamData(s, chunk, n * (int)(4 * sizeof(float)));
        frames -= n;
    }
}
static bool audio_open(void) {
    int n = 0;
    SDL_AudioDeviceID *ids = SDL_GetAudioPlaybackDevices(&n), dev = 0;
    for (int i = 0; ids && i < n && !dev; i++) {
        const char *name = SDL_GetAudioDeviceName(ids[i]);
        SDL_AudioSpec spec;
        if (name && (strstr(name, "DualSense") || strstr(name, "Wireless Controller")) &&
            SDL_GetAudioDeviceFormat(ids[i], &spec, NULL) && spec.channels >= 4)
            dev = ids[i];
    }
    SDL_free(ids);
    if (!dev) return false;
    SDL_AudioSpec want = {SDL_AUDIO_F32, 4, 48000};
    stream = SDL_OpenAudioDeviceStream(dev, &want, audio_cb, NULL);
    if (!stream) { LOG("[rumble] RenHDrum: the controller's audio device didn't open (%s)\n", SDL_GetError()); return false; }
    SDL_ResumeAudioStreamDevice(stream);
    LOG("[rumble] RenHDrum: the DualSense's actuators through its audio device (USB)\n");
    return true;
}

static void stop(void) {
    uint32_t id = atomic_exchange(&driven_id, 0);
    if (bt_thread) { atomic_store(&bt_stop, true); SDL_WaitThread(bt_thread, NULL); bt_thread = NULL; }
    if (hid) { SDL_hid_close(hid); hid = NULL; }
    if (stream) { SDL_DestroyAudioStream(stream); stream = NULL; }
    if (dsp) { SDL_LockMutex(lock); rh.destroy(dsp); dsp = NULL; SDL_UnlockMutex(lock); }
    if (id) LOG("[rumble] RenHDrum: off for that controller\n");
}

static void start(SDL_Gamepad *p) {
    wired = SDL_GetGamepadConnectionState(p) == SDL_JOYSTICK_CONNECTION_WIRED;
    volume = strength();
    dsp = rh.create(volume, wired);  // (the guide: crisp notes on USB, off over Bluetooth)
    if (!dsp) return;
    rh.speaker(dsp, 0);  // (as on the Switch: no sound from the controller's speaker)
    uint32_t id = SDL_GetGamepadID(p);
    if (wired) {
        audio_tried_ns = plat_now_ns();
        if (!audio_open()) LOG("[rumble] RenHDrum: the DualSense (USB) has no audio device yet: looked for again every 2 s\n");
    } else {
        const char *path = SDL_GetGamepadPath(p);
        hid = path ? SDL_hid_open_path(path) : NULL;
        if (!hid) {
            LOG("[rumble] RenHDrum: the DualSense's HID device didn't open (%s): SDL's rumble\n", path ? path : "no path");
            SDL_LockMutex(lock); rh.destroy(dsp); dsp = NULL; SDL_UnlockMutex(lock);
            return;
        }
        atomic_store(&bt_stop, false);
        bt_thread = SDL_CreateThread(bt_main, "renhdrum bt", NULL);
        LOG("[rumble] RenHDrum: the DualSense's actuators through HID report 0x32 (Bluetooth, %s)\n", path);
    }
    SDL_RumbleGamepad(p, 0, 0, 0);
    atomic_store(&driven_id, id);
}

// The event thread, every frame (input.c input_frame): the library follows player 1's controller - a DualSense -, the
// vibration setting's strength, and a USB controller's late audio device
void renhdrum_frame(void) {
    if (!load()) return;
    if (log_on < 0) log_on = getenv("CTOAD_LOG_RUMBLE") != NULL;
    uint32_t id = input_primary_id(), have = atomic_load(&driven_id);
    SDL_Gamepad *p = id ? SDL_GetGamepadFromID(id) : NULL;
    bool ds = p && SDL_GetGamepadType(p) == SDL_GAMEPAD_TYPE_PS5;
    static uint32_t tried;  // (a controller it didn't open: not again until another is player 1)
    if (have && (have != id || !ds || strength() != volume)) stop(), have = 0, tried = 0;  // (a new strength: again)
    if (!have && ds && tried != id) { tried = id; start(p); }
    if (!ds) tried = 0;
    if (atomic_load(&driven_id) && wired && !stream && plat_now_ns() - audio_tried_ns > 2000000000ull) {
        audio_tried_ns = plat_now_ns();
        audio_open();
    }
}

// The game's vibration value for one side of player 1's controller (input.c input_vibration): true when the library
// plays it (SDL's rumble then stays off)
bool renhdrum_vibration(uint32_t id, int side, const float v[4]) {
    if (!id || atomic_load(&driven_id) != id) return false;
    float a[4];
    for (int b = 0; b < 2; b++) {
        float amp = v[2 * b], f = v[2 * b + 1];
        a[2 * b] = isfinite(amp) && g_settings.rumble ? fminf(fmaxf(amp, 0), 1) : 0;
        a[2 * b + 1] = isfinite(f) && f > 0 ? f : b ? 320 : 160;  // (the bands' neutral frequencies)
    }
    if (a[0] > 0 || a[2] > 0) atomic_store(&last_active_ns, plat_now_ns());
    SDL_LockMutex(lock);
    if (dsp) rh.half_target(dsp, side == 1, a[0], a[1], a[2], a[3]);
    SDL_UnlockMutex(lock);
    if (log_on > 0) LOG("[rumble] RenHDrum side %d: %.2f @ %.0f Hz, %.2f @ %.0f Hz\n", side, a[0], a[1], a[2], a[3]);
    return true;
}

void renhdrum_shutdown(void) { if (loaded == 1) stop(); }
