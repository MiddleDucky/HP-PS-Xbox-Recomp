#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <shellapi.h>
#else
#include <SDL3/SDL.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cfloat>
#include <cstring>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>
#ifdef _WIN32
#include <backends/imgui_impl_dx11.h>
#include <backends/imgui_impl_win32.h>
#endif

#include "../single_instance.h"
#include "gamefiles.h"
#include "font/title_font.inc"
#include "xiso.h"

#ifdef _WIN32
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
#endif

namespace {

struct Settings {
    bool wide = false;
    int display = 0;
    uint32_t width = 1920, height = 1080;
    uint32_t internal_height = 0;
    uint32_t msaa = 0, aniso = 0;
    bool smaa = false, vsync = true;
    bool show = true;
    int fps = 0;
    int colorblind = 0;
    uint32_t cb_strength = 100;
    bool kbm = true;
    uint32_t mouse_sens = 50;
    bool vibration = true, invert_x = false, invert_y = false;
    bool controller = true;
    std::string language;
    uint32_t pad[3][16] = {{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
                           {16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16},
                           {16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16}};
    int opt[64] = {};
    std::string keys[25];
    uint32_t sneak_pad = 16;
};

const char* const kPadNames[17] = {"A",  "B",    "X",    "Y",     "Black", "White",  "LT",     "RT", "Up",
                                   "Down", "Left", "Right", "Start", "Back", "LThumb", "RThumb", "None"};
const char* const kKeyKeys[25] = {"a",          "b",           "x",           "y",          "black",
                                  "white",      "lt",          "rt",          "up",         "down",
                                  "left",       "right",       "start",       "back",       "lthumb",
                                  "rthumb",     "move_forward", "move_back",  "move_left",  "move_right",
                                  "camera_up",  "camera_down", "camera_left", "camera_right", "sneak"};
const char* const kKeyLabels[25] = {
    "A", "B", "X", "Y", "Black", "White", "LT", "RT", "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Start",
    "Back", "Left stick click", "Right stick click", "Move forward", "Move back", "Move left", "Move right",
    "Camera up", "Camera down", "Camera left", "Camera right", "Sneak (toggle)"};
const char* const kKeyDefaults[25] = {"Space", "E",  "Mouse1", "Mouse2", "R",     "Q",    "Shift", "Ctrl", "1",
                                      "2",     "3",  "4",      "Escape", "Tab",   "C",    "Mouse3", "W",   "S",
                                      "A",     "D",  "Up",     "Down",   "Left",  "Right", "CapsLock"};

const char* const kPadKeys[16] = {"a",    "b",    "x",     "y",     "black", "white",  "lt",     "rt",
                                  "up",   "down", "left",  "right", "start", "back",   "lthumb", "rthumb"};

enum OptType { kHeader, kCheck, kCheckNot, kSlider, kChoice, kSpeakers };
struct Opt {
    const char* tab;
    const char* key;
    const char* label;
    OptType type;
    int def, lo, hi;
    const char* fmt;
    const char* const* names;
    const char* note;
};
const char* const kPromptNames[] = {"Follow the last input", "Controller buttons", "Keyboard keys"};
const char* const kMoveNames[] = {"Sneak", "Walk", "Run"};
const char* const kFsrNames[] = {"Off", "Ultra quality (1.3x)", "Quality (1.5x)", "Balanced (1.7x)", "Performance (2x)"};
const Opt kOpts[] = {
    {"Game", nullptr, "Enhancements", kHeader, 0, 0, 0, nullptr, nullptr, nullptr},
    {"Game", "bean_names", "Announce bean flavours on pickup", kCheck, 1, 0, 0, nullptr, nullptr, nullptr},
    {"Game", "wide_menus", "Menus fill 16:9", kCheck, 1, 0, 0, nullptr, nullptr,
     "With 16:9, the menus, the menu movie and the loading screens fill the width. Off: 4:3 between bars."},
    {"Game", "camera_slide", "Enhanced camera (beta)", kCheck, 1, 0, 0, nullptr, nullptr,
     "Slides along walls and stays in the room, as in Prisoner of Azkaban. Beta: if it ends up outside the room, press Black (the camera reset)."},
    {"Game", "camera_auto_center", "Camera swings behind Harry", kCheck, 1, 0, 0, nullptr, nullptr,
     "The camera swings round behind Harry as he runs, as on the console. Off: it moves with him and stays at the angle you left it."},
    {"Game", "show_hints", "Show hints", kCheck, 1, 0, 0, nullptr, nullptr,
     "The game's hint boxes come up, as on the console. Off: none opens."},
    {"Game", "free_look", "Enhanced free look", kCheck, 1, 0, 0, nullptr, nullptr,
     "The first-person look turns all the way round and stays where it is left."},
    {"Game", "cutscene_skip", "Skip cutscenes (beta)", kCheck, 1, 0, 0, nullptr, nullptr,
     "Press Start (or its key) in a cutscene to skip it. Beta: a skip may end early or leave something out of place. Off: as the game."},
    {"Game", "cutscene_bars", "Cutscenes without black bars (16:9)", kCheckNot, 1, 0, 0, nullptr, nullptr, nullptr},
    {"Game", "skip_intro", "Skip the Warner Bros. and EA logos", kCheck, 0, 0, 0, nullptr, nullptr, nullptr},
    {"Game", "intro_on_new_game", "Opening cutscene at New Game", kCheck, 1, 0, 0, nullptr, nullptr,
     "The start shows the menu's trailer instead; the opening cutscene plays when a new game begins."},
    {"Game", "jump_button", "Jump on A", kCheck, 0, 0, 0, nullptr, nullptr,
     "Harry's running jump on A instead of by itself; the jumps a level places stay automatic."},
    {"Game", "full_heal_potion", "Full-heal Wiggenweld", kCheck, 1, 0, 0, nullptr, nullptr,
     "A Wiggenweld potion fills every bolt, not one."},
    {"Game", "full_detail_students", "Students in full at a distance", kCheck, 1, 0, 0, nullptr, nullptr,
     "Far-off students in the grounds keep their own look instead of the console's simple stand-in figure."},
    {"Game", "broom_land_higher", "Land the broom from higher", kCheck, 1, 0, 0, nullptr, nullptr,
     "The broom's land prompt comes on from higher up, not only right above the ground."},
    {"Game", "lake_clean", "Lake reflections as on the console", kCheckNot, 1, 0, 0, nullptr, nullptr,
     "Off: the lake shows only what lies under it (Harry, the shore and the castle no longer show in it)."},
    {"Display", "fps_counter", "FPS counter", kCheck, 0, 0, 0, nullptr, nullptr, nullptr},
    {"Graphics", "fsr", "AMD FSR 1 upscaling", kChoice, 0, 0, 4, nullptr, kFsrNames,
     "Draws at the window's height divided by the mode and upscales to it. While on, Internal resolution, Render "
     "scale and Max render height are not used."},
    {"Graphics", "fsr_sharpness", "FSR sharpness", kSlider, 90, 0, 100, "%d", nullptr, nullptr},
    {"Graphics", "render_percent", "Render scale %", kSlider, 100, 25, 400, "%d %%", nullptr,
     "Render scale and its limit apply with Internal resolution set to follow the window."},
    {"Graphics", "render_height_limit", "Max render height", kSlider, 0, 0, 8640, "%d lines", nullptr, nullptr},
    {"Graphics", "brightness", "Brightness", kSlider, 50, 0, 100, "%d", nullptr, nullptr},
    {"Graphics", "contrast", "Contrast", kSlider, 50, 0, 100, "%d", nullptr, nullptr},
    {"Graphics", "async_shaders", "Build shaders in the background", kCheck, 1, 0, 0, nullptr, nullptr,
     "A draw whose shader is still building is left out for a moment instead of waited for."},
    {"Post-processing", "sharpen", "Sharpening", kSlider, 0, 0, 100, "%d", nullptr, nullptr},
    {"Post-processing", "fov", "Field of view % (beta)", kSlider, 80, 80, 130, "%d %%", nullptr, nullptr},
    {"Audio", "speakers", "Speakers", kSpeakers, 0, 0, 1, nullptr, nullptr,
     "The game mixes stereo, as on the console: 5.1 spreads that stereo over all six speakers (an upmix, not discrete 5.1). Needs the system's speaker setup set to 5.1 (or a 5.1 HDMI receiver)."},
    {"Controls", "button_prompts", "Button prompts", kChoice, 0, 0, 2, nullptr, kPromptNames, nullptr},
    {"Controls", "mouse_invert_y", "Invert mouse Y", kCheck, 0, 0, 0, nullptr, nullptr, nullptr},
    {"Controls", "move_mode", "Movement keys (mouse wheel)", kChoice, 2, 0, 2, nullptr, kMoveNames, nullptr},
    {"Controls", "pace_sneak", "Sneak speed %", kSlider, 44, 5, 100, "%d", nullptr, nullptr},
    {"Controls", "pace_walk", "Walk speed %", kSlider, 54, 5, 100, "%d", nullptr, nullptr},
    {"Controls", nullptr, "Controller", kHeader, 0, 0, 0, nullptr, nullptr, nullptr},
    {"Controls", "deadzone_left", "Left stick deadzone %", kSlider, 10, 0, 50, "%d", nullptr, nullptr},
    {"Controls", "sensitivity_left", "Left stick sensitivity %", kSlider, 100, 25, 200, "%d", nullptr, nullptr},
    {"Controls", "deadzone_right", "Right stick deadzone %", kSlider, 10, 0, 50, "%d", nullptr, nullptr},
    {"Controls", "sensitivity_right", "Right stick sensitivity %", kSlider, 100, 25, 200, "%d", nullptr, nullptr},
    {"Controls", "stick_camera_speed", "Controller camera speed %", kSlider, 250, 100, 400, "%d", nullptr, nullptr},
    {"Controls", "vibration_strength", "Vibration strength %", kSlider, 100, 0, 100, "%d", nullptr, nullptr},
    {"Controls", "debug_logs", "Extra debug traces in the log", kCheck, 0, 0, 0, nullptr, nullptr, nullptr},
};
constexpr int kOptCount = int(sizeof(kOpts) / sizeof(kOpts[0]));
static_assert(kOptCount <= 64, "Settings::opt");

const char* const kColorBlindKeys[] = {"off", "protanopia", "deuteranopia", "tritanopia"};
const char* const kColorBlindNames[] = {"Off", "Protanopia (red-weak)", "Deuteranopia (green-weak)", "Tritanopia (blue-weak)"};

const char* const kLanguageKeys[] = {"english", "french", "german", "spanish", "italian", "dutch", "swedish"};
const char* const kLanguageNames[] = {"English", "Fran\xC3\xA7" "ais", "Deutsch", "Espa\xC3\xB1ol", "Italiano", "Nederlands", "Svenska"};
const char* const kLanguageKeysNtsc[] = {"english", "spanish"};
const char* const kLanguageNamesNtsc[] = {"English", "Espa\xC3\xB1ol"};

const char* const kDisplayKeys[] = {"windowed", "borderless", "fullscreen"};
const char* const kDisplayNames[] = {"Windowed", "Borderless", "Fullscreen"};
constexpr uint32_t kMsaaValues[] = {0, 2, 4, 8};
const char* const kMsaaNames[] = {"Off", "2x", "4x", "8x"};
constexpr uint32_t kAnisoValues[] = {0, 2, 4, 8, 16};
const char* const kAnisoNames[] = {"Game's", "2x", "4x", "8x", "16x"};

std::wstring ExeDir() {
    wchar_t buf[MAX_PATH];
#ifdef _WIN32
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
#else
    char exe[MAX_PATH];
    ssize_t len = readlink("/proc/self/exe", exe, sizeof exe - 1);
    exe[len > 0 ? len : 0] = 0;
    int n = std::max(MultiByteToWideChar(CP_UTF8, 0, exe, -1, buf, MAX_PATH), 1) - 1;
#endif
    std::wstring p(buf, n);
    return p.substr(0, p.find_last_of(L"\\/") + 1);
}

#ifdef _WIN32
std::wstring TopDir() { return ExeDir(); }
std::wstring BinDir() { return ExeDir() + L"bin\\"; }
#else
bool InBin() {
    std::wstring d = ExeDir();
    return d.size() > 5 && d.compare(d.size() - 5, 5, L"/bin/") == 0;
}
std::wstring TopDir() { return InBin() ? ExeDir().substr(0, ExeDir().size() - 4) : ExeDir(); }
std::wstring BinDir() { return ExeDir(); }
#endif

void MoveIntoBin() {
#ifndef _WIN32
    return;
#endif
    std::wstring top = TopDir(), bin = BinDir();
    CreateDirectoryW(bin.c_str(), nullptr);
    for (const wchar_t* name : {L"hpps.toml", L"shadercache", L"game_check.txt", L"debug.env"}) {
        std::wstring from = top + name, to = bin + name;
        if (GetFileAttributesW(from.c_str()) != INVALID_FILE_ATTRIBUTES &&
            GetFileAttributesW(to.c_str()) == INVALID_FILE_ATTRIBUTES)
            MoveFileW(from.c_str(), to.c_str());
    }
    std::wstring old_cache = top + L"shadercache\\", new_cache = bin + L"shadercache\\";
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((old_cache + L"*").c_str(), &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do {
            std::wstring n = fd.cFileName;
            if (n == L"." || n == L"..") continue;
            std::wstring from = old_cache + n, to = new_cache + n;
            if (GetFileAttributesW(to.c_str()) == INVALID_FILE_ATTRIBUTES) MoveFileW(from.c_str(), to.c_str());
            else if ((n.rfind(L"base_", 0) == 0 ||
                      (n.size() > 9 && n.compare(n.size() - 9, 9, L"_base.bin") == 0)) &&
                     !(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                DeleteFileW(from.c_str());
        } while (FindNextFileW(f, &fd));
        FindClose(f);
        RemoveDirectoryW((top + L"shadercache").c_str());
    }
    for (const wchar_t* name : {L"hpps_pal.dll", L"hpps_ntsc.dll", L"shadercache\\shaders.bin",
                                L"shadercache\\base_shaders.bin"})
        DeleteFileW((bin + name).c_str());
    for (const wchar_t* name : {L"SCDA-XBERecomp.txt", L"DearImGui.txt", L"xboxrecomp-MIT.txt"})
        DeleteFileW((top + L"licenses\\" + name).c_str());
}

std::string Narrow(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(size_t(std::max(n, 1) - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, s.data(), n, nullptr, nullptr);
    return s;
}

std::string BinFromTop() { return BinDir() == TopDir() ? std::string() : Narrow(BinDir().substr(TopDir().size())); }

#ifndef _WIN32
std::wstring Widen(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(size_t(std::max(n, 1) - 1), L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    return w;
}
#endif

#ifdef _WIN32
const wchar_t kSep = L'\\';
#else
const wchar_t kSep = L'/';
#endif

// --game=<folder>: the game's files are there instead of in the 'game' folder (RecompLauncher passes its own).
std::wstring g_game_dir;
std::wstring GameDir() { return g_game_dir.empty() ? TopDir() + L"game" : g_game_dir; }

// Where the game's own files go when RecompLauncher starts it: RECOMPLAUNCHER_DATA, else the launcher's folder.
std::wstring DataTop() {
#ifdef _WIN32
    const wchar_t* d = _wgetenv(L"RECOMPLAUNCHER_DATA");
    std::wstring w = d ? d : L"";
#else
    const char* d = std::getenv("RECOMPLAUNCHER_DATA");
    std::wstring w = d ? Widen(d) : std::wstring();
#endif
    if (w.empty()) return TopDir();
    if (w.back() != L'\\' && w.back() != L'/') w += kSep;
    return w;
}

bool SamePath(std::wstring a, std::wstring b) {
#ifdef _WIN32
    for (std::wstring* p : {&a, &b}) {
        for (auto& c : *p)
            if (c == L'/') c = L'\\';
        while (p->size() > 3 && p->back() == L'\\') p->pop_back();
    }
    return !_wcsicmp(a.c_str(), b.c_str());
#else
    char ra[PATH_MAX], rb[PATH_MAX];
    if (realpath(Narrow(a).c_str(), ra) && realpath(Narrow(b).c_str(), rb)) return !std::strcmp(ra, rb);
    for (std::wstring* p : {&a, &b})
        while (p->size() > 1 && p->back() == L'/') p->pop_back();
    return a == b;
#endif
}

int g_edition = GAME_EDITION_NONE;
bool EditionMissing();
#ifdef _WIN32
HWND g_hwnd = nullptr;
#else
SDL_Window* g_window = nullptr;
#endif

bool Ntsc() { return g_edition == GAME_EDITION_NTSC; }
const char* SubTitle() { return Ntsc() ? "and the Sorcerer's Stone" : "and the Philosopher's Stone"; }
const wchar_t* WindowTitle() {
    return Ntsc() ? L"Harry Potter and the Sorcerer's Stone (Xbox Recomp)"
                  : L"Harry Potter and the Philosopher's Stone (Xbox Recomp)";
}
#ifdef _WIN32
const wchar_t* GameExe() { return L"hpps.exe"; }
#else
const wchar_t* GameExe() { return L"hpps"; }
#endif
const char* EditionLabel() {
    switch (g_edition) {
        case GAME_EDITION_NTSC: return "NTSC-US (Sorcerer's Stone)";
        case GAME_EDITION_PAL: return "PAL (Philosopher's Stone)";
        case GAME_EDITION_OTHER: return "not a supported edition";
        default: return "no default.xbe";
    }
}

struct LangList {
    const char* const* keys;
    const char* const* names;
    int n;
};
LangList Langs() {
    if (Ntsc()) return {kLanguageKeysNtsc, kLanguageNamesNtsc, 2};
    return {kLanguageKeys, kLanguageNames, 7};
}
int LangIndex(const std::string& key) {
    LangList l = Langs();
    for (int i = 0; i < l.n; i++)
        if (key == l.keys[i]) return i;
    return 0;
}

void DetectEdition() {
    g_edition = gamefiles_DetectEdition(GameDir().c_str());
    gamefiles_SetEdition(g_edition);
#ifdef _WIN32
    if (g_hwnd) SetWindowTextW(g_hwnd, WindowTitle());
#else
    if (g_window) SDL_SetWindowTitle(g_window, Narrow(WindowTitle()).c_str());
#endif
}

std::string Trim(std::string s) {
    s.erase(0, s.find_first_not_of(" \t\r\n"));
    s.erase(s.find_last_not_of(" \t\r\n") + 1);
    return s;
}

std::vector<std::string> g_lines;

std::string Value(const std::string& key) {
    for (const auto& l : g_lines) {
        std::string t = Trim(l);
        if (t.empty() || t[0] == '#') continue;
        size_t eq = t.find('=');
        if (eq == std::string::npos || Trim(t.substr(0, eq)) != key) continue;
        std::string v = Trim(t.substr(eq + 1));
        if (v.size() >= 2 && (v[0] == '\'' || v[0] == '"')) v = v.substr(1, v.size() - 2);
        return v;
    }
    return {};
}

void SetValue(const std::string& key, const std::string& v) {
    for (auto& l : g_lines) {
        std::string t = Trim(l);
        if (t.empty() || t[0] == '#') continue;
        size_t eq = t.find('=');
        if (eq != std::string::npos && Trim(t.substr(0, eq)) == key) {
            l = key + " = " + v;
            return;
        }
    }
    g_lines.push_back(key + " = " + v);
}

std::string TomlPath() { return Narrow(BinDir()) + "hpps.toml"; }

Settings Load() {
    Settings s;
    g_lines.clear();
    std::ifstream f(TomlPath());
    for (std::string l; std::getline(f, l);) g_lines.push_back(l);
    auto u = [](const std::string& v, uint32_t d) { return v.empty() ? d : uint32_t(std::strtoul(v.c_str(), nullptr, 10)); };
    s.wide = Value("aspect") == "16:9";
    std::string dm = Value("display_mode");
    for (int i = 0; i < 3; i++)
        if (dm == kDisplayKeys[i]) s.display = i;
    s.width = u(Value("width"), s.width);
    s.height = u(Value("height"), s.height);
    s.internal_height = u(Value("internal_height"), 0);
    s.msaa = u(Value("msaa"), 0);
    s.aniso = u(Value("anisotropic_filtering"), 0);
    s.smaa = Value("smaa") == "true";
    s.vsync = Value("vsync") != "false";
    s.show = Value("show_launcher") != "false";
    s.fps = Value("fps_limit") == "unlocked" ? 2 : u(Value("fps_limit"), 0) == 30 ? 1 : 0;
    std::string cb = Value("colorblind");
    for (int i = 0; i < 4; i++)
        if (cb == kColorBlindKeys[i]) s.colorblind = i;
    s.cb_strength = std::min(u(Value("colorblind_strength"), 100), 100u);
    s.kbm = Value("keyboard_mouse") != "false";
    s.mouse_sens = std::clamp(u(Value("mouse_sensitivity"), 50), 1u, 100u);
    for (int b = 0; b < 16; b++)
        for (int k = 0; k < 3; k++) {
            std::string v = Value(std::string("pad_") + kPadKeys[b] + (k ? "_" + std::to_string(k + 1) : ""));
            for (uint32_t n = 0; n < (k ? 17u : 16u); n++)
                if (!_stricmp(v.c_str(), n < 16 ? kPadNames[n] : "none")) s.pad[k][b] = n;
        }
    for (int b = 0; b < 25; b++) {
        std::string v = Value(std::string("key_") + kKeyKeys[b]);
        s.keys[b] = v.empty() ? kKeyDefaults[b] : v;
    }
    {
        std::string v = Value("pad_sneak");
        for (uint32_t n = 0; n < 17; n++)
            if (!_stricmp(v.c_str(), n < 16 ? kPadNames[n] : "none")) s.sneak_pad = n;
    }
    s.vibration = Value("vibration") != "false";
    s.controller = Value("controller") != "false";
    s.invert_x = Value("invert_camera_x") == "true";
    s.invert_y = Value("invert_camera_y") == "true";
    s.language = Value("language");
    for (int i = 0; i < kOptCount; i++) {
        const Opt& o = kOpts[i];
        if (!o.key) continue;
        std::string v = Value(o.key);
        if (o.type == kCheck || o.type == kCheckNot) s.opt[i] = v.empty() ? o.def : v == "true";
        else if (o.type == kSpeakers) s.opt[i] = v == "6";
        else s.opt[i] = v.empty() ? o.def : std::clamp(int(std::strtol(v.c_str(), nullptr, 10)), o.lo, o.hi);
    }
    return s;
}

void Save(const Settings& s) {
    for (int i = 0; i < kOptCount; i++) {
        const Opt& o = kOpts[i];
        if (!o.key) continue;
        if (o.type == kCheck || o.type == kCheckNot) SetValue(o.key, s.opt[i] ? "true" : "false");
        else if (o.type == kSpeakers) SetValue(o.key, s.opt[i] ? "6" : "2");
        else SetValue(o.key, std::to_string(s.opt[i]));
    }
    auto q = [](const char* v) { return std::string("'") + v + "'"; };
    SetValue("display_mode", q(kDisplayKeys[s.display]));
    SetValue("width", std::to_string(s.width));
    SetValue("height", std::to_string(s.height));
    SetValue("aspect", q(s.wide ? "16:9" : "4:3"));
    SetValue("internal_height", std::to_string(s.internal_height));
    SetValue("msaa", std::to_string(s.msaa));
    SetValue("smaa", s.smaa ? "true" : "false");
    SetValue("anisotropic_filtering", std::to_string(s.aniso));
    SetValue("vsync", s.vsync ? "true" : "false");
    SetValue("show_launcher", s.show ? "true" : "false");
    SetValue("start_menu", "false");
    SetValue("fps_limit", s.fps == 2 ? "'unlocked'" : s.fps == 1 ? "30" : "0");
    SetValue("colorblind", q(kColorBlindKeys[s.colorblind]));
    SetValue("colorblind_strength", std::to_string(s.cb_strength));
    SetValue("keyboard_mouse", s.kbm ? "true" : "false");
    SetValue("mouse_sensitivity", std::to_string(s.mouse_sens));
    for (int b = 0; b < 16; b++)
        for (int k = 0; k < 3; k++)
            SetValue(std::string("pad_") + kPadKeys[b] + (k ? "_" + std::to_string(k + 1) : ""),
                     std::string("'") + (s.pad[k][b] < 16 ? kPadNames[s.pad[k][b]] : "none") + "'");
    for (int b = 0; b < 25; b++) SetValue(std::string("key_") + kKeyKeys[b], "'" + s.keys[b] + "'");
    SetValue("pad_sneak", std::string("'") + (s.sneak_pad < 16 ? kPadNames[s.sneak_pad] : "none") + "'");
    SetValue("vibration", s.vibration ? "true" : "false");
    SetValue("controller", s.controller ? "true" : "false");
    SetValue("invert_camera_x", s.invert_x ? "true" : "false");
    SetValue("invert_camera_y", s.invert_y ? "true" : "false");
    SetValue("language", q(Langs().keys[LangIndex(s.language)]));
    std::ofstream f(TomlPath(), std::ios::trunc);
    for (const auto& l : g_lines) f << l << "\n";
}

bool Shaped(uint32_t w, uint32_t h, bool wide) {
    float r = float(w) / float(h), want = wide ? 16.0f / 9.0f : 4.0f / 3.0f;
    return r > want - 0.02f && r < want + 0.02f;
}

#ifndef _WIN32
std::vector<std::pair<uint32_t, uint32_t>> DisplayModes() {
    std::vector<std::pair<uint32_t, uint32_t>> m;
    SDL_DisplayID d = SDL_GetPrimaryDisplay();
    if (const SDL_DisplayMode* dm = d ? SDL_GetDesktopDisplayMode(d) : nullptr)
        m.emplace_back(uint32_t(dm->w), uint32_t(dm->h));
    int n = 0;
    if (SDL_DisplayMode** list = d ? SDL_GetFullscreenDisplayModes(d, &n) : nullptr) {
        for (int i = 0; i < n; i++) m.emplace_back(uint32_t(list[i]->w), uint32_t(list[i]->h));
        SDL_free(list);
    }
    return m;
}
#endif

std::pair<uint32_t, uint32_t> ScreenMax() {
#ifndef _WIN32
    static const std::pair<uint32_t, uint32_t> max = [] {
        std::pair<uint32_t, uint32_t> best{1920, 1080};
        auto modes = DisplayModes();
        if (!modes.empty()) best = modes.front();
        for (auto m : modes)
            if (uint64_t(m.first) * m.second > uint64_t(best.first) * best.second) best = m;
        return best;
    }();
    return max;
#else
    static const std::pair<uint32_t, uint32_t> max = [] {
        uint32_t w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
        DEVMODEA dm{};
        dm.dmSize = sizeof(dm);
        auto take = [&] {
            if (uint64_t(dm.dmPelsWidth) * dm.dmPelsHeight > uint64_t(w) * h) {
                w = dm.dmPelsWidth;
                h = dm.dmPelsHeight;
            }
        };
        for (DWORD i = 0; EnumDisplaySettingsA(nullptr, i, &dm); i++) take();
        if (EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &dm)) take();
        return std::pair<uint32_t, uint32_t>{w, h};
    }();
    return max;
#endif
}

struct InternalChoice {
    uint32_t lines;
    std::string name;
};

std::vector<InternalChoice> InternalChoices(uint32_t screen_h, uint32_t cur) {
    static const uint32_t kSteps[] = {480, 720, 960, 1080, 1440, 1920, 2160, 2880, 3240, 3840, 4320};
    std::vector<uint32_t> v;
    for (uint32_t l : kSteps)
        if (l <= screen_h) v.push_back(l);
    if (screen_h >= 480) v.push_back(screen_h);
    if (cur) v.push_back(cur);
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
    std::vector<InternalChoice> out{{0, "Follow window"}};
    for (uint32_t l : v) {
        uint32_t x = (l * 100 + 240) / 480;
        std::string scale = std::to_string(x / 100);
        if (x % 100) scale += "." + std::to_string(x % 100 / 10) + (x % 10 ? std::to_string(x % 10) : "");
        std::string name = std::to_string(l) + " (" + (l == 480 ? "Xbox, " : "") + scale + "x";
        if (l == screen_h) name += ", screen";
        out.push_back({l, name + ")"});
    }
    return out;
}

std::pair<uint32_t, uint32_t> FitShape(uint32_t w, uint32_t h, bool wide) {
    uint32_t rw = wide ? 16 : 4, rh = wide ? 9 : 3, k = std::min(w / rw, h / rh) & ~1u;
    return {k * rw, k * rh};
}

std::vector<std::pair<uint32_t, uint32_t>> Sizes(bool wide) {
    static const std::pair<uint32_t, uint32_t> kCommon[] = {
        {640, 480},   {800, 600},   {1024, 768},  {1280, 960},  {1440, 1080}, {1600, 1200}, {1920, 1440},
        {2048, 1536}, {2880, 2160}, {1280, 720},  {1600, 900},  {1920, 1080}, {2560, 1440}, {3200, 1800},
        {3840, 2160}, {5120, 2880}, {7680, 4320}, {3840, 2880}, {5760, 4320}};
    auto [sw, sh] = ScreenMax();
    std::vector<std::pair<uint32_t, uint32_t>> m;
#ifdef _WIN32
    DEVMODEA dm{};
    dm.dmSize = sizeof(dm);
    for (DWORD i = 0; EnumDisplaySettingsA(nullptr, i, &dm); i++)
        if (dm.dmPelsWidth >= 640 && Shaped(dm.dmPelsWidth, dm.dmPelsHeight, wide))
            m.emplace_back(dm.dmPelsWidth, dm.dmPelsHeight);
#else
    for (auto [w, h] : DisplayModes())
        if (w >= 640 && Shaped(w, h, wide)) m.emplace_back(w, h);
#endif
    auto fit = FitShape(sw, sh, wide);
    if (fit.first >= 640) m.push_back(fit);
    for (auto [w, h] : kCommon)
        if (Shaped(w, h, wide) && w <= sw && h <= sh) m.emplace_back(w, h);
    std::sort(m.begin(), m.end(), [](auto a, auto b) { return a.first * a.second > b.first * b.second; });
    m.erase(std::unique(m.begin(), m.end()), m.end());
    if (!Shaped(sw, sh, wide)) m.insert(m.begin(), {sw, sh});
    return m;
}

void FitSize(Settings& s) {
    if (s.width && s.height && (Shaped(s.width, s.height, s.wide) || std::pair{s.width, s.height} == ScreenMax())) return;
    auto m = Sizes(s.wide);
    if (m.empty()) return;
    s.width = m.front().first;
    s.height = m.front().second;
}

std::string FilesLogLine();

#ifdef _WIN32
HANDLE g_game_proc = nullptr;
void ReportRunning() { hpps_ReportAlreadyRunning(); }
void RequestQuit() { PostQuitMessage(0); }

bool StartGame() {
    if (hpps_GameRunning()) {
        hpps_ReportAlreadyRunning();
        return true;
    }
    const std::pair<const wchar_t*, const wchar_t*> kEnv[] = {
        {L"RECOMP_TITLE_KEVENTS", L"1"}, {L"RECOMP_VBLANK", L"1"},       {L"RECOMP_AC97_READY", L"1"},
        {L"RECOMP_DSP_ACK", L"0x834D0810"}, {L"RECOMP_PB_EXEC", L"1"}, {L"RECOMP_FB_WINDOW", L"1"},
        {L"RECOMP_USB", L"1"},           {L"RECOMP_START_MENU", L"0"},  {L"RECOMP_ACK_SLEEP_US", L"250"},
        {L"RECOMP_HEAP_RECLAIM", L"1"},
    };
    for (auto [k, v] : kEnv)
        if (!GetEnvironmentVariableW(k, nullptr, 0)) SetEnvironmentVariableW(k, v);
    if (g_edition == GAME_EDITION_OTHER) return false;
    if (EditionMissing()) return false;
    SetEnvironmentVariableW(HPPS_LAUNCHER_ENV, L"1");
    std::wstring dir = TopDir(), exe = BinDir() + GameExe();
    std::wstring cmd = L"\"" + exe + L"\"";
    if (!g_game_dir.empty()) {
        dir = DataTop();
        if (!SamePath(g_game_dir, dir + L"game")) cmd += L" \"" + g_game_dir + L"\\default.xbe\"";
    }
    CreateDirectoryW(BinDir().c_str(), nullptr);
    SetEnvironmentVariableW(L"XBOX_LOG_DIR", g_game_dir.empty() ? L"bin\\logs" : L"logs");
    SetEnvironmentVariableA("HPPS_FILES_LOG", FilesLogLine().c_str());
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, 0, nullptr, dir.c_str(), &si, &pi);
    if (!ok) return false;
    CloseHandle(pi.hThread);
    if (!g_game_dir.empty()) g_game_proc = pi.hProcess;
    else CloseHandle(pi.hProcess);
    return true;
}

// Started with --game: stays until the game closes and passes on its exit code, so the program that started
// this one (RecompLauncher) sees when the game ends.
int WaitGame() {
    if (!g_game_proc) return 0;
    WaitForSingleObject(g_game_proc, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(g_game_proc, &code);
    CloseHandle(g_game_proc);
    g_game_proc = nullptr;
    return int(code);
}
#else
bool g_exec = false, g_quit = false;
std::vector<std::string> g_game_args;

void RequestQuit() { g_quit = true; }

void ReportRunning() {
    hpps_ReportAlreadyRunning();
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Harry Potter", "The game is already running.", g_window);
}

bool StartGame() {
    if (hpps_GameRunning()) {
        ReportRunning();
        return true;
    }
    if (g_edition == GAME_EDITION_OTHER || EditionMissing()) return false;
    if (access((Narrow(BinDir()) + "hpps").c_str(), X_OK) != 0) return false;
    setenv("HPPS_LAUNCHER", "1", 1);
    setenv("HPPS_FILES_LOG", FilesLogLine().c_str(), 1);
    setenv("XBOX_LOG_DIR", g_game_dir.empty() ? (BinFromTop() + "logs").c_str() : "logs", 1);
    if (!g_game_dir.empty() && !SamePath(g_game_dir, TopDir() + L"game"))
        g_game_args.insert(g_game_args.begin(), Narrow(g_game_dir) + "/default.xbe");
    g_exec = true;
    return true;
}

[[noreturn]] void ExecGame() {
    std::string exe = Narrow(BinDir()) + "hpps";
    std::vector<char*> argv{exe.data()};
    for (auto& a : g_game_args) argv.push_back(a.data());
    argv.push_back(nullptr);
    execv(exe.c_str(), argv.data());
    std::fprintf(stderr, "could not start %s: %s\n", exe.c_str(), std::strerror(errno));
    _exit(1);
}
#endif

struct Unpack {
    XisoProgress p{};
    HANDLE thread = nullptr;
    bool ok = false;
    std::wstring image, dir;
    std::string name;
};
Unpack g_unpack;

DWORD WINAPI UnpackThread(void*) {
    g_unpack.ok = xiso_Extract(g_unpack.image.c_str(), g_unpack.dir.c_str(), &g_unpack.p);
    return 0;
}

bool StartUnpack() {
    WCHAR image[MAX_PATH];
    g_unpack.dir = GameDir();
    if (!xiso_Find(g_unpack.dir.c_str(), image)) return false;
    g_unpack.image = image;
    g_unpack.name = Narrow(g_unpack.image.substr(g_unpack.image.find_last_of(L"\\/") + 1));
    g_unpack.thread = CreateThread(nullptr, 0, UnpackThread, nullptr, 0, nullptr);
    return g_unpack.thread != nullptr;
}

void DrawUnpack() {
    ImGuiIO& io = ImGui::GetIO();
    float sc = io.FontGlobalScale;
    float pw = 560 * sc;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.97f), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGui::SetNextWindowSize(ImVec2(pw, 0), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.72f);
    ImGui::Begin("##unpack", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextUnformatted("Unpacking the game files");
    ImGui::TextWrapped("From %s into the game folder. This happens once; the disc image is left as it is and can "
                       "be deleted afterwards.", g_unpack.name.c_str());
    ImGui::Spacing();
    double done = double(g_unpack.p.done), total = double(g_unpack.p.total);
    char text[64];
    std::snprintf(text, sizeof text, "%.2f of %.2f GB", done / 1e9, total / 1e9);
    ImGui::ProgressBar(total > 0 ? float(done / total) : 0.0f, ImVec2(-FLT_MIN, 28 * sc), text);
    ImGui::Spacing();
    bool cancelling = g_unpack.p.cancel != 0;
    if (cancelling) ImGui::BeginDisabled();
    if (ImGui::Button("Cancel", ImVec2(160 * sc, 36 * sc))) InterlockedExchange(&g_unpack.p.cancel, 1);
    if (cancelling) ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("The next start carries on where it stopped.");
    ImGui::End();
}

struct Check {
    GameCheck c{};
    HANDLE thread = nullptr;
    BOOL contents = FALSE;
    BOOL finished = FALSE;
    bool ran = false;
    std::string date;
};
Check g_check;

std::wstring StampPath() { return BinDir() + L"game_check.txt"; }

std::string Today() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    char d[16];
    std::snprintf(d, sizeof d, "%04u-%02u-%02u", t.wYear, t.wMonth, t.wDay);
    return d;
}

struct Stamp {
    bool valid = false;
    std::string date;
    std::vector<std::string> damaged;
};

Stamp ReadStamp() {
    Stamp st;
    std::ifstream f(Narrow(StampPath()));
    char want[32];
    std::snprintf(want, sizeof want, "list %08lX", (unsigned long)gamefiles_ListId());
    std::string l;
    if (!std::getline(f, l) || Trim(l) != want) return st;
    while (std::getline(f, l)) {
        l = Trim(l);
        if (l.rfind("date ", 0) == 0) st.date = l.substr(5);
        else if (l.rfind("damaged ", 0) == 0) st.damaged.push_back(l.substr(8));
    }
    st.valid = !st.date.empty();
    return st;
}

void WriteStamp() {
    std::ofstream f(Narrow(StampPath()), std::ios::trunc);
    char list[32];
    std::snprintf(list, sizeof list, "list %08lX", (unsigned long)gamefiles_ListId());
    f << list << "\n"
      << "date " << g_check.date << "\n";
    for (int k = 0; k < g_check.c.listed; k++)
        if (g_check.c.kind[k] == GAMEFILE_CONTENT) f << "damaged " << gamefiles_Name(g_check.c.index[k]) << "\n";
    f << "# hpps_launcher.exe's last full read of the game folder. Later starts check the sizes only; the launcher's\n"
         "# Verify game files button reads everything again (or delete this file to do it at the next start).\n";
}

DWORD WINAPI CheckThread(void*) {
    g_check.finished = gamefiles_Check(GameDir().c_str(), g_check.contents, &g_check.c);
    return 0;
}

bool StartCheck(bool contents) {
    DetectEdition();
    g_check.c = GameCheck{};
    g_check.contents = contents;
    g_check.finished = FALSE;
    g_check.thread = CreateThread(nullptr, 0, CheckThread, nullptr, 0, nullptr);
    return g_check.thread != nullptr;
}

bool FilesWhole() {
    return g_check.c.missing + g_check.c.wrong_size + g_check.c.wrong_content == 0;
}

std::string ProblemSig() {
    char buf[64];
    snprintf(buf, sizeof buf, "%08lX:%d:%d:%d", (unsigned long)gamefiles_ListId(), g_check.c.missing,
             g_check.c.wrong_size, g_check.c.wrong_content);
    std::string sig = buf;
    for (int k = 0; k < g_check.c.listed; k++)
        sig += "," + std::to_string(g_check.c.index[k]) + "/" + std::to_string(g_check.c.kind[k]);
    return sig;
}

bool ProblemsHidden() {
    if (FilesWhole() || !g_check.finished) return false;
    const std::string v = Value("files_problems_hidden");
    return !v.empty() && v == ProblemSig();
}

void HideProblems(bool hide) {
    SetValue("files_problems_hidden", hide ? "'" + ProblemSig() + "'" : std::string("''"));
    std::ofstream f(TomlPath(), std::ios::trunc);
    for (const auto& l : g_lines) f << l << "\n";
}

bool FilesOk() { return FilesWhole() || ProblemsHidden(); }

void FinishCheck(const Stamp* st = nullptr) {
    g_check.ran = true;
    if (!g_check.finished) return;
    if (g_check.contents) {
        g_check.date = Today();
        WriteStamp();
    } else if (st) {
        for (const std::string& name : st->damaged)
            gamefiles_AddResult(&g_check.c, gamefiles_Find(name.c_str()), GAMEFILE_CONTENT);
    }
}

const char* KindName(int kind) {
    return kind == GAMEFILE_MISSING ? "missing" : kind == GAMEFILE_SIZE ? "wrong size" : "damaged";
}

std::string FilesLogLine() {
    char head[200];
    std::string ed = std::string("[FILES] edition: ") + EditionLabel() + "\r\n";
    if (!g_check.ran) return ed + "[FILES] game folder not checked\r\n";
    if (!g_check.finished) {
        return ed + "[FILES] game folder check stopped: " + Narrow(g_check.c.error) + "\r\n";
    }
    std::snprintf(head, sizeof head, "[FILES] game folder: %d files listed, contents checked %s%s: ", gamefiles_Count(),
                  g_check.date.empty() ? "never" : g_check.date.c_str(), g_check.contents ? "" : ", sizes now");
    std::string line = ed + head;
    if (FilesWhole()) return line + "all match the disc\r\n";
    std::snprintf(head, sizeof head, "%d missing, %d wrong size, %d damaged:", g_check.c.missing, g_check.c.wrong_size,
                  g_check.c.wrong_content);
    line += head;
    for (int k = 0; k < g_check.c.listed; k++)
        line += std::string(" ") + gamefiles_Name(g_check.c.index[k]) + " (" + KindName(g_check.c.kind[k]) + ")";
    return line + "\r\n";
}

void DrawCheck() {
    ImGuiIO& io = ImGui::GetIO();
    float sc = io.FontGlobalScale;
    float pw = 560 * sc;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.97f), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGui::SetNextWindowSize(ImVec2(pw, 0), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.72f);
    ImGui::Begin("##check", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextUnformatted("Checking the game files");
    ImGui::TextWrapped("Every file in the game folder is compared with the game disc's, so a damaged or missing one "
                       "is found before you play. This happens once.");
    ImGui::Spacing();
    double done = double(g_check.c.done), total = double(g_check.c.total);
    char text[64];
    std::snprintf(text, sizeof text, "%.2f of %.2f GB", done / 1e9, total / 1e9);
    ImGui::ProgressBar(total > 0 ? float(done / total) : 0.0f, ImVec2(-FLT_MIN, 28 * sc), text);
    ImGui::TextDisabled("%s", gamefiles_Name(g_check.c.current));
    ImGui::Spacing();
    bool cancelling = g_check.c.cancel != 0;
    if (cancelling) ImGui::BeginDisabled();
    if (ImGui::Button("Skip", ImVec2(160 * sc, 36 * sc))) InterlockedExchange(&g_check.c.cancel, 1);
    if (cancelling) ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("It runs again at the next start.");
    ImGui::End();
}

bool EditionMissing() {
    if (g_edition != GAME_EDITION_PAL && g_edition != GAME_EDITION_NTSC) return false;
#ifdef _WIN32
    const wchar_t* exe = g_edition == GAME_EDITION_NTSC ? L"hpps_ntsc.exe" : L"hpps_pal.exe";
#else
    const wchar_t* exe = g_edition == GAME_EDITION_NTSC ? L"hpps_ntsc" : L"hpps_pal";
#endif
    return GetFileAttributesW((BinDir() + exe).c_str()) == INVALID_FILE_ATTRIBUTES;
}
std::string EditionMissingText() {
    const bool ntsc = g_edition == GAME_EDITION_NTSC;
    return std::string("The game in the 'game' folder is the ") +
           (ntsc ? "NTSC-US (Sorcerer's Stone)" : "PAL (Philosopher's Stone)") +
           " edition, but this download is for the " + (ntsc ? "PAL (Philosopher's Stone)" : "NTSC-US (Sorcerer's Stone)") +
           " edition. Get the " + (ntsc ? "NTSC-US" : "PAL") + " download of the port.";
}

enum class FilesAction { None, Verify, Repair };

FilesAction DrawFiles(float sc) {
    FilesAction act = FilesAction::None;
    if (g_edition == GAME_EDITION_OTHER) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 0.45f, 0.4f, 1));
        ImGui::TextWrapped("The default.xbe in the 'game' folder is neither the PAL (Europe) Philosopher's Stone nor the "
                           "NTSC-US Sorcerer's Stone, the two editions this port runs.");
        ImGui::PopStyleColor();
    } else if (EditionMissing()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 0.45f, 0.4f, 1));
        ImGui::TextWrapped("%s", EditionMissingText().c_str());
        ImGui::PopStyleColor();
    }
    if (g_check.ran && g_check.finished && !FilesWhole() && !ProblemsHidden()) {
        int bad = g_check.c.missing + g_check.c.wrong_size + g_check.c.wrong_content;
        int xbe = -1;
        for (int k = 0; k < g_check.c.listed; k++)
            if (g_check.c.kind[k] == GAMEFILE_CONTENT && !_stricmp(gamefiles_Name(g_check.c.index[k]), "default.xbe"))
                xbe = k;
        if (xbe >= 0) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 0.82f, 0.3f, 1));
            ImGui::TextWrapped("default.xbe is modified or damaged: it is the right edition but not byte for byte "
                               "the disc's (often a copy patched to run from a hard drive). The game usually plays "
                               "fine with it; if something goes wrong, copy it again from your disc.");
            ImGui::PopStyleColor();
        }
        int others = bad - (xbe >= 0 ? 1 : 0);
        if (others > 0) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 0.45f, 0.4f, 1));
            if (g_check.c.missing == gamefiles_Count())
                ImGui::TextWrapped("No game files found. Put the game's files, or its disc image (.iso), in the 'game' "
                                   "folder beside the launcher.");
            else
                ImGui::TextWrapped("%d game file%s %s damaged or missing. The game may crash, or lose sound or "
                                   "pictures, where it uses them:", others, others == 1 ? "" : "s",
                                   others == 1 ? "is" : "are");
            ImGui::PopStyleColor();
        }
        if (g_check.c.missing != gamefiles_Count()) {
            int shown = 0, k = 0;
            for (; k < g_check.c.listed && shown < 6; k++) {
                if (k == xbe) continue;
                ImGui::BulletText("%s (%s)", gamefiles_Name(g_check.c.index[k]), KindName(g_check.c.kind[k]));
                shown++;
            }
            if (others > shown) ImGui::TextDisabled("...and %d more (all of them in the run log, with debug logs on)", others - shown);
            WCHAR image[MAX_PATH];
            if (xiso_FindAny(GameDir().c_str(), image)) {
                std::wstring w(image);
                std::string name = Narrow(w.substr(w.find_last_of(L"\\/") + 1));
                if (ImGui::Button(("Repair from " + name).c_str(), ImVec2(-FLT_MIN, 34 * sc))) act = FilesAction::Repair;
            } else {
                ImGui::TextWrapped("Copy them again from your disc or game dump, or put the disc image (.iso) in the "
                                   "'game' folder and the launcher writes them again from it.");
            }
        }
    }
    if (g_check.ran && g_check.finished && !FilesWhole()) {
        bool hidden = ProblemsHidden();
        if (hidden) {
            int bad = g_check.c.missing + g_check.c.wrong_size + g_check.c.wrong_content;
            ImGui::TextDisabled("%d known file problem%s hidden (untick to see them).", bad, bad == 1 ? "" : "s");
        }
        if (ImGui::Checkbox("I know about these files: don't show this again", &hidden)) HideProblems(hidden);
    }
    if (ImGui::Button("Verify game files", ImVec2(200 * sc, 0))) act = FilesAction::Verify;
    ImGui::SameLine();
    if (!g_check.ran) ImGui::TextDisabled("Game files not checked.");
    else if (!g_check.finished) ImGui::TextDisabled("Skipped: runs again next start.");
    else if (FilesWhole())
        ImGui::TextDisabled("All match the disc (checked %s).", g_check.date.c_str());
    else if (g_check.contents) ImGui::TextDisabled("Read through just now.");
    else ImGui::TextDisabled("Sizes checked; contents %s.", g_check.date.c_str());
    return act;
}

