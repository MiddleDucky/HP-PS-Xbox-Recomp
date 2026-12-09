#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "app/app.h"
#include "render_queue.h"
#include "vk_host.h"
#include "xfront_game.h"
#include "xgpu.h"
#include "pcrec.h"

#if !defined(_WIN32) || defined(XBE_LIFTER)
extern "C" void xgpu_set_vsync(int on) __attribute__((weak));
extern "C" void xgpu_set_scale(float scale) __attribute__((weak));
extern "C" void xgpu_set_scale_xy(float scale_x, float scale_y) __attribute__((weak));
extern "C" void xgpu_set_aniso(uint32_t aniso) __attribute__((weak));
extern "C" void xgpu_set_msaa(uint32_t samples) __attribute__((weak));
extern "C" int xk_frame_report(char* out, size_t n, int report) __attribute__((weak));
#endif

extern "C" {
#include "video/video_player.h"

typedef void (*recomp_func_t)(void);
recomp_func_t recomp_lookup(uint32_t xbox_va);
extern ptrdiff_t g_xbox_mem_offset;
extern __thread uint32_t g_eax, g_ecx, g_edx, g_esp;
uint32_t xbox_Nv2aVblankCount(void);
double xbox_VblankHz(void);
void xbox_SetVblankHz(double hz);
void xbox_FramebufferWindowSetPresenter(int (*fn)(void*, const XboxPresentInfo*));
}

