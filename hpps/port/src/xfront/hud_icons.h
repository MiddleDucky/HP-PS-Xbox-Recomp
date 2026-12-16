#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <atomic>
#include <mutex>
#include <unordered_set>
#include <vector>

#include "xgpu.h"

namespace xf {
namespace hud_icons {

struct Icon {
    uint64_t print;
    uint32_t w, h;
    uint8_t black;
    const char* name;
};
inline const Icon kIcons[] = {
    {0x92C02F99436A70A5ull, 32, 32, 48, "Flipendo hand (HUD)"},
    {0xBE85753668B2E20Dull, 128, 128, 48, "Flipendo hand (spellbook)"},
    {0xEBBB67849B43242Cull, 128, 128, 16, "Bertie Bott's bag"},
    {0x5B754CD7697AD91Cull, 32, 32, 48, "R button prompt (spellbook)"},
};

inline const Icon kSprite{0, 0, 0, 48, "2D sprite"};
inline std::mutex g_sprite_m;
inline std::unordered_set<uint32_t> g_sprites;
inline std::atomic<uint32_t> g_sprite_gen{0};

inline void NoteDraw(const XgpuDraw& x) {
    const XgpuStage& st = x.stages[0];
    if (x.vertex_shader != 0x242 || !st.tex.data || !st.tex.palette) return;
    if (x.proj[3] != 0.0f || x.proj[7] != 0.0f || x.proj[11] != 0.0f || x.proj[15] != 1.0f) return;
    std::lock_guard<std::mutex> l(g_sprite_m);
    if (g_sprites.insert(st.tex.data).second) g_sprite_gen.fetch_add(1, std::memory_order_relaxed);
}
inline uint32_t Rematch() { return g_sprite_gen.load(std::memory_order_relaxed); }
inline bool IsSprite(uint32_t data) {
    std::lock_guard<std::mutex> l(g_sprite_m);
    return g_sprites.count(data) != 0;
}

inline void Soften(uint8_t* px, uint32_t w, uint32_t h) {
    const uint8_t kBlack = 48, kClear = 8, kSolid = 224;
    const int R = 2;
    const size_t n = size_t(w) * h;
    auto mx = [&](size_t i) { return std::max({px[i * 4], px[i * 4 + 1], px[i * 4 + 2]}); };
    for (size_t i = 0; i < n; i++)
        if (px[i * 4 + 3] < 48 && mx(i) < kBlack) px[i * 4 + 3] = 0;
    auto lum = [](float b, float g, float r) { return 0.114f * b + 0.587f * g + 0.299f * r; };
    for (int pass = 0; pass < 3; pass++) {
        std::vector<uint8_t> src(px, px + n * 4);
        auto clear = [&](uint32_t x, uint32_t y) { return src[(size_t(y) * w + x) * 4 + 3] < kClear; };
        for (uint32_t y = 0; y < h; y++)
            for (uint32_t x = 0; x < w; x++) {
                const size_t i = size_t(y) * w + x;
                const uint8_t* s = &src[i * 4];
                if (s[3] < kClear || std::max({s[0], s[1], s[2]}) >= kBlack) continue;
                const bool rim = (x > 0 && clear(x - 1, y)) || (x + 1 < w && clear(x + 1, y)) ||
                                 (y > 0 && clear(x, y - 1)) || (y + 1 < h && clear(x, y + 1));
                if (!rim) continue;
                uint32_t sum[3] = {}, k = 0;
                for (int dy = -R; dy <= R; dy++)
                    for (int dx = -R; dx <= R; dx++) {
                        const int nx = int(x) + dx, ny = int(y) + dy;
                        if (nx < 0 || ny < 0 || nx >= int(w) || ny >= int(h)) continue;
                        const uint8_t* q = &src[(size_t(ny) * w + uint32_t(nx)) * 4];
                        if (q[3] < kSolid || std::max({q[0], q[1], q[2]}) < kBlack) continue;
                        for (int c = 0; c < 3; c++) sum[c] += q[c];
                        k++;
                    }
                if (!k) continue;
                float ref[3];
                for (int c = 0; c < 3; c++) ref[c] = float(sum[c]) / float(k);
                const float l = lum(s[0], s[1], s[2]), lr = std::max(lum(ref[0], ref[1], ref[2]), 1.0f);
                uint8_t* p = px + i * 4;
                for (int c = 0; c < 3; c++) p[c] = uint8_t(ref[c] + 0.5f);
                p[3] = uint8_t(float(s[3]) * std::clamp(l / lr, 0.0f, 1.0f) + 0.5f);
            }
    }
    std::vector<uint8_t> src(px, px + n * 4);
    auto clear = [&](uint32_t x, uint32_t y) { return src[(size_t(y) * w + x) * 4 + 3] < kClear; };
    for (uint32_t y = 0; y < h; y++)
        for (uint32_t x = 0; x < w; x++) {
            const size_t i = size_t(y) * w + x;
            if (src[i * 4 + 3] < kClear || std::max({src[i * 4], src[i * 4 + 1], src[i * 4 + 2]}) >= kBlack) continue;
            const int k = (x == 0 || clear(x - 1, y)) + (x + 1 == w || clear(x + 1, y)) + (y == 0 || clear(x, y - 1)) +
                          (y + 1 == h || clear(x, y + 1));
            if (k >= 3) px[i * 4 + 3] = 0;
        }
}

inline uint64_t Mix(uint64_t v) {
    v = (v ^ (v >> 33)) * 0xFF51AFD7ED558CCDull;
    v = (v ^ (v >> 33)) * 0xC4CEB9FE1A85EC53ull;
    return v ^ (v >> 33);
}

inline const void* Match(const XgpuTexInfo* t) {
    if (t->code != 0x0B || !t->palette || !t->level0 || t->cube || t->width > 256 || t->height > 256) return nullptr;
    const uint32_t n = t->width * t->height;
    if (t->level0_bytes < n) return nullptr;
    auto sprite = [&]() -> const void* {
        if (!IsSprite(t->data)) return nullptr;
        static int told;
        if (told++ < 200)
            std::fprintf(stderr, "[ICON] sprite %ux%u at %08X: drawn without its painted dark rim and faint border\n",
                         t->width, t->height, t->data);
        return &kSprite;
    };
    bool size_known = false;
    for (const Icon& i : kIcons) size_known |= i.w == t->width && i.h == t->height;
    if (!size_known || t->width > 128 || t->height > 128) return sprite();
    const uint32_t* pal = static_cast<const uint32_t*>(t->palette);
    const uint8_t* idx = static_cast<const uint8_t*>(t->level0);
    uint64_t print = 0;
    for (uint32_t k = 0; k < n; k++) print += Mix(pal[idx[k]]);
    for (const Icon& i : kIcons)
        if (i.print == print && i.w == t->width && i.h == t->height) {
            static uint32_t told;
            if (!(told & 1u << (&i - kIcons))) {
                told |= 1u << (&i - kIcons);
                std::fprintf(stderr, "[ICON] %s at %08X: drawn without its dark edge\n", i.name, t->data);
            }
            return &i;
        }
    return sprite();
}

inline void Unshadow(uint8_t* px, uint32_t w, uint32_t h, uint8_t black) {
    const int R = 3;
    const uint8_t kSolid = 224, kClear = 8;
    const size_t n = size_t(w) * h;
    std::vector<uint8_t> good(n), shadow(n);
    std::vector<uint32_t> todo;
    for (size_t i = 0; i < n; i++) {
        const uint8_t* p = px + i * 4;
        good[i] = p[3] >= kSolid && std::max({p[0], p[1], p[2]}) >= black;
        if (p[3] < kClear) shadow[i] = 1, todo.push_back(uint32_t(i));
    }
    while (!todo.empty()) {
        const uint32_t i = todo.back();
        todo.pop_back();
        const uint32_t x = i % w, y = i / w;
        const uint32_t next[4] = {x > 0 ? i - 1 : i, x + 1 < w ? i + 1 : i, y > 0 ? i - w : i, y + 1 < h ? i + w : i};
        for (uint32_t j : next)
            if (!shadow[j] && !good[j]) shadow[j] = 1, todo.push_back(j);
    }
    std::vector<uint8_t> src(px, px + n * 4);
    auto lum = [](float b, float g, float r) { return 0.114f * b + 0.587f * g + 0.299f * r; };
    for (uint32_t y = 0; y < h; y++)
        for (uint32_t x = 0; x < w; x++) {
            const size_t i = size_t(y) * w + x;
            if (!shadow[i]) continue;
            uint32_t sum[3] = {}, k = 0;
            for (int dy = -R; dy <= R; dy++)
                for (int dx = -R; dx <= R; dx++) {
                    const int nx = int(x) + dx, ny = int(y) + dy;
                    if (nx < 0 || ny < 0 || nx >= int(w) || ny >= int(h)) continue;
                    const size_t j = size_t(ny) * w + uint32_t(nx);
                    if (!good[j]) continue;
                    for (int c = 0; c < 3; c++) sum[c] += src[j * 4 + c];
                    k++;
                }
            uint8_t* p = px + i * 4;
            if (!k) {
                p[3] = 0;
                continue;
            }
            float ref[3];
            for (int c = 0; c < 3; c++) ref[c] = float(sum[c]) / float(k);
            const float l = lum(src[i * 4], src[i * 4 + 1], src[i * 4 + 2]), lr = std::max(lum(ref[0], ref[1], ref[2]), 1.0f);
            for (int c = 0; c < 3; c++) p[c] = uint8_t(ref[c] + 0.5f);
            p[3] = uint8_t(float(src[i * 4 + 3]) * std::clamp(l / lr, 0.0f, 1.0f) + 0.5f);
        }
    auto clear = [&](uint32_t x, uint32_t y) {
        uint8_t* p = px + (size_t(y) * w + x) * 4;
        if (std::max({p[0], p[1], p[2]}) < 16) p[3] = 0;
    };
    for (uint32_t x = 0; x < w; x++) clear(x, 0), clear(x, h - 1);
    for (uint32_t y = 0; y < h; y++) clear(0, y), clear(w - 1, y);
}

inline void Edit(const void* tag, uint32_t w, uint32_t h, void* pixels, uint32_t bytes) {
    if (w < 2 || h < 2 || bytes < w * h * 4) return;
    if (tag == &kSprite) Soften(static_cast<uint8_t*>(pixels), w, h);
    else Unshadow(static_cast<uint8_t*>(pixels), w, h, static_cast<const Icon*>(tag)->black);
}

inline bool Is(const void* tag) {
    return tag == &kSprite ||
           (tag >= static_cast<const void*>(kIcons) && tag < static_cast<const void*>(kIcons + std::size(kIcons)));
}

}
}
