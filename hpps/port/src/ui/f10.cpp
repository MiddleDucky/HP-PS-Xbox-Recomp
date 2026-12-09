#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifdef _WIN32
#include <shellapi.h>
#else
#include <spawn.h>
extern char** environ;
#endif

#include "ui/f10.h"

#include <RmlUi/Core.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include "app/app.h"
#include "pad/pad.h"
#include "ui/f10_game.h"
#include "ui/ui_renderer.h"

namespace {
#include "launcher/font/title_font.inc"
}

extern "C" int app_GameOptRows(int page);
extern "C" const char* app_GameOptLabel(int page, int row);
extern "C" const char* app_GameOptValue(int page, int row);
extern "C" void app_GameOptStep(int page, int row, int dir);
extern "C" void app_GameOptLeave(int page);
extern "C" uint32_t xdeep_get(void) __attribute__((weak));
extern "C" void xdeep_set(uint32_t parts) __attribute__((weak));
extern "C" void xdeep_gpu_frames(uint32_t frames) __attribute__((weak));
extern "C" void xgpu_texture_pack_reload(void) __attribute__((weak));
extern "C" uint32_t xgpu_texture_pack_counts(uint32_t* found, uint32_t* dumped) __attribute__((weak));
constexpr uint32_t kDeepCpu = 0x7, kDeepHle = 0x8, kDeepGpu = 0xF0, kDeepCheck = 0x100;

#define GET_X_LPARAM(lp) int(short(LOWORD(lp)))
#define GET_Y_LPARAM(lp) int(short(HIWORD(lp)))

