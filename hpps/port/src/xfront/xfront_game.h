#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "app/app.h"
#include "prompts.h"
#include "hud_icons.h"
#include "xfront_wide.h"
#include "xgpu.h"

extern "C" void hpps_BookSlide(void);
extern "C" void hpps_PromptRefresh(void);
extern "C" volatile int64_t hpps_last_swap_qpc;
extern "C" void hpps_SetTitleInterval(uint32_t n);
extern "C" int hpps_HogCutsceneOn(void);

namespace xf {

constexpr bool kXfrontDefault = true;

constexpr uint32_t kAbsent = 0xFFFFF000u;

constexpr uint32_t kFnCreateDevice = 0x0019D860;
constexpr uint32_t kFnSwap = 0x0019E390;
constexpr uint32_t kFnSetGammaRamp = 0x00191E40;
constexpr uint32_t kFnGetDisplayMode = 0x00192270;
constexpr uint32_t kFnGetRasterStatus = kAbsent + 1;
constexpr uint32_t kFnBlockUntilVBlank = 0x00192090;
constexpr uint32_t kFnClear = 0x00194EC0;
constexpr uint32_t kFnCopyRects = 0x00192890;
constexpr uint32_t kFnDrawVertices = 0x00193EA0;
constexpr uint32_t kFnDrawIndexedVertices = 0x00193F40;
constexpr uint32_t kFnDrawVerticesUP = 0x00193D30;
constexpr uint32_t kFnDrawIndexedVerticesUP = kAbsent + 2;
constexpr uint32_t kFnBegin = 0x001941E0;
constexpr uint32_t kFnEnd = 0x00194220;
constexpr uint32_t kFnSetVertexData2f = 0x001941A0;
constexpr uint32_t kFnSetVertexData4f = kAbsent + 3;
constexpr uint32_t kFnMakeSpace = 0x00196040;
constexpr uint32_t kFnMakeRequestedSpace = 0x00195F00;
constexpr uint32_t kFnBeginStateBig = 0x00196050;
constexpr uint32_t kFnSetFence = 0x00195CD0;
constexpr uint32_t kFnInsertFence = 0x00192170;
constexpr uint32_t kFnKickOff = 0x00195BB0;
constexpr uint32_t kFnKickOffAndWait = 0x001960A0;
constexpr uint32_t kFnBlockOnTime = 0x00195D90;
constexpr uint32_t kFnBlockOnFence = 0x00192060;
constexpr uint32_t kFnBlockOnResource = 0x001960C0;
constexpr uint32_t kFnBlockOnResource2 = 0x00196140;
constexpr uint32_t kFnBlockUntilNotBusy = 0x00194CE0;
constexpr uint32_t kFnIsBusy = 0x00193490;
constexpr uint32_t kFnIsFencePending = 0x00195B90;
constexpr uint32_t kFnSetTileNoWait = 0x00193500;
constexpr uint32_t kFnInsertCallback = kAbsent + 4;
constexpr uint32_t kFnSetVsConstFast = kAbsent + 20;
constexpr uint32_t kFnSetTexture = 0x00193250;
constexpr uint32_t kFnSetRenderTarget = 0x00192340;
constexpr uint32_t kFnSetBumpEnv = kAbsent + 21;
constexpr uint32_t kFnSetVBlankCallback = 0x00192070;

constexpr uint32_t kDevicePtr = 0x001A13D8;
constexpr uint32_t kRenderState = 0x001A1140;
constexpr uint32_t kTextureState = 0x001A0F40;
constexpr uint32_t kStreams = 0x001A3898;
constexpr uint32_t kVsConstShadow = 0;
constexpr uint32_t kSegmentSize = 0x001A3B8C;
constexpr float kPixelCentre = 0.53125f;

enum : uint32_t {
    kPut = 0x000, kLimit = 0x004, kBaseVertex = 0x01C, kRingStart = 0x024, kRingEnd = 0x028, kTime = 0x02C,
    kGpuTimePtr = 0x030, kVsHandle = 0x794, kFvf = 0x798, kLightSlots = 0x7AC,
    kTransforms = 0xC60, kViewport = 0xEE0, kSsOffset = 0xEF8, kMaterial = 0xF00, kTextures = 0xF88,
    kPalettes = 0xF98, kRenderTarget = 0x1A04, kDepth = 0x1A08, kBackBuffer = 0x1A14, kFrontBuffer = 0x1A18,
    kTileTable = 0x1AC0,
    kVsRecord = 0,
    kPixelShaderPtr = 0x784,
    kUserDma = 0x1C20,
};
constexpr uint32_t kMsScaleX = 0x96C, kMsScaleY = 0x970;
constexpr uint32_t kWideAspectConst = 0;
constexpr bool kHasLights = true;
constexpr bool kHasPalettes = true;

inline uint32_t GameVblanksPerFrame(uint32_t title_interval) {
    const uint32_t limit = app::Get().fps_limit;
    if (limit == app::kFpsUnlocked) return 0;
    return title_interval > (limit == 30 ? 2u : 1u) ? title_interval : (limit == 30 ? 2u : 1u);
}
inline void GameTitleInterval(uint32_t n) { hpps_SetTitleInterval(n); }
inline bool GamePillarbox() { return app::LiveAspect() == app::AspectMode::Standard; }
inline bool GameShowFrame() { return true; }
inline void GameAfterSwap() {}
inline bool GameDraw(XgpuDraw& x) {
    hud_icons::NoteDraw(x);
    return wide::Draw(x);
}
inline void GameColorBlind(const app::Settings& set, float out[12]) {
    for (int i = 0; i < 12; i++) out[i] = 0;
    if (!set.colorblind || set.colorblind > 3 || !set.colorblind_strength) return;
    static const float kSim[3][9] = {
        {0.152286f, 1.052583f, -0.204868f, 0.114503f, 0.786281f, 0.099216f, -0.003882f, -0.048116f, 1.051998f},
        {0.367322f, 0.860646f, -0.227968f, 0.280085f, 0.672501f, 0.047413f, -0.011820f, 0.042940f, 0.968881f},
        {1.255528f, -0.076749f, -0.178779f, -0.078411f, 0.930809f, 0.147602f, 0.004733f, 0.691367f, 0.303900f}};
    static const float kErrRG[9] = {0, 0, 0, 0.7f, 1, 0, 0.7f, 0, 1};
    static const float kErrBY[9] = {1, 0, 0.7f, 0, 1, 0.7f, 0, 0, 0};
    const float* S = kSim[set.colorblind - 1];
    const float* E = set.colorblind == app::kCbTritanopia ? kErrBY : kErrRG;
    const float k = float(std::min(set.colorblind_strength, 100u)) / 100.0f;
    float d[9];
    for (int i = 0; i < 9; i++) d[i] = (i % 4 == 0 ? 1.0f : 0.0f) - S[i];
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) {
            float e = 0;
            for (int j = 0; j < 3; j++) e += E[r * 3 + j] * d[j * 3 + c];
            out[r * 4 + c] = (r == c ? 1.0f : 0.0f) + k * e;
        }
    out[3] = 1;
}
inline void GamePicture() {
    const app::Settings& set = app::Get();
    XgpuPost p{};
    p.sharpen = float(std::min(set.sharpen, 100u)) / 100.0f;
    p.brightness = (float(std::min(set.brightness, 100u)) - 50.0f) / 50.0f;
    p.contrast = (float(std::min(set.contrast, 100u)) - 50.0f) / 50.0f;
    p.smaa = set.smaa ? 1 : 0;
    p.fsr = set.fsr >= 1 && set.fsr <= 4 ? 1 : 0;
    p.fsr_sharpness = 2.0f * (1.0f - float(std::min(set.fsr_sharpness, 100u)) / 100.0f);
    GameColorBlind(set, p.colour);
    const bool clean = set.lake_clean;
    static float water_near = 150;
    static bool near_read;
    if (!near_read) {
        near_read = true;
        if (const char* e = std::getenv("RECOMP_WATER_REFLECT_NEAR")) water_near = float(std::atof(e));
    }
    const float wn = clean ? water_near : 0.0f;
    xf::rq::Run([p, wn, clean] {
        xgpu_post(&p);
        xgpu_refraction_reject(0);
#ifdef XGPU_HAS_WATER_KEEPS_SPRITES
        xgpu_water_keeps_sprites(0.0f);
#endif
#ifdef XGPU_HAS_WATER_REFLECT_NEAR
        xgpu_water_reflect_near(wn);
#else
        (void)wn;
#endif
#ifdef XGPU_HAS_WATER_NO_REFLECTION
        xgpu_water_no_reflection(clean ? 1 : 0);
#endif
#ifdef XGPU_HAS_WATER_CLEAN
        xgpu_water_clean(clean ? 2.0f : 0.0f);
#endif
        xgpu_reduce_partial_copies(1);
    });
}
namespace texture_hooks {
inline bool IsLoading(const void* tag) { return tag == &wide::loading::g_tag; }
inline const void* Match(const XgpuTexInfo* t) {
    if (const void* b = prompts::Match(t)) return b;
    if (const void* i = hud_icons::Match(t)) return i;
    return wide::loading::Match(t);
}
inline int Replace(const void* tag, const XgpuTexInfo*, XgpuTexImage* out) {
    return IsLoading(tag) || hud_icons::Is(tag) ? 0 : prompts::Replace(*static_cast<const prompts::Button*>(tag), out);
}
inline void Edit(const void* tag, const XgpuTexInfo* t, uint32_t face, uint32_t level, uint32_t w, uint32_t h,
                 void* pixels, uint32_t bytes) {
    if (IsLoading(tag)) wide::loading::Edit(tag, t, face, level, w, h, pixels, bytes);
    else if (hud_icons::Is(tag)) hud_icons::Edit(tag, w, h, pixels, bytes);
    else if (hud_icons::IsSprite(t->data)) hud_icons::Edit(&hud_icons::kSprite, w, h, pixels, bytes);
}
inline uint32_t Version(const void* tag) {
    if (IsLoading(tag) || hud_icons::Is(tag)) return 0;
    return prompts::Version(*static_cast<const prompts::Button*>(tag)) + (hud_icons::Rematch() << 20);
}
inline void Install() {
    static bool done;
    if (done) return;
    done = true;
    static const XgpuTexHooks hooks{Match, Replace, Edit, Version, hud_icons::Rematch};
    xf::rq::Run([] { xgpu_set_texture_hooks(&hooks); });
}
}

inline void GameBeforePresent(const XgpuSurface& f) {
    GamePicture();
    texture_hooks::Install();
    wide::Present(f);
}
inline void GameBeforeSwap() {
    hpps_PromptRefresh();
    hpps_BookSlide();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    hpps_last_swap_qpc = now.QuadPart;
}

}