#ifdef _WIN32

ID3D11Device* g_dev = nullptr;
ID3D11DeviceContext* g_ctx = nullptr;
IDXGISwapChain* g_swap = nullptr;
ID3D11RenderTargetView* g_rtv = nullptr;

void MakeRtv() {
    ID3D11Texture2D* bb = nullptr;
    g_swap->GetBuffer(0, IID_PPV_ARGS(&bb));
    g_dev->CreateRenderTargetView(bb, nullptr, &g_rtv);
    bb->Release();
}

bool InitD3D(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    D3D_FEATURE_LEVEL fl;
    HMODULE d3d11 = LoadLibraryExW(L"d3d11.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto create = d3d11 ? reinterpret_cast<PFN_D3D11_CREATE_DEVICE_AND_SWAP_CHAIN>(
                              reinterpret_cast<void*>(GetProcAddress(d3d11, "D3D11CreateDeviceAndSwapChain")))
                        : nullptr;
    if (!create || FAILED(create(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd,
                                 &g_swap, &g_dev, &fl, &g_ctx)))
        return false;
    MakeRtv();
    return true;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return 1;
    switch (msg) {
        case WM_SIZE:
            if (g_swap && wp != SIZE_MINIMIZED) {
                if (g_rtv) g_rtv->Release(), g_rtv = nullptr;
                g_swap->ResizeBuffers(0, LOWORD(lp), HIWORD(lp), DXGI_FORMAT_UNKNOWN, 0);
                MakeRtv();
            }
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
#endif

template <size_t N>
int IndexOf(const uint32_t (&values)[N], uint32_t v) {
    for (size_t i = 0; i < N; i++)
        if (values[i] == v) return int(i);
    return 0;
}

ImFont* g_title_font = nullptr;

void DrawBackground() {
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    float ww = io.DisplaySize.x, wh = io.DisplaySize.y;
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(ww, wh), IM_COL32(124, 10, 2, 255), IM_COL32(124, 10, 2, 255), IM_COL32(48, 4, 4, 255), IM_COL32(48, 4, 4, 255));
    ImFont* f = g_title_font ? g_title_font : ImGui::GetFont();
    struct Line {
        const char* text;
        float size;
    };
    float big = std::min(wh * 0.15f, ww * 0.13f), rest = big * 0.62f;
    float rest_w = f->CalcTextSizeA(rest, FLT_MAX, 0, SubTitle()).x;
    if (rest_w > ww * 0.92f) rest *= ww * 0.92f / rest_w;
    const Line lines[2] = {{"Harry Potter", big}, {SubTitle(), rest}};
    float y = wh * 0.05f;
    for (const Line& l : lines) {
        ImVec2 t = f->CalcTextSizeA(l.size, FLT_MAX, 0, l.text);
        ImVec2 p((ww - t.x) * 0.5f, y);
        dl->AddText(f, l.size, ImVec2(p.x + 2, p.y + 2), IM_COL32(0, 0, 0, 200), l.text);
        dl->AddText(f, l.size, p, IM_COL32(222, 186, 92, 255), l.text);
        y += l.size * 0.9f;
    }
}

int g_capture = -1;
int g_capture_frame = 0;
bool g_capture_shown = false;

const char* KeyNameOf(ImGuiKey k) {
    static char buf[8];
    if (k >= ImGuiKey_A && k <= ImGuiKey_Z) return buf[0] = char('A' + (k - ImGuiKey_A)), buf[1] = 0, buf;
    if (k >= ImGuiKey_0 && k <= ImGuiKey_9) return buf[0] = char('0' + (k - ImGuiKey_0)), buf[1] = 0, buf;
    if (k >= ImGuiKey_F1 && k <= ImGuiKey_F24) return std::snprintf(buf, sizeof buf, "F%d", int(k - ImGuiKey_F1) + 1), buf;
    if (k >= ImGuiKey_Keypad0 && k <= ImGuiKey_Keypad9)
        return std::snprintf(buf, sizeof buf, "Num%d", int(k - ImGuiKey_Keypad0)), buf;
    switch (k) {
        case ImGuiKey_Escape: return "none";
        case ImGuiKey_Space: return "Space";
        case ImGuiKey_Enter: case ImGuiKey_KeypadEnter: return "Enter";
        case ImGuiKey_Tab: return "Tab";
        case ImGuiKey_Backspace: return "Backspace";
        case ImGuiKey_LeftShift: case ImGuiKey_RightShift: return "Shift";
        case ImGuiKey_LeftCtrl: case ImGuiKey_RightCtrl: return "Ctrl";
        case ImGuiKey_LeftAlt: case ImGuiKey_RightAlt: return "Alt";
        case ImGuiKey_Pause: return "Pause";
        case ImGuiKey_CapsLock: return "CapsLock";
        case ImGuiKey_PageUp: return "PageUp";
        case ImGuiKey_PageDown: return "PageDown";
        case ImGuiKey_End: return "End";
        case ImGuiKey_Home: return "Home";
        case ImGuiKey_LeftArrow: return "Left";
        case ImGuiKey_UpArrow: return "Up";
        case ImGuiKey_RightArrow: return "Right";
        case ImGuiKey_DownArrow: return "Down";
        case ImGuiKey_Insert: return "Insert";
        case ImGuiKey_Delete: return "Delete";
        case ImGuiKey_KeypadMultiply: return "NumMultiply";
        case ImGuiKey_KeypadAdd: return "NumPlus";
        case ImGuiKey_KeypadSubtract: return "NumMinus";
        case ImGuiKey_KeypadDecimal: return "NumDecimal";
        case ImGuiKey_KeypadDivide: return "NumDivide";
        case ImGuiKey_Semicolon: return "Semicolon";
        case ImGuiKey_Equal: return "Equals";
        case ImGuiKey_Comma: return "Comma";
        case ImGuiKey_Minus: return "Minus";
        case ImGuiKey_Period: return "Period";
        case ImGuiKey_Slash: return "Slash";
        case ImGuiKey_GraveAccent: return "Backquote";
        case ImGuiKey_LeftBracket: return "LeftBracket";
        case ImGuiKey_Backslash: return "Backslash";
        case ImGuiKey_RightBracket: return "RightBracket";
        case ImGuiKey_Apostrophe: return "Quote";
        default: return nullptr;
    }
}

void TakeCapture(Settings& s) {
    ImGuiIO& io = ImGui::GetIO();
    if (g_capture < 0) return;
    io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
    if (ImGui::GetFrameCount() <= g_capture_frame + 1) return;
    const char* name = nullptr;
    static const char* const kMouse[5] = {"Mouse1", "Mouse2", "Mouse3", "Mouse4", "Mouse5"};
    for (int m = 0; m < 5 && !name; m++)
        if (ImGui::IsMouseClicked(m)) name = kMouse[m];
    for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END && !name; k++)
        if (ImGui::IsKeyPressed(ImGuiKey(k), false)) name = KeyNameOf(ImGuiKey(k));
    if (!name) return;
    s.keys[g_capture] = name;
    g_capture = -1;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
}

