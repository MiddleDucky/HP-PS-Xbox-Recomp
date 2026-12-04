#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "app/app.h"
#include "input/xinput_xbox.h"
#include "pad/pad.h"
#include "pad/pad_keys.h"
#include "pad/pad_map.h"

static_assert(sizeof(pad_state) == sizeof(XBOX_GAMEPAD), "pad_state is XINPUT_GAMEPAD");
static_assert(offsetof(pad_state, lx) == offsetof(XBOX_GAMEPAD, sThumbLX), "pad_state is XINPUT_GAMEPAD");
static_assert(app::kPadInputs == PAD_INPUTS, "the settings' pad inputs are pad_map's");

extern "C" int hpps_GameMenuUp(void);

namespace app {

namespace {

bool g_raw_mouse = false;
bool g_cursor_held = false;

bool Held(uint32_t key) { return pad_keys_held(key) != 0; }

unsigned MouseButton(unsigned msg, uintptr_t wp) {
    if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP) return PAD_KEY_MOUSE1;
    if (msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP) return PAD_KEY_MOUSE2;
    if (msg == WM_MBUTTONDOWN || msg == WM_MBUTTONUP) return PAD_KEY_MOUSE3;
    if (msg == WM_XBUTTONDOWN || msg == WM_XBUTTONUP) return HIWORD(wp) == XBUTTON2 ? PAD_KEY_MOUSE5 : PAD_KEY_MOUSE4;
    return 0;
}

float g_mouse_tilt_x, g_mouse_tilt_y;
float g_pad_boost = 1.0f;

void MouseStick(const Settings& s, float* rx, float* ry) {
    pad_keys_mouse_tilt(s.mouse_sensitivity, s.mouse_invert_y, rx, ry);
    g_mouse_tilt_x = *rx, g_mouse_tilt_y = *ry;
}

pad_map MapOf(const Settings& s) {
    pad_map m;
    pad_map_default(&m);
    m.use_pad = s.controller;
    for (uint32_t i = 0; i < kPadInputs; i++) {
        m.from[i][0] = uint8_t(std::min(s.pad_map[i], kPadInputs - 1));
        m.from[i][1] = uint8_t(std::min(s.pad_map2[i], kPadInputs));
        m.from[i][2] = uint8_t(std::min(s.pad_map3[i], kPadInputs));
    }
    m.deadzone[0] = s.deadzone_left, m.deadzone[1] = s.deadzone_right;
    m.response[0] = s.sensitivity_left, m.response[1] = s.sensitivity_right;
    m.invert_x = s.invert_x, m.invert_y = s.invert_y;
    m.rumble = s.vibration;
    m.rumble_strength = s.vibration_strength;
    return m;
}

}

std::atomic<unsigned long long> g_pace_note{0};

const char* KeyName(uint32_t vk) { return pad_key_name(vk); }
int KeyFromName(const char* name) { return pad_key_from_name(name); }

