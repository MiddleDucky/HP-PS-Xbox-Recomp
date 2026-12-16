#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "app/app.h"

namespace app {

void Changed(bool display) {
    Save();
    if (display) ApplyDisplay();
}

std::pair<uint32_t, uint32_t> ScreenMax() {
    static const std::pair<uint32_t, uint32_t> biggest = [] {
        std::pair<uint32_t, uint32_t> best{uint32_t(GetSystemMetrics(SM_CXSCREEN)), uint32_t(GetSystemMetrics(SM_CYSCREEN))};
        DEVMODEA dm{};
        dm.dmSize = sizeof dm;
        for (DWORD i = 0; EnumDisplaySettingsA(nullptr, i, &dm); i++)
            if (uint64_t(dm.dmPelsWidth) * dm.dmPelsHeight > uint64_t(best.first) * best.second)
                best = {dm.dmPelsWidth, dm.dmPelsHeight};
        return best;
    }();
    return biggest;
}

bool Shaped(uint32_t w, uint32_t h, AspectMode a) {
    if (a == AspectMode::Stretch) return true;
    const float ratio = float(w) / float(h), want = a == AspectMode::Wide ? 16.0f / 9.0f : 4.0f / 3.0f;
    return std::abs(ratio - want) < 0.02f;
}

namespace {

using Size = std::pair<uint32_t, uint32_t>;

bool Bigger(Size x, Size y) { return uint64_t(x.first) * x.second > uint64_t(y.first) * y.second; }

Size Fit(uint32_t w, uint32_t h, AspectMode a) {
    if (a == AspectMode::Stretch) return {w, h};
    const uint32_t rw = a == AspectMode::Wide ? 16 : 4, rh = a == AspectMode::Wide ? 9 : 3;
    const uint32_t k = std::min(w / rw, h / rh) & ~1u;
    return {k * rw, k * rh};
}

}

std::vector<Size> ModesFor(AspectMode a) {
    static const Size kCommon[] = {{640, 480},   {800, 600},   {1024, 768},  {1280, 960},  {1440, 1080},
                                   {1600, 1200}, {1920, 1440}, {2048, 1536}, {2880, 2160}, {3840, 2880},
                                   {5760, 4320}, {1280, 720},  {1600, 900},  {1920, 1080}, {2560, 1440},
                                   {3200, 1800}, {3840, 2160}, {5120, 2880}, {7680, 4320}};
    const Size screen = ScreenMax();
    std::vector<Size> out;
    auto offer = [&](Size s) {
        if (s.first >= 640 && s.second >= 480 && s.first <= screen.first && s.second <= screen.second &&
            Shaped(s.first, s.second, a))
            out.push_back(s);
    };
    DEVMODEA dm{};
    dm.dmSize = sizeof dm;
    for (DWORD i = 0; EnumDisplaySettingsA(nullptr, i, &dm); i++) offer({dm.dmPelsWidth, dm.dmPelsHeight});
    offer(Fit(screen.first, screen.second, a));
    for (Size s : kCommon) offer(s);
    std::sort(out.begin(), out.end(), Bigger);
    out.erase(std::unique(out.begin(), out.end()), out.end());
    if (!Shaped(screen.first, screen.second, a)) out.insert(out.begin(), screen);
    return out;
}

std::vector<InternalChoice> InternalChoices(uint32_t screen_h, uint32_t cur) {
    static const uint32_t kSteps[] = {480, 720, 960, 1080, 1440, 1920, 2160, 2880, 3240, 3840, 4320};
    std::vector<uint32_t> lines;
    for (uint32_t l : kSteps)
        if (l <= screen_h) lines.push_back(l);
    if (screen_h >= 480) lines.push_back(screen_h);
    if (cur) lines.push_back(cur);
    std::sort(lines.begin(), lines.end());
    lines.erase(std::unique(lines.begin(), lines.end()), lines.end());
    std::vector<InternalChoice> out{{0, "Follow window"}};
    for (uint32_t l : lines) {
        const uint32_t hundredths = (l * 100 + 240) / 480;
        std::string scale = std::to_string(hundredths / 100);
        if (hundredths % 100) {
            scale += "." + std::to_string(hundredths % 100 / 10);
            if (hundredths % 10) scale += std::to_string(hundredths % 10);
        }
        std::string name = std::to_string(l) + " (" + (l == 480 ? "Xbox, " : "") + scale + "x";
        if (l == screen_h) name += ", screen";
        out.push_back({l, name + ")"});
    }
    return out;
}

namespace {

const char* const kDisplayNames[] = {"Windowed", "Borderless", "Fullscreen"};
const char* const kAspectNames[] = {"4:3", "16:9", "Stretch"};
constexpr uint32_t kAniso[] = {0, 2, 4, 8, 16};
const char* const kAnisoNames[] = {"Game's", "2x", "4x", "8x", "16x"};
constexpr uint32_t kMsaa[] = {0, 2, 4, 8};
const char* const kMsaaNames[] = {"Off", "2x", "4x", "8x"};
const char* const kFsrNames[] = {"Off", "Ultra quality", "Quality", "Balanced", "Performance"};

std::string OnOff(bool b) { return b ? "On" : "Off"; }
int Wrap(int i, int dir, int n) { return ((i + dir) % n + n) % n; }
uint32_t Step(uint32_t v, int dir, uint32_t lo, uint32_t hi, uint32_t by) {
    return uint32_t(std::clamp<int64_t>(int64_t(v) + int64_t(dir) * by, lo, hi));
}
template <size_t N>
int Index(const uint32_t (&list)[N], uint32_t v) {
    for (size_t i = 0; i < N; i++)
        if (list[i] == v) return int(i);
    return 0;
}
template <size_t N>
uint32_t StepList(const uint32_t (&list)[N], uint32_t v, int dir) {
    return list[std::clamp(Index(list, v) + dir, 0, int(N) - 1)];
}
template <size_t N>
uint32_t Toward(const uint32_t (&list)[N], uint32_t v, int dir) {
    if (dir > 0) {
        for (uint32_t x : list)
            if (x > v) return x;
        return list[N - 1];
    }
    for (size_t i = N; i-- > 0;)
        if (list[i] < v) return list[i];
    return list[0];
}
std::string Lines(uint32_t l) {
    return !l ? "Match window" : l == 480 ? "Original 480p" : l == 2160 ? "4K 2160p" : std::to_string(l) + "p";
}

struct Row {
    const char* label;
    std::string (*value)(const Settings&);
    void (*step)(Settings&, int dir);
    bool display = false;
    bool held = false;
};

const Row kDisplay[] = {
    {"Aspect ratio", [](const Settings& s) { return std::string(kAspectNames[std::min(uint32_t(s.aspect), 2u)]); },
     [](Settings& s, int d) {
         s.aspect = AspectMode(Wrap(int(s.aspect), d, 3));
         if (s.width && s.height && !Shaped(s.width, s.height, s.aspect)) {
             const auto sizes = ModesFor(s.aspect);
             if (!sizes.empty()) s.width = sizes.front().first, s.height = sizes.front().second;
         }
     },
     true, true},
    {"Display mode", [](const Settings& s) { return std::string(kDisplayNames[std::min(uint32_t(s.display_mode), 2u)]); },
     [](Settings& s, int d) { s.display_mode = DisplayMode(Wrap(int(s.display_mode), d, 3)); }, true},
    {"Resolution",
     [](const Settings& s) {
         return s.width && s.height ? std::to_string(s.width) + " x " + std::to_string(s.height) : std::string("Desktop");
     },
     [](Settings& s, int d) {
         const auto sizes = ModesFor(s.aspect);
         int at = 0;
         for (size_t i = 0; i < sizes.size(); i++)
             if (sizes[i] == std::make_pair(s.width, s.height)) at = int(i) + 1;
         at = Wrap(at, d, int(sizes.size()) + 1);
         s.width = at ? sizes[size_t(at - 1)].first : 0;
         s.height = at ? sizes[size_t(at - 1)].second : 0;
     },
     true, true},
    {"Vsync", [](const Settings& s) { return OnOff(s.vsync); }, [](Settings& s, int) { s.vsync = !s.vsync; }},
    {"Frame rate",
     [](const Settings& s) {
         return std::string(s.fps_limit == 30 ? "30 fps" : s.fps_limit == kFpsUnlocked ? "Unlocked" : "60 fps");
     },
     [](Settings& s, int d) {
         static const uint32_t k[] = {0, 30, kFpsUnlocked};
         s.fps_limit = k[Wrap(Index(k, s.fps_limit), d, 3)];
     }},
    {"Launcher at startup", [](const Settings& s) { return OnOff(s.show_launcher); },
     [](Settings& s, int) { s.show_launcher = !s.show_launcher; }},
};

const Row kGraphics[] = {
    {"Internal resolution", [](const Settings& s) { return Lines(s.internal_height); },
     [](Settings& s, int d) {
         const auto choices = InternalChoices(ScreenMax().second, s.internal_height);
         int at = 0;
         for (size_t i = 0; i < choices.size(); i++)
             if (choices[i].lines == s.internal_height) at = int(i);
         s.internal_height = choices[size_t(std::clamp(at + d, 0, int(choices.size()) - 1))].lines;
     }},
    {"Render scale", [](const Settings& s) { return std::to_string(s.render_percent); },
     [](Settings& s, int d) { s.render_percent = Step(s.render_percent, d, 25, 200, 25); }},
    {"Max render height",
     [](const Settings& s) { return s.render_max_height ? Lines(s.render_max_height) : std::string("No limit"); },
     [](Settings& s, int d) {
         static const uint32_t k[] = {480, 720, 960, 1080, 1440, 2160, 2880, 4320, 0xFFFFFFFFu};
         const uint32_t v = Toward(k, s.render_max_height ? s.render_max_height : 0xFFFFFFFFu, d);
         s.render_max_height = v == 0xFFFFFFFFu ? 0 : v;
     }},
    {"MSAA", [](const Settings& s) { return std::string(kMsaaNames[Index(kMsaa, s.msaa)]); },
     [](Settings& s, int d) { s.msaa = StepList(kMsaa, s.msaa, d); }},
    {"SMAA", [](const Settings& s) { return OnOff(s.smaa); }, [](Settings& s, int) { s.smaa = !s.smaa; }},
    {"FSR upscaling", [](const Settings& s) { return std::string(kFsrNames[std::min(s.fsr, 4u)]); },
     [](Settings& s, int d) { s.fsr = uint32_t(Wrap(int(std::min(s.fsr, 4u)), d, 5)); }},
    {"FSR sharpness", [](const Settings& s) { return std::to_string(s.fsr_sharpness); },
     [](Settings& s, int d) { s.fsr_sharpness = Step(s.fsr_sharpness, d, 0, 100, 5); }},
    {"Anisotropic filter", [](const Settings& s) { return std::string(kAnisoNames[Index(kAniso, s.aniso)]); },
     [](Settings& s, int d) { s.aniso = StepList(kAniso, s.aniso, d); }},
    {"Brightness", [](const Settings& s) { return std::to_string(s.brightness); },
     [](Settings& s, int d) { s.brightness = Step(s.brightness, d, 0, 100, 5); }},
    {"Contrast", [](const Settings& s) { return std::to_string(s.contrast); },
     [](Settings& s, int d) { s.contrast = Step(s.contrast, d, 0, 100, 5); }},
    {"Field of view (beta)",
     [](const Settings& s) {
         const uint32_t f = std::clamp(s.fov, 80u, 130u);
         return f == 100 ? std::string("Game") : std::to_string(f);
     },
     [](Settings& s, int d) { s.fov = Step(std::clamp(s.fov, 80u, 130u), d, 80, 130, 5); }},
    {"FPS counter", [](const Settings& s) { return OnOff(s.fps_counter); },
     [](Settings& s, int) { s.fps_counter = !s.fps_counter; }},
};

const Row kPost[] = {
    {"Sharpening", [](const Settings& s) { return s.sharpen ? std::to_string(s.sharpen) : std::string("Off"); },
     [](Settings& s, int d) { s.sharpen = Step(s.sharpen, d, 0, 100, 5); }},
};

const Row kAudio[] = {
    {"Speakers", [](const Settings&) { return std::string("Stereo"); }, [](Settings&, int) {}},
};

#define PERCENT_ROW(label, field, lo, hi, by)                                         \
    {label, [](const Settings& s) { return std::to_string(s.field); },               \
     [](Settings& s, int d) { s.field = Step(s.field, d, lo, hi, by); }}
#define ON_OFF_ROW(label, field) \
    {label, [](const Settings& s) { return OnOff(s.field); }, [](Settings& s, int) { s.field = !s.field; }}

const Row kControls[] = {
    ON_OFF_ROW("Keyboard and mouse", kbm),
    {"Button prompts",
     [](const Settings& s) {
         static const char* const k[] = {"Automatic", "Controller", "Keyboard"};
         return std::string(k[std::min(s.button_prompts, 2u)]);
     },
     [](Settings& s, int d) { s.button_prompts = uint32_t(Wrap(int(std::min(s.button_prompts, 2u)), d, 3)); }},
    {"Controller buttons",
     [](const Settings& s) {
         static const char* const k[] = {"Original Xbox", "Xbox One / Series", "PlayStation", "Switch"};
         return std::string(k[std::min(s.pad_icons, 3u)]);
     },
     [](Settings& s, int d) { s.pad_icons = uint32_t(Wrap(int(std::min(s.pad_icons, 3u)), d, 4)); }},
    PERCENT_ROW("Mouse sensitivity", mouse_sensitivity, 1, 100, 1),
    ON_OFF_ROW("Invert mouse Y", mouse_invert_y),
    {"Movement keys",
     [](const Settings& s) { return std::string(kMoveModeNames[std::min<uint32_t>(s.move_mode, kMoveModes - 1)]); },
     [](Settings& s, int d) {
         s.move_mode = uint32_t(Wrap(int(std::min<uint32_t>(s.move_mode, kMoveModes - 1)), d, int(kMoveModes)));
     }},
    PERCENT_ROW("Sneak speed", pace_sneak, 5, 100, 1),
    PERCENT_ROW("Walk speed", pace_walk, 5, 100, 1),
    ON_OFF_ROW("Use controller", controller),
    PERCENT_ROW("Left deadzone", deadzone_left, 0, 50, 1),
    PERCENT_ROW("Left sensitivity", sensitivity_left, 25, 200, 5),
    PERCENT_ROW("Right deadzone", deadzone_right, 0, 50, 1),
    PERCENT_ROW("Right sensitivity", sensitivity_right, 25, 200, 5),
    PERCENT_ROW("Controller camera speed", stick_camera_speed, 100, 400, 10),
    ON_OFF_ROW("Invert camera X", invert_x),
    ON_OFF_ROW("Invert camera Y", invert_y),
    ON_OFF_ROW("Camera swings behind Harry", camera_auto_center),
    ON_OFF_ROW("Enhanced free look", free_look),
    ON_OFF_ROW("Mouse in menus", menu_mouse),
    ON_OFF_ROW("Pointer sound in pause menu", pause_hover_sound),
    ON_OFF_ROW("Walk - L3 to sprint", walk_sprint),
    ON_OFF_ROW("Jump on A", jump_button),
    ON_OFF_ROW("Vibration", vibration),
    PERCENT_ROW("Vibration strength", vibration_strength, 0, 100, 5),
};

const Row kAccess[] = {
    {"Colour filter",
     [](const Settings& s) {
         static const char* const k[] = {"Off", "Protanopia", "Deuteranopia", "Tritanopia"};
         return std::string(k[std::min(s.colorblind, 3u)]);
     },
     [](Settings& s, int d) { s.colorblind = uint32_t(Wrap(int(std::min(s.colorblind, 3u)), d, 4)); }},
    PERCENT_ROW("Filter strength", colorblind_strength, 0, 100, 5),
};

const Row kEnhance[] = {
    ON_OFF_ROW("Bean flavours", bean_names),
    ON_OFF_ROW("Menus fill 16:9", wide_menus),
    ON_OFF_ROW("Enhanced camera (beta)", camera_slide),
    ON_OFF_ROW("Show hints", show_hints),
    {"Skip cutscenes (beta)", [](const Settings& s) { return std::string(s.cutscene_skip ? "Press Start" : "Off"); },
     [](Settings& s, int) { s.cutscene_skip = !s.cutscene_skip; }},
    {"Cutscene bars", [](const Settings& s) { return std::string(s.cutscene_bars ? "Shown" : "Hidden"); },
     [](Settings& s, int) { s.cutscene_bars = !s.cutscene_bars; }},
    ON_OFF_ROW("Skip logo movies", skip_intro),
    ON_OFF_ROW("Intro cutscene at New Game", intro_on_new_game),
    ON_OFF_ROW("Full-heal Wiggenweld", full_heal_potion),
    ON_OFF_ROW("Students in full at a distance", full_detail_students),
    ON_OFF_ROW("Land the broom from higher", broom_land_higher),
    ON_OFF_ROW("Fast book animations", fast_books),
    {"Lake reflections", [](const Settings& s) { return std::string(s.lake_clean ? "Off" : "As console"); },
     [](Settings& s, int) { s.lake_clean = !s.lake_clean; }},
};
#undef PERCENT_ROW
#undef ON_OFF_ROW

struct Page {
    const char* name;
    const Row* rows;
    int count;
};
#define PAGE(name, rows) {name, rows, int(std::size(rows))}
const Page kPages[] = {PAGE("Display", kDisplay),   PAGE("Graphics", kGraphics),       PAGE("Post-processing", kPost),
                       PAGE("Audio", kAudio),       PAGE("Controls", kControls),       PAGE("Accessibility", kAccess),
                       PAGE("Enhancements", kEnhance)};
#undef PAGE

const Page* PageAt(int p) { return p >= 0 && p < int(std::size(kPages)) ? &kPages[p] : nullptr; }
const Row* RowAt(int page, int row) {
    const Page* p = PageAt(page);
    return p && row >= 0 && row < p->count ? &p->rows[row] : nullptr;
}

Settings g_pending;
int g_pending_page = -1;

}
}

