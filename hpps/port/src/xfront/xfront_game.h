#pragma once
#include <algorithm>
#include <chrono>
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

struct D3dName { uint32_t addr; const char* name; };
constexpr D3dName kD3dNames[] = {
    {0x0019D860, "Direct3D_CreateDevice"},
    {0x001960C0, "D3D_BlockOnResource"},
    {0x00196140, "D3D_BlockOnResource (variant)"},
    {0x00194CE0, "D3DResource_BlockUntilNotBusy"},
    {0x00193490, "D3DDevice_IsBusy"},
    {0x00195D90, "D3D_BlockOnTime"},
    {0x00195CD0, "D3D_SetFence"},
    {0x001960A0, "D3D_KickOffAndWaitForIdle"},
    {0x00195BB0, "CDevice_KickOff"},
    {0x00196040, "D3DDevice_MakeSpace"},
    {0x00195F00, "D3D_MakeRequestedSpace"},
    {0x00196050, "D3DDevice_BeginStateBig"},
    {0x00192090, "D3DDevice_BlockUntilVerticalBlank"},
    {0x00192170, "D3DDevice_InsertFence"},
    {0x00195B90, "D3DDevice_IsFencePending"},
    {0x00192060, "D3DDevice_BlockOnFence"},
    {0x00191E40, "D3DDevice_SetGammaRamp"},
    {0x00192070, "D3DDevice_SetVerticalBlankCallback"},
    {0x001920C0, "D3DDevice_SetFlickerFilter"},
    {0x00192110, "D3DDevice_SetSoftDisplayFilter"},
    {0x00193500, "D3D_SetTileNoWait"},
    {0x00192270, "D3DDevice_GetDisplayMode"},
    {0x00192340, "D3DDevice_SetRenderTarget"},
    {0x001925C0, "D3DDevice_GetBackBuffer2"},
    {0x00192BC0, "D3DDevice_GetRenderTarget2"},
    {0x00192BE0, "D3DDevice_GetDepthStencilSurface2"},
    {0x0019E390, "D3DDevice_Swap"},
    {0x00194EC0, "D3DDevice_Clear"},
    {0x00192890, "D3DDevice_CopyRects"},
    {0x00192C00, "D3DDevice_SetViewport"},
    {0x001935E0, "D3DDevice_SetScissors"},
    {0x001938E0, "D3DDevice_SetScreenSpaceOffset"},
    {0x00190750, "D3DDevice_SetRenderState_Simple (fastcall)"},
    {0x00190780, "D3DDevice_SetRenderStateNotInline"},
    {0x00190D60, "D3DDevice_SetRenderState_ZBias"},
    {0x00190FC0, "D3DDevice_SetTextureState_TexCoordIndex"},
    {0x001910D0, "D3DDevice_SetTextureState_BumpEnv"},
    {0x00191140, "D3DDevice_SetTextureState_BorderColor"},
    {0x00191180, "D3DDevice_SetTextureState_ColorKeyColor"},
    {0x001911C0, "D3DDevice_SetTextureStageStateNotInline"},
    {0x00191ED0, "D3DDevice_SetTransform"},
    {0x00192020, "D3DDevice_SetMaterial"},
    {0x00193250, "D3DDevice_SetTexture"},
    {0x00193400, "D3DDevice_SetPalette"},
    {0x001944D0, "D3DDevice_SetStreamSource"},
    {0x001948B0, "D3DDevice_SetVertexShader"},
    {0x00194560, "D3DDevice_LoadVertexShader"},
    {0x001945C0, "D3DDevice_SelectVertexShader"},
    {0x00194660, "D3DDevice_SetShaderConstantMode"},
    {0x001952B0, "D3DDevice_CreatePixelShader"},
    {0x00195300, "D3DDevice_SetPixelShader"},
    {0x00195500, "D3DDevice_SetPixelShaderConstant"},
    {0x00193EA0, "D3DDevice_DrawVertices"},
    {0x00193F40, "D3DDevice_DrawIndexedVertices"},
    {0x00193D30, "D3DDevice_DrawVerticesUP"},
    {0x001941E0, "D3DDevice_Begin"},
    {0x00194220, "D3DDevice_End"},
    {0x001941A0, "D3DDevice_SetVertexData2f"},
    {0x00190720, "D3DDevice_SetRenderState_PSTextureModes"},
    {0x00190F70, "D3DDevice_SetRenderState_VertexBlend"},
    {0x00190AD0, "D3DDevice_SetRenderState_FogColor"},
    {0x00190E40, "D3DDevice_SetRenderState_FillMode"},
    {0x00190E90, "D3DDevice_SetRenderState_BackFillMode"},
    {0x00190EF0, "D3DDevice_SetRenderState_TwoSidedLighting"},
    {0x00190BD0, "D3DDevice_SetRenderState_NormalizeNormals"},
    {0x001919A0, "D3DDevice_SetRenderState_ZEnable"},
    {0x00191A30, "D3DDevice_SetRenderState_StencilEnable"},
    {0x00191AC0, "D3DDevice_SetRenderState_StencilFail"},
    {0x00190B90, "D3DDevice_SetRenderState_FrontFace"},
    {0x00190B20, "D3DDevice_SetRenderState_CullMode"},
    {0x00190C10, "D3DDevice_SetRenderState_TextureFactor"},
    {0x00190DE0, "D3DDevice_SetRenderState_LogicOp"},
    {0x00190A50, "D3DDevice_SetRenderState_EdgeAntiAlias"},
    {0x00191D00, "D3DDevice_SetRenderState_MultiSampleAntiAlias"},
    {0x00191D80, "D3DDevice_SetRenderState_MultiSampleMask"},
    {0x00191CD0, "D3DDevice_SetRenderState_MultiSampleRenderTargetMode"},
    {0x00191CA0, "D3DDevice_SetRenderState_MultiSampleMode"},
    {0x00190A90, "D3DDevice_SetRenderState_ShadowFunc"},
    {0x00190C70, "D3DDevice_SetRenderState_LineWidth"},
    {0x00191DD0, "D3DDevice_SetRenderState_SampleAlpha"},
    {0x00190CE0, "D3DDevice_SetRenderState_Dxt1NoiseEnable"},
    {0x00191B30, "D3DDevice_SetRenderState_YuvEnable"},
    {0x00191B60, "D3DDevice_SetRenderState_OcclusionCullEnable"},
    {0x00191BD0, "D3DDevice_SetRenderState_StencilCullEnable"},
    {0x00191C40, "D3DDevice_SetRenderState_RopZCmpAlwaysRead"},
    {0x00191C60, "D3DDevice_SetRenderState_RopZRead"},
    {0x00191C80, "D3DDevice_SetRenderState_DoNotCullUncompressed"},
    {0x00198370, "Lock2DSurface"},
    {0x00192E30, "D3DDevice_SetLight"},
    {0x001930F0, "D3DDevice_LightEnable"},
};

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