namespace {

inline void* Host(uint32_t va) { return reinterpret_cast<void*>(uintptr_t(va) + g_xbox_mem_offset); }
inline uint32_t R32(uint32_t va) { return *static_cast<volatile uint32_t*>(Host(va)); }
inline void W32(uint32_t va, uint32_t v) { *static_cast<volatile uint32_t*>(Host(va)) = v; }
inline float RF(uint32_t va) { uint32_t u = R32(va); float f; std::memcpy(&f, &u, 4); return f; }
inline uint32_t Arg(int i) { return R32(g_esp + 4 + 4 * uint32_t(i)); }
inline float ArgF(int i) { uint32_t u = Arg(i); float f; std::memcpy(&f, &u, 4); return f; }

inline uint32_t Virt(uint32_t data) { return data ? (data | 0x80000000u) : 0; }

using namespace xf;

inline uint32_t Dev() { return R32(kDevicePtr); }
inline uint32_t D(uint32_t off) { return R32(Dev() + off); }

int g_active = -1;
bool g_ready = false;
uint32_t g_guest_w = 640, g_guest_h = 480, g_interval = 1, g_mode_flags = 0, g_mode_format = 0;
uint32_t g_swaps = 0, g_last_vblank = 0;
uint32_t g_title_interval = 1;
DWORD g_last_swap_ms = 0;
uint32_t g_swap_rt = 0, g_swap_zs = 0, g_swap_tex0 = 0;
bool g_swap_open = false;
struct Counts { uint32_t draws, skipped, clears, copies, presents, makespace; } g_n{};
struct Cpu { int64_t ours, draw, present; } g_cpu{};
inline int64_t Ticks() { LARGE_INTEGER c; QueryPerformanceCounter(&c); return c.QuadPart; }
DWORD g_report_ms = 0;
struct Pacing {
    int64_t ret;
    uint32_t frames, slow, late, over50;
    int64_t game, wait, present;
    int64_t worst, w_game, w_wait, w_present;
    uint32_t w_vblanks;
} g_pace{};

bool Active() {
    if (g_active < 0) {
        const char* r = std::getenv("RECOMP_RENDERER");
        g_active = r && !_stricmp(r, "vulkan") ? 1 : r && !_stricmp(r, "d3d12") ? 0 : kXfrontDefault;
        std::fprintf(stderr, g_active ? "[XF] our own D3D8 front end on xgpu (RECOMP_RENDERER=d3d12 for D3D12)\n"
                                      : "[XF] TGP's D3D12 renderer (RECOMP_RENDERER=vulkan for our own front end on xgpu)\n");
    }
    return g_active != 0;
}

extern "C" uint32_t xbox_HeapAlloc(uint32_t size, uint32_t alignment);
extern "C" void xbox_SetVblankHook(void (*fn)(void));

void CallGuest(uint32_t va, std::initializer_list<uint32_t> args) {
    recomp_func_t fn = recomp_lookup(va);
    if (!fn) return;
    const uint32_t saved = g_esp;
    std::vector<uint32_t> a(args);
    for (auto it = a.rbegin(); it != a.rend(); ++it) g_esp -= 4, W32(g_esp, *it);
    g_esp -= 4, W32(g_esp, 0);
    fn();
    g_esp = saved;
}

uint32_t g_vblank_cb = 0, g_vblank_data = 0;
void VblankHook() {
    const uint32_t cb = g_vblank_cb;
    if (!cb || !g_vblank_data) return;
    static bool first = true;
    if (first) {
        first = false;
        std::fprintf(stderr, "[XF] the title's vblank callback %08X runs on the runtime's vblank\n", cb);
    }
    W32(g_vblank_data + 0, xbox_Nv2aVblankCount());
    W32(g_vblank_data + 4, g_swaps);
    W32(g_vblank_data + 8, 0);
    CallGuest(cb, {g_vblank_data});
}

void GpuCaughtUp() {
    uint32_t d = Dev();
    if (!d) return;
    if (uint32_t p = R32(d + kGpuTimePtr)) W32(p, R32(d + kTime));
    if (uint32_t user = R32(d + kUserDma)) W32(user + 0x44, R32(d + kPut) & 0x0FFFFFFFu);
}

void SizeOf(uint32_t hdr, uint32_t& w, uint32_t& h) {
    uint32_t format = R32(hdr + 12), size = R32(hdr + 16);
    if (size) {
        w = (size & 0xFFF) + 1;
        h = ((size >> 12) & 0xFFF) + 1;
    } else {
        w = 1u << ((format >> 20) & 0xF);
        h = 1u << ((format >> 24) & 0xF);
    }
}

XgpuSurface SurfaceOf(uint32_t hdr) {
    if (!hdr) return {};
    uint32_t va = Virt(R32(hdr + 4));
    if (!va) return {};
    XgpuSurface s{};
    s.data = va;
    SizeOf(hdr, s.width, s.height);
    s.host = Host(va);
    return s;
}

float DepthScale(uint32_t zs_hdr) {
    if (!zs_hdr) return 16777215.0f;
    switch ((R32(zs_hdr + 12) >> 8) & 0xFF) {
        case 0x2C: case 0x30: case 0x2D: case 0x31: return 65535.0f;
        default: return 16777215.0f;
    }
}

void MsScale(float& x, float& y) {
    x = y = 1.0f;
    if (!kMsScaleX || !Dev()) return;
    if (R32(Dev() + kRenderTarget) != R32(Dev() + kBackBuffer)) return;
    x = RF(Dev() + kMsScaleX), y = RF(Dev() + kMsScaleY);
    if (!(x >= 1.0f && x <= 4.0f)) x = 1.0f;
    if (!(y >= 1.0f && y <= 4.0f)) y = 1.0f;
}

XgpuViewport ViewportOf() {
    uint32_t d = Dev();
    float mx, my;
    MsScale(mx, my);
    auto sc = [](uint32_t v, float k) { return uint32_t(std::lround(double(v) * k)); };
    return {sc(R32(d + kViewport), mx), sc(R32(d + kViewport + 4), my), sc(R32(d + kViewport + 8), mx),
            sc(R32(d + kViewport + 12), my), RF(d + kViewport + 16), RF(d + kViewport + 20)};
}

thread_local uint32_t t_deep_fn = 0;
#include "xfront_deep.h"

XgpuDraw g_draw;

void ProbeProgram(uint32_t handle, uint32_t ps) {
    static uint32_t seen[96], nseen;
    for (uint32_t i = 0; i < nseen; i++)
        if (seen[i] == handle) goto pixel;
    if (nseen < 96) {
        seen[nseen++] = handle;
        const uint32_t r = handle - 1;
        std::fprintf(stderr, "[XPROG] vs %08X: +0 %u flags %X +8 %u +C %u +10 %X\n", handle, R32(r), R32(r + 4), R32(r + 8),
                     R32(r + 0xC), R32(r + 0x10));
        for (uint32_t a = 0; a < 16; a++) {
            const uint32_t e = r + 0x10 + a * 16;
            if (R32(e + 0xC) != 2)
                std::fprintf(stderr, "[XPROG]   v%u: stream %u offset %u format %X\n", a, R32(e + 4), R32(e + 8), R32(e + 0xC));
        }
        const uint32_t n = std::min<uint32_t>(R32(r + 0xC), 4 * 136);
        for (uint32_t i = 0; i + 3 < n; i += 4)
            std::fprintf(stderr, "[XPROG]   %3u: %08X %08X %08X %08X\n", i / 4, R32(r + 0x114 + i * 4), R32(r + 0x118 + i * 4),
                         R32(r + 0x11C + i * 4), R32(r + 0x120 + i * 4));
    }
pixel:
    static uint32_t pseen[96], npseen;
    if (!ps) return;
    for (uint32_t i = 0; i < npseen; i++)
        if (pseen[i] == ps) return;
    if (npseen < 96) {
        pseen[npseen++] = ps;
        const uint32_t def = R32(ps + 8);
        std::fprintf(stderr, "[XPROG] ps %08X: def %08X combiners %u\n", ps, def, R32(def + 53 * 4));
        for (uint32_t i = 0; i < 57; i += 4)
            std::fprintf(stderr, "[XPROG]   ps[%2u]: %08X %08X %08X %08X\n", i, R32(def + i * 4), R32(def + i * 4 + 4),
                         R32(def + i * 4 + 8), R32(def + i * 4 + 12));
    }
}

uint32_t g_bumpenv[4][6] = {};

void FillState(XgpuDraw& x) {
    std::memset(&x, 0, sizeof(x));
    const uint32_t d = Dev();
    const uint32_t zs = R32(d + kDepth);
    x.rt = SurfaceOf(R32(d + kRenderTarget));
    x.zs = SurfaceOf(zs);
    x.vp = ViewportOf();
    MsScale(x.pos_scale[0], x.pos_scale[1]);
    std::memcpy(x.rs, Host(kRenderState), sizeof(x.rs));
    const uint32_t vs = R32(d + kVsHandle);
    x.vertex_shader = (vs & 1) ? vs : R32(d + kFvf);
    if (vs & 1) ProbeProgram(vs, kPixelShaderPtr ? R32(d + kPixelShaderPtr) : 0);
    x.pixel_program = kPixelShaderPtr && R32(d + kPixelShaderPtr) ? 1 : 0;
    for (uint32_t s = 0; s < 4; s++) {
        XgpuStage& st = x.stages[s];
        std::memcpy(st.tss, Host(kTextureState + s * 32 * 4), sizeof(st.tss));
        if (kFnSetBumpEnv != kAbsent && (kFnSetBumpEnv & ~0xFFFu) != kAbsent)
            std::memcpy(st.tss + 22, g_bumpenv[s], sizeof(g_bumpenv[s]));
        std::memcpy(st.matrix, Host(d + kTransforms + (2 + s) * 64), 64);
        if (uint32_t t = R32(d + kTextures + s * 4)) {
            uint32_t va = Virt(R32(t + 4));
            st.tex = {va, va ? Host(va) : nullptr, R32(t + 12), R32(t + 16), nullptr};
            if (uint32_t p = kHasPalettes ? R32(d + kPalettes + s * 4) : 0)
                if (uint32_t pva = Virt(R32(p + 4))) st.tex.palette = static_cast<const uint32_t*>(Host(pva));
        }
    }
    std::memcpy(x.view, Host(d + kTransforms + 0 * 64), 64);
    std::memcpy(x.proj, Host(d + kTransforms + 1 * 64), 64);
    std::memcpy(x.world, Host(d + kTransforms + 6 * 64), 64);
    std::memcpy(x.material, Host(d + kMaterial), sizeof(x.material));
    for (uint32_t k = 0; kHasLights && k < 8; k++) {
        const uint32_t e = R32(d + kLightSlots + k * 4);
        if (!e) continue;
        std::memcpy(x.lights[k], Host(e), sizeof(x.lights[k]));
        x.light_enable |= 1u << k;
    }
    x.zscale = DepthScale(zs);
    x.ss_offset[0] = RF(d + kSsOffset) - kPixelCentre;
    x.ss_offset[1] = RF(d + kSsOffset + 4) - kPixelCentre;
}

XgpuProgram g_program;
uint32_t g_code[136 * 4];

void BuildProgram(XgpuDraw& x) {
    const uint32_t rec = kVsRecord ? R32(Dev() + kVsRecord) : 0;
    XgpuProgram& pr = g_program;
    std::memset(&pr, 0, sizeof(pr));
    pr.ninsn = 0;
    if (!rec || !kVsConstShadow) return;
    const uint32_t want = std::min<uint32_t>(R32(rec + 8), 136), words = R32(rec + 0xC);
    uint32_t at = rec + 0x114, left = words, n = 0;
    while (left > 1 && n < want * 4) {
        const uint32_t hdr = R32(at), cnt = hdr >> 18 & 0x7FF;
        at += 4, left--;
        for (uint32_t i = 0; i < cnt && i < left && n < want * 4; i++) g_code[n++] = R32(at + i * 4);
        at += cnt * 4, left = left > cnt ? left - cnt : 0;
    }
    pr.ninsn = n / 4;
    pr.code = g_code;
    {
        float* c = static_cast<float*>(Host(kVsConstShadow));
        const float w = float(x.vp.w ? x.vp.w : x.rt.width), h = float(x.vp.h ? x.vp.h : x.rt.height);
        const float zr = (x.vp.max_z - x.vp.min_z) * x.zscale;
        c[58 * 4 + 0] = w * 0.5f, c[58 * 4 + 1] = -h * 0.5f, c[58 * 4 + 2] = zr, c[58 * 4 + 3] = 0;
        c[59 * 4 + 0] = float(x.vp.x) + w * 0.5f, c[59 * 4 + 1] = float(x.vp.y) + h * 0.5f,
        c[59 * 4 + 2] = x.vp.min_z * x.zscale, c[59 * 4 + 3] = 0;
    }
    pr.consts = static_cast<const float*>(Host(kVsConstShadow));
    for (uint32_t a = 0; a < 16; a++) {
        const uint32_t e = rec + 0x10 + a * 16, fmt = R32(e + 0xC);
        if (fmt == 2) continue;
        const uint32_t stream = R32(e + 4), off = R32(e + 8);
        const uint8_t* base = nullptr;
        uint32_t stride = 0;
        if (stream == 0 && x.vertices) {
            base = x.vertices, stride = x.stride;
        } else if (const uint32_t vb = R32(kStreams + stream * 12 + 8)) {
            if (const uint32_t va = Virt(R32(vb + 4))) base = static_cast<const uint8_t*>(Host(va));
            stride = R32(kStreams + stream * 12);
        }
        if (!base) continue;
        pr.attr[a] = {base + off, stride, fmt};
    }
    x.program = &pr;
}

std::unordered_map<uint32_t, uint64_t> g_res_ticket;
std::unordered_map<uint32_t, uint64_t> g_fence_ticket;
std::mutex g_track_m;

inline void Used(uint32_t hdr, uint64_t t) {
    if (!hdr || !t) return;
    std::lock_guard<std::mutex> l(g_track_m);
    g_res_ticket[hdr] = t;
}
void UsedByDraw(uint64_t t, bool all_streams) {
    if (!t) return;
    const uint32_t d = Dev();
    Used(R32(d + kRenderTarget), t);
    Used(R32(d + kDepth), t);
    for (uint32_t s = 0; s < 4; s++) {
        Used(R32(d + kTextures + s * 4), t);
        if (kHasPalettes) Used(R32(d + kPalettes + s * 4), t);
    }
    for (uint32_t i = 0; i < (all_streams ? 16u : 1u); i++) Used(R32(kStreams + i * 12 + 8), t);
}
void WaitResource(uint32_t hdr) {
    uint64_t t;
    {
        std::lock_guard<std::mutex> l(g_track_m);
        auto it = g_res_ticket.find(hdr);
        if (it == g_res_ticket.end()) return;
        t = it->second;
    }
    xf::rq::Wait(t, xf::rq::kWaitResource);
    std::lock_guard<std::mutex> l(g_track_m);
    auto it = g_res_ticket.find(hdr);
    if (it != g_res_ticket.end() && xf::rq::Ran(it->second)) g_res_ticket.erase(it);
}
void NoteFence(uint32_t time) {
    if (!xf::rq::g_q.started) return;
    std::lock_guard<std::mutex> l(g_track_m);
    if (g_fence_ticket.size() > 4096)
        for (auto it = g_fence_ticket.begin(); it != g_fence_ticket.end();)
            it = xf::rq::Ran(it->second) ? g_fence_ticket.erase(it) : std::next(it);
    g_fence_ticket[time] = xf::rq::Last();
}
uint64_t FenceTicket(uint32_t time) {
    std::lock_guard<std::mutex> l(g_track_m);
    auto it = g_fence_ticket.find(time);
    return it != g_fence_ticket.end() ? it->second : xf::rq::Last();
}

bool g_draw_up = false;

void Draw(XgpuDraw& x) {
    if (!g_ready) return;
    if (x.vertex_shader & 1) BuildProgram(x);
    const uint32_t dp = deep::On();
    if (dp & (deep::kDraw | deep::kCheck)) deep::Draw(x, g_draw_up, t_deep_fn);
    if (!GameDraw(x)) {
        if (dp & deep::kDraw) DLOG("[DRAW]     left out by the port's own rules (GameDraw)");
        g_n.skipped++;
        return;
    }
    {
        static uint32_t handed = 0;
        const uint32_t m = prompts::ModeNow();
        if (m != handed) {
            handed = m;
            if (xf::rq::g_q.started) xf::rq::Run([m] { prompts::g_mode.store(m, std::memory_order_relaxed); });
            else prompts::g_mode.store(m, std::memory_order_relaxed);
        }
    }
    const int64_t t0 = Ticks();
    if (!xf::rq::g_q.started) {
        if (xgpu_draw(&x)) g_n.draws++;
        else g_n.skipped++;
        g_cpu.draw += Ticks() - t0;
        return;
    }
    struct Copy {
        XgpuDraw d;
        std::vector<uint16_t> idx;
        std::vector<uint8_t> verts;
        XgpuProgram prog;
        std::vector<uint32_t> code;
        std::vector<float> consts;
    };
    auto c = std::make_shared<Copy>();
    c->d = x;
    uint32_t nv = 0;
    if (x.indices) {
        c->idx.assign(x.indices, x.indices + x.count);
        if (g_draw_up)
            for (uint16_t i : c->idx) nv = std::max(nv, uint32_t(int32_t(i) + x.base_vertex) + 1);
    } else if (g_draw_up) {
        nv = x.start + x.count;
    }
    const uint8_t* up0 = x.vertices;
    const size_t up_bytes = g_draw_up && x.vertices ? size_t(nv) * x.stride : 0;
    if (up_bytes) c->verts.assign(up0, up0 + up_bytes);
    if ((x.vertex_shader & 1) && x.program) {
        c->prog = *x.program;
        c->code.assign(x.program->code, x.program->code + size_t(x.program->ninsn) * 4);
        c->consts.assign(x.program->consts, x.program->consts + 192 * 4);
        for (XgpuAttr& a : c->prog.attr)
            if (up_bytes && a.data >= up0 && a.data < up0 + up_bytes) a.data = c->verts.data() + (a.data - up0);
    }
    const uint64_t ticket = xf::rq::Run([c] {
        XgpuDraw& d = c->d;
        if (d.indices) d.indices = c->idx.data();
        if (!c->verts.empty()) d.vertices = c->verts.data();
        if ((d.vertex_shader & 1) && d.program) {
            c->prog.code = c->code.data();
            c->prog.consts = c->consts.data();
            d.program = &c->prog;
        }
        xgpu_draw(&d);
    });
    UsedByDraw(ticket, (x.vertex_shader & 1) != 0);
    g_n.draws++;
    g_cpu.draw += Ticks() - t0;
}

void Stream0(XgpuDraw& x) {
    const uint32_t vb = R32(kStreams + 8);
    x.stride = R32(kStreams + 0);
    if (uint32_t va = vb ? Virt(R32(vb + 4)) : 0) x.vertices = static_cast<const uint8_t*>(Host(va));
}

uint32_t g_im_prim = 0;
float g_im_reg[13][4];
std::vector<float> g_im_verts;

void ImSet(uint32_t reg, float a, float b, float c, float d) {
    const bool send = reg == 0 || reg == 0xFFFFFFFFu;
    if (reg == 0xFFFFFFFFu) reg = 0;
    if (reg < 13) g_im_reg[reg][0] = a, g_im_reg[reg][1] = b, g_im_reg[reg][2] = c, g_im_reg[reg][3] = d;
    if (send) g_im_verts.insert(g_im_verts.end(), &g_im_reg[0][0], &g_im_reg[0][0] + 13 * 4);
}

uint32_t PackColor(const float* c) {
    auto b = [](float v) { return uint32_t(std::lround(std::fmin(std::fmax(v, 0.0f), 1.0f) * 255.0f)); };
    return b(c[3]) << 24 | b(c[0]) << 16 | b(c[1]) << 8 | b(c[2]);
}

void ImEnd() {
    const uint32_t fvf = D(kFvf), n = uint32_t(g_im_verts.size() / (13 * 4));
    std::vector<uint32_t> out;
    auto put = [&](float f) { uint32_t u; std::memcpy(&u, &f, 4); out.push_back(u); };
    for (uint32_t v = 0; v < n; v++) {
        const float(*r)[4] = reinterpret_cast<const float(*)[4]>(&g_im_verts[size_t(v) * 13 * 4]);
        const uint32_t pos = fvf & 0x00E;
        put(r[0][0]), put(r[0][1]), put(r[0][2]);
        if (pos == 0x004) put(r[0][3]);
        if (fvf & 0x010) put(r[2][0]), put(r[2][1]), put(r[2][2]);
        if (fvf & 0x020) put(r[6][0]);
        if (fvf & 0x040) out.push_back(PackColor(r[3]));
        if (fvf & 0x080) out.push_back(PackColor(r[4]));
        for (uint32_t t = 0; t < ((fvf >> 8) & 0xF); t++) {
            static const uint32_t kSize[4] = {2, 3, 4, 1};
            for (uint32_t c = 0; c < kSize[(fvf >> (16 + 2 * t)) & 3]; c++) put(r[9 + t][c]);
        }
    }
    g_im_verts.clear();
    if (!n) return;
    FillState(g_draw);
    g_draw.prim = g_im_prim;
    g_draw.count = n;
    g_draw.vertices = reinterpret_cast<const uint8_t*>(out.data());
    g_draw.stride = uint32_t(out.size() / n * 4);
    g_draw_up = true;
    Draw(g_draw);
    g_draw_up = false;
}

static int SlowMs() {
    static int ms = -1;
    if (ms < 0) {
        const char* e = std::getenv("RECOMP_SLOW_MS");
        ms = e ? std::atoi(e) : 20;
        if (ms < 0) ms = 0;
    }
    return ms;
}
#ifdef _WIN32
struct SlowSample { uint64_t rip, ret; };
static SRWLOCK g_slow_lock = SRWLOCK_INIT;
static SlowSample g_slow_s[600];
static uint32_t g_slow_n, g_slow_seq;
static std::atomic<int64_t> g_slow_start{0};
static std::atomic<uint32_t> g_slow_frame{0};
static HANDLE g_slow_thread;
static uint64_t g_exe_lo, g_exe_hi, g_title_stack_hi;
static DWORD WINAPI SlowSampler(LPVOID) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    const int64_t after = f.QuadPart / 100;
    for (;;) {
        Sleep(1);
        const int64_t st = g_slow_start.load(std::memory_order_acquire);
        if (!st || Ticks() - st < after) continue;
        const uint32_t fr = g_slow_frame.load(std::memory_order_acquire);
        if (SuspendThread(g_slow_thread) == (DWORD)-1) continue;
        CONTEXT c;
        c.ContextFlags = CONTEXT_CONTROL;
        SlowSample sm{0, 0};
        if (GetThreadContext(g_slow_thread, &c)) {
            sm.rip = c.Rip;
            if (c.Rip < g_exe_lo || c.Rip >= g_exe_hi) {
                const uint64_t* sp = reinterpret_cast<const uint64_t*>(c.Rsp);
                for (int i = 0; i < 256 && uint64_t(sp + i + 1) <= g_title_stack_hi; i++)
                    if (sp[i] >= g_exe_lo && sp[i] < g_exe_hi) { sm.ret = sp[i]; break; }
            }
        }
        ResumeThread(g_slow_thread);
        if (!sm.rip) continue;
        AcquireSRWLockExclusive(&g_slow_lock);
        if (g_slow_seq == fr && g_slow_n < 600) g_slow_s[g_slow_n++] = sm;
        ReleaseSRWLockExclusive(&g_slow_lock);
    }
    return 0;
}
static void SlowInit() {
    if (g_slow_thread || !SlowMs()) return;
    HMODULE exe = GetModuleHandleW(nullptr);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(exe);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const uint8_t*>(exe) + dos->e_lfanew);
    g_exe_lo = uint64_t(exe), g_exe_hi = g_exe_lo + nt->OptionalHeader.SizeOfImage;
    g_title_stack_hi = uint64_t(reinterpret_cast<NT_TIB*>(NtCurrentTeb())->StackBase);
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_slow_thread,
                         THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0)) {
        g_slow_thread = nullptr;
        return;
    }
    HANDLE t = CreateThread(nullptr, 0, SlowSampler, nullptr, 0, nullptr);
    if (t) {
        SetThreadPriority(t, THREAD_PRIORITY_ABOVE_NORMAL);
        CloseHandle(t);
    }
    std::fprintf(stderr, "[SLOW] frames whose title work runs over %d ms are reported (RECOMP_SLOW_MS); exe at %llX, "
                 "code offsets resolve with nm -n against the exe\n", SlowMs(), (unsigned long long)g_exe_lo);
}
static void SlowSamples(char* out, size_t n) {
    out[0] = 0;
    AcquireSRWLockExclusive(&g_slow_lock);
    std::unordered_map<uint64_t, uint32_t> by;
    const uint32_t total = g_slow_n;
    for (uint32_t i = 0; i < g_slow_n; i++) {
        const SlowSample& sm = g_slow_s[i];
        const uint64_t k = sm.rip >= g_exe_lo && sm.rip < g_exe_hi ? sm.rip - g_exe_lo
                           : sm.ret ? (sm.ret - g_exe_lo) | 1ull << 63 : ~0ull;
        by[k]++;
    }
    g_slow_n = 0;
    g_slow_seq++;
    g_slow_frame.store(g_slow_seq, std::memory_order_release);
    ReleaseSRWLockExclusive(&g_slow_lock);
    if (!total) return;
    std::vector<std::pair<uint32_t, uint64_t>> v;
    for (auto& [k, c] : by) v.push_back({c, k});
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first > b.first; });
    size_t m = size_t(std::snprintf(out, n, "%u samples:", total));
    for (size_t i = 0; i < v.size() && i < 8 && m < n; i++) {
        const uint64_t k = v[i].second;
        if (k == ~0ull) m += size_t(std::snprintf(out + m, n - m, " outside the exe x%u", v[i].first));
        else if (k >> 63) m += size_t(std::snprintf(out + m, n - m, " (outside, from %llX) x%u",
                                                    (unsigned long long)(k & ~(1ull << 63)), v[i].first));
        else m += size_t(std::snprintf(out + m, n - m, " %llX x%u", (unsigned long long)k, v[i].first));
    }
}
#endif
static void SlowFrame(int64_t game_ticks, int64_t total_ticks, int64_t freq, int64_t p_out) {
    const int ms = SlowMs();
    if (!ms) return;
    const bool slow = game_ticks * 1000 > int64_t(ms) * freq;
    char k[512] = "", smp[640] = "";
    if (xk_frame_report) xk_frame_report(k, sizeof k, slow);
#ifdef _WIN32
    SlowInit();
    if (g_slow_thread) {
        if (slow) SlowSamples(smp, sizeof smp);
        else {
            AcquireSRWLockExclusive(&g_slow_lock);
            g_slow_n = 0;
            g_slow_seq++;
            g_slow_frame.store(g_slow_seq, std::memory_order_release);
            ReleaseSRWLockExclusive(&g_slow_lock);
        }
        g_slow_start.store(p_out, std::memory_order_release);
    }
#endif
    if (!slow) return;
    static DWORD sec;
    static int in_sec;
    const DWORD now = GetTickCount();
    if (now - sec >= 1000) sec = now, in_sec = 0;
    if (in_sec++ >= 10) return;
    std::fprintf(stderr, "[SLOW] frame %.1f ms, title work %.1f ms | %s | %s\n", total_ticks * 1000.0 / freq,
                 game_ticks * 1000.0 / freq, k[0] ? k : "no kernel numbers", smp[0] ? smp : "no samples");
}

