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
#include <vector>

#include "app/app.h"
#include "input/xinput_xbox.h"
#include "pad/pad.h"
#include "pad/pad_keys.h"
#include "pad/pad_map.h"

static_assert(sizeof(pad_state) == sizeof(XBOX_GAMEPAD), "pad_state is XINPUT_GAMEPAD");
static_assert(offsetof(pad_state, lx) == offsetof(XBOX_GAMEPAD, sThumbLX), "pad_state is XINPUT_GAMEPAD");
static_assert(app::kPadInputs == PAD_INPUTS, "the settings' pad inputs are pad_map's");

extern "C" int hpps_GameMenuUp(void);
extern "C" int hpps_InventoryUp(void);
extern "C" void front_set_cursor_rgba(const uint8_t* rgba, int w, int h, int hot_x, int hot_y) __attribute__((weak));
extern "C" void front_cursor_custom(int on) __attribute__((weak));
extern "C" void front_cursor_pad_hide(int on) __attribute__((weak));
extern "C" int xgpu_window_to_frame(float wx, float wy, float* fx, float* fy) __attribute__((weak));
extern "C" int hpps_MenuPointerTarget(void);
extern "C" int hpps_BookEsc(int check);
extern "C" void hpps_BookCardClick(void);
extern "C" int hpps_BookEnter(int check);
extern "C" int hpps_BookKeys(void);
extern "C" int hpps_InventoryScreen(void);
extern "C" int hpps_PointerMenuUp(void);
extern "C" int hpps_MenuKeys(void);
extern "C" int hpps_FrontEnd(void);

namespace app {

namespace {

bool g_raw_mouse = false;
bool g_cursor_held = false;

bool Held(uint32_t key) { return pad_keys_held(key) != 0; }

}

std::atomic<int> g_menu_wheel{0};
std::atomic<int> g_ptr_x{-1}, g_ptr_y{-1};
std::atomic<uint32_t> g_ptr_seq{0};
bool MenuMouseOn() {
    return Get().menu_mouse && (hpps_GameMenuUp() || hpps_InventoryUp()) &&
           GetForegroundWindow() == static_cast<HWND>(Window());
}
bool IsMouseKey(uint32_t k) {
    return k == PAD_KEY_MOUSE1 || k == PAD_KEY_MOUSE2 || k == PAD_KEY_MOUSE3 || k == PAD_KEY_MOUSE4 ||
           k == PAD_KEY_MOUSE5;
}
static int g_inv_click;
static std::atomic<int> g_device{-1};
static bool PadPlays() { return g_device.load(std::memory_order_relaxed) == 0; }
static bool InvMouse() {
    return MenuMouseOn() && hpps_InventoryUp() && !hpps_GameMenuUp() && !MenuOpen() && !PadPlays();
}
static int InvClick() {
    static bool was;
    const bool held = InvMouse() && Held(PAD_KEY_MOUSE1);
    if (held && !was) {
        const int t = hpps_MenuPointerTarget();
        g_inv_click = t == 1 || t == 2 || (t >= 5 && t <= 8) ? t : 0;
        if (t == 8) hpps_BookCardClick();
        const int sc = hpps_InventoryScreen();
        if (!g_inv_click && sc >= 6 && sc != 12 && sc != 13 && sc != 16) g_inv_click = 7;
        if (g_inv_click)
            std::fprintf(stderr, "[MENUMOUSE] inventory click: %s\n",
                         t == 1 ? "A (close book / open)" : t == 2 ? "Back (exit)" : t == 5 ? "L" : t == 6 ? "R" : t == 8 ? "a card to trade (select)" : "nothing (a card / a book's page)");
    }
    if (!held) g_inv_click = 0;
    was = held;
    return g_inv_click;
}
static bool KbmActive();
bool MenuMouse(uint8_t* out) {
    static bool was_on;
    static uint32_t seen_seq;
    bool used = false;
    const bool in_menu = (hpps_GameMenuUp() || hpps_InventoryUp()) &&
                         GetForegroundWindow() == static_cast<HWND>(Window()) && !MenuOpen();
    static bool esc_armed, enter_armed;
    const bool title = in_menu && hpps_MenuKeys() && KbmActive();
    if (!title) esc_armed = enter_armed = false;
    if (title && !Held(VK_ESCAPE)) esc_armed = true;
    if (title && !Held(VK_RETURN)) enter_armed = true;
    if (title && esc_armed && Held(VK_ESCAPE)) out[1] = 255, used = true;
    if (title && enter_armed && Held(VK_RETURN)) out[0] = 255, used = true;
    static bool esc_was;
    const bool esc = Held(VK_ESCAPE);
    if (esc && !esc_was && in_menu && hpps_InventoryUp() && KbmActive() && hpps_BookEsc(1)) {
        hpps_BookEsc(0);
        used = true;
        std::fprintf(stderr, "[MENUMOUSE] card book: Esc\n");
    }
    esc_was = esc;
    static bool enter_was;
    const bool enter = Held(VK_RETURN);
    if (enter && !enter_was && in_menu && hpps_InventoryUp() && KbmActive() && hpps_BookEnter(1)) {
        hpps_BookEnter(0);
        used = true;
        std::fprintf(stderr, "[MENUMOUSE] card book: Enter\n");
    }
    enter_was = enter;
    if (in_menu) {
        const Settings& s = Get();
        static const uint32_t arrows[4] = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT};
        static const int stick[4] = {16, 17, 18, 19};
        for (uint32_t d = 0; d < 4; d++) {
            const bool held = (s.keys[8 + d] && Held(s.keys[8 + d])) || Held(arrows[d]) ||
                              (!KbmActive() && s.keys[stick[d]] && Held(s.keys[stick[d]]));
            if (held) out[8 + d] = 255, used = true;
        }
    }
    const bool on = MenuMouseOn() && !MenuOpen();
    if (on != was_on) {
        std::fprintf(stderr, "[MENUMOUSE] %s (%s)\n", on ? "on" : "off",
                     hpps_InventoryUp() ? "inventory" : hpps_GameMenuUp() ? "menu" : "play");
        was_on = on;
        if (!on) g_menu_wheel = 0;
    }
    if (!on) return used;
    if (g_ptr_seq.load() != seen_seq) seen_seq = g_ptr_seq.load(), used = true;
    if (InvMouse()) {
        const int t = InvClick();
        if (t == 1) out[0] = 255;
        if (t == 2) out[13] = 255;
        if (t == 5) out[6] = 255;
        if (t == 6) out[7] = 255;
        if (t) used = true;
    } else if (Held(PAD_KEY_MOUSE1)) {
        const int t = hpps_MenuPointerTarget();
        if (t == 1) out[0] = 255;
        if (t == 2) out[1] = 255;
        if (t == 3) out[10] = 255;
        if (t == 4) out[11] = 255;
        used = true;
    }
    if (Held(PAD_KEY_MOUSE2) && hpps_GameMenuUp() && !hpps_FrontEnd()) {
        out[1] = 255;
        used = true;
    }
    return used;
}
}

