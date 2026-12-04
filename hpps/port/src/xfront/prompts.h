#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_set>
#include <vector>
#include <ft2build.h>
#include FT_FREETYPE_H

#include "app/app.h"
#include "xgpu.h"

extern "C" int app_PromptsKbm(void);
extern "C" uint32_t app_PadInputKey(int pad_input);

namespace xf::prompts {

constexpr int kWheel = 100;

struct Button {
    uint32_t hash;
    int input;
    uint8_t r, g, b;
    const char* name;
    float scale;
};
inline const Button kButtons[] = {
    {0x40230B37u, kWheel, 0, 0, 0, "the face buttons (HUD, inventory)", 0.62f},
    {0x096BB5B1u, kWheel, 0, 0, 0, "the face buttons (HUD, a button held)", 0.62f},
    {0x8A5448DDu, kWheel, 0, 0, 0, "the face buttons (menus)", 0.62f},
    {0x2C81DF34u, 0, 0x4C, 0xB0, 0x2C, "A", 1.0f},
    {0xF271E68Du, 2, 0x2C, 0x58, 0xD0, "X", 1.0f},
    {0xFD4551AAu, 3, 0xE8, 0xC0, 0x20, "Y", 1.0f},
    {0xAE8CA95Au, 1, 0xD0, 0x2C, 0x2C, "B", 1.0f},
    {0x19A0D9FFu, 13, 0x90, 0x90, 0x90, "Back", 1.0f},
    {0xF9EBFCC5u, 6, 0x90, 0x90, 0x90, "LT", 0.62f},
    {0x189731D1u, 7, 0x90, 0x90, 0x90, "RT", 0.62f},
};
constexpr int kCount = int(sizeof kButtons / sizeof kButtons[0]);

inline uint32_t DecodedHash(const XgpuTexInfo* t) {
    const uint32_t n = t->width;
    const uint8_t* idx = static_cast<const uint8_t*>(t->level0);
    if (!idx || t->level0_bytes < n * n) return 0;
    uint32_t h = 2166136261u;
    for (uint32_t y = 0; y < n; y++)
        for (uint32_t x = 0; x < n; x++) {
            uint32_t a = 0;
            for (uint32_t bit = 0, o = 0; (1u << bit) < n; bit++) {
                a |= ((x >> bit) & 1u) << o++;
                a |= ((y >> bit) & 1u) << o++;
            }
            const uint32_t c = t->palette[idx[a]];
            const uint8_t px[4] = {uint8_t(c), uint8_t(c >> 8), uint8_t(c >> 16), uint8_t(c >> 24)};
            for (uint8_t v : px) h = (h ^ v) * 16777619u;
        }
    return h;
}

inline const Button* Match(const XgpuTexInfo* t) {
    if (t->code != 0x0B || !t->palette || t->linear || t->cube || t->width != t->height ||
        !(t->width == 32 || t->width == 64 || t->width == 128))
        return nullptr;
    const uint32_t h = DecodedHash(t);
    for (const Button& b : kButtons)
        if (b.hash == h) {
            static std::unordered_set<uint32_t> told;
            if (told.insert(h).second) std::fprintf(stderr, "[PROMPTS] %s found at %08X\n", b.name, t->data);
            return &b;
        }
    static const bool log = [] {
        const char* e = std::getenv("RECOMP_PROMPT_LOG");
        return e && e[0] == '1';
    }();
    if (log) {
        static std::unordered_set<uint32_t> told;
        if (told.insert(h).second)
            std::fprintf(stderr, "[PROMPTS] P8 %ux%u at %08X hash %08X (not a button here)\n", t->width, t->height, t->data, h);
    }
    return nullptr;
}

inline float RoundRect(float x, float y, float cx, float cy, float hx, float hy, float r) {
    const float qx = std::fabs(x - cx) - (hx - r), qy = std::fabs(y - cy) - (hy - r);
    const float out = std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - r;
    return std::clamp(0.5f - out, 0.0f, 1.0f);
}
inline void Over(uint8_t* px, float a, uint8_t r, uint8_t g, uint8_t b) {
    if (a <= 0.0f) return;
    const float da = px[3] / 255.0f, oa = a + da * (1 - a);
    auto mix = [&](uint8_t dst, uint8_t src) { return uint8_t((src * a + dst * da * (1 - a)) / oa + 0.5f); };
    px[0] = mix(px[0], b), px[1] = mix(px[1], g), px[2] = mix(px[2], r), px[3] = uint8_t(oa * 255 + 0.5f);
}

inline FT_Face BoldFace() {
    static FT_Library lib = nullptr;
    static FT_Face face = nullptr;
    static bool tried = false;
    if (tried) return face;
    tried = true;
    if (FT_Init_FreeType(&lib)) return nullptr;
#ifdef _WIN32
    static const char* kFiles[] = {"C:\\Windows\\Fonts\\arialbd.ttf", "C:\\Windows\\Fonts\\tahomabd.ttf",
                                   "C:\\Windows\\Fonts\\segoeuib.ttf"};
#else
    static const char* kFiles[] = {
        "/usr/share/fonts/liberation/LiberationSans-Bold.ttf", "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
        "/usr/share/fonts/TTF/LiberationSans-Bold.ttf", "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/noto/NotoSans-Bold.ttf", "/usr/share/fonts/google-noto/NotoSans-Bold.ttf"};
#endif
    for (const char* f : kFiles)
        if (!FT_New_Face(lib, f, 0, &face)) {
            std::fprintf(stderr, "[PROMPTS] key names in %s\n", f);
            return face;
        }
    face = nullptr;
    std::fprintf(stderr, "[PROMPTS] no bold font found: key names left out\n");
    return nullptr;
}

inline std::vector<uint8_t> LabelMask(const char* text, int size, int fit_w, int start_px) {
    std::vector<uint8_t> m(size_t(size) * size);
    FT_Face f = BoldFace();
    if (!f || !*text) return m;
    for (int px = std::max(start_px, 8);; px = std::max(px - 2, 8)) {
        if (FT_Set_Pixel_Sizes(f, 0, FT_UInt(px))) return m;
        long width = 0;
        for (const char* c = text; *c; c++)
            if (!FT_Load_Char(f, FT_ULong(uint8_t(*c)), FT_LOAD_DEFAULT)) width += f->glyph->advance.x;
        width >>= 6;
        if (width > fit_w && px > 8) continue;
        const long asc = f->size->metrics.ascender >> 6, desc = f->size->metrics.descender >> 6;
        long pen = (size - width) / 2;
        const long base = (size - (asc - desc)) / 2 + asc;
        for (const char* c = text; *c; c++) {
            if (FT_Load_Char(f, FT_ULong(uint8_t(*c)), FT_LOAD_RENDER)) continue;
            const FT_GlyphSlot g = f->glyph;
            const FT_Bitmap& b = g->bitmap;
            for (unsigned y = 0; y < b.rows; y++)
                for (unsigned x = 0; x < b.width; x++) {
                    const long qx = pen + g->bitmap_left + long(x), qy = base - g->bitmap_top + long(y);
                    if (qx < 0 || qy < 0 || qx >= size || qy >= size) continue;
                    uint8_t& o = m[size_t(qy) * size + size_t(qx)];
                    o = std::max(o, b.buffer[size_t(y) * size_t(b.pitch) + x]);
                }
            pen += g->advance.x >> 6;
        }
        return m;
    }
}

inline bool Key(std::vector<uint8_t>& px, int stride, int ox, int oy, int input, uint8_t r, uint8_t g, uint8_t b, float s) {
    constexpr int N = 128;
    constexpr float kMouse = 0.6f;
    auto rr = [](float fx, float fy, float k, float cx, float cy, float hx, float hy, float rad) {
        return RoundRect(fx, fy, 64 + (cx - 64) * k, 64 + (cy - 64) * k, hx * k, hy * k, rad * k);
    };
    const uint32_t vk = app_PadInputKey(input);
    if (!vk) return false;
    const bool mouse = vk == 0x01 || vk == 0x02 || vk == 0x04;
    const float ms = s * kMouse;
    auto at = [&](int x, int y) { return &px[(size_t(oy + y) * stride + ox + x) * 4]; };
    for (int y = 0; y < N; y++) {
        for (int x = 0; x < N; x++) {
            uint8_t* o = at(x, y);
            const float fx = x + 0.5f, fy = y + 0.5f;
            Over(o, rr(fx, fy, s, 64, 64, 62, 62, 62), 0x20, 0x1C, 0x18);
            Over(o, rr(fx, fy, s, 64, 64, 58, 58, 58), 0xE8, 0xDC, 0xB0);
            const float hl =
                std::clamp(1.0f - std::hypot(fx - (64 - 18 * s), fy - (64 - 20 * s)) / (60 * s), 0.0f, 1.0f) * 0.45f;
            auto lift = [hl](uint8_t c) { return uint8_t(c + (255 - c) * hl + 0.5f); };
            Over(o, rr(fx, fy, s, 64, 64, 49, 49, 49), lift(r), lift(g), lift(b));
            if (!mouse) continue;
            const float u = 64 + (fx - 64) / ms, v = 64 + (fy - 64) / ms;
            Over(o, rr(fx, fy, ms, 64, 64, 40, 58, 38), 0x20, 0x1C, 0x18);
            Over(o, rr(fx, fy, ms, 64, 64, 34, 52, 32), 0xFF, 0xFC, 0xF4);
            const bool lit = vk == 0x04 ? std::fabs(u - 64) < 7 && v > 20 && v < 52 : (vk == 0x01 ? u < 62 : u > 66) && v < 58;
            if (lit) Over(o, rr(fx, fy, ms, 64, 64, 34, 52, 32), uint8_t(r * 0.6f), uint8_t(g * 0.6f), uint8_t(b * 0.6f));
            if (std::fabs(fy - (64 + (60 - 64) * ms)) < std::max(2.5f * ms, 0.75f) && std::fabs(u - 64) < 34)
                Over(o, 1.0f, 0x20, 0x1C, 0x18);
            if (std::fabs(fx - 64) < std::max(2.0f * ms, 0.75f) && v > 12 && v < 60) Over(o, 1.0f, 0x20, 0x1C, 0x18);
        }
    }
    if (!mouse) {
        std::string label = app::KeyName(vk);
        if (label == "Escape") label = "Esc";
        else if (label == "Backspace") label = "Bksp";
        else if (label == "CapsLock") label = "Caps";
        else if (label == "Mouse4") label = "M4";
        else if (label == "Mouse5") label = "M5";
        const std::vector<uint8_t> m = LabelMask(label.c_str(), N, int(78 * s), int((label.size() == 1 ? 60 : 34) * s));
        const bool light = 0.299f * r + 0.587f * g + 0.114f * b > 160;
        const int sh = std::max(1, int(3 * s + 0.5f));
        if (!light)
            for (int y = sh; y < N; y++)
                for (int x = sh; x < N; x++) {
                    const uint8_t c = m[size_t(y - sh) * N + x - sh];
                    if (c) Over(at(x, y), c / 255.0f * 0.8f, 0x20, 0x1C, 0x18);
                }
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                const uint8_t c = m[size_t(y) * N + x];
                if (!c) continue;
                if (light) Over(at(x, y), c / 255.0f, 0x22, 0x1E, 0x18);
                else Over(at(x, y), c / 255.0f, 0xFF, 0xFF, 0xFF);
            }
    }
    return true;
}

