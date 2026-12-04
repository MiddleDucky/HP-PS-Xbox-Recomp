#pragma once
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
};

Settings& Get();
AspectMode BootAspect();
void* Window();
std::filesystem::path ExeDir();
inline void OpenStartMenu() {}
inline bool StartMenuOpen() { return false; }

}