extern "C" int app_MenuPointer(float* fx, float* fy, uint32_t* seq) {
    if (!app::MenuMouseOn() || app::MenuOpen() || app::PadPlays() || !xgpu_window_to_frame || app::g_ptr_x < 0)
        return 0;
    *seq = app::g_ptr_seq.load();
    return xgpu_window_to_frame(float(app::g_ptr_x.load()), float(app::g_ptr_y.load()), fx, fy);
}
extern "C" int app_MenuWheelTake(void) { return app::g_menu_wheel.exchange(0); }
extern "C" int app_PauseHoverSound(void) { return app::Get().pause_hover_sound ? 1 : 0; }
extern "C" int app_PadIcons(void) { return int(app::Get().pad_icons); }

namespace app {

namespace {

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
            if (MenuMouseOn() && !MenuOpen()) {
                static int menu_wheel;
                menu_wheel += GET_WHEEL_DELTA_WPARAM(wp);
                const int notches = menu_wheel / WHEEL_DELTA;
                menu_wheel -= notches * WHEEL_DELTA;
                g_menu_wheel = std::clamp(g_menu_wheel.load() + notches, -10, 10);
                break;
            }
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
        case WM_MOUSEMOVE:
            g_ptr_x = int(int16_t(LOWORD(lp))), g_ptr_y = int(int16_t(HIWORD(lp)));
            g_ptr_seq++;
            break;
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

static std::vector<uint8_t> WandPicture(int S, int* hot) {
    std::vector<float> c(size_t(S) * S * 4, 0.0f);
    auto over = [&](int x, int y, float r, float g, float b, float a) {
        if (x < 0 || y < 0 || x >= S || y >= S || a <= 0.0f) return;
        float* p = &c[(size_t(y) * S + x) * 4];
        a = std::min(a, 1.0f);
        p[0] = r * a + p[0] * (1 - a), p[1] = g * a + p[1] * (1 - a), p[2] = b * a + p[2] * (1 - a);
        p[3] = a + p[3] * (1 - a);
    };
    const float k = S / 40.0f;
    const float x0 = 4.0f * k, y0 = 4.0f * k, x1 = S - 6.0f * k, y1 = S - 6.0f * k;
    const float dx = x1 - x0, dy = y1 - y0, len = std::sqrt(dx * dx + dy * dy), ux = dx / len, uy = dy / len;
    auto radius = [&](float t) {
        if (t < 0.60f) return (0.8f + 0.9f * t / 0.60f) * k;
        if (t < 0.93f) return 2.2f * k;
        return (2.2f + 0.7f * std::sin((t - 0.93f) / 0.07f * 1.5708f)) * k;
    };
    for (int y = 0; y < S; y++)
        for (int x = 0; x < S; x++) {
            const float px = x + 0.5f - x0, py = y + 0.5f - y0;
            float t = (px * ux + py * uy) / len;
            const float side = px * uy - py * ux;
            if (t < -0.02f || t > 1.02f) continue;
            const float tc = std::clamp(t, 0.0f, 1.0f), r = radius(tc);
            float d = std::fabs(side);
            if (t < 0 || t > 1) d = std::hypot(d, (t < 0 ? t : t - 1) * len);
            const float edge = std::clamp(r + 0.9f * k - d + 0.5f, 0.0f, 1.0f);
            const float fill = std::clamp(r - d + 0.5f, 0.0f, 1.0f);
            if (edge <= 0) continue;
            over(x, y, 0.14f, 0.08f, 0.04f, edge);
            if (fill <= 0) continue;
            const bool grip = tc >= 0.60f;
            const bool band = (tc > 0.61f && tc < 0.645f) || (tc > 0.67f && tc < 0.70f);
            float R = grip ? 0.43f : 0.60f, G = grip ? 0.25f : 0.38f, B = grip ? 0.13f : 0.21f;
            if (band) R = 0.30f, G = 0.17f, B = 0.09f;
            const float light = std::clamp(-side / std::max(r, 0.5f), -1.0f, 1.0f);
            const float lift = 0.22f * light + (grip ? 0.0f : 0.05f);
            R = std::clamp(R + lift, 0.0f, 1.0f), G = std::clamp(G + lift * 0.8f, 0.0f, 1.0f), B = std::clamp(B + lift * 0.5f, 0.0f, 1.0f);
            if (grip && !band && ((int(tc * 60) & 1) == 0)) R *= 0.93f, G *= 0.93f, B *= 0.93f;
            over(x, y, R, G, B, fill);
        }
    const float sx = x0 - 0.5f * k, sy = y0 - 0.5f * k;
    for (int y = 0; y < S; y++)
        for (int x = 0; x < S; x++) {
            const float ex = x + 0.5f - sx, ey = y + 0.5f - sy, d = std::hypot(ex, ey);
            const float glow = std::clamp(1.0f - d / (5.0f * k), 0.0f, 1.0f);
            if (glow > 0) over(x, y, 0.45f, 1.0f, 0.45f, glow * glow * 0.85f);
            const float arm = std::min(std::fabs(ex), std::fabs(ey));
            const float star = std::clamp(1.0f - arm / (0.7f * k), 0.0f, 1.0f) * std::clamp(1.0f - d / (6.5f * k), 0.0f, 1.0f);
            if (star > 0) over(x, y, 0.75f, 1.0f, 0.75f, star);
            const float heart = std::clamp(1.0f - d / (1.4f * k), 0.0f, 1.0f);
            if (heart > 0) over(x, y, 1.0f, 1.0f, 1.0f, heart);
        }
    std::vector<uint8_t> out(size_t(S) * S * 4);
    for (size_t i = 0; i < size_t(S) * S; i++) {
        const float a = c[i * 4 + 3];
        for (int ch = 0; ch < 3; ch++)
            out[i * 4 + size_t(ch)] = uint8_t(std::lround(std::clamp(a > 0 ? c[i * 4 + size_t(ch)] / a : 0.0f, 0.0f, 1.0f) * 255));
        out[i * 4 + 3] = uint8_t(std::lround(std::clamp(a, 0.0f, 1.0f) * 255));
    }
    hot[0] = int(sx), hot[1] = int(sy);
    return out;
}

void InputFrame() {
    static bool wand_set;
    if (!wand_set && front_set_cursor_rgba) {
        int hot[2];
        const int S = 80;
        const std::vector<uint8_t> px = WandPicture(S, hot);
        front_set_cursor_rgba(px.data(), S, S, hot[0], hot[1]);
        wand_set = true;
    }
    HWND w = static_cast<HWND>(Window());
    if (KbmActive() && w && GetForegroundWindow() == w && !MenuOpen() && !MenuMouseOn()) {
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
static std::atomic<bool> g_sprint{false};

static void SprintLatch(const Settings& s, uint8_t out[kPadInputs], const XBOX_GAMEPAD* g) {
    static bool was;
    static ULONGLONG still_since;
    constexpr uint32_t kLThumb = 14;
    if (!s.walk_sprint) {
        g_sprint.store(false);
        was = false;
        return;
    }
    const bool l3 = out[kLThumb] > 128;
    out[kLThumb] = 0;
    if (l3 && !was) {
        g_sprint.store(!g_sprint.load());
        still_since = 0;
        std::fprintf(stderr, "[SPRINT] L3: %s\n", g_sprint.load() ? "sprint" : "walk");
    }
    was = l3;
    if (!g_sprint.load()) return;
    const float x = g->sThumbLX / 32767.0f, y = g->sThumbLY / 32767.0f;
    if (x * x + y * y > 0.25f * 0.25f) {
        still_since = 0;
        return;
    }
    const ULONGLONG now = GetTickCount64();
    if (!still_since) still_since = now;
    else if (now - still_since >= 250) {
        g_sprint.store(false);
        std::fprintf(stderr, "[SPRINT] stick let go: walk\n");
    }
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
extern "C" int hpps_CutsceneInputLocked(void);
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
    if (s.cutscene_skip && !hpps_GameMenuUp() && hpps_CutsceneInputLocked()) {
        static bool told;
        bool any = false;
        for (uint32_t i = 0; i < app::kPadInputs; i++) {
            if (i == uint32_t(kStart)) continue;
            any |= out[i] > XBOX_ANALOG_BUTTON_THRESHOLD;
            out[i] = 0;
        }
        if (any && !told) std::fprintf(stderr, "[SKIP] buttons pressed in a cutscene: kept from the game\n");
        told = any;
    }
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
extern "C" void app_SkipFlags(int* black, int* hush, int* skipping) {
    *black = app::g_skip_black.load(), *hush = app::g_skip_hush.load(), *skipping = app::g_skipping.load();
}
extern "C" int app_SkipFast(void) { return app::g_skip_black.load() && hpps_SkipClockFast(); }

extern "C" int hpps_WalkCap(void) { return app::Get().walk_sprint && !app::g_sprint.load(); }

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
        const bool menu_mouse = app::MenuMouseOn();
        const bool inv_mouse = app::InvMouse();
        const int inv_click = app::InvClick();
        const bool menu_keys = (hpps_GameMenuUp() || hpps_InventoryUp()) && hpps_MenuKeys();
        const bool ask_keys = hpps_InventoryUp() && hpps_BookEsc(1);
        for (uint32_t i = 0; i < app::kPadInputs; i++)
            if (app::Held(s.keys[i]) &&
                !(menu_mouse && app::IsMouseKey(s.keys[i]) &&
                  (!inv_mouse || (s.keys[i] == PAD_KEY_MOUSE1 && inv_click))) &&
                !(menu_keys && (s.keys[i] == VK_ESCAPE || s.keys[i] == VK_RETURN)) &&
                !(ask_keys && (s.keys[i] == VK_ESCAPE || s.keys[i] == VK_RETURN)))
                out[i] = 255;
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
    if (port == 0 && app::MenuMouse(out)) kbm_used = true;
    if (pad_used != kbm_used) app::NoteDevice(kbm_used);
    if (port == 0 && front_cursor_pad_hide) front_cursor_pad_hide(app::g_device.load() == 0 && !app::MenuOpen());
    if (port == 0) app::MenuRepeat(g);
    pad_map_invert(&m, p);
    if (port == 0) {
        const bool keys = app::KbmActive() && GetForegroundWindow() == static_cast<HWND>(app::Window()) &&
                          !app::MenuOpen();
        app::SneakToggle(s, in, keys);
        if (app::SneakOn()) app::SneakStick(&g->sThumbLX, &g->sThumbLY);
        app::SprintLatch(s, out, g);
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
extern "C" int hpps_PromptMenuKeys(void);
extern "C" uint32_t app_PadInputKeyRaw(int pad_input) {
    return pad_input >= 0 && pad_input < int(app::kPadInputs) ? app::Get().keys[pad_input] : 0;
}
extern "C" uint32_t app_PadInputKey(int pad_input) {
    if ((hpps_PromptMenuKeys() || hpps_BookKeys()) && (pad_input == 0 || pad_input == 1))
        return pad_input == 0 ? VK_RETURN : VK_ESCAPE;
    return pad_input >= 0 && pad_input < int(app::kPadInputs) ? app::Get().keys[pad_input] : 0;
}
extern "C" int app_MenuSqueeze(void) { return app::LiveAspect() == app::AspectMode::Wide; }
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