#ifdef _WIN32
struct Placement {
    std::atomic<uint64_t> cpus{0};
    std::atomic<uint32_t> samples{0}, moves{0};
    std::atomic<uint32_t> l3[4] = {};
    uint32_t last = ~0u;
};
static Placement g_place_title, g_place_render;
static uint64_t g_l3_mask[4];
static int g_l3_n = -1;
static void L3Init() {
    g_l3_n = 0;
    DWORD len = 0;
    GetLogicalProcessorInformationEx(RelationCache, nullptr, &len);
    std::vector<uint8_t> buf(len);
    if (!len || !GetLogicalProcessorInformationEx(RelationCache, reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data()), &len))
        return;
    for (DWORD off = 0; off < len;) {
        const auto* e = reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buf.data() + off);
        if (e->Relationship == RelationCache && e->Cache.Level == 3 && e->Cache.GroupMask.Group == 0 && g_l3_n < 4)
            g_l3_mask[g_l3_n++] = e->Cache.GroupMask.Mask;
        off += e->Size;
    }
}
static void PlaceNote(Placement& p) {
    PROCESSOR_NUMBER pn;
    GetCurrentProcessorNumberEx(&pn);
    if (pn.Group != 0 || pn.Number >= 64) return;
    const uint32_t cpu = pn.Number;
    p.cpus.fetch_or(1ull << cpu, std::memory_order_relaxed);
    p.samples.fetch_add(1, std::memory_order_relaxed);
    if (p.last != ~0u && p.last != cpu) p.moves.fetch_add(1, std::memory_order_relaxed);
    p.last = cpu;
    for (int i = 0; i < g_l3_n; i++)
        if (g_l3_mask[i] >> cpu & 1) p.l3[i].fetch_add(1, std::memory_order_relaxed);
}
static void PlaceText(Placement& p, char* out, size_t n) {
    const uint64_t cpus = p.cpus.exchange(0);
    const uint32_t samples = p.samples.exchange(0), moves = p.moves.exchange(0);
    size_t k = (size_t)std::snprintf(out, n, "on CPUs ");
    for (int c = 0, first = 1; c < 64 && k < n; c++)
        if (cpus >> c & 1) k += (size_t)std::snprintf(out + k, n - k, "%s%d", first ? "" : ",", c), first = 0;
    for (int i = 0; i < g_l3_n && k < n; i++) {
        const uint32_t s = p.l3[i].exchange(0);
        k += (size_t)std::snprintf(out + k, n - k, "%sL3 %d %.0f%%", i ? ", " : " (", i, samples ? 100.0 * s / samples : 0.0);
    }
    if (k < n) std::snprintf(out + k, n - k, "%s, moved %u times in %u frames", g_l3_n > 0 ? ")" : "", moves, samples);
}
#endif