extern "C" int app_GameOptRows(int page) {
    if (page < 0) return int(std::size(app::kPages));
    const app::Page* p = app::PageAt(page);
    return p ? p->count : 0;
}

extern "C" const char* app_GameOptLabel(int page, int row) {
    if (page < 0) return app::PageAt(row) ? app::kPages[row].name : "";
    const app::Row* r = app::RowAt(page, row);
    return r ? r->label : "";
}

extern "C" const char* app_GameOptValue(int page, int row) {
    static thread_local std::string text;
    const app::Row* r = app::RowAt(page, row);
    if (!r) return "";
    std::lock_guard lock(app::UiLock());
    text = r->value(r->held && app::g_pending_page == page ? app::g_pending : app::Get());
    return text.c_str();
}

namespace app {
namespace {
std::vector<std::string> Choices(int page, int row, const Row& r, const Settings& start, int* cur) {
    auto has = [](const std::vector<std::string>& v, const std::string& x) {
        return std::find(v.begin(), v.end(), x) != v.end();
    };
    const std::string v0 = r.value(start);
    std::vector<std::string> seen{v0}, fwd, back;
    bool wraps = false;
    for (int dir : {1, -1}) {
        Settings s = start;
        for (int i = 0; i < 64; i++) {
            const std::string prev = r.value(s);
            r.step(s, dir);
            const std::string v = r.value(s);
            if (v == prev) break;
            if (has(seen, v)) {
                wraps = wraps || v == v0;
                break;
            }
            (dir > 0 ? fwd : back).push_back(v);
            seen.push_back(v);
        }
    }
    std::vector<std::string> list(back.rbegin(), back.rend());
    list.push_back(v0);
    list.insert(list.end(), fwd.begin(), fwd.end());
    *cur = int(back.size());
    if (wraps) {
        static std::unordered_map<int, std::string> first;
        auto [it, fresh] = first.emplace(page * 256 + row, list.front());
        auto at = std::find(list.begin(), list.end(), it->second);
        if (!fresh && at != list.end()) {
            const int shift = int(at - list.begin());
            std::rotate(list.begin(), at, list.end());
            *cur = (*cur - shift + int(list.size())) % int(list.size());
        }
    }
    return list;
}
Settings& Target(int page, const Row& r) {
    if (!r.held) return Get();
    if (g_pending_page != page) g_pending = Get(), g_pending_page = page;
    return g_pending;
}
thread_local std::vector<std::string> g_choices;
}
}