inline uint32_t KeysOf(const Button& b) {
    if (b.input != kWheel) return app_PadInputKey(b.input);
    return app_PadInputKey(0) ^ app_PadInputKey(1) << 8 ^ app_PadInputKey(2) << 16 ^ app_PadInputKey(3) << 24;
}

inline int Replace(const Button& pb, XgpuTexImage* out) {
    if (!app_PromptsKbm()) return 0;
    static std::vector<uint8_t> px;
    uint32_t w = 128;
    if (pb.input == kWheel) {
        w = 256;
        px.assign(size_t(w) * w * 4, 0);
        bool any = Key(px, 256, 0, 0, 3, 0xE8, 0xC0, 0x20, pb.scale);
        any |= Key(px, 256, 128, 0, 1, 0xD0, 0x2C, 0x2C, pb.scale);
        any |= Key(px, 256, 0, 128, 0, 0x4C, 0xB0, 0x2C, pb.scale);
        any |= Key(px, 256, 128, 128, 2, 0x2C, 0x58, 0xD0, pb.scale);
        if (!any) return 0;
    } else {
        px.assign(size_t(w) * w * 4, 0);
        if (!Key(px, 128, 0, 0, pb.input, pb.r, pb.g, pb.b, pb.scale)) return 0;
    }
    std::fprintf(stderr, "[PROMPTS] %s drawn as %s\n", pb.name, pb.input == kWheel ? "keys" : app::KeyName(KeysOf(pb)));
    out->width = out->height = w;
    out->bgra = px.data();
    return 1;
}

inline uint32_t Version(const Button& pb) {
    const uint32_t v = app_PromptsKbm() ? (KeysOf(pb) * 2654435761u) | 1u : 0u;
    static uint32_t last[kCount] = {};
    static bool seen[kCount] = {};
    const int i = int(&pb - kButtons);
    if (i >= 0 && i < kCount && (!seen[i] || last[i] != v)) {
        if (seen[i])
            std::fprintf(stderr, "[PROMPTS] %s: now %s (uploaded again where next drawn)\n", pb.name,
                         v ? "the keys" : "the game's buttons");
        seen[i] = true, last[i] = v;
    }
    return v;
}

}