void Report() {
    DWORD now = GetTickCount();
    if (now - g_report_ms < 5000) return;
    if (g_report_ms && g_n.presents) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        const double ms = 1000.0 / double(f.QuadPart) / g_n.presents;
        std::fprintf(stderr, "[XF] 5 s: %u presents, %u draws (%u left out), %u clears, %u copies, %u pushbuffer rewinds"
                     " | CPU ms per frame: frame %.2f, our calls %.2f (xgpu_draw %.2f, xgpu_present %.2f)\n",
                     g_n.presents, g_n.draws, g_n.skipped, g_n.clears, g_n.copies, g_n.makespace,
                     double(now - g_report_ms) / g_n.presents, g_cpu.ours * ms, g_cpu.draw * ms, g_cpu.present * ms);
        const double tm = 1000.0 / double(f.QuadPart), sm = g_pace.slow ? tm / g_pace.slow : 0.0;
        std::fprintf(stderr, "[PACE] 5 s: %u frames, %u slow (>1.5 frames), %u late on the vblank clock, %u over 50 ms"
                     " | slow frames avg ms: game %.1f, vblank wait %.1f, present %.1f | worst %.1f ms (game %.1f,"
                     " wait %.1f, present %.1f, %u vblanks)\n",
                     g_pace.frames, g_pace.slow, g_pace.late, g_pace.over50, g_pace.game * sm, g_pace.wait * sm,
                     g_pace.present * sm, g_pace.worst * tm, g_pace.w_game * tm, g_pace.w_wait * tm,
                     g_pace.w_present * tm, g_pace.w_vblanks);
    }
    if (g_report_ms && xf::rq::g_q.started) {
        xf::rq::Queue& Q = xf::rq::g_q;
        uint64_t n[5], waits, wns, wmax, depth;
        {
            std::lock_guard<std::mutex> l(Q.m);
            std::memcpy(n, Q.wait_n, sizeof n);
            waits = Q.waits, wns = Q.wait_ns, wmax = Q.wait_ns_max, depth = Q.depth_max;
            std::memset(Q.wait_n, 0, sizeof Q.wait_n);
            Q.waits = Q.wait_ns = Q.wait_ns_max = Q.depth_max = 0;
        }
        const double busy = double(Q.busy_ns.exchange(0)) / 1e6;
        std::fprintf(stderr, "[XF] render thread 5 s: %llu waits (resource %llu, fence %llu, idle %llu, callback %llu, "
                     "frame ahead %llu), %.1f ms waited in all, longest %.2f ms; queue at most %llu calls; render thread "
                     "busy %.0f ms (%.0f%%); %llu calls handed over in all\n",
                     (unsigned long long)waits, (unsigned long long)n[0], (unsigned long long)n[1],
                     (unsigned long long)n[2], (unsigned long long)n[3], (unsigned long long)n[4], double(wns) / 1e6,
                     double(wmax) / 1e6, (unsigned long long)depth, busy, busy / 50.0,
                     (unsigned long long)Q.queued);
#ifdef _WIN32
        std::fprintf(stderr, "[XF] render thread 5 s: slowest call %.2f ms (%llu over 20 ms), slowest present %.2f ms\n",
                     double(Q.call_ns_max.exchange(0)) / 1e6, (unsigned long long)Q.calls_slow.exchange(0),
                     double(Q.present_ns_max.exchange(0)) / 1e6);
        if (g_l3_n >= 0) {
            char title[384], render[384];
            PlaceText(g_place_title, title, sizeof title);
            PlaceText(g_place_render, render, sizeof render);
            std::fprintf(stderr, "[XF] threads 5 s: the title's %s | the render thread %s | %d L3 caches\n", title,
                         render, g_l3_n);
        }
#endif
    }
    { const int64_t ret = g_pace.ret; g_pace = {}; g_pace.ret = ret; }
    g_n = {};
    g_cpu = {};
    g_report_ms = now;
}