bool DrawPage(Settings& s, std::string& error, FilesAction& files) {
    ImGuiIO& io = ImGui::GetIO();
    float sc = io.FontGlobalScale;
    float pw = 560 * sc;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.97f), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGui::SetNextWindowSize(ImVec2(pw, 0), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.72f);
    ImGui::Begin("##page", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);

    float bw = (pw - ImGui::GetStyle().WindowPadding.x * 2 - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    static float foot = 260.0f * sc;
    const float big = std::min(io.DisplaySize.y * 0.15f, io.DisplaySize.x * 0.13f);
    const float title_end = io.DisplaySize.y * 0.05f + big * 0.9f + big * 0.62f * 0.9f + 16.0f * sc;
    const float tab_h = std::max(160.0f * sc, io.DisplaySize.y * 0.97f - title_end - foot);
    auto opts = [&](const char* tab) {
        static const char* const kSpeakerChoice[] = {"Stereo", "5.1 (upmixed stereo)"};
        for (int i = 0; i < kOptCount; i++) {
            const Opt& o = kOpts[i];
            if (std::strcmp(o.tab, tab)) continue;
            switch (o.type) {
                case kHeader:
                    ImGui::Spacing();
                    ImGui::SeparatorText(o.label);
                    break;
                case kCheck: {
                    bool v = s.opt[i] != 0;
                    if (ImGui::Checkbox(o.label, &v)) s.opt[i] = v;
                    break;
                }
                case kCheckNot: {
                    bool v = s.opt[i] == 0;
                    if (ImGui::Checkbox(o.label, &v)) s.opt[i] = !v;
                    break;
                }
                case kSlider:
                    ImGui::SliderInt(o.label, &s.opt[i], o.lo, o.hi,
                                     !s.opt[i] && !std::strcmp(o.key, "render_height_limit") ? "No limit" : o.fmt);
                    break;
                case kChoice:
                    ImGui::Combo(o.label, &s.opt[i], o.names, o.hi - o.lo + 1);
                    break;
                case kSpeakers:
                    ImGui::Combo(o.label, &s.opt[i], kSpeakerChoice, 2);
                    break;
            }
            if (o.note) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
                ImGui::TextWrapped("%s", o.note);
                ImGui::PopStyleColor();
            }
        }
    };
    ImGui::PushItemWidth(pw * 0.5f);
    if (ImGui::BeginTabBar("##tabs")) {
        auto tab = [&](const char* name) {
            if (!ImGui::BeginTabItem(name)) return false;
            ImGui::BeginChild("##tab", ImVec2(0, tab_h), false);
            return true;
        };
        auto end_tab = [] {
            ImGui::EndChild();
            ImGui::EndTabItem();
        };
        if (tab("Game")) {
            ImGui::TextDisabled("Game disc: %s", EditionLabel());
            {
                LangList l = Langs();
                int li = LangIndex(s.language);
                if (ImGui::Combo("Language", &li, l.names, l.n)) s.language = l.keys[li];
            }
            opts("Game");
            ImGui::Spacing();
            ImGui::SeparatorText("Game files");
            files = DrawFiles(sc);
            end_tab();
        }
        if (tab("Display")) {
            static const char* const kAspectNames[] = {"4:3 (original)", "16:9 (widescreen)"};
            int aspect = s.wide ? 1 : 0;
            if (ImGui::Combo("Aspect ratio", &aspect, kAspectNames, 2) && (aspect == 1) != s.wide) {
                s.wide = aspect == 1;
                FitSize(s);
            }
            ImGui::Combo("Display mode", &s.display, kDisplayNames, 3);
            {
                auto sizes = Sizes(s.wide);
                std::string cur = std::to_string(s.width) + " x " + std::to_string(s.height);
                if (ImGui::BeginCombo(s.display == 0 ? "Window size" : "Resolution", cur.c_str())) {
                    for (auto [w, h] : sizes) {
                        std::string name = std::to_string(w) + " x " + std::to_string(h);
                        if (std::pair{w, h} == ScreenMax()) name += "  (screen)";
                        if (ImGui::Selectable(name.c_str(), w == s.width && h == s.height)) {
                            s.width = w;
                            s.height = h;
                        }
                    }
                    ImGui::EndCombo();
                }
            }
            ImGui::Checkbox("Vsync", &s.vsync);
            const char* const kFps[] = {"Game's rate (60 fps)", "30 fps", "Unlocked (experimental)"};
            ImGui::Combo("Frame rate", &s.fps, kFps, 3);
            opts("Display");
            end_tab();
        }
        if (tab("Graphics")) {
            auto choices = InternalChoices(ScreenMax().second, s.internal_height);
            const InternalChoice* cur = &choices.front();
            for (const auto& c : choices)
                if (c.lines == s.internal_height) cur = &c;
            if (ImGui::BeginCombo("Internal resolution", cur->name.c_str())) {
                for (const auto& c : choices)
                    if (ImGui::Selectable(c.name.c_str(), &c == cur)) s.internal_height = c.lines;
                ImGui::EndCombo();
            }
            int ms = IndexOf(kMsaaValues, s.msaa);
            if (ImGui::Combo("MSAA", &ms, kMsaaNames, int(std::size(kMsaaNames)))) s.msaa = kMsaaValues[ms];
            ImGui::Checkbox("SMAA", &s.smaa);
            int an = IndexOf(kAnisoValues, s.aniso);
            if (ImGui::Combo("Anisotropic filtering", &an, kAnisoNames, int(std::size(kAnisoNames)))) s.aniso = kAnisoValues[an];
            opts("Graphics");
            end_tab();
        }
        if (tab("Post-processing")) {
            opts("Post-processing");
            end_tab();
        }
        if (tab("Audio")) {
            opts("Audio");
            end_tab();
        }
        if (tab("Controls")) {
            ImGui::Checkbox("Keyboard and mouse", &s.kbm);
            int sens = int(s.mouse_sens);
            if (ImGui::SliderInt("Mouse sensitivity", &sens, 1, 100)) s.mouse_sens = uint32_t(sens);
            ImGui::Checkbox("Use controller", &s.controller);
            ImGui::Checkbox("Invert camera X", &s.invert_x);
            ImGui::SameLine(0, 30 * sc);
            ImGui::Checkbox("Invert camera Y", &s.invert_y);
            ImGui::Checkbox("Vibration", &s.vibration);
            if (ImGui::TreeNode("Button remapping")) {
                ImGui::TextDisabled("The pad buttons each game button reads: any of them presses it.");
                ImGui::PushItemWidth(110 * sc);
                for (int b = 0; b < 16; b++) {
                    ImGui::PushID(b);
                    for (int k = 0; k < 3; k++) {
                        if (k) ImGui::SameLine();
                        int v = int(s.pad[k][b]);
                        ImGui::PushID(k);
                        if (ImGui::Combo("##p", &v, kPadNames, k ? 17 : 16)) s.pad[k][b] = uint32_t(v);
                        ImGui::PopID();
                    }
                    ImGui::SameLine();
                    ImGui::Text("Game %s", kPadNames[b]);
                    ImGui::PopID();
                }
                ImGui::PopItemWidth();
                if (ImGui::Button("Default buttons"))
                    for (int b = 0; b < 16; b++) s.pad[0][b] = uint32_t(b), s.pad[1][b] = s.pad[2][b] = 16;
                ImGui::TreePop();
            }
            {
                int v = int(s.sneak_pad);
                if (ImGui::Combo("Controller sneak toggle", &v, kPadNames, 17)) s.sneak_pad = uint32_t(v);
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
                ImGui::TextWrapped("A pad button that toggles sneaking instead of its game action (a gentle push of "
                                   "the stick sneaks anyway).");
                ImGui::PopStyleColor();
            }
            if (ImGui::TreeNode("Key bindings")) {
                g_capture_shown = true;
                TakeCapture(s);
                ImGui::TextDisabled("Click one, then press a key or mouse button (Esc clears it).");
                for (int b = 0; b < 25; b++) {
                    ImGui::PushID(b);
                    const bool waiting = g_capture == b;
                    if (ImGui::Button(waiting ? "Press a key..." : s.keys[b].c_str(), ImVec2(170 * sc, 0)) &&
                        !waiting) {
                        g_capture = b;
                        g_capture_frame = ImGui::GetFrameCount();
                    }
                    ImGui::SameLine();
                    ImGui::TextUnformatted(kKeyLabels[b]);
                    ImGui::PopID();
                }
                if (ImGui::Button("Default keys")) {
                    for (int b = 0; b < 25; b++) s.keys[b] = kKeyDefaults[b];
                    g_capture = -1;
                }
                ImGui::TreePop();
            }
            opts("Controls");
            end_tab();
        }
        if (tab("Accessibility")) {
            ImGui::Combo("Colour-blind filter", &s.colorblind, kColorBlindNames, 4);
            if (s.colorblind) {
                int st = int(s.cb_strength);
                if (ImGui::SliderInt("Filter strength %", &st, 0, 100)) s.cb_strength = uint32_t(st);
            }
            end_tab();
        }
        ImGui::EndTabBar();
    }
    if (!g_capture_shown) g_capture = -1;
    g_capture_shown = false;
    if (g_capture < 0) io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::PopItemWidth();
    ImGui::Spacing();
    bool skip = !s.show;
    if (ImGui::Checkbox("Don't show this at the next startup", &skip)) s.show = !skip;
