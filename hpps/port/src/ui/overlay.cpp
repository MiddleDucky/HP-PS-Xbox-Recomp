#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <cstdint>
#include <cmath>
#include <cstdio>

#include <imgui.h>
#if defined(_WIN32) && !defined(XBE_LIFTER)
#include <backends/imgui_impl_win32.h>
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
#endif

#include "app/app.h"
#include "../launcher/font/title_font.inc"

extern "C" void xbox_FramebufferWindowSetMsgHook(int (*fn)(void*, unsigned, uintptr_t, intptr_t));
extern "C" int app_PromptsKbm(void);
extern "C" const char* app_ButtonKeyLabel(int pad_input);

extern "C" void front_cursor_custom(int on) __attribute__((weak));
extern "C" int xgpu_frame_to_window(float fx, float fy, float* wx, float* wy) __attribute__((weak));
extern "C" int hpps_MenuScroll(int* up, int* down, float* fx, float* fy);

namespace ui {
bool F10Ready();
void F10Message(unsigned msg, uintptr_t wp, intptr_t lp);
}

namespace app {

bool (*g_imgui_panel)(bool start) = nullptr;

namespace {

std::atomic<bool> g_open{false};
std::atomic<bool> g_start{false};
std::atomic<bool> g_ui{false};
ImFont* g_title_font;

void Shadowed(ImDrawList* dl, ImFont* font, float size, ImVec2 p, ImU32 colour, const char* text, float off = 1.0f) {
    dl->AddText(font, size, ImVec2(p.x + off, p.y + off), IM_COL32(0, 0, 0, 200), text);
    dl->AddText(font, size, p, colour, text);
}

void DrawFps() {
    const Perf& pf = g_perf;
    char lines[3][96];
    int n = 0;
    if (pf.frame_ms > 0) std::snprintf(lines[n++], sizeof lines[0], "%.0f FPS  %.1f ms", g_fps.load(), pf.frame_ms.load());
    else std::snprintf(lines[n++], sizeof lines[0], "%.0f FPS", g_fps.load());
    if (pf.cpu_pct >= 0)
        std::snprintf(lines[n++], sizeof lines[0], "CPU %.0f%% (%.1f cores)  RAM %.2f GB", pf.cpu_pct.load(),
                      pf.cpu_cores.load(), pf.ram_mb / 1024.0f);
    if (pf.gpu_pct >= 0 && pf.vram_mb >= 0)
        std::snprintf(lines[n++], sizeof lines[0], "GPU %.0f%% (%.1f ms)  VRAM %.0f / %.0f MB", pf.gpu_pct.load(),
                      pf.gpu_ms.load(), pf.vram_mb.load(), pf.vram_budget_mb.load());
    else if (pf.gpu_pct >= 0)
        std::snprintf(lines[n++], sizeof lines[0], "GPU %.0f%% (%.1f ms)", pf.gpu_pct.load(), pf.gpu_ms.load());
    else if (pf.vram_mb >= 0)
        std::snprintf(lines[n++], sizeof lines[0], "VRAM %.0f / %.0f MB", pf.vram_mb.load(), pf.vram_budget_mb.load());
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImVec2 p(12, 8);
    for (int i = 0; i < n; i++) {
        const float size = ImGui::GetFontSize() * (i ? 1.0f : 1.25f);
        Shadowed(dl, ImGui::GetFont(), size, p, i ? IM_COL32(230, 230, 230, 255) : IM_COL32(255, 255, 80, 255), lines[i]);
        p.y += size + 2;
    }
}

void DrawSkipHint() {
    const bool skipping = g_skipping.load();
    if (!skipping && !g_skip_offer.load()) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = ImGui::GetFont();
    ImFont* words = g_title_font ? g_title_font : font;
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float unit = ImGui::GetFontSize() * 1.25f, text_size = unit * 1.5f, margin = unit * 1.4f;
    if (skipping) {
        dl->AddRectFilled(ImVec2(0, 0), screen, IM_COL32(0, 0, 0, 255));
        const float phase = float(GetTickCount64() % 1600) / 1600.0f * 2.0f * 3.14159265f;
        const float glow = 0.15f + 0.85f * (0.5f + 0.5f * std::cos(phase));
        const auto a = [glow](int v) { return int(v * glow); };
        const char* text = "Skipping...";
        const float big = text_size * 1.45f;
        const ImVec2 size = words->CalcTextSizeA(big, FLT_MAX, 0.0f, text);
        const ImVec2 at(screen.x - size.x - margin, screen.y - size.y - margin);
        dl->AddText(words, big, ImVec2(at.x + 2.5f, at.y + 2.5f), IM_COL32(40, 22, 0, a(220)), text);
        dl->AddText(words, big, ImVec2(at.x, at.y - 1.0f), IM_COL32(255, 236, 160, a(255)), text);
        dl->AddText(words, big, at, IM_COL32(222, 172, 60, a(255)), text);
        return;
    }
    const uint64_t offer = g_skip_offer.load();
    const uint64_t age = offer ? GetTickCount64() - offer : ~0ull;
    if (age > 4000) return;
    const float fade = age > 3000 ? 1.0f - float(age - 3000) / 1000.0f : 1.0f;
    const auto alpha = [fade](int a) { return int(a * fade); };
    const char* key = app_PromptsKbm() ? app_ButtonKeyLabel(12) : "";
    char text[64];
    std::snprintf(text, sizeof text, "Press %s to skip", *key ? key : "START");
    const ImVec2 ts = words->CalcTextSizeA(text_size, FLT_MAX, 0.0f, text);
    const ImVec2 at(screen.x - ts.x - margin, screen.y - ts.y - margin);
    dl->AddText(words, text_size, ImVec2(at.x + 2.0f, at.y + 2.0f), IM_COL32(40, 22, 0, alpha(220)), text);
    dl->AddText(words, text_size, ImVec2(at.x, at.y - 1.0f), IM_COL32(255, 236, 160, alpha(255)), text);
    dl->AddText(words, text_size, at, IM_COL32(222, 172, 60, alpha(255)), text);
}

void DrawScrollArrows() {
    int up = 0, down = 0;
    float fx = 0, fy = 0, wx = 0, wy = 0;
    if (!xgpu_frame_to_window || !hpps_MenuScroll(&up, &down, &fx, &fy) || !xgpu_frame_to_window(fx, fy, &wx, &wy))
        return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float h = ImGui::GetIO().DisplaySize.y, a = std::max(7.0f, h * 0.011f);
    const ImU32 on = IM_COL32(235, 240, 255, 235), off = IM_COL32(60, 100, 170, 110), rim = IM_COL32(0, 0, 0, 150);
    const ImVec2 u0(wx - 3.2f * a, wy), d0(wx - 0.8f * a, wy);
    auto tri = [&](ImVec2 c, bool point_up, ImU32 col) {
        const float k = point_up ? -1.0f : 1.0f;
        const ImVec2 p1(c.x, c.y + k * a * 0.9f), p2(c.x - a, c.y - k * a * 0.7f), p3(c.x + a, c.y - k * a * 0.7f);
        dl->AddTriangleFilled(ImVec2(p1.x + 1.5f, p1.y + 1.5f), ImVec2(p2.x + 1.5f, p2.y + 1.5f),
                              ImVec2(p3.x + 1.5f, p3.y + 1.5f), rim);
        dl->AddTriangleFilled(p1, p2, p3, col);
    };
    tri(u0, true, up ? on : off);
    tri(d0, false, down ? on : off);
}

void DrawNotes() {
    const char* text = nullptr;
    char pace[32];
    ImU32 colour = IM_COL32(255, 255, 255, 255);
    if (SneakOn()) {
        text = "Sneaking", colour = IM_COL32(170, 200, 255, 255);
    } else if (GetTickCount64() - g_pace_note.load() < 2000) {
        std::snprintf(pace, sizeof pace, "Keys: %s", kMoveModeNames[std::min<uint32_t>(Get().move_mode, kMoveModes - 1)]);
        text = pace;
    }
    if (!text) return;
    const float size = ImGui::GetFontSize() * 1.25f;
    Shadowed(ImGui::GetForegroundDrawList(), ImGui::GetFont(), size, ImVec2(12, Get().fps_counter ? 8 + size * 1.3f : 8),
             colour, text);
}

bool Down(unsigned msg) { return msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN; }
bool Repeat(intptr_t lp) { return (lp & (1 << 30)) != 0; }

int MsgHook(void* hwnd, unsigned msg, uintptr_t wp, intptr_t lp) {
    InputMessage(hwnd, msg, wp, lp);
    const bool open = g_open || g_start;
    if (msg == WM_SETCURSOR && LOWORD(lp) == HTCLIENT) {
        const bool wand = !open && MenuMouseOn();
        if (front_cursor_custom) front_cursor_custom(wand ? 1 : 0);
        if (!open && !wand) {
            SetCursor(nullptr);
            return 1;
        }
    }
    if (Down(msg) && wp == VK_F10) {
        if (!Repeat(lp) && !g_start) ToggleMenu();
        return 1;
    }
    if (msg == WM_SYSKEYDOWN && wp == VK_RETURN && (lp & (1 << 29))) {
        if (!Repeat(lp)) {
            Settings& s = Get();
            s.display_mode = s.display_mode == DisplayMode::Windowed ? DisplayMode::Borderless : DisplayMode::Windowed;
            Changed(true);
        }
        return 1;
    }
    if (g_open && ui::F10Ready()) ui::F10Message(msg, wp, lp);
#if defined(_WIN32) && !defined(XBE_LIFTER)
    else if (g_ui && g_imgui_panel && open) {
        std::lock_guard lock(UiLock());
        ImGui_ImplWin32_WndProcHandler(static_cast<HWND>(hwnd), msg, WPARAM(wp), LPARAM(lp));
    }
#endif
    if (!open) return 0;
    switch (msg) {
        case WM_KEYDOWN: case WM_CHAR: case WM_MOUSEWHEEL: case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: return 1;
        case WM_SYSKEYDOWN: return wp != VK_F4;
        default: return 0;
    }
}

}

bool MenuOpen() { return g_open || g_start; }
bool PanelOpen() { return g_open; }
void ToggleMenu() { g_open = !g_open; }
bool StartMenuOpen() { return g_start; }

void OpenStartMenu() {
    if (g_imgui_panel) g_start = true;
    else std::fprintf(stderr, "[UI] no start menu in this build: F10 has the settings\n");
}

void InitUi() {
    std::lock_guard lock(UiLock());
    if (g_ui) return;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    if (g_imgui_panel) io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.Fonts->AddFontDefault();
    ImFontConfig title{};
    title.FontDataOwnedByAtlas = false;
    g_title_font = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(kTitleFont), int(sizeof kTitleFont), 48.0f,
                                                  &title);
    ImGui::StyleColorsDark();
    ImGui::GetStyle().WindowRounding = 4;
#if defined(_WIN32) && !defined(XBE_LIFTER)
    ImGui_ImplWin32_Init(Window());
#endif
    g_ui = true;
    xbox_FramebufferWindowSetMsgHook(MsgHook);
    std::fprintf(stderr, "[UI] F10 opens the settings, Alt+Enter flips windowed / borderless\n");
}

void DrawUi() {
    InputFrame();
    ImGuiIO& io = ImGui::GetIO();
    io.FontGlobalScale = std::max(1.0f, io.DisplaySize.y / 720.0f);
    io.MouseDrawCursor = false;
    if (g_start) g_start = g_imgui_panel && g_imgui_panel(true);
    else if (g_open && !ui::F10Ready() && g_imgui_panel && !g_imgui_panel(false)) g_open = false;
    if (Get().fps_counter) DrawFps();
    DrawScrollArrows();
    DrawSkipHint();
    DrawNotes();
}

}

extern "C" int hpps_MenuOpen(void) { return app::MenuOpen(); }