void Pace() {
    const uint32_t interval = GameVblanksPerFrame(g_title_interval);
    if (interval == 0) return;
    const uint32_t want = g_last_vblank + interval;
    while (int32_t(xbox_Nv2aVblankCount() - want) < 0) Sleep(1);
    g_last_vblank = xbox_Nv2aVblankCount();
}
thread_local bool t_pace_owed = false;
thread_local uint64_t t_frame_owed = 0;
void PaceSwap() {
    if (!GamePaceAtFence()) { t_pace_owed = false; Pace(); return; }
    if (t_pace_owed) Pace();
    t_pace_owed = true;
}
void PaceFence() {
    if (t_pace_owed) {
        t_pace_owed = false;
        Pace();
    }
    if (t_frame_owed) {
        xf::rq::Wait(t_frame_owed, xf::rq::kWaitFrame);
        t_frame_owed = 0;
    }
}

struct RenderSize {
    uint32_t lines;
    float x, y;
};
RenderSize RenderSizeFor(uint32_t fw, uint32_t fh, bool pillar) {
    const app::Settings& set = app::Get();
    RECT r{};
    if (app::Window()) GetClientRect(static_cast<HWND>(app::Window()), &r);
    const double ww = std::max(0.0, double(r.right) - double(r.left)), wh = std::max(0.0, double(r.bottom) - double(r.top));
    const uint32_t lines = app::RenderLines(set, uint32_t(wh));
    if (!lines || !fw || !fh) return {0, 0.0f, 0.0f};
    double aspect = ww > 0 && wh > 0 ? ww / wh : 4.0 / 3.0;
    if (pillar && aspect > 4.0 / 3.0) aspect = 4.0 / 3.0;
    return {lines, std::clamp(float(double(lines) * aspect / double(fw)), 1.0f, 8.0f),
            std::clamp(float(lines) / float(fh), 1.0f, 8.0f)};
}
float g_scale_x = 0, g_scale_y = 0;

extern "C" void hpps_FramePresented(void);
void Present(uint32_t surface_hdr) {
    if (!g_ready) return;
    XgpuSurface f = SurfaceOf(surface_hdr);
    xbox_FramebufferWindowOverlayRead(
        [](const XboxPresentInfo* pi, void* ctx) {
            const XgpuSurface& f = *static_cast<const XgpuSurface*>(ctx);
            if (!pi->ov_on || !pi->ov) {
                xf::rq::Run([] { xgpu_overlay(nullptr, 0, 0, 0, 0, 0, 0, 0); });
                return;
            }
            double sx = pi->fb_w && f.width ? double(f.width) / pi->fb_w : 1.0;
            double sy = pi->fb_h && f.height ? double(f.height) / pi->fb_h : 1.0;
            static uint32_t sent_version = 0xFFFFFFFFu, sent_w, sent_h;
            const bool fresh = pi->ov_version != sent_version || pi->ov_w != sent_w || pi->ov_h != sent_h;
            sent_version = pi->ov_version, sent_w = pi->ov_w, sent_h = pi->ov_h;
            std::vector<uint32_t> px;
            if (fresh) px.assign(pi->ov, pi->ov + size_t(pi->ov_w) * pi->ov_h);
            xf::rq::Run([px = std::move(px), w = pi->ov_w, h = pi->ov_h, x = int32_t(pi->ov_x * sx),
                         y = int32_t(pi->ov_y * sy), dw = int32_t(pi->ov_dw * sx), dh = int32_t(pi->ov_dh * sy),
                         v = pi->ov_version] {
                static std::vector<uint32_t> last;
                if (!px.empty()) last = px;
                if (!last.empty()) xgpu_overlay(last.data(), w, h, x, y, dw, dh, v);
            });
        },
        &f);
    const int64_t t0 = Ticks();
    const bool pillar = GamePillarbox();
    static int last_pillar = -1;
    if (int(pillar) != last_pillar) {
        last_pillar = int(pillar);
        std::fprintf(stderr, "[XF] pillarbox %s (swap %u)\n", pillar ? "ON" : "off", g_swaps);
    }
    GameBeforePresent(f);
    hpps_FramePresented();
    {
        static int vsync = -1;
        const int want = app::Get().vsync ? 1 : 0;
        if (vsync < 0) vsync = want;
        if (want != vsync) {
            vsync = want;
#if !defined(_WIN32) || defined(XBE_LIFTER)
            if (xgpu_set_vsync) xf::rq::Run([want] { xgpu_set_vsync(want); });
#endif
        }
    }
    {
        static uint32_t aniso = 0xFFFFFFFFu;
        const app::Settings& set = app::Get();
        const RenderSize rs = RenderSizeFor(f.width, f.height, pillar);
        if (rs.lines && (std::fabs(rs.x - g_scale_x) > 0.01f || std::fabs(rs.y - g_scale_y) > 0.01f)) {
            g_scale_x = rs.x, g_scale_y = rs.y;
            std::fprintf(stderr, "[XF] render %ux%u for the %ux%u frame (scale %.2f across, %.2f down) from now on\n",
                         uint32_t(std::lround(f.width * rs.x)), uint32_t(std::lround(f.height * rs.y)), f.width,
                         f.height, rs.x, rs.y);
#if !defined(_WIN32) || defined(XBE_LIFTER)
            if (xgpu_set_scale_xy) xf::rq::Run([x = rs.x, y = rs.y] { xgpu_set_scale_xy(x, y); });
            else if (xgpu_set_scale) xf::rq::Run([y = rs.y] { xgpu_set_scale(y); });
#endif
        }
        if (aniso == 0xFFFFFFFFu) aniso = set.aniso;
        if (set.aniso != aniso) {
            aniso = set.aniso;
            std::fprintf(stderr, "[XF] anisotropic filtering %u from now on\n", aniso);
#if !defined(_WIN32) || defined(XBE_LIFTER)
            if (xgpu_set_aniso) xf::rq::Run([a = aniso] { xgpu_set_aniso(a); });
#endif
        }
        static uint32_t msaa = 0xFFFFFFFFu;
        if (msaa == 0xFFFFFFFFu) msaa = set.msaa;
        if (set.msaa != msaa) {
            msaa = set.msaa;
            std::fprintf(stderr, "[XF] MSAA %u from now on\n", msaa);
#if !defined(_WIN32) || defined(XBE_LIFTER)
            if (xgpu_set_msaa) xf::rq::Run([m = msaa] { xgpu_set_msaa(m); });
#endif
        }
    }
    static uint64_t last_present = 0;
#ifdef _WIN32
    if (g_l3_n < 0) L3Init();
    PlaceNote(g_place_title);
    const uint64_t ticket = xf::rq::Run([f, pillar] {
        PlaceNote(g_place_render);
        const auto p0 = std::chrono::steady_clock::now();
        xgpu_present(&f, pillar);
        const uint64_t ns = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - p0).count());
        if (ns > xf::rq::g_q.present_ns_max.load(std::memory_order_relaxed))
            xf::rq::g_q.present_ns_max.store(ns, std::memory_order_relaxed);
    });