extern "C" void app_GameOptStep(int page, int row, int dir) {
    const app::Row* r = app::RowAt(page, row);
    if (!r) return;
    std::lock_guard lock(app::UiLock());
    app::Settings& s = app::Target(page, *r);
    const int d = dir < 0 ? -1 : 1;
    const std::string before = r->value(s);
    r->step(s, d);
    if (r->value(s) == before) {
        int cur = 0;
        const auto list = app::Choices(page, row, *r, s, &cur);
        if (list.size() > 2 && list.size() <= 16)
            for (int i = 0; i < 64 && r->value(s) != (d > 0 ? list.front() : list.back()); i++) r->step(s, -d);
    }
    if (!r->held) app::Changed(r->display);
}

extern "C" int app_GameOptChoices(int page, int row, int* current) {
    const app::Row* r = app::RowAt(page, row);
    int cur = 0;
    app::g_choices.clear();
    if (r) {
        std::lock_guard lock(app::UiLock());
        const app::Settings& s = r->held && app::g_pending_page == page ? app::g_pending : app::Get();
        app::g_choices = app::Choices(page, row, *r, s, &cur);
    }
    if (current) *current = cur;
    return int(app::g_choices.size());
}
extern "C" const char* app_GameOptChoice(int index) {
    return index >= 0 && size_t(index) < app::g_choices.size() ? app::g_choices[size_t(index)].c_str() : "";
}
extern "C" void app_GameOptPick(int page, int row, int index) {
    const app::Row* r = app::RowAt(page, row);
    if (!r || index < 0 || size_t(index) >= app::g_choices.size()) return;
    const std::string want = app::g_choices[size_t(index)];
    std::lock_guard lock(app::UiLock());
    app::Settings& live = app::Target(page, *r);
    for (int d : {1, -1}) {
        app::Settings s = live;
        for (int i = 0; i < 64 && r->value(s) != want; i++) {
            const std::string prev = r->value(s);
            r->step(s, d);
            if (r->value(s) == prev) break;
        }
        if (r->value(s) == want) {
            live = s;
            if (!r->held) app::Changed(r->display);
            return;
        }
    }
}

extern "C" void app_GameOptLeave(int page) {
    std::lock_guard lock(app::UiLock());
    if (app::g_pending_page != page) return;
    app::g_pending_page = -1;
    app::Settings& s = app::Get();
    const app::Settings& p = app::g_pending;
    if (s.aspect == p.aspect && s.width == p.width && s.height == p.height) return;
    s.aspect = p.aspect, s.width = p.width, s.height = p.height;
    app::Changed(true);
}