#ifdef _WIN32
    if (skip) ImGui::TextDisabled("Play starts the game directly. Hold Shift while starting to bring this back.");
#else
    if (skip) ImGui::TextDisabled("Play starts the game directly. Start the launcher with --settings (or turn "
                                  "Launcher at startup on in F10) to bring this back.");
#endif
    ImGui::Spacing();
    bool play = false;
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.45f, 0.15f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.2f, 0.6f, 0.2f, 1.0f));
    if (ImGui::Button("Play", ImVec2(bw, 40 * sc))) play = true;
    ImGui::PopStyleColor(2);
    ImGui::SetItemDefaultFocus();
    ImGui::SameLine();
    if (ImGui::Button("Quit", ImVec2(bw, 40 * sc))) RequestQuit();
    if (!error.empty()) ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "%s", error.c_str());
    {
        const float f = ImGui::GetCursorPosY() + ImGui::GetStyle().WindowPadding.y - tab_h;
        if (std::fabs(f - foot) > 1.0f) foot = f;
    }
    ImGui::End();

    if (play) Save(s);
    return play;
}

struct Run {
    Settings s;
    std::string error;
    bool unpacking = false, checking = false;
    bool shift = false;
    bool started = false;
};

bool Begin(Run& r) {
    MoveIntoBin();
    r.unpacking = StartUnpack();
    DetectEdition();
    if (!r.unpacking) {
        Stamp st = ReadStamp();
        if (!st.valid) {
            r.checking = StartCheck(true);
        } else {
            g_check.date = st.date;
            g_check.contents = FALSE;
            g_check.finished = gamefiles_Check(GameDir().c_str(), FALSE, &g_check.c);
            FinishCheck(&st);
        }
    }
    return !r.unpacking && !r.checking && (!g_game_dir.empty() || !Load().show) && FilesOk() && !r.shift && StartGame();
}