#else
    const uint64_t ticket = xf::rq::Run([f, pillar] { xgpu_present(&f, pillar); });
#endif
    Used(surface_hdr, ticket);
    if (GamePaceAtFence()) {
        if (t_frame_owed) xf::rq::Wait(t_frame_owed, xf::rq::kWaitFrame);
        t_frame_owed = last_present;
    } else {
        xf::rq::Wait(last_present, xf::rq::kWaitFrame);
    }
    last_present = ticket;
    xbox_FramebufferWindowFlipped();
    const int64_t t1 = Ticks();
    g_cpu.present += t1 - t0;
    gpu::VkHostAfterPresent();
    g_n.presents++;
    if (PCREC_ON(PCREC_GPU)) {
        static int64_t last_t = 0, last_ours = 0, freq = 0;
        static uint32_t last_draws = 0, frame = 0;
        if (!freq) { LARGE_INTEGER q; QueryPerformanceFrequency(&q); freq = q.QuadPart; }
        const uint32_t draws_now = g_n.draws;
        const uint32_t d = draws_now >= last_draws ? draws_now - last_draws : draws_now;
        PCREC(PCREC_GPU, PCREC_EV_GPU_FRAME, ++frame, last_t ? uint32_t((t1 - last_t) * 1000000 / freq) : 0,
              uint32_t((t1 - t0) * 1000000 / freq), uint32_t((g_cpu.ours >= last_ours ? g_cpu.ours - last_ours : g_cpu.ours) * 1000000 / freq), d);
        last_t = t1, last_draws = draws_now, last_ours = g_cpu.ours;
    }
    Report();
}

#if !defined(_WIN32) || defined(XBE_LIFTER)
extern "C" int xbe_wtrack_watch(const void* p, size_t n) __attribute__((weak));
extern "C" int xbe_wtrack_clean(const void* p, size_t n) __attribute__((weak));
extern "C" uint64_t xbe_wtrack_stamp(const void* p, size_t n) __attribute__((weak));
#endif

bool StartXgpu() {
    const uint32_t pp = Arg(4);
    XgpuConfig c{};
    c.hwnd = app::Window();
    c.hinstance = GetModuleHandleW(nullptr);
#if !defined(_WIN32) || defined(XBE_LIFTER)
    c.vk_extensions = xbox_FramebufferWindowVkExtensions;
    c.vk_surface = xbox_FramebufferWindowVkSurface;
    c.pixel_size = xbox_FramebufferWindowPixelSize;
    if (!getenv("XGPU_NO_WRITE_WATCH")) {
        c.mem_watch = xbe_wtrack_watch;
        c.mem_clean = xbe_wtrack_clean;
        c.mem_stamp = xbe_wtrack_stamp;
    }
#endif
    c.guest_w = R32(pp + 0x00) ? R32(pp + 0x00) : 640;
    c.guest_h = R32(pp + 0x04) ? R32(pp + 0x04) : 480;
    c.vsync = app::Get().vsync;
    {
        const app::Settings& set = app::Get();
        const uint32_t ms = R32(pp + 0x10);
        const uint32_t fw = c.guest_w * std::max(ms >> 4 & 0xF, 1u), fh = c.guest_h * std::max(ms & 0xF, 1u);
        const RenderSize rs = RenderSizeFor(fw, fh, GamePillarbox());
        c.scale = rs.y;
        c.scale_x = rs.x;
        g_scale_x = rs.x, g_scale_y = rs.y;
        c.aniso = set.aniso;
        c.msaa = set.msaa;
        std::fprintf(stderr,
                     "[XF] render %ux%u for the %ux%u frame (scale %.2f across, %.2f down; multisample type 0x%X), "
                     "anisotropic %u, MSAA %u\n",
                     uint32_t(std::lround(fw * rs.x)), uint32_t(std::lround(fh * rs.y)), fw, fh, rs.x, rs.y, ms,
                     c.aniso, c.msaa);
    }
    c.validation = std::getenv("RECOMP_VK_VALIDATION") != nullptr;
    std::error_code ec;
    const std::filesystem::path cache = app::ExeDir() / "shadercache";
    std::filesystem::create_directories(cache, ec);
    const std::string cache_dir = cache.string();
    c.cache_dir = ec ? nullptr : cache_dir.c_str();
    g_ready = xgpu_init(&c) != 0;
    if (g_ready) std::fprintf(stderr, "[SYSTEM] GPU: %s\n", xgpu_device_desc());
    if (!g_ready) std::fprintf(stderr, "[XF] xgpu could not start: TGP's D3D12 renderer instead\n");
    else xf::rq::Start();
    return g_ready;
}

uint32_t CreateDevice(void (*gen)(void)) {
    const uint32_t pp = Arg(4);
    g_guest_w = R32(pp + 0x00) ? R32(pp + 0x00) : 640;
    g_guest_h = R32(pp + 0x04) ? R32(pp + 0x04) : 480;
    g_mode_format = R32(pp + 0x08);
    g_mode_flags = R32(pp + 0x28);
    g_interval = R32(pp + 0x30);
    g_title_interval = g_interval >= 2 && g_interval <= 4 ? g_interval : 1;
    GameTitleInterval(g_title_interval);
    if (R32(pp + 0x2C) == 50) xbox_SetVblankHz(50.0);
    std::fprintf(stderr, "[XF] CreateDevice %ux%u format 0x%X flags 0x%X interval 0x%X: the game's own device init\n",
                 g_guest_w, g_guest_h, g_mode_format, g_mode_flags, g_interval);
    gen();
    const uint32_t hr = g_eax;
    std::fprintf(stderr, "[XF] CreateDevice returned 0x%08X, device 0x%08X, back 0x%08X front 0x%08X depth 0x%08X\n", hr,
                 Dev(), Dev() ? D(kBackBuffer) : 0, Dev() ? D(kFrontBuffer) : 0, Dev() ? D(kDepth) : 0);
    GpuCaughtUp();
    if (hr == 0 && g_ready) {
        gpu::VkHostPanel();
        xbox_FramebufferWindowSetPresenter([](void*, const XboxPresentInfo*) { return 1; });
        g_last_vblank = xbox_Nv2aVblankCount();
        if (app::Get().start_menu) {
            app::OpenStartMenu();
            const uint32_t back = D(kBackBuffer);
            while (app::StartMenuOpen()) {
                XgpuSurface b = SurfaceOf(back);
                XgpuViewport vp{0, 0, b.width, b.height, 0.0f, 1.0f};
                xf::rq::Run([b, vp] { xgpu_clear(&b, nullptr, &vp, 0, nullptr, XGPU_CLEAR_TARGET, 0xFF000000u, 1.0f, 0); });
                Present(back);
                Sleep(16);
            }
        }
    }
    if (hr == 0 && kWideAspectConst && app::BootAspect() == app::AspectMode::Wide) {
        const float wide = 16.0f / 9.0f;
        std::memcpy(Host(kWideAspectConst), &wide, 4);
        std::fprintf(stderr, "[XF] 16:9 camera aspect\n");
    }
    return hr;
}