void InputMessage(void* hwnd, unsigned msg, uintptr_t wp, intptr_t lp) {
    if (!g_raw_mouse && hwnd) {
        RAWINPUTDEVICE mouse{};
        mouse.usUsagePage = 0x01;
        mouse.usUsage = 0x02;
        mouse.hwndTarget = static_cast<HWND>(hwnd);
        g_raw_mouse = RegisterRawInputDevices(&mouse, 1, sizeof mouse) != FALSE;
    }
    switch (msg) {
        case WM_KEYDOWN: case WM_SYSKEYDOWN:
            if (wp < PAD_KEYS) {
                if (wp != VK_F10) pad_keys_capture_offer(unsigned(wp));
                pad_keys_key(unsigned(wp), 1);
            }
            break;
        case WM_KEYUP: case WM_SYSKEYUP:
            if (wp < PAD_KEYS) pad_keys_key(unsigned(wp), 0);
            break;
        case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_XBUTTONDOWN:
            pad_keys_capture_offer(MouseButton(msg, wp));
            pad_keys_key(MouseButton(msg, wp), 1);
            break;
        case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP: case WM_XBUTTONUP:
            pad_keys_key(MouseButton(msg, wp), 0);
            break;
        case WM_MOUSEWHEEL: {
            static int wheel;
            Settings& s = Get();
            if (!s.kbm || MenuOpen()) break;
            wheel += GET_WHEEL_DELTA_WPARAM(wp);
            const int notches = wheel / WHEEL_DELTA;
            if (!notches) break;
            wheel -= notches * WHEEL_DELTA;
            const uint32_t v = uint32_t(std::clamp(int(s.move_mode) + notches, 0, int(kMoveModes) - 1));
            std::fprintf(stderr, "[WHEEL] %d notch(es): movement keys %s\n", notches, kMoveModeNames[v]);
            g_pace_note = GetTickCount64();
            if (v != s.move_mode) {
                s.move_mode = v;
                Save();
            }
            break;
        }
        case WM_INPUT: {
            RAWINPUT in;
            UINT size = sizeof in;
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &in, &size, sizeof(RAWINPUTHEADER)) ==
                UINT(-1))
                break;
            if (in.header.dwType == RIM_TYPEMOUSE && !(in.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE))
                pad_keys_mouse_move(in.data.mouse.lLastX, in.data.mouse.lLastY);
            break;
        }
        case WM_KILLFOCUS:
            pad_keys_release_all();
            break;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) pad_keys_release_all();
            break;
        default:
            break;
    }
}

static std::atomic<bool> g_pad0{true};
static bool KbmActive() { return Get().kbm || !g_pad0.load(std::memory_order_relaxed); }

static std::atomic<int> g_device{-1};

bool PromptsKbmNow() {
    const Settings& s = Get();
    if (s.button_prompts == 1) return false;
    if (s.button_prompts == 2) return true;
    const int d = g_device.load(std::memory_order_relaxed);
    return d < 0 ? !g_pad0.load(std::memory_order_relaxed) : d == 1;
}

static void NoteDevice(bool kbm) {
    if (g_device.exchange(kbm ? 1 : 0) != (kbm ? 1 : 0))
        std::fprintf(stderr, "[PROMPTS] playing with the %s\n", kbm ? "keyboard and mouse" : "controller");
}

void InputFrame() {
    HWND w = static_cast<HWND>(Window());
    if (KbmActive() && w && GetForegroundWindow() == w && !MenuOpen()) {
        RECT r;
        if (GetClientRect(w, &r)) {
            MapWindowPoints(w, nullptr, reinterpret_cast<POINT*>(&r), 2);
            ClipCursor(&r);
            g_cursor_held = true;
        }
    } else if (g_cursor_held) {
        ClipCursor(nullptr);
        g_cursor_held = false;
    }
}

void StartKeyCapture(int binding) { pad_keys_capture_start(binding); }
int KeyCaptureBinding() { return pad_keys_capture_binding(); }
bool TakeCapturedKey(uint32_t* vk) { return pad_keys_capture_take(vk) != 0; }
void CancelKeyCapture() { pad_keys_capture_cancel(); }

}