void Frame(Run& r) {
    DrawBackground();
    if (r.unpacking) {
        DrawUnpack();
        if (WaitForSingleObject(g_unpack.thread, 0) == WAIT_OBJECT_0) {
            CloseHandle(g_unpack.thread);
            g_unpack.thread = nullptr;
            r.unpacking = false;
            if (!g_unpack.ok)
                r.error = Narrow(g_unpack.p.error) + " The game can't start until it is unpacked; open the launcher "
                          "again to carry on.";
            else
                r.checking = StartCheck(true);
        }
    } else if (r.checking) {
        DrawCheck();
        if (WaitForSingleObject(g_check.thread, 0) == WAIT_OBJECT_0) {
            CloseHandle(g_check.thread);
            g_check.thread = nullptr;
            r.checking = false;
            FinishCheck();
            if (g_check.finished && FilesOk() && (!g_game_dir.empty() || !r.s.show) && !r.shift && StartGame()) r.started = true;
        }
    } else if (FilesAction files = FilesAction::None; DrawPage(r.s, r.error, files)) {
        WCHAR image[MAX_PATH];
        if (xiso_Find(GameDir().c_str(), image))
            r.error = "The game files are not unpacked yet. Open the launcher again to carry on.";
        else if (g_edition == GAME_EDITION_OTHER)
            r.error = "This game version can't be played: see above.";
        else if (EditionMissing())
            r.error = EditionMissingText();
        else if (StartGame())
            r.started = true;
        else
#ifdef _WIN32
            r.error = Narrow(GameExe()) + " could not be started (it must be in the bin folder beside the launcher).";
#else
            r.error = Narrow(GameExe()) + " could not be started (it must be beside the launcher).";
#endif
    } else if (files == FilesAction::Verify) {
        r.error.clear();
        r.checking = StartCheck(true);
    } else if (files == FilesAction::Repair) {
        WCHAR image[MAX_PATH];
        r.error.clear();
        if (xiso_FindAny(GameDir().c_str(), image)) {
            gamefiles_RemoveDamaged(GameDir().c_str(), &g_check.c);
            g_unpack = Unpack{};
            g_unpack.dir = GameDir();
            g_unpack.image = image;
            g_unpack.name = Narrow(g_unpack.image.substr(g_unpack.image.find_last_of(L"\\/") + 1));
            g_unpack.thread = CreateThread(nullptr, 0, UnpackThread, nullptr, 0, nullptr);
            r.unpacking = g_unpack.thread != nullptr;
        }
    }
}

