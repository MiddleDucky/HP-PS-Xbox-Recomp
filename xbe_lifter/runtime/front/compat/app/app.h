#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>

namespace app {

enum class AspectMode : uint32_t { Standard, Wide, Stretch };
constexpr uint32_t kFpsUnlocked = 1000;

struct Settings {
    bool vsync = true;
    uint32_t fps_limit = 0;
    bool start_menu = false;
    uint32_t internal_height = 0;
    uint32_t render_percent = 100;
    uint32_t render_max_height = 0;
    uint32_t aniso = 0;
    uint32_t msaa = 0;
};

Settings& Get();
AspectMode BootAspect();
void* Window();
std::filesystem::path ExeDir();
inline void OpenStartMenu() {}
inline bool StartMenuOpen() { return false; }
inline uint32_t RenderLines(const Settings& s, uint32_t wh) {
    if (s.internal_height) return s.internal_height;
    uint32_t lines = uint32_t(uint64_t(wh) * (s.render_percent ? s.render_percent : 1) / 100);
    if (s.render_max_height) lines = lines < s.render_max_height ? lines : s.render_max_height;
    return lines;
}
inline std::atomic<bool> g_fast_forward{false};
inline std::atomic<float> g_interp_fps{0.0f};
inline std::atomic<bool> g_ff_hidden{false};

}
