#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace app {

enum class DisplayMode : uint32_t { Windowed, Borderless, Fullscreen };
enum class AspectMode : uint32_t { Standard, Wide, Stretch };
constexpr uint32_t kFpsUnlocked = 1000;
enum ColorBlind : uint32_t { kCbOff, kCbProtanopia, kCbDeuteranopia, kCbTritanopia };

constexpr uint32_t kPadInputs = 16;
inline const char* const kPadInputNames[kPadInputs] = {"A",    "B",     "X",     "Y",     "Black", "White",
                                                       "LT",   "RT",    "Up",    "Down",  "Left",  "Right",
                                                       "Start", "Back", "LThumb", "RThumb"};
inline const char* const kPadSlotNames[kPadInputs + 1] = {"A",    "B",     "X",    "Y",      "Black",  "White",
                                                          "LT",   "RT",    "Up",   "Down",   "Left",   "Right",
                                                          "Start", "Back", "LThumb", "RThumb", "None"};
constexpr uint32_t kKeyBinds = kPadInputs + 9;
constexpr uint32_t kKeySneak = kPadInputs + 8;
inline const char* const kKeyBindNames[kKeyBinds] = {
    "A", "B", "X", "Y", "Black", "White", "LT", "RT", "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Start",
    "Back", "Left stick click", "Right stick click", "Move forward", "Move back", "Move left", "Move right",
    "Camera up", "Camera down", "Camera left", "Camera right", "Sneak (toggle)"};
#define kDefaultKeys                                                                                          \
    0x20, 'E', 0x01, 0x02, 'R', 'Q', 0x10, 0x11, '1', '2', '3', '4', 0x1B, 0x09, 'C', 0x04, 'W', 'S', 'A', 'D', \
        0x26, 0x28, 0x25, 0x27, 0x14

struct Settings {
    DisplayMode display_mode = DisplayMode::Windowed;
    uint32_t width = 1920, height = 1080;
    AspectMode aspect = AspectMode::Standard;
    bool vsync = true;
    uint32_t fps_limit = 0;
    bool show_launcher = true;
    bool start_menu = false;
    uint32_t internal_height = 0;
    uint32_t render_percent = 100;
    uint32_t render_max_height = 0;
    uint32_t aniso = 0;
    uint32_t msaa = 0;
    bool smaa = false;
    uint32_t fsr = 0;
    uint32_t fsr_sharpness = 90;
    bool async_shaders = true;
    uint32_t brightness = 50;
    uint32_t contrast = 50;
    uint32_t fov = 80;
    bool fps_counter = false;
    uint32_t sharpen = 0;
    uint32_t colorblind = 0;
    uint32_t colorblind_strength = 100;
    uint32_t speakers = 2;
    uint32_t language = 0;
    bool skip_intro = false;
    bool intro_on_new_game = true;
    bool cutscene_skip = true;
    bool cutscene_bars = true;
    bool bean_names = true;
    bool free_look = true;
    bool wide_menus = true;
    bool camera_slide = true;
    bool camera_auto_center = true;
    bool show_hints = true;
    bool texture_pack = true;
    bool texture_dump = false;
    bool jump_button = false;
    bool pause_hover_sound = false;
    bool menu_mouse = true;
    bool walk_sprint = false;
    bool full_heal_potion = true;
    bool full_detail_students = true;
    bool broom_land_higher = true;
    bool fast_books = true;
    bool lake_clean = true;
    bool empty_chests = true;
    bool stop_run_at_idle = true;
    bool mirror_idle = true;
    bool antidote_red = true;
    bool respawn_fix = true;
    bool health_bar_empty = true;
    bool calm_crowd = true;
    bool card_prefects = true;
    bool ground_pupil = true;
    bool night_post_pupils = true;
    bool idle_pupils = true;
    bool house_cup_robes = true;
    bool volume_zero = true;
    bool a_label_centred = true;
    bool debug_logs = false;
    bool controller = true;
    bool kbm = true;
    uint32_t pad_icons = 0;
    uint32_t button_prompts = 0;
    uint32_t mouse_sensitivity = 50;
    bool mouse_invert_y = false;
    uint32_t deadzone_left = 10, deadzone_right = 10;
    uint32_t sensitivity_left = 100, sensitivity_right = 100;
    uint32_t stick_camera_speed = 250;
    bool invert_x = false, invert_y = false;
    bool vibration = true;
    uint32_t vibration_strength = 100;
    uint32_t pad_map[kPadInputs] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    uint32_t pad_map2[kPadInputs] = {16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16};
    uint32_t pad_map3[kPadInputs] = {16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16};
    uint32_t move_mode = 2;
    uint32_t pace_sneak = 44, pace_walk = 54;
    uint32_t sneak_pad = kPadInputs;
    uint32_t keys[kKeyBinds] = {kDefaultKeys};
};