void End() {
    if (g_unpack.thread) {
        InterlockedExchange(&g_unpack.p.cancel, 1);
        WaitForSingleObject(g_unpack.thread, INFINITE);
        CloseHandle(g_unpack.thread);
        g_unpack.thread = nullptr;
    }
    if (g_check.thread) {
        InterlockedExchange(&g_check.c.cancel, 1);
        WaitForSingleObject(g_check.thread, INFINITE);
        CloseHandle(g_check.thread);
        g_check.thread = nullptr;
    }
}

// --prepare [--game=<disc image or folder>]: RecompLauncher's setup step, without a window. Unpacks the player's
// disc image (or copies their game folder) into the 'game' folder of RECOMPLAUNCHER_DATA (else beside the
// launcher), checks every file against the disc's and prints "progress <0-1> <text>" lines. A game that is already
// set up is left as it is; without --game it is set up again from the files kept there.
void Say(const std::string& line) {
    const std::string l = line + "\n";
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD put = 0;
    if (h && h != INVALID_HANDLE_VALUE) WriteFile(h, l.data(), DWORD(l.size()), &put, nullptr);
#else
    std::fputs(l.c_str(), stdout);
    std::fflush(stdout);
#endif
}

void SayProgress(double f, const std::string& text) {
    char n[16];
    std::snprintf(n, sizeof n, "%.3f", std::clamp(f, 0.0, 1.0));
    Say(std::string("progress ") + n + " " + text);
}

void Follow(HANDLE th, const volatile LONG64& done, const LONG64& total, double lo, double hi, const char* what) {
    for (int tick = 0; WaitForSingleObject(th, 0) == WAIT_TIMEOUT; tick++) {
#ifdef _WIN32
        Sleep(250);
#else
        usleep(250000);
#endif
        if (tick % 8) continue;
        const double t = double(total), d = double(done), f = t > 0 ? std::min(d / t, 1.0) : 0.0;
        char b[160];
        std::snprintf(b, sizeof b, "%s: %.2f of %.2f GB", what, d / 1e9, t / 1e9);
        SayProgress(lo + (hi - lo) * f, b);
    }
    WaitForSingleObject(th, INFINITE);
    CloseHandle(th);
}

bool HoldSetupLock(const std::wstring& path) {
#ifdef _WIN32
    // Held until this process ends, however it ends: a setup that was stopped leaves nothing that blocks the next.
    return CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                       FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr) != INVALID_HANDLE_VALUE;
#else
    int fd = open(Narrow(path).c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    return fd >= 0 && flock(fd, LOCK_EX | LOCK_NB) == 0;
#endif
}

std::string ReadSmall(const std::wstring& path) {
    std::string s;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return s;
    char b[4096];
    DWORD got = 0;
    if (ReadFile(h, b, sizeof b, &got, nullptr)) s.assign(b, got);
    CloseHandle(h);
    return s;
}

bool WriteSmall(const std::wstring& path, const std::string& s) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0;
    const bool ok = WriteFile(h, s.data(), DWORD(s.size()), &put, nullptr) && put == s.size();
    CloseHandle(h);
    return ok;
}