namespace ui {
namespace {

class System : public Rml::SystemInterface {
public:
    double GetElapsedTime() override {
        static LARGE_INTEGER f, t0;
        LARGE_INTEGER c;
        if (!f.QuadPart) QueryPerformanceFrequency(&f), QueryPerformanceCounter(&t0);
        QueryPerformanceCounter(&c);
        return double(c.QuadPart - t0.QuadPart) / double(f.QuadPart);
    }
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override {
        if (message.rfind("Could not get value from data variable 'rows[", 0) == 0) return true;
        if (type <= Rml::Log::LT_WARNING) std::fprintf(stderr, "[UI] RmlUi: %s\n", message.c_str());
        return true;
    }
};

System g_system;
UiRenderer* g_render = nullptr;
Rml::Context* g_ctx = nullptr;
Rml::ElementDocument* g_doc = nullptr;
Rml::DataModelHandle g_model;
bool g_ready = false;
std::vector<Rml::byte> g_body_font;

enum class Kind { Open, Value, Action, Info };

struct Row {
    std::string label, value;
    Kind kind = Kind::Info;
    int arg = 0;
};

struct RowView {
    Rml::String label, value;
    bool sel = false, head = false, dim = false;
};

enum Page { kList = -1, kKeys = 100, kRemap = 101, kRemapButton = 102, kDebug = 103 };

struct Place {
    int page = kList, sel = 0, arg = 0;
};

std::vector<Place> g_stack{Place{}};
std::vector<Row> g_rows;
std::vector<RowView> g_view;
Rml::String g_title, g_hints;
int g_marks = 0;

std::mutex g_queue_lock;
struct Msg {
    unsigned msg;
    uintptr_t wp;
    intptr_t lp;
};
std::vector<Msg> g_queue;

Place& Here() { return g_stack.back(); }

std::string PadName(uint32_t i) { return i < app::kPadInputs ? app::kPadInputNames[i] : "none"; }

void Save() { app::Save(); }

int GamePages() { return app_GameOptRows(-1); }

std::string PageName(int page) {
    if (page == kList) return "Options";
    if (page == kKeys) return "Key bindings";
    if (page == kRemap) return "Button remapping";
    if (page == kRemapButton) return std::string("Game button ") + app::kPadInputNames[Here().arg];
    if (page == kDebug) return "Debug";
    return app_GameOptLabel(-1, page);
}

void BuildRows() {
    g_rows.clear();
    app::Settings& s = app::Get();
    const Place& h = Here();
    auto add = [](std::string label, std::string value, Kind kind, int arg = 0) {
        g_rows.push_back({std::move(label), std::move(value), kind, arg});
    };
    switch (h.page) {
        case kList:
            for (int p = 0; p < GamePages(); p++) add(app_GameOptLabel(-1, p), "", Kind::Open, p);
            add("Key bindings", "", Kind::Open, kKeys);
            add("Button remapping", "", Kind::Open, kRemap);
            add("Debug", "", Kind::Open, kDebug);
            add("Close", "", Kind::Action, 0);
            break;
        case kKeys:
            for (uint32_t i = 0; i < app::kKeyBinds; i++) {
                const bool waiting = app::KeyCaptureBinding() == int(i);
                add(app::kKeyBindNames[i], waiting ? "Press a key or mouse button (Esc clears)" : app::KeyName(s.keys[i]),
                    Kind::Value, int(i));
            }
            add("Default keys", "", Kind::Action, 1);
            break;
        case kRemap:
            for (uint32_t i = 0; i < app::kPadInputs; i++) {
                std::string v = PadName(s.pad_map[i]);
                if (s.pad_map2[i] < app::kPadInputs) v += " + " + PadName(s.pad_map2[i]);
                if (s.pad_map3[i] < app::kPadInputs) v += " + " + PadName(s.pad_map3[i]);
                add(std::string("Game ") + app::kPadInputNames[i], v, Kind::Open, int(i));
            }
            add("Default buttons", "", Kind::Action, 2);
            break;
        case kRemapButton: {
            const uint32_t i = uint32_t(h.arg);
            add("Pad button", PadName(s.pad_map[i]), Kind::Value, 0);
            add("Also", PadName(s.pad_map2[i]), Kind::Value, 1);
            add("And also", PadName(s.pad_map3[i]), Kind::Value, 2);
            add("Any of them presses the game's button. On a 360 / One pad LB is White, RB Black.", "", Kind::Info);
            break;
        }
        case kDebug:
#ifdef F10_TRAINER
            add("Open the trainer (F6)", "", Kind::Action, 10);
#endif
            add("Mark this moment in the log", g_marks ? std::to_string(g_marks) + " written" : "", Kind::Action, 11);
            add("Open the logs folder", "", Kind::Action, 12);
            if (xdeep_get && xdeep_set) {
                const uint32_t d = xdeep_get();
                auto onoff = [d](uint32_t m) { return std::string((d & m) == m ? "On" : (d & m) ? "Partly" : "Off"); };
                add("Deep log: CPU", onoff(kDeepCpu), Kind::Value, 15);
                add("Deep log: enhancements", onoff(kDeepHle), Kind::Value, 16);
                add("Deep log: GPU", onoff(kDeepGpu), Kind::Value, 17);
                add("Deep log: corruption checks", onoff(kDeepCheck), Kind::Value, 18);
                if (xdeep_gpu_frames) add("Deep log: capture the next GPU frame", "", Kind::Action, 19);
            }
            if (xgpu_texture_pack_reload && xgpu_texture_pack_counts) {
                uint32_t found = 0, dumped = 0;
                const uint32_t drawn = xgpu_texture_pack_counts(&found, &dumped);
                add("Texture pack: HD textures from textures/HPPS",
                    std::string(s.texture_pack ? "On" : "Off") + (s.texture_pack ? ", " + std::to_string(found) + " found, " +
                                                                      std::to_string(drawn) + " drawn" : ""),
                    Kind::Value, 20);
                add("Texture pack: dump textures to textures/dump/HPPS",
                    std::string(s.texture_dump ? "On, " + std::to_string(dumped) + " written" : "Off"), Kind::Value, 21);
                add("Texture pack: read the folder again (after adding or changing files)", "", Kind::Action, 22);
            }
#ifdef F10_DEBUG_KEYS
            add("Renderer debug keys (F7 F8 F9)", s.debug_keys ? "On" : "Off", Kind::Value, 13);
#endif
#ifdef F10_AUDIO_TRACE
            add("Audio trace", s.audio_trace ? "On" : "Off", Kind::Value, 14);
#endif
            break;
        default:
            for (int r = 0; r < app_GameOptRows(h.page); r++)
                add(app_GameOptLabel(h.page, r), app_GameOptValue(h.page, r), Kind::Value, r);
            break;
    }
}

void Open(int page, int arg = 0) { g_stack.push_back(Place{page, 0, arg}); }

void Close() {
    app::CancelKeyCapture();
    while (g_stack.size() > 1) {
        if (Here().page >= 0 && Here().page < 100) app_GameOptLeave(Here().page);
        g_stack.pop_back();
    }
    g_stack.back().sel = 0;
    if (app::PanelOpen()) app::ToggleMenu();
}

void Back() {
    if (app::KeyCaptureBinding() >= 0) {
        app::CancelKeyCapture();
        return;
    }
    if (g_stack.size() == 1) {
        Close();
        return;
    }
    if (Here().page >= 0 && Here().page < 100) app_GameOptLeave(Here().page);
    g_stack.pop_back();
}

void Turn(int dir) {
    if (g_stack.size() != 2) return;
    const int pages = GamePages() + 3;
    auto index = [&](int page) { return page < 100 ? page : GamePages() + (page - kKeys); };
    auto page_at = [&](int i) { return i < GamePages() ? i : kKeys + (i - GamePages()); };
    if (Here().page >= 0 && Here().page < 100) app_GameOptLeave(Here().page);
    const int next = page_at(((index(Here().page) + dir) % pages + pages) % pages);
    g_stack.back() = Place{next, 0, 0};
    g_stack.front().sel = index(next);
}

void Step(const Row& r, int dir) {
    app::Settings& s = app::Get();
    const Place& h = Here();
    if (r.kind != Kind::Value) return;
    if (h.page >= 0 && h.page < 100) {
        app_GameOptStep(h.page, r.arg, dir);
        return;
    }
    if (h.page == kRemapButton) {
        uint32_t* slot[3] = {&s.pad_map[h.arg], &s.pad_map2[h.arg], &s.pad_map3[h.arg]};
        const int n = r.arg == 0 ? int(app::kPadInputs) : int(app::kPadInputs) + 1;
        *slot[r.arg] = uint32_t(((int(std::min<uint32_t>(*slot[r.arg], uint32_t(n - 1))) + dir) % n + n) % n);
        Save();
    } else if (h.page == kDebug) {
#ifdef F10_DEBUG_KEYS
        if (r.arg == 13) s.debug_keys = !s.debug_keys, Save();
#endif
#ifdef F10_AUDIO_TRACE
        if (r.arg == 14) s.audio_trace = !s.audio_trace;
#endif
        if (r.arg == 20) s.texture_pack = !s.texture_pack, Save();
        if (r.arg == 21) s.texture_dump = !s.texture_dump, Save();
        if (xdeep_get && xdeep_set && r.arg >= 15 && r.arg <= 18) {
            static const uint32_t kPart[4] = {kDeepCpu, kDeepHle, kDeepGpu, kDeepCheck};
            const uint32_t m = kPart[r.arg - 15], d = xdeep_get();
            xdeep_set((d & m) == m ? d & ~m : d | m);
        }
        (void)s;
    }
}

void Press(const Row& r) {
    app::Settings& s = app::Get();
    switch (r.kind) {
        case Kind::Open:
            Open(Here().page == kRemap ? kRemapButton : r.arg, r.arg);
            return;
        case Kind::Value:
            if (Here().page == kKeys) app::StartKeyCapture(r.arg);
            else Step(r, +1);
            return;
        case Kind::Action:
            break;
        case Kind::Info:
            return;
    }
    switch (r.arg) {
        case 0: Close(); break;
        case 1: {
            const app::Settings d;
            std::copy(std::begin(d.keys), std::end(d.keys), std::begin(s.keys));
            Save();
            break;
        }
        case 2:
            for (uint32_t i = 0; i < app::kPadInputs; i++)
                s.pad_map[i] = i, s.pad_map2[i] = s.pad_map3[i] = app::kPadInputs;
            Save();
            break;
#ifdef F10_TRAINER
        case 10:
            Close();
            F10OpenTrainer();
            break;
#endif
        case 11: {
            SYSTEMTIME t;
            GetLocalTime(&t);
            std::fprintf(stderr, "[MARK] %d at %02u:%02u:%02u.%03u (marked from F10's Debug page)\n", ++g_marks, t.wHour,
                         t.wMinute, t.wSecond, t.wMilliseconds);
            F10MarkExtra();
            break;
        }
        case 22:
            if (xgpu_texture_pack_reload) xgpu_texture_pack_reload();
            break;
        case 19:
            Close();
            if (xdeep_gpu_frames) xdeep_gpu_frames(1);
            break;
        case 12: {
            std::error_code ec;
            const char* ld = std::getenv("XBOX_LOG_DIR");
            std::filesystem::path dir = std::filesystem::current_path(ec) / (ld && *ld ? ld : "logs");
            if (!std::filesystem::is_directory(dir, ec)) dir = app::ExeDir() / "logs";
            if (!std::filesystem::is_directory(dir, ec)) dir = app::ExeDir();
#ifdef _WIN32
            ShellExecuteW(nullptr, L"open", dir.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
            {
                const std::string d = dir.string();
                char* argv[] = {const_cast<char*>("xdg-open"), const_cast<char*>(d.c_str()), nullptr};
                pid_t pid;
                posix_spawnp(&pid, "xdg-open", nullptr, nullptr, argv, environ);
            }
#endif
            break;
        }
    }
}

void Select(int i) {
    if (g_rows.empty()) return;
    Here().sel = std::clamp(i, 0, int(g_rows.size()) - 1);
}

void Move(int dir) {
    if (g_rows.empty()) return;
    int i = Here().sel;
    for (size_t n = 0; n < g_rows.size(); n++) {
        i = (i + dir + int(g_rows.size())) % int(g_rows.size());
        if (g_rows[size_t(i)].kind != Kind::Info) break;
    }
    Here().sel = i;
}

const Row* Current() {
    const int i = Here().sel;
    return i >= 0 && i < int(g_rows.size()) ? &g_rows[size_t(i)] : nullptr;
}

enum Act { kUp, kDown, kLeft, kRight, kA, kB, kLb, kRb, kStart, kActs };

void Do(Act a) {
    if (app::KeyCaptureBinding() >= 0) {
        if (a == kB) Back();
        return;
    }
    const Row* r = Current();
    switch (a) {
        case kUp: Move(-1); break;
        case kDown: Move(+1); break;
        case kLeft: if (r) Step(*r, -1); break;
        case kRight: if (r) Step(*r, +1); break;
        case kA: if (r) Press(*r); break;
        case kB: Back(); break;
        case kLb: Turn(-1); break;
        case kRb: Turn(+1); break;
        case kStart: Close(); break;
        default: break;
    }
}

void PollPad() {
    static bool held[kActs];
    static double since[kActs], last[kActs];
    pad_state p;
    bool now[kActs] = {};
    if (pad_read(0, &p, nullptr)) {
        now[kUp] = (p.buttons & PAD_DPAD_UP) || p.ly > 16000;
        now[kDown] = (p.buttons & PAD_DPAD_DOWN) || p.ly < -16000;
        now[kLeft] = (p.buttons & PAD_DPAD_LEFT) || p.lx < -16000;
        now[kRight] = (p.buttons & PAD_DPAD_RIGHT) || p.lx > 16000;
        now[kA] = p.analog[PAD_A] > 64;
        now[kB] = p.analog[PAD_B] > 64;
        now[kLb] = p.analog[PAD_WHITE] > 64;
        now[kRb] = p.analog[PAD_BLACK] > 64;
        now[kStart] = (p.buttons & PAD_START) != 0;
    }
    const double t = g_system.GetElapsedTime();
    for (int a = 0; a < kActs; a++) {
        if (now[a] && !held[a]) {
            Do(Act(a));
            since[a] = last[a] = t;
        } else if (now[a] && a <= kRight && t - since[a] > 0.35 && t - last[a] > 0.09) {
            Do(Act(a));
            last[a] = t;
        }
        held[a] = now[a];
    }
}

void HandleMessages() {
    std::vector<Msg> q;
    {
        std::lock_guard lock(g_queue_lock);
        q.swap(g_queue);
    }
    for (const Msg& m : q) {
        switch (m.msg) {
            case WM_KEYDOWN:
                if (app::KeyCaptureBinding() >= 0) break;
                switch (m.wp) {
                    case VK_UP: Do(kUp); break;
                    case VK_DOWN: Do(kDown); break;
                    case VK_LEFT: Do(kLeft); break;
                    case VK_RIGHT: Do(kRight); break;
                    case VK_RETURN: case VK_SPACE: Do(kA); break;
                    case VK_ESCAPE: case VK_BACK: Do(kB); break;
                    case VK_PRIOR: Do(kLb); break;
                    case VK_NEXT: Do(kRb); break;
                    default: break;
                }
                break;
            case WM_MOUSEMOVE:
                g_ctx->ProcessMouseMove(GET_X_LPARAM(m.lp), GET_Y_LPARAM(m.lp), 0);
                break;
            case WM_LBUTTONDOWN: g_ctx->ProcessMouseButtonDown(0, 0); break;
            case WM_LBUTTONUP: g_ctx->ProcessMouseButtonUp(0, 0); break;
            case WM_RBUTTONDOWN: Do(kB); break;
            case WM_MOUSEWHEEL:
                g_ctx->ProcessMouseWheel(-float(GET_WHEEL_DELTA_WPARAM(m.wp)) / float(WHEEL_DELTA), 0);
                break;
            default:
                break;
        }
    }
}

const char kDocument[] = R"RML(
<rml>
<head>
<title>Options</title>
<style>
body { width: 100%; height: 100%; font-family: Quorum; font-size: 20dp; color: #f3ead2; }
#frame {
    position: absolute; left: 50%; top: 50%; width: 780dp; height: 600dp; margin-left: -390dp; margin-top: -300dp;
    padding: 18dp 34dp; box-sizing: border-box;
    decorator: vertical-gradient(%TOP% %BOTTOM%);
    border: 2dp #deba5c;
}
#game { display: block; font-family: "Magic School One"; font-size: 46dp; color: #deba5c; text-align: center; }
#page { display: block; font-size: 24dp; color: #deba5c; text-align: center; margin: 2dp 0 12dp 0;
        border-bottom: 1dp #deba5c80; padding-bottom: 8dp; }
#rows { display: block; height: 430dp; overflow-y: auto; }
.row { display: block; padding: 7dp 14dp; border-left: 4dp transparent; }
.row.sel { background-color: #deba5c30; border-left-color: #deba5c; color: #ffffff; }
.row.dim { color: #b7a8c9; font-size: 16dp; }
.value { float: right; color: #deba5c; }
#hints { position: absolute; left: 0; right: 0; bottom: 14dp; text-align: center; font-size: 16dp; color: #b7a8c9; }
scrollbarvertical { width: 6dp; margin-left: 4dp; }
scrollbarvertical slidertrack { background-color: #00000040; }
scrollbarvertical sliderbar { background-color: #deba5c90; }
</style>
</head>
<body data-model="f10">
<div id="frame">
    <span id="game">Harry Potter</span>
    <span id="page">{{title}}</span>
    <div id="rows">
        <div class="row" data-for="r, i : rows" data-class-sel="r.sel" data-class-dim="r.dim"
             data-event-mouseover="hover(i)" data-event-click="press(i)">
            {{r.label}}<span class="value">{{r.value}}</span>
        </div>
    </div>
    <div id="hints">{{hints}}</div>
</div>
</body>
</rml>
)RML";

bool LoadFonts() {
    bool title = Rml::LoadFontFace({reinterpret_cast<const Rml::byte*>(kTitleFont), sizeof kTitleFont},
                                   "Magic School One", Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Normal);
    for (const auto& p : F10BodyFonts()) {
        std::ifstream f(p, std::ios::binary);
        if (!f) continue;
        g_body_font.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        if (g_body_font.empty()) continue;
        if (Rml::LoadFontFace({g_body_font.data(), g_body_font.size()}, "Quorum", Rml::Style::FontStyle::Normal,
                              Rml::Style::FontWeight::Normal, true)) {
            std::fprintf(stderr, "[UI] panel text in %s\n", p.string().c_str());
            return title;
        }
    }
#ifdef _WIN32
    for (const wchar_t* face : {L"Segoe UI", L"Tahoma", L"Arial"}) {
        HDC dc = CreateCompatibleDC(nullptr);
        HFONT font = CreateFontW(-20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS,
                                 CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, face);
        HGDIOBJ old = dc && font ? SelectObject(dc, font) : nullptr;
        wchar_t got[LF_FACESIZE] = {};
        if (old) GetTextFaceW(dc, LF_FACESIZE, got);
        const DWORD n = old && !_wcsicmp(got, face) ? GetFontData(dc, 0, 0, nullptr, 0) : GDI_ERROR;
        if (n != GDI_ERROR && n > 0) {
            g_body_font.resize(n);
            if (GetFontData(dc, 0, 0, g_body_font.data(), n) != n) g_body_font.clear();
        }
        if (old) SelectObject(dc, old);
        if (font) DeleteObject(font);
        if (dc) DeleteDC(dc);
        if (!g_body_font.empty() &&
            Rml::LoadFontFace({g_body_font.data(), g_body_font.size()}, "Quorum", Rml::Style::FontStyle::Normal,
                              Rml::Style::FontWeight::Normal, true)) {
            std::fprintf(stderr, "[UI] panel text in %ls (from the system, no font file)\n", face);
            return title;
        }
        g_body_font.clear();
    }
#endif
    std::fprintf(stderr, "[UI] no font for the panel's text\n");
    return false;
}

void RefreshView() {
    BuildRows();
    if (!g_rows.empty() && (Here().sel >= int(g_rows.size()) || g_rows[size_t(Here().sel)].kind == Kind::Info))
        Select(Here().sel), Move(Here().sel >= int(g_rows.size()) - 1 ? -1 : +1);
    g_view.resize(g_rows.size());
    for (size_t i = 0; i < g_rows.size(); i++) {
        const Row& r = g_rows[i];
        RowView& v = g_view[i];
        v.label = r.label;
        v.value = r.kind == Kind::Value ? "<  " + r.value + "  >" : r.value;
        v.sel = int(i) == Here().sel;
        v.dim = r.kind == Kind::Info;
    }
    g_title = PageName(Here().page);
    const bool pad = F10PromptsPad();
    if (app::KeyCaptureBinding() >= 0)
        g_hints = pad ? "B  cancel" : "Press the key or mouse button to bind     Esc  clear it";
    else if (g_stack.size() == 2)
        g_hints = pad ? "A  select     B  back     LB / RB  page     Start  close"
                      : "Enter  select     Esc  back     PgUp / PgDn  page     F10  close";
    else
        g_hints = pad ? "A  select     B  back     Start  close" : "Enter  select     Esc  back     F10  close";
    g_model.DirtyAllVariables();
}

}

bool F10Init(UiRenderer* renderer) {
    if (g_ready) return true;
    if (const char* e = std::getenv("RECOMP_F10_IMGUI"); e && *e == '1') return false;
    if (!renderer) return false;
    g_render = renderer;
    Rml::SetRenderInterface(g_render);
    Rml::SetSystemInterface(&g_system);
    if (!Rml::Initialise()) return false;
    if (!LoadFonts()) std::fprintf(stderr, "[UI] some of the panel's fonts are missing\n");
    g_ctx = Rml::CreateContext("f10", Rml::Vector2i(1280, 720));
    if (!g_ctx) return false;
    if (Rml::DataModelConstructor c = g_ctx->CreateDataModel("f10")) {
        if (auto rv = c.RegisterStruct<RowView>()) {
            rv.RegisterMember("label", &RowView::label);
            rv.RegisterMember("value", &RowView::value);
            rv.RegisterMember("sel", &RowView::sel);
            rv.RegisterMember("head", &RowView::head);
            rv.RegisterMember("dim", &RowView::dim);
        }
        c.RegisterArray<std::vector<RowView>>();
        c.Bind("rows", &g_view);
        c.Bind("title", &g_title);
        c.Bind("hints", &g_hints);
        c.BindEventCallback("hover", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a) {
            if (!a.empty() && app::KeyCaptureBinding() < 0) {
                const int i = a[0].Get<int>();
                if (i >= 0 && i < int(g_rows.size()) && g_rows[size_t(i)].kind != Kind::Info) Select(i);
            }
        });
        c.BindEventCallback("press", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a) {
            if (a.empty() || app::KeyCaptureBinding() >= 0) return;
            const int i = a[0].Get<int>();
            if (i < 0 || i >= int(g_rows.size())) return;
            Select(i);
            const Row r = g_rows[size_t(i)];
            Press(r);
        });
        g_model = c.GetModelHandle();
    }
    BuildRows();
    g_view.resize(g_rows.size());
    std::string doc = kDocument;
    doc.replace(doc.find("%TOP%"), 5, kF10Top);
    doc.replace(doc.find("%BOTTOM%"), 8, kF10Bottom);
    g_doc = g_ctx->LoadDocumentFromMemory(doc, "[f10]");
    if (!g_doc) return false;
    g_ready = true;
    std::fprintf(stderr, "[UI] F10 panel on RmlUi %s\n", Rml::GetVersion().c_str());
    return true;
}

bool F10Ready() { return g_ready; }

void F10Message(unsigned msg, uintptr_t wp, intptr_t lp) {
    if (!g_ready) return;
    std::lock_guard lock(g_queue_lock);
    if (g_queue.size() < 256) g_queue.push_back({msg, wp, lp});
}

void F10Frame(void* cmd) {
    if (!g_ready) return;
    static bool was_open = false;
    const bool open = app::PanelOpen();
    if (!open) {
        if (was_open) {
            app::CancelKeyCapture();
            while (g_stack.size() > 1) {
                if (Here().page >= 0 && Here().page < 100) app_GameOptLeave(Here().page);
                g_stack.pop_back();
            }
            g_doc->Hide();
        }
        was_open = false;
        std::lock_guard lock(g_queue_lock);
        g_queue.clear();
        return;
    }
    if (!was_open) {
        g_doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
        was_open = true;
        PollPad();
        std::lock_guard lock(g_queue_lock);
        g_queue.clear();
    } else {
        HandleMessages();
        PollPad();
    }
    if (const int b = app::KeyCaptureBinding(); b >= 0 && b < int(app::kKeyBinds)) {
        if (uint32_t vk; app::TakeCapturedKey(&vk)) {
            app::Get().keys[b] = vk;
            Save();
        }
    }
    if (!app::PanelOpen()) return;

    RECT rc{};
    GetClientRect(static_cast<HWND>(app::Window()), &rc);
    const int w = std::max<LONG>(rc.right - rc.left, 1), h = std::max<LONG>(rc.bottom - rc.top, 1);
    g_ctx->SetDimensions(Rml::Vector2i(w, h));
    g_ctx->SetDensityIndependentPixelRatio(std::max(0.5f, float(h) / 720.0f));
    RefreshView();
    g_ctx->Update();
    if (Rml::Element* sel = g_doc->QuerySelector(".row.sel")) sel->ScrollIntoView(Rml::ScrollIntoViewOptions(Rml::ScrollAlignment::Nearest));
    g_render->Begin(cmd, w, h);
    g_ctx->Render();
    g_render->End();
}

}