namespace app {
static std::atomic<bool> g_sneak{false};
bool SneakOn() { return g_sneak.load(std::memory_order_relaxed); }

static void SneakToggle(const Settings& s, const uint8_t in[kPadInputs], bool keys) {
    static bool key_was, pad_was;
    bool key = keys && s.keys[kKeySneak] && Held(s.keys[kKeySneak]);
    bool pad = s.sneak_pad < kPadInputs && in[s.sneak_pad] > 128;
    if ((key && !key_was) || (pad && !pad_was)) g_sneak.store(!g_sneak.load());
    key_was = key;
    pad_was = pad;
}

static void PaceStick(int16_t* x, int16_t* y, uint32_t percent) {
    float k = std::clamp(float(percent) / 100.0f, 0.05f, 1.0f);
    *x = int16_t(float(*x) * k);
    *y = int16_t(float(*y) * k);
}

static void SneakStick(int16_t* x, int16_t* y) { PaceStick(x, y, Get().pace_sneak); }

static void KeysPace(const Settings& s, int16_t* x, int16_t* y) {
    if (s.move_mode == kMoveSneak) SneakStick(x, y);
    else if (s.move_mode == kMoveWalk) PaceStick(x, y, s.pace_walk);
}
void MenuRepeat(XBOX_GAMEPAD* g) {
    static ULONGLONG since[4], next[4], stat_t;
    static bool let_go[4];
    static unsigned reads, repeats;
    const ULONGLONG now = GetTickCount64();
    if (!hpps_GameMenuUp()) {
        for (int d = 0; d < 4; d++) since[d] = 0, let_go[d] = false;
        return;
    }
    const int lx = g->sThumbLX, ly = g->sThumbLY;
    const bool held[4] = {(g->wButtons & 1u) || ly > 16000, (g->wButtons & 2u) || ly < -16000,
                          (g->wButtons & 4u) || lx < -16000, (g->wButtons & 8u) || lx > 16000};
    bool any = false;
    for (int d = 0; d < 4; d++) {
        if (!held[d]) {
            since[d] = 0, let_go[d] = false;
            continue;
        }
        any = true;
        if (!since[d]) {
            since[d] = now, next[d] = now + 300;
            continue;
        }
        if (let_go[d]) {
            let_go[d] = false;
            continue;
        }
        if (now < next[d]) continue;
        next[d] = now + (now - since[d] > 1000 ? 30 : 60);
        let_go[d] = true;
        repeats++;
        g->wButtons &= uint16_t(~(1u << d));
        if (d < 2) g->sThumbLY = 0;
        else g->sThumbLX = 0;
    }
    if (any) {
        reads++;
        if (!stat_t) stat_t = now;
        if (now - stat_t >= 1000) {
            fprintf(stderr, "[MENUREPEAT] %u pad reads, %u repeats in %.2f s\n", reads, repeats, (now - stat_t) / 1000.0);
            stat_t = now, reads = repeats = 0;
        }
    } else {
        stat_t = 0, reads = repeats = 0;
    }
}
}

