#pragma once
#include <filesystem>
#include <vector>

#include "app/app.h"

namespace ui {

constexpr const char* kF10Top = "#7c0a02f4";
constexpr const char* kF10Bottom = "#300404f4";

inline std::vector<std::filesystem::path> F10BodyFonts() {
#ifdef _WIN32
    return {"C:\\Windows\\Fonts\\segoeui.ttf", "C:\\Windows\\Fonts\\tahoma.ttf", "C:\\Windows\\Fonts\\arial.ttf"};
#else
    return {"/usr/share/fonts/noto/NotoSans-Regular.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf",
            "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",
            "/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
            "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
            "/usr/share/fonts/google-noto/NotoSans-Regular.ttf"};
#endif
}

inline bool F10PromptsPad() { return !app::PromptsKbmNow(); }

inline void F10MarkExtra() {}

}