uint32_t Swap(uint32_t flags) {
    const uint32_t d = Dev();
    GpuCaughtUp();
    if (flags & 0x3) {
        const uint32_t back = R32(d + kBackBuffer), front = R32(d + kFrontBuffer);
        g_swap_rt = R32(d + kRenderTarget);
        g_swap_zs = R32(d + kDepth);
        g_swap_tex0 = R32(d + kTextures);
        for (uint32_t r : {g_swap_rt, g_swap_zs, g_swap_tex0})
            if (r) W32(r, R32(r) + 0x80000);
        if (flags & 1) {
            XgpuSurface a = SurfaceOf(back), b = SurfaceOf(front);
            if (g_ready && a.data && b.data) {
                const uint64_t t = xf::rq::Run([a, b] { xgpu_copy(&a, &b, 0, nullptr, nullptr); });
                Used(back, t);
                Used(front, t);
            }
        } else {
            CallGuest(kFnSetTexture, {0, back});
        }
        CallGuest(kFnSetRenderTarget, {front, 0});
        g_swap_open = true;
        return g_swaps;
    }
    uint32_t shown = R32(d + kBackBuffer);
    if (flags & 4 && g_swap_open) {
        shown = R32(d + kFrontBuffer);
        CallGuest(kFnSetRenderTarget, {g_swap_rt, g_swap_zs});
        CallGuest(kFnSetTexture, {0, g_swap_tex0});
        for (uint32_t r : {g_swap_rt, g_swap_zs, g_swap_tex0})
            if (r) W32(r, R32(r) - 0x80000);
        g_swap_open = false;
    }
    const int64_t p_in = Ticks();
#ifdef _WIN32
    g_slow_start.store(0, std::memory_order_release);
#endif
    const uint32_t vb_before = g_last_vblank;
    GameBeforeSwap();
    PaceSwap();
    const int64_t p_paced = Ticks();
    if (GameShowFrame()) Present(shown);
    {
        const int64_t p_out = Ticks();
        if (g_pace.ret) {
            static int64_t freq;
            if (!freq) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); freq = f.QuadPart; }
            const double hz = xbox_VblankHz() > 0 ? xbox_VblankHz() : 59.94;
            const uint32_t interval = GameVblanksPerFrame(g_title_interval) ? GameVblanksPerFrame(g_title_interval) : 1;
            const int64_t total = p_out - g_pace.ret, game = p_in - g_pace.ret, wait = p_paced - p_in,
                          pres = p_out - p_paced;
            const uint32_t vbs = g_last_vblank - vb_before;
            g_pace.frames++;
            if (vbs > interval) g_pace.late++;
            if (total * hz > 1.5 * interval * freq) {
                g_pace.slow++, g_pace.game += game, g_pace.wait += wait, g_pace.present += pres;
                if (total * 20 > freq) g_pace.over50++;
            }
            if (total > g_pace.worst)
                g_pace.worst = total, g_pace.w_game = game, g_pace.w_wait = wait, g_pace.w_present = pres,
                g_pace.w_vblanks = vbs;
            SlowFrame(game, total, freq, p_out);
        }
        g_pace.ret = p_out;
    }
    g_last_swap_ms = GetTickCount();
    GameAfterSwap();
    return ++g_swaps;
}

uint32_t Clear(uint32_t count, uint32_t rects, uint32_t flags, uint32_t color, float z, uint32_t stencil) {
    if (!g_ready) return 0;
    const uint32_t d = Dev();
    XgpuSurface rt = SurfaceOf(R32(d + kRenderTarget)), zs = SurfaceOf(R32(d + kDepth));
    XgpuViewport vp = ViewportOf();
    std::vector<int32_t> r;
    if (rects && count) {
        float mx, my;
        MsScale(mx, my);
        const int32_t* in = static_cast<const int32_t*>(Host(rects));
        r.resize(size_t(count) * 4);
        for (uint32_t i = 0; i < count * 4; i++) r[i] = int32_t(std::lround(in[i] * (i % 2 ? my : mx)));
    }
    const uint64_t ct = xf::rq::Run([rt, zs, vp, count, has_rects = rects != 0, r = std::move(r), flags, color, z, stencil] {
        xgpu_clear(rt.data ? &rt : nullptr, zs.data ? &zs : nullptr, &vp, has_rects ? count : 0,
                   has_rects ? r.data() : nullptr, flags, color, z, stencil);
    });
    Used(R32(d + kRenderTarget), ct);
    Used(R32(d + kDepth), ct);
    g_n.clears++;
    return 0;
}

uint32_t CopyRects(uint32_t src, uint32_t rects, uint32_t count, uint32_t dst, uint32_t points) {
    if (!g_ready) return 0;
    XgpuSurface a = SurfaceOf(src), b = SurfaceOf(dst);
    if (!a.data || !b.data) return 0;
    std::vector<int32_t> rv, pv;
    if (rects && count) rv.assign(static_cast<const int32_t*>(Host(rects)), static_cast<const int32_t*>(Host(rects)) + count * 4);
    if (points && count) pv.assign(static_cast<const int32_t*>(Host(points)), static_cast<const int32_t*>(Host(points)) + count * 2);
    const uint64_t cp = xf::rq::Run([a, b, count, rv = std::move(rv), pv = std::move(pv)] {
        xgpu_copy(&a, &b, rv.empty() ? 0 : count, rv.empty() ? nullptr : rv.data(), pv.empty() ? nullptr : pv.data());
    });
    Used(src, cp);
    Used(dst, cp);
    g_n.copies++;
    return 0;
}

uint32_t Rewind(uint32_t need) {
    const uint32_t d = Dev();
    const uint32_t start = R32(d + kRingStart), end = R32(d + kRingEnd);
    uint32_t limit = end - 0x4000;
    if (start + need > limit) limit = end;
    W32(d + kPut, start);
    W32(d + kLimit, limit);
    g_n.makespace++;
    GpuCaughtUp();
    return start;
}

uint32_t SetFence() {
    const uint32_t d = Dev();
    const uint32_t t = R32(d + kTime);
    W32(d + kTime, t + 1);
    GpuCaughtUp();
    return t;
}

void CountDrawSite(uint32_t fn) {
    static int on = -1;
    if (on < 0) {
        const char* t = std::getenv("RECOMP_PARTICLE_TRACE");
        on = t && *t && *t != '0';
    }
    if (!on) return;
    struct Site { uint32_t ret, fn, n; };
    static Site sites[256];
    static int64_t since;
    const uint32_t ret = R32(g_esp);
    int i = 0;
    while (i < 256 && sites[i].ret && !(sites[i].ret == ret && sites[i].fn == fn)) i++;
    if (i < 256) sites[i].ret = ret, sites[i].fn = fn, sites[i].n++;
    const int64_t now = int64_t(GetTickCount64());
    if (!since) since = now;
    if (now - since < 5000) return;
    for (int k = 0; k < 256 && sites[k].ret; k++)
        if (sites[k].n >= 2000)
            std::fprintf(stderr, "[DRAWSITES] %9.2f s: %u calls of %08X in %.1f s from %08X\n", now / 1000.0, sites[k].n,
                         sites[k].fn, (now - since) / 1000.0, sites[k].ret);
    std::memset(sites, 0, sizeof sites);
    since = now;
}

}

#if !defined(_WIN32) || defined(XBE_LIFTER)
extern "C" void xgpu_native_layer(const XgpuSurface* rt, int on) __attribute__((weak));
#endif

extern "C" void xfront_native_layer(int on) {
#if !defined(_WIN32) || defined(XBE_LIFTER)
    if (!xgpu_native_layer || !g_ready || !Dev()) return;
    static uint32_t open_rt;
    if (on) {
        const uint32_t rt = R32(Dev() + kRenderTarget);
        if (open_rt || !rt || rt != R32(Dev() + kBackBuffer)) return;
        XgpuSurface s = SurfaceOf(rt);
        xf::rq::Run([s] { xgpu_native_layer(&s, 1); });
        open_rt = rt;
    } else if (open_rt) {
        XgpuSurface s = SurfaceOf(open_rt);
        xf::rq::Run([s] { xgpu_native_layer(&s, 0); });
        open_rt = 0;
    }
#else
    (void)on;
#endif
}

static thread_local void (*t_deep_gen)(void) = nullptr;
static thread_local bool t_deep_gen_ran = false;
static void DeepGen() {
    void (*g)(void) = t_deep_gen;
    t_deep_gen_ran = true;
    g();
}

static int TryInner(uint32_t addr, void (*gen)(void), uint32_t nargs);

extern "C" int xfront_try(uint32_t addr, void (*gen)(void), uint32_t nargs) {
    const uint32_t dp = deep::On();
    if (!dp) {
        const int r = TryInner(addr, gen, nargs);
        if (addr == kFnSwap) {
            if (xdeep_frame) xdeep_frame();
            deep::SyncXgpu();
        }
        return r;
    }
    if (!Active()) return 0;
    deep::SyncXgpu();
    const uint32_t saved_fn = t_deep_fn;
    void (*saved_gen)(void) = t_deep_gen;
    const bool saved_ran = t_deep_gen_ran;
    t_deep_fn = addr, t_deep_gen = gen, t_deep_gen_ran = false;
    if (dp & (deep::kPush | deep::kCheck)) {
        char why[96];
        std::snprintf(why, sizeof why, "before %s", deep::FnName(addr));
        deep::Push(why);
    }
    deep::CallNote note{};
    if (dp & deep::kD3d) note = deep::D3dEnter(addr, nargs);
    const int r = TryInner(addr, DeepGen, nargs);
    if (dp & deep::kD3d) {
        if (r) deep::D3dLeave(note, !t_deep_gen_ran);
        else DLOG("[D3D] f%u   (not answered: the game's own body runs)", deep::Frame());
    }
    if (dp & (deep::kPush | deep::kCheck)) {
        char why[96];
        std::snprintf(why, sizeof why, "written by %s", deep::FnName(addr));
        deep::Push(why);
    }
    t_deep_fn = saved_fn, t_deep_gen = saved_gen, t_deep_gen_ran = saved_ran;
    if (addr == kFnSwap && xdeep_frame) xdeep_frame();
    return r;
}