extern "C" int hpps_CutscenePlaying(void);
extern "C" void hpps_CutsceneMarkSeen(void);
extern "C" int hpps_CutsceneSkipTaken(void);
extern "C" int hpps_CutsceneOn(void);
extern "C" uint32_t hpps_CutsceneId(void);
extern "C" int hpps_ScriptCutPlaying(void);
extern "C" void hpps_ScriptSkipAsk(void);
extern "C" int hpps_ScriptSkipActive(void);
extern "C" void hpps_SkipWhyNot(void);
namespace {
void CutsceneSkip(const app::Settings& s, uint8_t* out) {
    constexpr uint64_t kPressMs = 3000, kShowMs = 6000;
    constexpr int kStart = 12;
    constexpr int kPress = 0;
    static uint64_t skip_ms;
    static bool block;
    static bool script_skip;
    const uint64_t now = GetTickCount64();
    const bool start = out[kStart] > XBOX_ANALOG_BUTTON_THRESHOLD;
    const bool hog = s.cutscene_skip && hpps_CutscenePlaying() && !hpps_GameMenuUp();
    const bool script = s.cutscene_skip && !hog && hpps_ScriptCutPlaying() && !hpps_GameMenuUp();
    app::g_skip_hold = 0.0f;
    {
        static uint8_t was[16];
        const bool can = (hog || script) && !app::g_skipping.load();
        for (int i = 0; i < 16; i++) {
            const bool down = out[i] > XBOX_ANALOG_BUTTON_THRESHOLD, before = was[i] > XBOX_ANALOG_BUTTON_THRESHOLD;
            if (can && i != kStart && down && !before) app::g_skip_offer = now;
            was[i] = out[i];
        }
        if (!can) app::g_skip_offer = 0;
    }
    if (hog) hpps_CutsceneMarkSeen();
    if (!start) block = false;
    if (block) out[kStart] = 0;
    if (hog || hpps_CutscenePlaying()) out[kPress] = 0;
    static uint32_t pulse;
    if (app::g_skipping.load() && script_skip) {
        if (hpps_CutscenePlaying() && !hpps_CutsceneSkipTaken()) out[kPress] = (pulse++ & 1) ? 255 : 0;
        if (!hpps_ScriptSkipActive()) app::g_skipping = false, app::g_skip_black = false;
        return;
    }
    if (app::g_skipping.load()) {
        const bool taken = hpps_CutsceneSkipTaken();
        if (!taken && now - skip_ms < kPressMs) out[kPress] = (pulse++ & 1) ? 255 : 0;
        else if (!taken) out[kPress] = 0;
        if (!hpps_CutsceneOn() || now - skip_ms > kShowMs || (!taken && now - skip_ms >= kPressMs)) {
            app::g_skipping = false;
            app::g_skip_hush = false;
            std::fprintf(stderr, "[SKIP] %s after %llu ms\n",
                         !hpps_CutsceneOn() ? "cutscene over" : taken ? "still on: given up" : "the game took no A press",
                         (unsigned long long)(now - skip_ms));
        }
        return;
    }
    static bool was;
    const bool pressed = start && !was;
    was = start;
    if (block || !pressed) return;
    if (!hog && !script) {
        if (s.cutscene_skip && !hpps_GameMenuUp()) hpps_SkipWhyNot();
        return;
    }
    block = true;
    out[kStart] = 0;
    app::g_skipping = true;
    skip_ms = now;
    script_skip = script;
    app::g_skip_black = script;
    app::g_skip_hush = !script;
    if (script) {
        std::fprintf(stderr, "[SKIP] Start pressed in a script cutscene: skipped\n");
        hpps_ScriptSkipAsk();
    } else {
        std::fprintf(stderr, "[SKIP] Start pressed in cutscene %u: A pressed for the game's own skip\n",
                     hpps_CutsceneId());
    }
}
}

extern "C" int hpps_SkipClockFast(void);
extern "C" int app_SkipMuted(void) { return app::g_skip_black.load() || app::g_skip_hush.load(); }
extern "C" int app_SkipFast(void) { return app::g_skip_black.load() && hpps_SkipClockFast(); }