uint64_t SizeOf(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        return UINT64_MAX;
    return (uint64_t(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
}

struct CopyJob {
    XisoProgress p{};
    std::wstring from, to;
    bool ok = false;
};
CopyJob g_copy;

void ListTree(const std::wstring& root, const std::wstring& rel, std::vector<std::wstring>& files) {
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((root + rel + L"*").c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return;
    do {
        const std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ListTree(root, rel + n + kSep, files);
        else files.push_back(rel + n);
    } while (FindNextFileW(f, &fd));
    FindClose(f);
}

bool CopyOne(const std::wstring& from, const std::wstring& to, uint8_t* buf) {
    XisoProgress& p = g_copy.p;
    HANDLE in = CreateFileW(from.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (in == INVALID_HANDLE_VALUE) {
        swprintf_s(p.error, sizeof p.error / sizeof p.error[0], L"Could not read %ls.", from.c_str());
        return false;
    }
    HANDLE out = CreateFileW(to.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE) {
        CloseHandle(in);
        swprintf_s(p.error, sizeof p.error / sizeof p.error[0], L"Could not create %ls.", to.c_str());
        return false;
    }
    bool ok = true;
    for (DWORD got = 0; ok;) {
        if (p.cancel || !ReadFile(in, buf, 4u << 20, &got, nullptr)) ok = false;
        if (!ok || !got) break;
        DWORD put = 0;
        if (!WriteFile(out, buf, got, &put, nullptr) || put != got) ok = false;
        else InterlockedAdd64(&p.done, got);
    }
    CloseHandle(in);
    CloseHandle(out);
    if (!ok) {
        DeleteFileW(to.c_str());
        swprintf_s(p.error, sizeof p.error / sizeof p.error[0], L"Could not copy %ls.", from.c_str());
    }
    return ok;
}

// Copies a game folder the way xiso_Extract unpacks an image: files already there at their size are kept, and
// default.xbe goes in last, so a copy that was stopped never looks finished.
DWORD WINAPI CopyThread(void*) {
    std::vector<std::wstring> files;
    ListTree(g_copy.from, L"", files);
    for (const auto& f : files) g_copy.p.total += LONG64(SizeOf(g_copy.from + f));
    std::vector<uint8_t> buf(4u << 20);
    bool ok = true;
    for (const auto& f : files) {
        if (!_wcsicmp(f.c_str(), L"default.xbe")) continue;
        for (size_t k = f.find(kSep); k != std::wstring::npos; k = f.find(kSep, k + 1))
            CreateDirectoryW((g_copy.to + f.substr(0, k)).c_str(), nullptr);
        const uint64_t size = SizeOf(g_copy.from + f);
        if (SizeOf(g_copy.to + f) == size) InterlockedAdd64(&g_copy.p.done, LONG64(size));
        else if (!(ok = CopyOne(g_copy.from + f, g_copy.to + f, buf.data()))) break;
    }
    if (ok) {
        const std::wstring part = g_copy.to + L"default.xbe.part";
        ok = CopyOne(g_copy.from + L"default.xbe", part, buf.data()) &&
             MoveFileExW(part.c_str(), (g_copy.to + L"default.xbe").c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    g_copy.ok = ok;
    return 0;
}

int Failed(bool input, const std::string& why) {
    Say(input ? "wrong-input game " + why : why);
    return 1;
}

int Prepare(const std::wstring& src) {
    const std::wstring top = DataTop(), dir = top + L"game", marker = dir + kSep + L"hpps_prepared.txt";
    const bool have = !src.empty();
    g_game_dir = dir;
    SayProgress(0, "Looking at the game folder");
    if (hpps_GameRunning()) return Failed(false, "The game is running: close it, then set it up again.");
    if (!HoldSetupLock(top + L"hpps_setup.lock")) return Failed(false, "Another setup of the game is still running.");

    // Already set up (from this copy, when one is given): nothing to do.
    const std::string from = Narrow(src), kept = ReadSmall(marker);
    std::string source;
    if (size_t s = kept.find("\nsource "); s != std::string::npos) {
        source = kept.substr(s + 8);
        source.erase(std::min(source.find('\n'), source.size()));
    }
    DetectEdition();
    char list[32];
    std::snprintf(list, sizeof list, "list %08lX\n", (unsigned long)gamefiles_ListId());
    if (kept.rfind(list, 0) == 0 && (!have || source == from) &&
        (g_edition == GAME_EDITION_PAL || g_edition == GAME_EDITION_NTSC) && !EditionMissing() && ReadStamp().valid) {
        GameCheck c{};
        if (gamefiles_Check(dir.c_str(), FALSE, &c) && c.missing + c.wrong_size == 0) {
            SayProgress(1, "Already set up");
            return 0;
        }
    }

    DeleteFileW(marker.c_str());
    DeleteFileW((dir + kSep + L"default.xbe.part").c_str());
    CreateDirectoryW(dir.c_str(), nullptr);
    bool folder = false;
    if (have) {
        const DWORD a = GetFileAttributesW(src.c_str());
        if (a == INVALID_FILE_ATTRIBUTES) return Failed(true, "That file or folder isn't there any more.");
        folder = (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (folder && SizeOf(src + kSep + L"default.xbe") == UINT64_MAX)
            return Failed(true, "That folder has no default.xbe. Choose the folder with the game's files, or the disc image.");
    } else if (SizeOf(dir + kSep + L"default.xbe") == UINT64_MAX) {
        return Failed(false, "Choose your copy of the game (its disc image or its folder), then set it up again.");
    }
    const bool place = have && !(folder && SamePath(src, dir));
    for (int pass = 0;; pass++) {
        const double lo = pass ? 0.8 : 0.02, mid = pass ? 0.85 : 0.6, hi = pass ? 0.98 : 0.8;
        if (place) {
            HANDLE th = nullptr;
            const XisoProgress* p = nullptr;
            if (folder) {
                g_copy = CopyJob{};
                g_copy.from = src + kSep;
                g_copy.to = dir + kSep;
                th = CreateThread(nullptr, 0, CopyThread, nullptr, 0, nullptr);
                p = &g_copy.p;
            } else {
                g_unpack = Unpack{};
                g_unpack.image = src;
                g_unpack.dir = dir;
                th = CreateThread(nullptr, 0, UnpackThread, nullptr, 0, nullptr);
                p = &g_unpack.p;
            }
            if (!th) return Failed(false, "The setup could not start.");
            Follow(th, p->done, p->total, lo, mid, folder ? "Copying the game files" : "Unpacking the disc image");
            if (!(folder ? g_copy.ok : g_unpack.ok)) {
                if (!folder && !p->total)
                    return Failed(true, "That isn't an Xbox disc image (.iso) this setup can read. Choose the game's "
                                        "disc image or the folder with its files.");
                return Failed(false, Narrow(p->error));
            }
        }
        DetectEdition();
        if (g_edition != GAME_EDITION_PAL && g_edition != GAME_EDITION_NTSC)
            return Failed(have, "That isn't Harry Potter and the Philosopher's Stone (PAL) or the Sorcerer's Stone "
                                "(NTSC-US) for the original Xbox.");
        if (EditionMissing())
            return Failed(have, std::string("That is the ") + EditionLabel() + " edition, but this download plays the " +
                                    (Ntsc() ? "PAL (Philosopher's Stone)" : "NTSC-US (Sorcerer's Stone)") +
                                    " edition. Choose that copy, or install that edition's download.");
        g_check = Check{};
        g_check.contents = TRUE;
        HANDLE th = CreateThread(nullptr, 0, CheckThread, nullptr, 0, nullptr);
        if (!th) return Failed(false, "The setup could not start.");
        Follow(th, g_check.c.done, g_check.c.total, mid, hi, "Checking the game files");
        g_check.ran = true;
        if (!g_check.finished) return Failed(false, Narrow(g_check.c.error));
        if (FilesWhole()) break;
        if (pass || !place || g_check.c.wrong_size + g_check.c.wrong_content == 0) {
            std::string names;
            for (int k = 0; k < g_check.c.listed && k < 6; k++)
                names += std::string(k ? ", " : "") + gamefiles_Name(g_check.c.index[k]) + " (" +
                         KindName(g_check.c.kind[k]) + ")";
            const int bad = g_check.c.missing + g_check.c.wrong_size + g_check.c.wrong_content;
            return Failed(have, std::to_string(bad) + " of the game's files are missing or don't match the " +
                                    EditionLabel() + " disc: " + names + ". Choose a complete copy of the game.");
        }
        gamefiles_RemoveDamaged(dir.c_str(), &g_check.c);
    }
    g_check.date = Today();
    WriteStamp();
    std::snprintf(list, sizeof list, "list %08lX\n", (unsigned long)gamefiles_ListId());
    if (!WriteSmall(marker, std::string(list) + "source " + (have ? from : source) + "\n"))
        return Failed(false, "Could not write " + Narrow(marker) + ".");
    SayProgress(1, "Ready to play");
    return 0;
}

// --game=<folder>, or its default.xbe.
std::wstring GameFolder(std::wstring p) {
    while (p.size() > 1 && (p.back() == L'/' || p.back() == L'\\')) p.pop_back();
    const size_t s = p.find_last_of(L"\\/");
    if (s != std::wstring::npos && !_wcsicmp(p.c_str() + s + 1, L"default.xbe")) p.erase(s);
    return p;
}

void SetupImGui(float ch) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.FontGlobalScale = std::max(1.0f, ch / 600.0f);
    io.Fonts->AddFontDefault();
    {
        ImFontConfig cfg;
        cfg.FontDataOwnedByAtlas = false;
        g_title_font = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(kTitleFont), int(sizeof kTitleFont),
                                                      64.0f, &cfg);
    }
    ImGui::StyleColorsDark();
    ImGui::GetStyle().WindowRounding = 6;
    ImGui::GetStyle().FrameRounding = 4;
}

#ifndef _WIN32

SDL_Renderer* g_renderer = nullptr;
SDL_Texture* g_font_tex = nullptr;

ImGuiKey KeyOf(SDL_Keycode k) {
    switch (k) {
        case SDLK_TAB: return ImGuiKey_Tab;
        case SDLK_LEFT: return ImGuiKey_LeftArrow;
        case SDLK_RIGHT: return ImGuiKey_RightArrow;
        case SDLK_UP: return ImGuiKey_UpArrow;
        case SDLK_DOWN: return ImGuiKey_DownArrow;
        case SDLK_PAGEUP: return ImGuiKey_PageUp;
        case SDLK_PAGEDOWN: return ImGuiKey_PageDown;
        case SDLK_HOME: return ImGuiKey_Home;
        case SDLK_END: return ImGuiKey_End;
        case SDLK_DELETE: return ImGuiKey_Delete;
        case SDLK_BACKSPACE: return ImGuiKey_Backspace;
        case SDLK_SPACE: return ImGuiKey_Space;
        case SDLK_RETURN: return ImGuiKey_Enter;
        case SDLK_KP_ENTER: return ImGuiKey_KeypadEnter;
        case SDLK_ESCAPE: return ImGuiKey_Escape;
        case SDLK_LCTRL: return ImGuiKey_LeftCtrl;
        case SDLK_RCTRL: return ImGuiKey_RightCtrl;
        case SDLK_LSHIFT: return ImGuiKey_LeftShift;
        case SDLK_RSHIFT: return ImGuiKey_RightShift;
        case SDLK_LALT: return ImGuiKey_LeftAlt;
        case SDLK_RALT: return ImGuiKey_RightAlt;
        case SDLK_INSERT: return ImGuiKey_Insert;
        case SDLK_PAUSE: return ImGuiKey_Pause;
        case SDLK_CAPSLOCK: return ImGuiKey_CapsLock;
        case SDLK_KP_MULTIPLY: return ImGuiKey_KeypadMultiply;
        case SDLK_KP_PLUS: return ImGuiKey_KeypadAdd;
        case SDLK_KP_MINUS: return ImGuiKey_KeypadSubtract;
        case SDLK_KP_PERIOD: return ImGuiKey_KeypadDecimal;
        case SDLK_KP_DIVIDE: return ImGuiKey_KeypadDivide;
        case SDLK_KP_0: return ImGuiKey_Keypad0;
        case SDLK_SEMICOLON: return ImGuiKey_Semicolon;
        case SDLK_EQUALS: return ImGuiKey_Equal;
        case SDLK_COMMA: return ImGuiKey_Comma;
        case SDLK_MINUS: return ImGuiKey_Minus;
        case SDLK_PERIOD: return ImGuiKey_Period;
        case SDLK_SLASH: return ImGuiKey_Slash;
        case SDLK_GRAVE: return ImGuiKey_GraveAccent;
        case SDLK_LEFTBRACKET: return ImGuiKey_LeftBracket;
        case SDLK_BACKSLASH: return ImGuiKey_Backslash;
        case SDLK_RIGHTBRACKET: return ImGuiKey_RightBracket;
        case SDLK_APOSTROPHE: return ImGuiKey_Apostrophe;
        default: break;
    }
    if (k >= SDLK_A && k <= SDLK_Z) return ImGuiKey(ImGuiKey_A + int(k - SDLK_A));
    if (k >= SDLK_0 && k <= SDLK_9) return ImGuiKey(ImGuiKey_0 + int(k - SDLK_0));
    if (k >= SDLK_F1 && k <= SDLK_F12) return ImGuiKey(ImGuiKey_F1 + int(k - SDLK_F1));
    if (k >= SDLK_F13 && k <= SDLK_F24) return ImGuiKey(ImGuiKey_F13 + int(k - SDLK_F13));
    if (k >= SDLK_KP_1 && k <= SDLK_KP_9) return ImGuiKey(ImGuiKey_Keypad1 + int(k - SDLK_KP_1));
    return ImGuiKey_None;
}

ImGuiKey PadKeyOf(Uint8 b) {
    switch (b) {
        case SDL_GAMEPAD_BUTTON_SOUTH: return ImGuiKey_GamepadFaceDown;
        case SDL_GAMEPAD_BUTTON_EAST: return ImGuiKey_GamepadFaceRight;
        case SDL_GAMEPAD_BUTTON_WEST: return ImGuiKey_GamepadFaceLeft;
        case SDL_GAMEPAD_BUTTON_NORTH: return ImGuiKey_GamepadFaceUp;
        case SDL_GAMEPAD_BUTTON_BACK: return ImGuiKey_GamepadBack;
        case SDL_GAMEPAD_BUTTON_START: return ImGuiKey_GamepadStart;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return ImGuiKey_GamepadL1;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return ImGuiKey_GamepadR1;
        case SDL_GAMEPAD_BUTTON_LEFT_STICK: return ImGuiKey_GamepadL3;
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return ImGuiKey_GamepadR3;
        case SDL_GAMEPAD_BUTTON_DPAD_UP: return ImGuiKey_GamepadDpadUp;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return ImGuiKey_GamepadDpadDown;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return ImGuiKey_GamepadDpadLeft;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return ImGuiKey_GamepadDpadRight;
        default: return ImGuiKey_None;
    }
}

void PadAxis(Uint8 axis, Sint16 v) {
    ImGuiIO& io = ImGui::GetIO();
    auto set = [&](ImGuiKey k, float x) {
        x = std::clamp((x - 0.25f) / 0.75f, 0.0f, 1.0f);
        io.AddKeyAnalogEvent(k, x > 0.1f, x);
    };
    float f = v / 32767.0f;
    switch (axis) {
        case SDL_GAMEPAD_AXIS_LEFTX: set(ImGuiKey_GamepadLStickLeft, -f), set(ImGuiKey_GamepadLStickRight, f); break;
        case SDL_GAMEPAD_AXIS_LEFTY: set(ImGuiKey_GamepadLStickUp, -f), set(ImGuiKey_GamepadLStickDown, f); break;
        case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: set(ImGuiKey_GamepadL2, f); break;
        case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: set(ImGuiKey_GamepadR2, f); break;
        default: break;
    }
}

void HandleEvent(const SDL_Event& e) {
    ImGuiIO& io = ImGui::GetIO();
    switch (e.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED: g_quit = true; break;
        case SDL_EVENT_MOUSE_MOTION: io.AddMousePosEvent(e.motion.x, e.motion.y); break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            int b = e.button.button == SDL_BUTTON_LEFT ? 0 : e.button.button == SDL_BUTTON_RIGHT ? 1
                  : e.button.button == SDL_BUTTON_MIDDLE ? 2 : e.button.button == SDL_BUTTON_X1 ? 3
                  : e.button.button == SDL_BUTTON_X2 ? 4 : -1;
            if (b >= 0) io.AddMouseButtonEvent(b, e.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
            break;
        }
        case SDL_EVENT_MOUSE_WHEEL: io.AddMouseWheelEvent(-e.wheel.x, e.wheel.y); break;
        case SDL_EVENT_WINDOW_MOUSE_LEAVE: io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); break;
        case SDL_EVENT_TEXT_INPUT: io.AddInputCharactersUTF8(e.text.text); break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            const bool down = e.type == SDL_EVENT_KEY_DOWN;
            io.AddKeyEvent(ImGuiMod_Ctrl, (e.key.mod & SDL_KMOD_CTRL) != 0);
            io.AddKeyEvent(ImGuiMod_Shift, (e.key.mod & SDL_KMOD_SHIFT) != 0);
            io.AddKeyEvent(ImGuiMod_Alt, (e.key.mod & SDL_KMOD_ALT) != 0);
            if (ImGuiKey k = KeyOf(e.key.key); k != ImGuiKey_None) io.AddKeyEvent(k, down);
            break;
        }
        case SDL_EVENT_WINDOW_FOCUS_GAINED: io.AddFocusEvent(true); break;
        case SDL_EVENT_WINDOW_FOCUS_LOST: io.AddFocusEvent(false); break;
        case SDL_EVENT_GAMEPAD_ADDED: SDL_OpenGamepad(e.gdevice.which); break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            if (ImGuiKey k = PadKeyOf(e.gbutton.button); k != ImGuiKey_None)
                io.AddKeyEvent(k, e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION: PadAxis(e.gaxis.axis, e.gaxis.value); break;
        default: break;
    }
}

bool MakeFontTexture() {
    ImGuiIO& io = ImGui::GetIO();
    unsigned char* px;
    int w, h;
    io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);
    g_font_tex = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (!g_font_tex) return false;
    SDL_UpdateTexture(g_font_tex, nullptr, px, w * 4);
    SDL_SetTextureBlendMode(g_font_tex, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(g_font_tex, SDL_SCALEMODE_LINEAR);
    io.Fonts->SetTexID((ImTextureID)(intptr_t)g_font_tex);
    return true;
}

void RenderDrawData(ImDrawData* dd) {
    float sx = dd->FramebufferScale.x, sy = dd->FramebufferScale.y;
    SDL_SetRenderScale(g_renderer, sx, sy);
    std::vector<SDL_Vertex> verts;
    for (int n = 0; n < dd->CmdListsCount; n++) {
        const ImDrawList* dl = dd->CmdLists[n];
        if (dl->VtxBuffer.Size == 0) continue;
        verts.resize(size_t(dl->VtxBuffer.Size));
        for (int i = 0; i < dl->VtxBuffer.Size; i++) {
            const ImDrawVert& v = dl->VtxBuffer[i];
            verts[size_t(i)] = SDL_Vertex{{v.pos.x - dd->DisplayPos.x, v.pos.y - dd->DisplayPos.y},
                                          {(v.col & 0xFF) / 255.0f, ((v.col >> 8) & 0xFF) / 255.0f,
                                           ((v.col >> 16) & 0xFF) / 255.0f, (v.col >> 24) / 255.0f},
                                          {v.uv.x, v.uv.y}};
        }
        for (const ImDrawCmd& c : dl->CmdBuffer) {
            if (c.UserCallback) {
                if (c.UserCallback != ImDrawCallback_ResetRenderState) c.UserCallback(dl, &c);
                continue;
            }
            ImVec2 lo(c.ClipRect.x - dd->DisplayPos.x, c.ClipRect.y - dd->DisplayPos.y);
            ImVec2 hi(c.ClipRect.z - dd->DisplayPos.x, c.ClipRect.w - dd->DisplayPos.y);
            if (hi.x <= lo.x || hi.y <= lo.y) continue;
            SDL_Rect r{int(lo.x * sx), int(lo.y * sy), int((hi.x - lo.x) * sx), int((hi.y - lo.y) * sy)};
            SDL_SetRenderClipRect(g_renderer, &r);
            static_assert(sizeof(ImDrawIdx) == 2 || sizeof(ImDrawIdx) == 4, "ImDrawIdx");
            SDL_RenderGeometryRaw(g_renderer, (SDL_Texture*)(intptr_t)c.GetTexID(), &verts[0].position.x,
                                  int(sizeof(SDL_Vertex)), &verts[0].color, int(sizeof(SDL_Vertex)),
                                  &verts[0].tex_coord.x, int(sizeof(SDL_Vertex)), int(verts.size()),
                                  dl->IdxBuffer.Data + c.IdxOffset, int(c.ElemCount), int(sizeof(ImDrawIdx)));
        }
    }
    SDL_SetRenderClipRect(g_renderer, nullptr);
}
#endif

}

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int show) {
    {
        int argc = 0;
        wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        bool prepare = false;
        std::wstring game;
        for (int i = 1; argv && i < argc; i++) {
            const std::wstring a = argv[i];
            if (a == L"--prepare") prepare = true;
            else if (a.rfind(L"--game=", 0) == 0) game = a.substr(7);
            else if (a == L"--game" && i + 1 < argc) game = argv[++i];
        }
        if (argv) LocalFree(argv);
        if (prepare) return Prepare(game);
        if (!game.empty()) g_game_dir = GameFolder(game);
    }
    if (hpps_GameRunning()) {
        hpps_ReportAlreadyRunning();
        return 0;
    }
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    Run r;
    r.shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    if (Begin(r)) {
        CoUninitialize();
        return WaitGame();
    }
    SetProcessDPIAware();
    WNDCLASSEXW wc{sizeof(wc), CS_CLASSDC, WndProc, 0, 0, inst, LoadIconW(inst, MAKEINTRESOURCEW(1)), LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)),
                   nullptr, nullptr, L"hpps_launcher", nullptr};
    RegisterClassExW(&wc);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    int ch = std::clamp(sh * 2 / 3, 600, 1200), cw = ch * 4 / 3;
    RECT rc{0, 0, cw, ch};
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&rc, style, FALSE);
    HWND hwnd = CreateWindowW(wc.lpszClassName, WindowTitle(), style, CW_USEDEFAULT,
                              CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, inst, nullptr);
    g_hwnd = hwnd;
    if (!InitD3D(hwnd)) {
        MessageBoxW(hwnd, L"Direct3D 11 could not start.", L"Launcher", MB_ICONERROR);
        return 1;
    }
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);

    SetupImGui(float(ch));
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_dev, g_ctx);

    r.s = Load();
    FitSize(r.s);
    for (MSG msg{}; !r.started;) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) goto done;
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        Frame(r);
        ImGui::Render();
        const float black[4] = {0, 0, 0, 1};
        g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_ctx->ClearRenderTargetView(g_rtv, black);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swap->Present(1, 0);
    }