extern "C" int app_SkipFast(void);
inline uint32_t GameVblanksPerFrame(uint32_t title_interval) {
    const uint32_t limit = app::Get().fps_limit;
    if (limit == app::kFpsUnlocked || app_SkipFast()) return 0;
    return title_interval > (limit == 30 ? 2u : 1u) ? title_interval : (limit == 30 ? 2u : 1u);
}
inline void GameTitleInterval(uint32_t n) { hpps_SetTitleInterval(n); }
extern "C" int hpps_OnLoadScreenThread(void);
inline bool GamePaceAtFence() { return hpps_OnLoadScreenThread() != 0; }
inline bool GamePillarbox() { return app::LiveAspect() == app::AspectMode::Standard; }
inline bool GameShowFrame() {
    if (!app_SkipFast()) return true;
    static std::chrono::steady_clock::time_point last;
    const auto now = std::chrono::steady_clock::now();
    if (now - last < std::chrono::milliseconds(50)) return false;
    last = now;
    return true;
}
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

namespace texture_pack {
inline void Apply() {
    static int last = -1;
    const app::Settings& s = app::Get();
    const int now = (s.texture_pack ? 1 : 0) | (s.texture_dump ? 2 : 0);
    if (now == last) return;
    last = now;
    auto utf8 = [](const std::filesystem::path& p) {
        const auto u = p.u8string();
        return std::string(reinterpret_cast<const char*>(u.c_str()), u.size());
    };
    std::filesystem::path top = app::ExeDir();
    if (top.filename() == "bin") top = top.parent_path();
    const std::string load = utf8(top / "textures" / "HPPS");
    const std::string dump = utf8(top / "textures" / "dump" / "HPPS");
    xgpu_texture_pack(load.c_str(), dump.c_str(), now & 1, (now >> 1) & 1);
}
}

inline void GameBeforePresent(const XgpuSurface& f) {
    GamePicture();
    texture_hooks::Install();
    texture_pack::Apply();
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
