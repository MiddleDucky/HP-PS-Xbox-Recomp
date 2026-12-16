#pragma once
#include <atomic>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <set>
#include <unordered_map>

#include "app/app.h"
#include "render_queue.h"
#include "xgpu.h"

extern "C" int hpps_MenuMovie(void);
extern "C" int hpps_LoadingScreen(void);
extern "C" int hpps_TitleMenuUp(void);
extern "C" int hpps_TitleOptionsDrawing(void);
extern "C" int hpps_TextIconData(uint32_t pixels);
extern "C" void hpps_TextIconDump(void);
extern "C" void hpps_CircleDraw(float angle);

namespace xf {
namespace wide {
inline std::atomic<unsigned long long> g_bars_seen_ms{0};
inline std::atomic<unsigned long long> g_bars_from_ms{0};
inline std::atomic<int> g_bars_dir{0};
inline float g_bars_in = 0;

constexpr uint32_t kRsBlendEnable = 59, kRsColorWrite = 67, kRsZEnable = 143, kRsStencilEnable = 144;

struct Frame {
    uint32_t scene = 0;
    bool was_live = false;
    bool wiped = false;
    bool backdrop = false;
    bool title_wide = false;
    float vp_y = 0, vp_h = 0;
    float view_y = 0, view_h = 0;
    bool panel = false;
    float panel_r[4] = {};
    float track[4] = {};
    float bar_top = 0;
};
inline Frame g_wf;
inline float g_fw = 640, g_fh = 480;

struct HudSeen {
    uint32_t tex;
    float r[4];
};
inline HudSeen g_hud_seen[64];
inline uint32_t g_hud_next = 0;
inline bool HudKnown(uint32_t tex, const float* r) {
    for (const HudSeen& h : g_hud_seen)
        if (h.tex == tex && std::fabs(h.r[0] - r[0]) <= 1 && std::fabs(h.r[1] - r[1]) <= 1 &&
            std::fabs(h.r[2] - r[2]) <= 1 && std::fabs(h.r[3] - r[3]) <= 1)
            return true;
    return false;
}
inline void HudRemember(uint32_t tex, const float* r) {
    if (!tex || HudKnown(tex, r)) return;
    HudSeen& h = g_hud_seen[g_hud_next++ % 64];
    h.tex = tex;
    std::memcpy(h.r, r, sizeof(h.r));
}

inline bool Live(const Frame& wf) {
    if (wf.backdrop) return false;
    return wf.scene >= 16 || (wf.was_live && wf.scene >= 1 && !wf.wiped);
}

inline int CopiedPosition(const XgpuProgram& pr) {
    int reg = -1, writes = 0;
    for (uint32_t i = 0; i < pr.ninsn && i < 136; i++) {
        const uint32_t t1 = pr.code[i * 4 + 1], t2 = pr.code[i * 4 + 2], t3 = pr.code[i * 4 + 3];
        const uint32_t ilu = t1 >> 25 & 7, mac = t1 >> 21 & 15;
        const bool use_ilu = (t3 >> 2 & 1) != 0;
        const uint32_t omask = t3 >> 12 & 15;
        const bool to_opos = (t3 >> 11 & 1) && omask && (t3 >> 3 & 15) == 0 && ((use_ilu && ilu) || (!use_ilu && mac));
        const bool to_r12 = !use_ilu && mac && mac != 13 && (t3 >> 20 & 15) == 12 && (t3 >> 24 & 15);
        if (!to_opos && !to_r12) continue;
        writes++;
        const uint32_t sa = (t1 >> 6 & 3) << 6 | (t1 >> 4 & 3) << 4 | (t1 >> 2 & 3) << 2 | (t1 & 3);
        if (to_opos && !use_ilu && mac == 1 && (t2 >> 26 & 3) == 2 && sa == 0x1B && !(t1 >> 8 & 1) && omask == 15)
            reg = int(t1 >> 9 & 15);
        else
            reg = -1;
    }
    return writes == 1 ? reg : -1;
}

struct Pos {
    const uint8_t* base = nullptr;
    uint32_t stride = 0;
};
inline uint32_t Vertex(const XgpuDraw& x, uint32_t i) {
    return x.indices ? uint32_t(int32_t(x.indices[i]) + x.base_vertex) : x.start + i;
}
inline bool PosRect(const XgpuDraw& x, const Pos& p, float* r) {
    if (!p.base || !x.count) return false;
    r[0] = r[1] = 1e30f, r[2] = r[3] = -1e30f;
    for (uint32_t i = 0; i < x.count && i < 4096; i++) {
        float v[2];
        std::memcpy(v, p.base + size_t(Vertex(x, i)) * p.stride, 8);
        if (!std::isfinite(v[0]) || !std::isfinite(v[1])) return false;
        r[0] = std::min(r[0], v[0]), r[1] = std::min(r[1], v[1]), r[2] = std::max(r[2], v[0]), r[3] = std::max(r[3], v[1]);
    }
    return true;
}
inline bool PosFirst(const XgpuDraw& x, const Pos& p, float* f) {
    if (!p.base || !x.count) return false;
    std::memcpy(f, p.base + size_t(Vertex(x, 0)) * p.stride, 8);
    return std::isfinite(f[0]) && std::isfinite(f[1]);
}
inline bool OneQuad(const XgpuDraw& x) {
    return (x.count == 4 && (x.prim == 8 || x.prim == 6 || x.prim == 7)) || (x.count == 6 && x.prim == 5);
}

struct TexDesc {
    uint32_t format = 0, width = 0, height = 0;
};
inline bool Describe(const XgpuTexture& t, TexDesc& d) {
    if (!t.host) return false;
    d.format = t.format >> 8 & 0xFF;
    if (t.size) {
        d.width = (t.size & 0xFFF) + 1, d.height = (t.size >> 12 & 0xFFF) + 1;
    } else {
        d.width = 1u << (t.format >> 20 & 15), d.height = 1u << (t.format >> 24 & 15);
    }
    return true;
}

inline void MatMul(const float* a, const float* b, float* o) {
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) {
            float s = 0;
            for (int k = 0; k < 4; k++) s += a[r * 4 + k] * b[k * 4 + c];
            o[r * 4 + c] = s;
        }
}

inline void Crop(float fw, float fh, float vy, float vh, float out[4]) {
    out[0] = out[1] = out[2] = out[3] = 0;
    if (vh < fh) {
        out[1] = vy;
        out[3] = vh;
        out[2] = fw * vh / fh;
    }
    out[0] = (fw - out[2]) * 0.5f;
}

inline std::unordered_map<uint32_t, std::chrono::steady_clock::time_point> g_spun;
constexpr auto kSpunFor = std::chrono::milliseconds(1000);

inline void Squeeze(XgpuDraw& x, float sx, float ax, float sy = 1.0f, float ay = 0.0f) {
    x.squeeze = sx;
    x.squeeze_anchored = 1;
    x.squeeze_x_at = ax;
    x.squeeze_y = sy;
    x.squeeze_y_at = ay;
}

inline bool Draw(XgpuDraw& x) {
    if (app::LiveAspect() != app::AspectMode::Wide) return true;
    const float fw = g_fw, fh = g_fh;
    if (float(x.rt.width) != fw || float(x.rt.height) != fh) return true;
    Frame& wf = g_wf;
    if (x.vp.x == 0 && float(x.vp.w) == fw && x.vp.y > 0 && x.vp.y <= 48) wf.vp_y = float(x.vp.y), wf.vp_h = float(x.vp.h);
    const uint32_t tex = x.stages[0].tex.host ? x.stages[0].tex.data : 0;
    const bool prog = (x.vertex_shader & 1) != 0;
    const bool rhw = !prog && (x.vertex_shader & 0x00E) == 0x004;
    const bool fixed_transform = !prog && !rhw;
    Pos pos;
    if (prog) {
        const int reg = x.program ? CopiedPosition(*x.program) : -1;
        if (reg >= 0) {
            const XgpuAttr& a = x.program->attr[reg];
            if (a.data && (a.format & 15) == 2 && (a.format >> 4) >= 2) pos.base = a.data, pos.stride = a.stride;
        }
    } else {
        pos.base = x.vertices, pos.stride = x.stride;
    }
    float r[4];
    bool flat = !fixed_transform && PosRect(x, pos, r);
    if (flat && rhw) {
        const float kx = x.pos_scale[0] > 0 ? x.pos_scale[0] : 1.0f, ky = x.pos_scale[1] > 0 ? x.pos_scale[1] : 1.0f;
        r[0] *= kx, r[2] *= kx, r[1] *= ky, r[3] *= ky;
    }
    bool marker = false;
    if (fixed_transform) {
        float wv[16], m[16];
        MatMul(x.world, x.view, wv);
        MatMul(wv, x.proj, m);
        const XgpuViewport& v = x.vp;
        const float vw = float(v.w ? v.w : uint32_t(fw)), vh = float(v.h ? v.h : uint32_t(fh));
        if (std::fabs(m[3]) > 1e-6f || std::fabs(m[7]) > 1e-6f || std::fabs(m[11]) > 1e-6f || !(m[15] > 0.0f)) {
            static const float kMenuX = std::nextafter(std::nextafter(2.4f, 3.0f), 3.0f);
            const bool menu = x.proj[0] == kMenuX && x.proj[5] == 3.2f;
            if (std::fabs(x.proj[5] - 3.2f) < 0.01f) {
                static uint32_t told;
                static float last[5];
                const float now[5] = {wv[12], wv[13], wv[14], x.proj[0], x.proj[5]};
                bool moved = false;
                for (int k = 0; k < 5; k++)
                    if (std::fabs(now[k] - last[k]) > 0.01f * std::max(1.0f, std::fabs(last[k]))) moved = true;
                if (moved && told < 600) {
                    told++;
                    std::memcpy(last, now, sizeof now);
                    std::fprintf(stderr, "[BOOK3D] camera space %.1f %.1f %.1f, proj x %.4f y %.4f%s (scene draws %u, fill %d)\n",
                                 now[0], now[1], now[2], now[3], now[4], menu ? " (menu tag)" : "", wf.scene,
                                 int(wf.wiped));
                }
            }
            if (!menu || !(m[15] > 1e-6f)) {
                wf.scene++;
                return true;
            }
            const float px = (m[12] / m[15] + 1) * 0.5f * vw + float(v.x);
            const float py = (1 - m[13] / m[15]) * 0.5f * vh + float(v.y);
            r[0] = r[2] = px;
            r[1] = r[3] = py;
            flat = true;
        }
        float p[4];
        if (!flat && PosRect(x, pos, p)) {
            r[0] = r[1] = 1e30f, r[2] = r[3] = -1e30f;
            for (int k = 0; k < 4; k++) {
                const float qx = p[k & 1 ? 2 : 0], qy = p[k & 2 ? 3 : 1];
                const float sx = ((qx * m[0] + qy * m[4] + m[12]) / m[15] + 1) * 0.5f * vw + float(v.x);
                const float sy = (1 - (qx * m[1] + qy * m[5] + m[13]) / m[15]) * 0.5f * vh + float(v.y);
                r[0] = std::min(r[0], sx), r[2] = std::max(r[2], sx);
                r[1] = std::min(r[1], sy), r[3] = std::max(r[3], sy);
            }
            float f[2];
            if (OneQuad(x) && PosFirst(x, pos, f)) {
                const float fx = ((f[0] * m[0] + f[1] * m[4] + m[12]) / m[15] + 1) * 0.5f * vw + float(v.x);
                const float fy = (1 - (f[0] * m[1] + f[1] * m[5] + m[13]) / m[15]) * 0.5f * vh + float(v.y);
                marker = fx > r[0] + 0.5f || fy > r[1] + 0.5f;
                if (marker) hpps_CircleDraw(std::atan2(fy - (r[1] + r[3]) * 0.5f, fx - (r[0] + r[2]) * 0.5f));
                if (tex) {
                    const auto now = std::chrono::steady_clock::now();
                    if (marker) {
                        auto [it, added] = g_spun.insert_or_assign(tex, now);
                        static uint32_t told;
                        if (added && told < 32) {
                            told++;
                            std::fprintf(stderr, "[WIDE] turned quad, a mark on the scene: t0 %08X rect %.0f %.0f %.0f %.0f\n",
                                         tex, r[0], r[1], r[2], r[3]);
                        }
                    } else if (auto it = g_spun.find(tex); it != g_spun.end()) {
                        if (now - it->second <= kSpunFor) marker = true;
                        else g_spun.erase(it);
                    }
                }
            }
        } else if (!flat) {
            r[0] = r[2] = fw * 0.5f;
            r[1] = r[3] = fh * 0.5f;
        }
        flat = true;
    }
    if (!flat) return true;
    if (!tex) {
        static std::set<uint64_t> told;
        const uint64_t key = uint64_t(int(r[1])) << 32 | uint64_t(int(r[3])) << 16 | uint64_t(int(r[2] - r[0]) & 0xFFFF);
        if (told.size() < 48 && told.insert(key).second)
            std::fprintf(stderr, "[WIDE] untextured 2D rect %.2f %.2f %.2f %.2f in viewport %u %u %u %u (verts %u, prim %u)\n",
                         r[0], r[1], r[2], r[3], x.vp.x, x.vp.y, x.vp.w, x.vp.h, x.count, x.prim);
    }
    if (r[0] <= 1.0f && r[2] >= fw - 1.0f) {
        if (!tex) {
            const float vt = float(x.vp.y), vb = float(x.vp.y + (x.vp.h ? x.vp.h : uint32_t(fh)));
            if (r[1] <= vt + 1.0f && r[3] >= vb - 1.0f && !x.rs[kRsBlendEnable]) {
                const uint32_t cw = x.rs[kRsColorWrite];
                const bool paints = (cw & 0x00010101u) == 0x00010101u && !x.rs[kRsStencilEnable];
                static std::set<uint64_t> told;
                const uint64_t key = uint64_t(cw) << 8 | uint64_t(x.rs[kRsStencilEnable] != 0) << 1 | (x.rs[kRsZEnable] != 0);
                if (told.size() < 16 && told.insert(key).second)
                    std::fprintf(stderr, "[WIDE] opaque fill over the frame: colour writes %08X stencil %u z %u%s -> %s (scene draws %u)\n",
                                 cw, x.rs[kRsStencilEnable], x.rs[kRsZEnable], Live(wf) ? " over gameplay" : "",
                                 paints ? "hides the scene" : "scene stays", wf.scene);
                if (paints) wf.scene = 0, wf.wiped = true;
            }
            if (r[3] - r[1] < fh * 0.25f && (r[1] <= vt + 1.0f || r[3] >= vb - 1.0f)) {
                const float in = std::min(r[3], vb) - std::max(r[1], vt);
                if (in > 2.0f) {
                    if (in > g_bars_in + 0.5f) g_bars_dir = 1;
                    else if (in < g_bars_in - 0.5f) g_bars_dir = -1;
                    g_bars_in = in;
                    const unsigned long long now = GetTickCount64();
                    if (now - g_bars_seen_ms.load() >= 200) g_bars_from_ms = now;
                    g_bars_seen_ms = now;
                }
                if (!app::Get().cutscene_bars) {
                    static bool told;
                    if (!told) {
                        told = true;
                        std::fprintf(stderr, "[WIDE] cutscene bars off: the title's two bars are not drawn (counted in "
                                             "[XF]'s left out, 2 a frame; drawn slid out also in gameplay)\n");
                    }
                    return false;
                }
                const float h = r[3] - r[1];
                if (h > 1.0f) {
                    const bool top = r[1] <= vt + 1.0f;
                    if (!top) wf.bar_top = wf.bar_top > 0 ? std::min(wf.bar_top, r[1]) : r[1];
                    Squeeze(x, 1.0f, fw * 0.5f, (h + 2.0f) / h, top ? r[3] : r[1]);
                    static int told;
                    if (told++ < 2)
                        std::fprintf(stderr, "[WIDE] cutscene bar (%s) rows %.2f-%.2f in viewport %.0f-%.0f: drawn to its edge\n",
                                     top ? "top" : "bottom", r[1], r[3], vt, vb);
                }
                return true;
            }
            return true;
        }
        if (Live(wf)) return true;
        TexDesc td;
        const bool described = Describe(x.stages[0].tex, td);
        {
            static std::set<uint32_t> told;
            if (told.size() < 64 && told.insert(tex).second && described)
                std::fprintf(stderr, "[WIDE] picture across the frame, a backdrop: t0 %08X format %02X %ux%u blend %u rect %.0f %.0f %.0f %.0f (scene draws %u, fill %d)\n",
                             tex, td.format, td.width, td.height, x.rs[kRsBlendEnable], r[0], r[1], r[2], r[3], wf.scene,
                             int(wf.wiped));
        }
        if (x.rs[kRsBlendEnable]) return true;
        wf.backdrop = true;
        const bool movie = hpps_MenuMovie() && described && td.format == 0x24 && td.width == 640 && td.height == 480;
        const bool title = hpps_TitleMenuUp() && r[3] - r[1] >= fh * 0.9f;
        if (app::Get().wide_menus && (movie || title || (hpps_LoadingScreen() && r[3] - r[1] >= fh * 0.9f))) {
            if (movie || title) wf.title_wide = true;
            Squeeze(x, 1.0f, fw * 0.5f, 4.0f / 3.0f, (r[1] + r[3]) * 0.5f);
            return true;
        }
    }
    if (Live(wf) && r[2] - r[0] >= fw * 0.5f && r[3] - r[1] >= fh * 0.5f) {
        for (int i = 0; i < 4; ++i)
            wf.panel_r[i] = !wf.panel ? r[i] : i < 2 ? std::min(wf.panel_r[i], r[i]) : std::max(wf.panel_r[i], r[i]);
        wf.panel = true;
    }
    const float mx = (r[0] + r[2]) * 0.5f, my = (r[1] + r[3]) * 0.5f;
    const bool on_panel = wf.panel && mx >= wf.panel_r[0] && mx <= wf.panel_r[2] && my >= wf.panel_r[1] && my <= wf.panel_r[3];
    if (!Live(wf) && !wf.backdrop && OneQuad(x) && tex) {
        TexDesc d;
        if (Describe(x.stages[0].tex, d) && r[2] - r[0] >= 2.0f * float(d.width) && r[3] - r[1] >= 2.0f * float(d.height))
            return true;
    }
    const bool live = Live(wf);
    const float vy = wf.vp_h > 0 ? wf.vp_y : wf.view_h > 0 ? wf.view_y : 0;
    const float vh = wf.vp_h > 0 ? wf.vp_h : wf.view_h > 0 ? wf.view_h : fh;
    float gc[4];
    Crop(fw, fh, vy, vh, gc);
    const float gx = gc[2] > 0 ? gc[0] : 0;
    const bool centred = std::fabs(mx - fw * 0.5f) <= 16.0f;
    const bool left = !centred && r[0] < fw / 3 && r[2] <= fw * 2 / 3;
    const bool right = !centred && r[0] >= fw / 3 && r[2] > fw * 2 / 3;
    const bool icon = tex && hpps_TextIconData(tex);
    const bool on_track = wf.track[2] > wf.track[0] && r[1] >= wf.track[1] - 2 && r[3] <= wf.track[3] + 2 &&
                          mx >= wf.track[0] - 2 && mx <= wf.track[2] + 2;
    if (live && centred && !icon && r[2] - r[0] >= 3 * (r[3] - r[1]))
        wf.track[0] = r[0], wf.track[1] = r[1], wf.track[2] = r[2], wf.track[3] = r[3];
    float anchor = fw * 0.5f;
    const bool title_line = !live && wf.title_wide && (!centred || hpps_TitleOptionsDrawing());
    if (title_line) anchor = r[0];
    const bool hud_kept = !live && !wf.backdrop && !wf.wiped && !wf.panel && tex && (left || right) && !icon &&
                          HudKnown(tex, r);
    if (hud_kept) anchor = left ? gx + fw * (12.0f / 640.0f) * 4.0f : fw - gx;
    if (live) {
        if (icon || (on_track && !centred) || on_panel) anchor = fw * 0.5f;
        else if (marker) anchor = mx;
        else if (left) anchor = gx + fw * (12.0f / 640.0f) * 4.0f;
        else if (right) anchor = fw - gx;
        else anchor = mx;
        if (!icon && !(on_track && !centred) && !on_panel && !marker && (left || right)) HudRemember(tex, r);
    }
    {
        static std::set<int> told;
        const int kind = hud_kept ? 9 : title_line ? 8 : !live ? 0 : icon ? 1 : on_track ? 2 : on_panel ? 3 : marker ? 4 : left ? 5 : right ? 6 : 7;
        static const char* const kNames[] = {"menu / 4:3 screen: about the middle", "icon in a line: about the middle",
                                             "on the HUD's track: about the middle", "on a panel: about the middle",
                                             "mark on the scene: about itself", "left HUD: kept from the left edge",
                                             "right HUD: kept from the right edge", "gameplay 2D: about itself",
                                             "title line on the 16:9 backdrop: from its left edge",
                                             "gameplay HUD on a frame with no scene: kept at its side"};
        if (told.insert(kind).second)
            std::fprintf(stderr, "[WIDE] 2D %s, e.g. t0 %08X rect %.0f %.0f %.0f %.0f -> 3/4 about column %.1f\n",
                         kNames[kind], tex, r[0], r[1], r[2], r[3], anchor);
    }
    Squeeze(x, 0.75f, anchor);
    if (wf.bar_top > 0 && tex) {
        const bool crosses = r[1] < wf.bar_top && r[3] > wf.bar_top;
        const bool sub_line = (centred || icon) && r[1] >= fh * 0.5f && r[3] <= wf.bar_top;
        if (crosses || sub_line) {
            x.clip[0] = 0, x.clip[1] = wf.bar_top, x.clip[2] = fw, x.clip[3] = fh;
            static int told;
            if (told++ < 3)
                std::fprintf(stderr, "[WIDE] subtitle %s the bottom bar (top row %.1f): rect %.0f %.0f %.0f %.0f clipped to it\n",
                             crosses ? "crossing" : "above", wf.bar_top, r[0], r[1], r[2], r[3]);
        }
    }
    return true;
}

inline void Present(const XgpuSurface& f) {
    if (f.width && f.height) g_fw = float(f.width), g_fh = float(f.height);
    const bool on = app::LiveAspect() == app::AspectMode::Wide;
    Frame& wf = g_wf;
    const bool live = Live(wf);
    {
        static uint32_t told;
        if (on && live != wf.was_live && told < 400) {
            told++;
            std::fprintf(stderr, "[WIDE] HUD layout: %s (scene draws %u, backdrop %d, opaque fill %d)\n",
                         live ? "gameplay" : "menu / 4:3", wf.scene, int(wf.backdrop), int(wf.wiped));
        }
    }
    float cr[4] = {};
    if (on && wf.vp_h > 0) Crop(g_fw, g_fh, wf.vp_y, wf.vp_h, cr);
    {
        static float last[4] = {-1, -1, -1, -1};
        if (std::memcmp(last, cr, sizeof cr)) {
            std::memcpy(last, cr, sizeof cr);
            if (cr[2] > 0)
                std::fprintf(stderr, "[WIDE] shown: the viewport's rows %.0f-%.0f, columns %.0f-%.0f (overscan left out)\n",
                             cr[1], cr[1] + cr[3], cr[0], cr[0] + cr[2]);
            else
                std::fprintf(stderr, "[WIDE] shown: the whole frame\n");
        }
    }
    {
        std::array<float, 4> c4{cr[0], cr[1], cr[2], cr[3]};
        xf::rq::Run([c4] { xgpu_present_crop(c4.data()); });
    }
    Frame next;
    next.was_live = live;
    next.view_y = wf.vp_y, next.view_h = wf.vp_h;
    wf = next;
}

namespace loading {
inline int g_tag;
inline const void* Match(const XgpuTexInfo* t) {
    if (t->code != 0x0B || t->width != 512 || t->height != 512 || t->dxt || t->cube) return nullptr;
    if (app::LiveAspect() != app::AspectMode::Wide || !app::Get().wide_menus || !hpps_LoadingScreen()) return nullptr;
    return &g_tag;
}
inline void Edit(const void*, const XgpuTexInfo*, uint32_t face, uint32_t level, uint32_t w, uint32_t h, void* pixels,
                 uint32_t bytes) {
    if (face || level || w != 512 || h != 512 || bytes < 512u * 512u * 4u) return;
    uint8_t* px = static_cast<uint8_t*>(pixels);
    const uint32_t pitch = 512 * 4;
    auto lum = [&](uint32_t x, uint32_t y) {
        const uint8_t* q = &px[size_t(y) * pitch + x * 4];
        return (q[0] + q[1] + q[2]) / 3;
    };
    uint32_t line = 0, below = 0;
    for (uint32_t x = 60; x < 450; x++) line += lum(x, 431), below += lum(x, 437);
    if (!(line > 390 * 30 && line > below * 4)) return;
    const uint32_t y0 = 420, y1 = 437;
    for (uint32_t x = 40; x < 472; x++) {
        const uint8_t* a = &px[size_t(y0) * pitch + x * 4];
        const uint8_t* b = &px[size_t(y1) * pitch + x * 4];
        for (uint32_t y = y0 + 1; y < y1; y++) {
            uint8_t* q = &px[size_t(y) * pitch + x * 4];
            const uint32_t t = (y - y0) * 256 / (y1 - y0);
            for (int c = 0; c < 4; c++) q[c] = uint8_t((a[c] * (256 - t) + b[c] * t) >> 8);
        }
    }
    static bool told;
    if (!told) told = true, std::fprintf(stderr, "[LOAD] painted loading bar track left out of the loading picture\n");
}
}

}
}