done:
    End();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    if (g_rtv) g_rtv->Release();
    if (g_swap) g_swap->Release();
    if (g_ctx) g_ctx->Release();
    if (g_dev) g_dev->Release();
    DestroyWindow(hwnd);
    CoUninitialize();
    return WaitGame();
}
#else
int main(int argc, char** argv) {
    if (chdir(Narrow(TopDir()).c_str()) != 0) return 1;
    Run r;
    bool prepare = false;
    std::string game;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--settings")) r.shift = true;
        else if (!std::strcmp(argv[i], "--prepare")) prepare = true;
        else if (!std::strncmp(argv[i], "--game=", 7)) game = argv[i] + 7;
        else if (!std::strcmp(argv[i], "--game") && i + 1 < argc) game = argv[++i];
        else g_game_args.push_back(argv[i]);
    }
    if (prepare) return Prepare(Widen(game));
    if (!game.empty()) g_game_dir = GameFolder(Widen(game));
    if (hpps_GameRunning()) {
        SDL_Init(SDL_INIT_VIDEO);
        ReportRunning();
        SDL_Quit();
        return 0;
    }
    if (Begin(r)) ExecGame();
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        std::fprintf(stderr, "hpps_launcher: SDL could not start: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Rect usable{0, 0, 1280, 960};
    SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable);
    int ch = std::clamp(usable.h * 2 / 3, std::min(600, usable.h), 1200), cw = ch * 4 / 3;
    g_window = SDL_CreateWindow(Narrow(WindowTitle()).c_str(), cw, ch, 0);
    g_renderer = g_window ? SDL_CreateRenderer(g_window, nullptr) : nullptr;
    if (!g_renderer) {
        std::fprintf(stderr, "hpps_launcher: no window: %s\n", SDL_GetError());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Launcher", "The launcher's window could not open.", nullptr);
        End();
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderVSync(g_renderer, 1);
    SDL_StartTextInput(g_window);

    SetupImGui(float(ch));
    ImGuiIO& io = ImGui::GetIO();
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    MakeFontTexture();

    r.s = Load();
    FitSize(r.s);
    Uint64 last = SDL_GetTicksNS();
    while (!r.started && !g_quit) {
        for (SDL_Event e; SDL_PollEvent(&e);) HandleEvent(e);
        int w, h, pw, ph;
        SDL_GetWindowSize(g_window, &w, &h);
        SDL_GetRenderOutputSize(g_renderer, &pw, &ph);
        io.DisplaySize = ImVec2(float(w), float(h));
        if (w > 0 && h > 0) io.DisplayFramebufferScale = ImVec2(float(pw) / w, float(ph) / h);
        Uint64 now = SDL_GetTicksNS();
        io.DeltaTime = std::max((now - last) / 1e9f, 1e-4f);
        last = now;
        if (SDL_GetWindowFlags(g_window) & SDL_WINDOW_MINIMIZED) {
            SDL_Delay(16);
            continue;
        }
        ImGui::NewFrame();
        Frame(r);
        ImGui::Render();
        SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
        SDL_RenderClear(g_renderer);
        RenderDrawData(ImGui::GetDrawData());
        SDL_RenderPresent(g_renderer);
    }
    End();
    ImGui::DestroyContext();
    SDL_DestroyTexture(g_font_tex);
    SDL_DestroyRenderer(g_renderer);
    SDL_DestroyWindow(g_window);
    g_window = nullptr;
    SDL_Quit();
    if (g_exec) ExecGame();
    return 0;
}
#endif
