#include <cstdint>

extern "C" {
volatile int64_t hpps_last_swap_qpc = 0;
}

#include <cstdio>
#include "app/app.h"
namespace {
uint32_t g_interval = 1;
}
extern "C" void hpps_RequestCapture(void) {
    std::fprintf(stderr, "[TRAINER] capture asked for: use F12 (xgpu's capture) on this build\n");
}
extern "C" int hpps_Widescreen(void) { return app::LiveAspect() == app::AspectMode::Wide; }
extern "C" void hpps_SetTitleInterval(uint32_t n) { g_interval = n ? n : 1; }
extern "C" double hpps_TitleFrameSeconds(void) {
    if (app::Get().fps_limit == 0) return 0.0;
    return g_interval * 1001.0 / 60000.0;
}
extern "C" void xbe_report_threads(FILE* f);
extern "C" void hpps_StackDumpTo(const char* path) {
    if (FILE* f = std::fopen(path, "w")) {
        xbe_report_threads(f);
        std::fclose(f);
    }
}

#include "edition.h"
extern "C" const char* front_game_title(void) { return HPPS_GAME_TITLE " (Xbox Recomp)"; }