Settings& Get();
void Save();
void Poll();
void ApplyDisplay();
bool MenuMouseOn();
void* Window();
float RenderScale(uint32_t guest_height);
constexpr float kFsrDivisor[5] = {1.0f, 1.3f, 1.5f, 1.7f, 2.0f};
inline uint32_t RenderLines(const Settings& s, uint32_t wh) {
    if (s.fsr >= 1 && s.fsr <= 4) return uint32_t(float(wh) / kFsrDivisor[s.fsr] + 0.5f);
    if (s.internal_height) return s.internal_height;
    uint32_t lines = uint32_t(uint64_t(wh) * (s.render_percent ? s.render_percent : 1) / 100);
    if (s.render_max_height) lines = lines < s.render_max_height ? lines : s.render_max_height;
    return lines;
}
float Aspect();
AspectMode BootAspect();
AspectMode LiveAspect();
void SetBootAspect(AspectMode a);
inline float Narrow() { return 4.0f / 3.0f / Aspect(); }
inline bool Widescreen() { return Aspect() > 1.34f; }
std::filesystem::path ExeDir();
std::recursive_mutex& UiLock();

enum MoveMode : uint32_t { kMoveSneak, kMoveWalk, kMoveRun, kMoveModes };
inline const char* const kMoveModeNames[kMoveModes] = {"Sneak", "Walk", "Run"};
extern std::atomic<unsigned long long> g_pace_note;

const char* KeyName(uint32_t vk);
int KeyFromName(const char* name);
void InputMessage(void* hwnd, unsigned msg, uintptr_t wp, intptr_t lp);
void InputFrame();
void StartKeyCapture(int binding);
int KeyCaptureBinding();
bool TakeCapturedKey(uint32_t* vk);
void CancelKeyCapture();
bool SneakOn();
bool PromptsKbmNow();

bool MenuOpen();
bool PanelOpen();
void ToggleMenu();
void OpenStartMenu();
bool StartMenuOpen();
void InitUi();
void DrawUi();
extern bool (*g_imgui_panel)(bool start);

void Changed(bool display = false);
std::pair<uint32_t, uint32_t> ScreenMax();
bool Shaped(uint32_t w, uint32_t h, AspectMode a);
std::vector<std::pair<uint32_t, uint32_t>> ModesFor(AspectMode a);
struct InternalChoice {
    uint32_t lines;
    std::string name;
};
std::vector<InternalChoice> InternalChoices(uint32_t screen_h, uint32_t cur);

inline std::atomic<float> g_fps{0};
struct Perf {
    std::atomic<float> frame_ms{0}, gpu_ms{0}, gpu_pct{-1}, cpu_pct{-1}, cpu_cores{0}, ram_mb{0}, vram_mb{-1},
        vram_budget_mb{0};
};
inline Perf g_perf;
inline std::atomic<float> g_skip_hold{0};
inline std::atomic<uint64_t> g_skip_offer{0};
inline std::atomic<bool> g_skipping{false};
inline std::atomic<bool> g_skip_black{false};
inline std::atomic<bool> g_skip_hush{false};

}