extern "C" void app_InputPad(int port, XBOX_GAMEPAD* g) {
    const app::Settings& s = app::Get();
    const pad_map m = app::MapOf(s);
    pad_state* p = reinterpret_cast<pad_state*>(g);
    if (!m.use_pad) std::memset(g, 0, sizeof(*g));
    uint8_t in[app::kPadInputs], out[app::kPadInputs];
    pad_inputs_get(p, in);
    if (port == 0) app::g_mouse_tilt_x = app::g_mouse_tilt_y = 0;
    pad_map_buttons(&m, in, out);
    if (port == 0 && s.sneak_pad < app::kPadInputs) {
        for (uint32_t i = 0; i < app::kPadInputs; i++)
            if (std::min(s.pad_map[i], app::kPadInputs - 1) == s.sneak_pad) out[i] = 0;
    }
    pad_stick_shape(&p->lx, &p->ly, m.deadzone[0], m.response[0]);
    pad_stick_shape(&p->rx, &p->ry, m.deadzone[1], m.response[1]);
    if (port == 0) app::g_pad_boost = (g->sThumbRX || g->sThumbRY) ? s.stick_camera_speed / 100.0f : 1.0f;
    bool pad_used = false, kbm_used = false;
    if (port == 0) {
        for (uint32_t i = 0; i < app::kPadInputs; i++) pad_used |= in[i] > 64;
        pad_used |= std::abs(int(g->sThumbLX)) > 16000 || std::abs(int(g->sThumbLY)) > 16000 ||
                    std::abs(int(g->sThumbRX)) > 16000 || std::abs(int(g->sThumbRY)) > 16000;
    }
    if (port == 0 && app::KbmActive() && GetForegroundWindow() == static_cast<HWND>(app::Window()) && !app::MenuOpen()) {
        for (uint32_t i = 0; i < app::kKeyBinds; i++) kbm_used |= s.keys[i] && app::Held(s.keys[i]);
        for (uint32_t i = 0; i < app::kPadInputs; i++)
            if (app::Held(s.keys[i])) out[i] = 255;
        float lx = float(app::Held(s.keys[19])) - float(app::Held(s.keys[18]));
        float ly = float(app::Held(s.keys[16])) - float(app::Held(s.keys[17]));
        if (lx || ly) {
            const float len = std::sqrt(lx * lx + ly * ly);
            g->sThumbLX = pad_axis(lx / len);
            g->sThumbLY = pad_axis(ly / len);
            if (port == 0 && !app::SneakOn()) app::KeysPace(s, &g->sThumbLX, &g->sThumbLY);
        }
        float rx, ry;
        app::MouseStick(s, &rx, &ry);
        kbm_used |= std::fabs(rx) > 0.2f || std::fabs(ry) > 0.2f;
        rx += float(app::Held(s.keys[23])) - float(app::Held(s.keys[22]));
        ry += float(app::Held(s.keys[20])) - float(app::Held(s.keys[21]));
        if (rx || ry) {
            app::g_pad_boost = 1.0f;
            const float len = std::sqrt(rx * rx + ry * ry);
            if (len > 1.0f) rx /= len, ry /= len;
            g->sThumbRX = pad_axis(rx);
            g->sThumbRY = pad_axis(ry);
        }
    }
    if (pad_used != kbm_used) app::NoteDevice(kbm_used);
    if (port == 0) app::MenuRepeat(g);
    pad_map_invert(&m, p);
    if (port == 0) {
        const bool keys = app::KbmActive() && GetForegroundWindow() == static_cast<HWND>(app::Window()) &&
                          !app::MenuOpen();
        app::SneakToggle(s, in, keys);
        if (app::SneakOn()) app::SneakStick(&g->sThumbLX, &g->sThumbLY);
        CutsceneSkip(s, out);
    }
    pad_inputs_put(p, out);
}

extern "C" int app_MouseDrives(void) {
    return app::KbmActive() && app::g_device.load(std::memory_order_relaxed) == 1;
}
extern "C" float app_MouseTiltX(void) { return app::g_mouse_tilt_x; }
extern "C" float app_MouseTiltY(void) { return app::g_mouse_tilt_y; }

extern "C" float app_MouseBoostX(void) {
    return std::min(4.0f, std::max(app::g_pad_boost, std::fabs(app::g_mouse_tilt_x)));
}
extern "C" float app_MouseBoostY(void) {
    return std::min(4.0f, std::max(app::g_pad_boost, std::fabs(app::g_mouse_tilt_y)));
}

extern "C" int app_KbmOn(void) { return app::KbmActive(); }

extern "C" int app_PromptsKbm(void) { return app::PromptsKbmNow(); }
extern "C" uint32_t app_PadInputKey(int pad_input) {
    return pad_input >= 0 && pad_input < int(app::kPadInputs) ? app::Get().keys[pad_input] : 0;
}
extern "C" const char* app_ButtonKeyLabel(int pad_input) {
    const uint32_t vk = app_PadInputKey(pad_input);
    switch (vk) {
        case 0: return "";
        case 0x01: return "Left Click";
        case 0x02: return "Right Click";
        case 0x04: return "Middle Click";
        case 0x05: return "Mouse 4";
        case 0x06: return "Mouse 5";
        default: return app::KeyName(vk);
    }
}
extern "C" void app_InputPad0Present(int present) { app::g_pad0.store(present != 0, std::memory_order_relaxed); }

extern "C" void app_InputRumble(uint16_t* left, uint16_t* right) {
    const pad_map m = app::MapOf(app::Get());
    pad_map_rumble(&m, left, right);
}