static int TryInner(uint32_t addr, void (*gen)(void), uint32_t nargs) {
    if (!Active()) return 0;
    if (addr == kFnCreateDevice && !g_ready && !StartXgpu()) {
        g_active = 0;
        return 0;
    }
    const int64_t t0 = Ticks();
    uint32_t r = 0;
    if (addr == kFnDrawVertices || addr == kFnDrawIndexedVertices || addr == kFnDrawVerticesUP ||
        addr == kFnDrawIndexedVerticesUP)
        CountDrawSite(addr);
    switch (addr) {
        case kFnCreateDevice: r = CreateDevice(gen); break;
        case kFnSwap: r = Swap(Arg(0)); break;
        case kFnSetGammaRamp:
            if (g_ready) {
                std::vector<uint8_t> ramp(static_cast<const uint8_t*>(Host(Arg(1))), static_cast<const uint8_t*>(Host(Arg(1))) + 768);
                xf::rq::Run([ramp = std::move(ramp)] { xgpu_gamma(ramp.data()); });
            }
            break;
        case kFnGetDisplayMode: {
            const uint32_t m = Arg(0);
            const double hz = xbox_VblankHz();
            W32(m, g_guest_w), W32(m + 4, g_guest_h), W32(m + 8, hz < 55.0 ? 50 : 60);
            W32(m + 12, g_mode_flags), W32(m + 16, g_mode_format);
            break;
        }
        case kFnGetRasterStatus: {
            const double hz = xbox_VblankHz() > 0 ? xbox_VblankHz() : 59.94;
            const uint32_t lines = hz < 55.0 ? 625 : 525, shown = hz < 55.0 ? 576 : 480;
            LARGE_INTEGER c, f;
            QueryPerformanceCounter(&c), QueryPerformanceFrequency(&f);
            const double frame = std::fmod(double(c.QuadPart) / double(f.QuadPart) * hz, 1.0);
            const uint32_t line = uint32_t(frame * lines);
            W32(Arg(0), line >= shown), W32(Arg(0) + 4, line >= shown ? 0 : line);
            break;
        }
        case kFnBlockUntilVBlank: {
            const uint32_t v = xbox_Nv2aVblankCount();
            while (xbox_Nv2aVblankCount() == v) Sleep(1);
            break;
        }
        case kFnClear: r = Clear(Arg(0), Arg(1), Arg(2), Arg(3), ArgF(4), Arg(5)); break;
        case kFnCopyRects: r = CopyRects(Arg(0), Arg(1), Arg(2), Arg(3), Arg(4)); break;
        case kFnDrawVertices:
            FillState(g_draw), Stream0(g_draw);
            g_draw.prim = Arg(0), g_draw.start = Arg(1), g_draw.count = Arg(2);
            Draw(g_draw);
            break;
        case kFnDrawIndexedVertices:
            FillState(g_draw), Stream0(g_draw);
            g_draw.prim = Arg(0), g_draw.count = Arg(1);
            g_draw.indices = static_cast<const uint16_t*>(Host(Arg(2)));
            g_draw.base_vertex = int32_t(D(kBaseVertex));
            Draw(g_draw);
            break;
        case kFnDrawVerticesUP:
            FillState(g_draw);
            g_draw.prim = Arg(0), g_draw.count = Arg(1);
            g_draw.vertices = static_cast<const uint8_t*>(Host(Arg(2))), g_draw.stride = Arg(3);
            g_draw_up = true;
            Draw(g_draw);
            g_draw_up = false;
            break;
        case kFnDrawIndexedVerticesUP:
            FillState(g_draw);
            g_draw.prim = Arg(0), g_draw.count = Arg(1);
            g_draw.indices = static_cast<const uint16_t*>(Host(Arg(2)));
            g_draw.vertices = static_cast<const uint8_t*>(Host(Arg(3))), g_draw.stride = Arg(4);
            g_draw_up = true;
            Draw(g_draw);
            g_draw_up = false;
            break;
        case kFnBegin: g_im_prim = Arg(0), g_im_verts.clear(); break;
        case kFnEnd: ImEnd(); break;
        case kFnSetVertexData2f: ImSet(Arg(0), ArgF(1), ArgF(2), 0.0f, 1.0f); break;
        case kFnSetVertexData4f: ImSet(Arg(0), ArgF(1), ArgF(2), ArgF(3), ArgF(4)); break;
        case kFnMakeSpace: r = Rewind(R32(kSegmentSize)); break;
        case kFnMakeRequestedSpace: r = Rewind(Arg(1)); break;
        case kFnBeginStateBig: {
            const uint32_t d = Dev();
            r = R32(d + kPut) + Arg(0) * 4 < R32(d + kLimit) + 0x200 ? R32(d + kPut) : Rewind(Arg(0) * 4 + 0x204);
            break;
        }
        case kFnSetVBlankCallback: {
            const uint32_t cb = Arg(0);
            gen();
            if (!g_vblank_data && (g_vblank_data = xbox_HeapAlloc(16, 16)) != 0) {
                std::memset(Host(g_vblank_data), 0, 16);
                xbox_SetVblankHook(VblankHook);
            }
            g_vblank_cb = cb;
            return 1;
        }
        case kFnSetBumpEnv: {
            const uint32_t st = Arg(0) & 3, type = Arg(1), value = Arg(2);
            gen();
            if (type >= 22 && type <= 27) g_bumpenv[st][type - 22] = value;
            return 1;
        }
        case kFnSetVsConstFast: {
            const uint32_t reg = g_ecx, src = g_edx, count = Arg(0) / 4;
            gen();
            if (kVsConstShadow && reg < 192 && src)
                std::memcpy(Host(kVsConstShadow + reg * 16), Host(src), std::min(count, 192 - reg) * 16);
            return 1;
        }
        case kFnSetFence: r = SetFence(); NoteFence(r); break;
        case kFnInsertFence: r = SetFence(); NoteFence(r); break;
        case kFnKickOff:
        case kFnKickOffAndWait:
        case kFnBlockOnTime:
        case kFnBlockOnFence:
        case kFnBlockOnResource:
        case kFnBlockOnResource2:
        case kFnBlockUntilNotBusy:
            if (addr == kFnBlockOnResource || addr == kFnBlockOnResource2 || addr == kFnBlockUntilNotBusy)
                WaitResource(Arg(0));
            else if (addr == kFnBlockOnTime || addr == kFnBlockOnFence) {
                if (addr == kFnBlockOnFence) PaceFence();
                xf::rq::Wait(FenceTicket(Arg(0)), xf::rq::kWaitFence);
            }
            else if (addr == kFnKickOffAndWait)
                xf::rq::Finish();
            GpuCaughtUp();
            break;
        case kFnIsBusy:
            r = xf::rq::Ran(xf::rq::Last()) ? 0 : 1;
            if (!r) GpuCaughtUp();
            break;
        case kFnIsFencePending:
            PaceFence();
            r = xf::rq::Ran(FenceTicket(Arg(0))) ? 0 : 1;
            if (!r) GpuCaughtUp();
            break;
        case kFnInsertCallback:
            xf::rq::Finish(xf::rq::kWaitCallback);
            GpuCaughtUp();
            if (Arg(1)) CallGuest(Arg(1), {Arg(2)});
            break;
        case kFnSetTileNoWait: {
            const uint32_t t = Arg(1), slot = Dev() + kTileTable + Arg(0) * 24;
            for (uint32_t i = 0; i < 6; i++) W32(slot + i * 4, t ? R32(t + i * 4) : 0);
            break;
        }
        default:
            gen();
            return 1;
    }
    if (addr != kFnCreateDevice) g_esp += 4 + 4 * nargs;
    g_eax = r;
    g_cpu.ours += Ticks() - t0;
    return 1;
}

extern "C" uint32_t xfront_SwapCount(void) { return g_swaps; }

extern "C" int xfront_OverlayPresent(void) {
    if (!g_active || !g_ready || !Dev()) return 0;
    if (GetTickCount() - g_last_swap_ms >= 50) Present(D(kBackBuffer));
    return 1;
}

#if __has_include("xfront_wide.h")
extern "C" int hpps_CutsceneBarsShown(void) { return GetTickCount64() - wide::g_bars_seen_ms.load() < 200; }
extern "C" int hpps_CutsceneBarsDir(void) { return wide::g_bars_dir.load(); }
extern "C" unsigned hpps_CutsceneBarsFor(void) {
    return hpps_CutsceneBarsShown() ? (unsigned)(GetTickCount64() - wide::g_bars_from_ms.load()) : 0u;
}
#endif
