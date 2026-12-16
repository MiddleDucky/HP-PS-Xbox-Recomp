#pragma once

extern "C" {
extern volatile uint32_t g_deep __attribute__((weak));
void xdeep_frame(void) __attribute__((weak));
uint32_t xdeep_frame_no(void) __attribute__((weak));
void xlog(int ch, const char* fmt, ...) __attribute__((weak, format(printf, 2, 3)));
const char* xdeep_name(uint32_t va) __attribute__((weak));
uint32_t mem_alloc_of(uint32_t pa, uint32_t* start) __attribute__((weak));
}

namespace deep {

enum : uint32_t { kD3d = 1u << 4, kDraw = 1u << 5, kPush = 1u << 6, kXgpu = 1u << 7, kCheck = 1u << 8 };

inline uint32_t On() { return &g_deep ? g_deep : 0; }

#define DLOG(...) (xlog ? xlog(1  , __VA_ARGS__) : (void)(std::fprintf(stderr, __VA_ARGS__), std::fputc('\n', stderr)))

inline uint32_t Frame() { return xdeep_frame_no ? xdeep_frame_no() : g_swaps; }

const char* FnName(uint32_t addr) {
    for (const auto& n : kD3dNames)
        if (n.addr == addr) return n.name;
    return "D3D?";
}

void XgpuLine(const char* line) { DLOG("%s", line); }
void SyncXgpu() {
    static uint32_t last = ~0u;
    const uint32_t m = (On() & kXgpu ? XGPU_DLOG_CALLS : 0) | (On() & kCheck ? XGPU_DLOG_CHECK : 0);
    if (m == last) return;
    last = m;
    xgpu_set_debug_log(m, XgpuLine);
}

inline bool Ram(uint32_t va, uint32_t n = 4) {
    const uint32_t hi = va >> 28, off = va & 0x0FFFFFFFu;
    if (hi != 0 && hi != 8 && hi != 0xF) return false;
    return off >= 0x1000 && off < 0x04000000u && 0x04000000u - off >= n;
}

thread_local uint32_t t_d3d_depth;
struct CallNote { uint32_t addr, esp, ra; };

CallNote D3dEnter(uint32_t addr, uint32_t nargs) {
    CallNote c{addr, g_esp, R32(g_esp)};
    char a[160];
    size_t k = 0;
    a[0] = 0;
    for (uint32_t i = 0; i < nargs && i < 12 && k + 12 < sizeof a; i++)
        k += size_t(std::snprintf(a + k, sizeof a - k, "%s%08X", i ? " " : "", Arg(int(i))));
    const char* caller = xdeep_name ? xdeep_name(c.ra) : nullptr;
    DLOG("[D3D] f%u %*s> %s (%08X) from %08X%s%s ecx %08X edx %08X args %s", Frame(), int(2 * t_d3d_depth), "",
         FnName(addr), addr, c.ra, caller ? " " : "", caller ? caller : "", g_ecx, g_edx, nargs ? a : "-");
    t_d3d_depth++;
    return c;
}

void D3dLeave(const CallNote& c, bool ours) {
    if (t_d3d_depth) t_d3d_depth--;
    DLOG("[D3D] f%u %*s< %s = %08X (%s), esp %+d", Frame(), int(2 * t_d3d_depth), "", FnName(c.addr), g_eax,
         ours ? "xfront" : "the game's XDK body", int(g_esp - c.esp));
}

uint32_t g_pb_from = 0;

const char* MethodName(uint32_t m) {
    switch (m) {
        case 0x0000: return "SET_OBJECT";
        case 0x0100: return "NO_OPERATION";
        case 0x0B00: return "SET_TRANSFORM_PROGRAM";
        case 0x0B80: return "SET_TRANSFORM_CONSTANT";
        case 0x17FC: return "SET_BEGIN_END";
        case 0x1800: return "ARRAY_ELEMENT16";
        case 0x1808: return "ARRAY_ELEMENT32";
        case 0x1810: return "DRAW_ARRAYS";
        case 0x1818: return "INLINE_ARRAY";
        case 0x1E9C: return "SET_TRANSFORM_PROGRAM_LOAD";
        case 0x1EA0: return "SET_TRANSFORM_PROGRAM_START";
        case 0x1EA4: return "SET_TRANSFORM_CONSTANT_LOAD";
        default: return "";
    }
}

void Push(const char* why) {
    const uint32_t d = Dev();
    if (!d) return;
    const uint32_t start = R32(d + kRingStart), end = R32(d + kRingEnd), put = R32(d + kPut);
    if (!g_pb_from || g_pb_from < start || g_pb_from > end) g_pb_from = start;
    if (put < g_pb_from) g_pb_from = start;
    if (!(On() & (kPush | kCheck)) || put == g_pb_from) {
        g_pb_from = put;
        return;
    }
    const bool show = On() & kPush;
    if (!Ram(g_pb_from, put - g_pb_from)) {
        if (On() & kCheck) DLOG("ERR check: f%u pushbuffer %08X-%08X (ring %08X-%08X) not in RAM", Frame(), g_pb_from, put, start, end);
        g_pb_from = put;
        return;
    }
    if (show) DLOG("[PB] f%u %s: %u dwords %08X-%08X", Frame(), why, (put - g_pb_from) / 4, g_pb_from, put);
    uint32_t a = g_pb_from, guard = 0;
    while (a + 4 <= put && guard++ < 200000) {
        const uint32_t h = R32(a);
        if ((h & 0xE0000003u) == 0x20000000u || (h & 3u) == 1u || (h & 3u) == 2u || h == 0x00020000u) {
            if (show)
                DLOG("[PB]   %08X: %s %08X", a, h == 0x00020000u ? "return" : (h & 3u) == 2u ? "call" : "jump",
                     h == 0x00020000u ? 0 : (h & 3u) ? (h & ~3u) : (h & 0x1FFFFFFCu));
            a += 4;
            continue;
        }
        const uint32_t type = h & 0xE0030003u;
        if (type != 0 && type != 0x40000000u) {
            if (On() & kCheck)
                DLOG("ERR check: f%u pushbuffer header %08X at %08X is no method, jump, call or return (corrupted or "
                     "not a header: the decode stops here)", Frame(), h, a);
            break;
        }
        const uint32_t method = h & 0x1FFCu, sub = (h >> 13) & 7u, count = (h >> 18) & 0x7FFu;
        const bool same = type == 0x40000000u;
        if (a + 4 + count * 4 > put) {
            if (On() & kCheck)
                DLOG("ERR check: f%u pushbuffer method %04X at %08X wants %u dwords, %u are written", Frame(), method, a, count,
                     (put - a - 4) / 4);
            break;
        }
        if (show) {
            char data[120];
            size_t k = 0;
            data[0] = 0;
            for (uint32_t i = 0; i < count && i < 12 && k + 10 < sizeof data; i++)
                k += size_t(std::snprintf(data + k, sizeof data - k, "%s%08X", i ? " " : "", R32(a + 4 + i * 4)));
            const char* nm = MethodName(method);
            DLOG("[PB]   %08X: sub %u %04X%s%s x%u%s: %s%s", a, sub, method, *nm ? " " : "", nm, count,
                 same ? " (same method)" : "", data, count > 12 ? " ..." : "");
        }
        a += 4 + count * 4;
    }
    g_pb_from = put;
}

XgpuDraw g_prev;
uint32_t g_prev_frame = ~0u, g_draw_no = 0;

bool BadF(float v, float lim) { return !std::isfinite(v) || std::fabs(v) > lim; }

void Matrix(const char* name, const float* m, const float* old, bool full) {
    if (!full && !std::memcmp(m, old, 64)) return;
    DLOG("[DRAW]     %s: %g %g %g %g | %g %g %g %g | %g %g %g %g | %g %g %g %g", name, m[0], m[1], m[2], m[3], m[4], m[5],
         m[6], m[7], m[8], m[9], m[10], m[11], m[12], m[13], m[14], m[15]);
    if (On() & kCheck)
        for (int i = 0; i < 16; i++)
            if (BadF(m[i], 1e8f)) {
                DLOG("ERR check: f%u d%u %s matrix element %d is %g (NaN, infinite or huge: corrupted?)", Frame(), g_draw_no, name, i, m[i]);
                break;
            }
}

void Dwords(const char* label, const uint32_t* now, const uint32_t* old, uint32_t n, bool full) {
    char line[440];
    size_t k = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (!full && now[i] == old[i]) continue;
        if (!full && !now[i] && !old[i]) continue;
        if (full && !now[i]) continue;
        k += size_t(std::snprintf(line + k, sizeof line - k, " %u=%X", i, now[i]));
        if (k > 380) {
            DLOG("[DRAW]     %s:%s", label, line);
            k = 0;
        }
    }
    if (k) DLOG("[DRAW]     %s:%s", label, line);
}

uint32_t GuestOf(const void* p) { return uint32_t(reinterpret_cast<uintptr_t>(p) - uintptr_t(g_xbox_mem_offset)); }

void Draw(const XgpuDraw& x, bool up, uint32_t fn) {
    const uint32_t f = Frame();
    const bool full = f != g_prev_frame;
    if (full) g_prev_frame = f, g_draw_no = 0;
    g_draw_no++;
    const bool show = On() & kDraw, check = On() & kCheck;
    const uint32_t vva = x.vertices && !up ? GuestOf(x.vertices) : 0;
    if (show) {
        DLOG("[DRAW] f%u d%u %s (%08X)%s: prim %u start %u count %u %s base %d %s %08X stride %u vertices %s%08X",
             f, g_draw_no, FnName(fn), fn, full ? " (frame's first: whole state)" : "", x.prim, x.start, x.count,
             x.indices ? "indexed" : "not indexed", x.base_vertex, (x.vertex_shader & 1) ? "program" : "FVF", x.vertex_shader,
             x.stride, up ? "(UP data) " : "", vva);
        DLOG("[DRAW]     rt %08X %ux%u zs %08X %ux%u vp %u,%u %ux%u z %g..%g zscale %g ss %g,%g pos_scale %g,%g pixel "
             "program %u lights %02X squeeze %g", x.rt.data, x.rt.width, x.rt.height, x.zs.data, x.zs.width, x.zs.height,
             x.vp.x, x.vp.y, x.vp.w, x.vp.h, x.vp.min_z, x.vp.max_z, x.zscale, x.ss_offset[0], x.ss_offset[1],
             x.pos_scale[0], x.pos_scale[1], x.pixel_program, x.light_enable, x.squeeze);
        Dwords("render states", x.rs, g_prev.rs, 166, full);
        for (int s = 0; s < 4; s++) {
            const XgpuStage &st = x.stages[s], &ps = g_prev.stages[s];
            if (full || std::memcmp(&st.tex, &ps.tex, sizeof st.tex))
                DLOG("[DRAW]     stage %d texture %08X format %08X size %08X palette %s", s, st.tex.data, st.tex.format,
                     st.tex.size, st.tex.palette ? "yes" : "none");
            char label[24];
            std::snprintf(label, sizeof label, "stage %d states", s);
            Dwords(label, st.tss, ps.tss, 32, full);
            std::snprintf(label, sizeof label, "stage %d matrix", s);
            if (st.tex.data) Matrix(label, st.matrix, ps.matrix, full);
        }
        Matrix("world", x.world, g_prev.world, full);
        Matrix("view", x.view, g_prev.view, full);
        Matrix("proj", x.proj, g_prev.proj, full);
        if (full || std::memcmp(x.material, g_prev.material, sizeof x.material))
            Dwords("material", reinterpret_cast<const uint32_t*>(x.material), reinterpret_cast<const uint32_t*>(g_prev.material), 17, true);
        for (int l = 0; l < 8; l++)
            if ((x.light_enable >> l & 1) && (full || std::memcmp(x.lights[l], g_prev.lights[l], sizeof x.lights[l]))) {
                char label[16];
                std::snprintf(label, sizeof label, "light %d", l);
                Dwords(label, x.lights[l], g_prev.lights[l], 26, true);
            }
        if (x.indices && x.count) {
            char ib[120];
            size_t k = 0;
            for (uint32_t i = 0; i < x.count && i < 16 && k + 8 < sizeof ib; i++)
                k += size_t(std::snprintf(ib + k, sizeof ib - k, "%s%u", i ? " " : "", x.indices[i]));
            DLOG("[DRAW]     indices: %s%s", ib, x.count > 16 ? " ..." : "");
        }
        if (x.vertices && x.stride && !(x.vertex_shader & 1)) {
            const uint32_t first = x.indices ? 0 : x.start;
            for (uint32_t v = 0; v < 3 && v < x.count; v++) {
                const uint8_t* p = x.vertices + size_t(first + v) * x.stride;
                if (vva && !Ram(GuestOf(p), std::min<uint32_t>(x.stride, 64))) break;
                char vb[300];
                size_t k = 0;
                for (uint32_t i = 0; i + 4 <= x.stride && i < 64 && k + 20 < sizeof vb; i += 4) {
                    uint32_t u;
                    std::memcpy(&u, p + i, 4);
                    float fl;
                    std::memcpy(&fl, &u, 4);
                    k += size_t(std::snprintf(vb + k, sizeof vb - k, i < 16 ? " %08X(%g)" : " %08X", u, fl));
                }
                DLOG("[DRAW]     vertex %u:%s", first + v, vb);
            }
        }
    }
    if (check) {
        auto bad = [&](const char* what, uint32_t a, uint32_t b = 0) {
            DLOG("ERR check: f%u d%u %s: %s %08X %08X", f, g_draw_no, FnName(fn), what, a, b);
        };
        if (x.prim < 1 || x.prim > 10) bad("primitive type no title sends", x.prim);
        if (!x.count || x.count > 1000000) bad("vertex / index count none or absurd", x.count);
        if (x.vertices && !(x.vertex_shader & 1) && (!x.stride || x.stride > 512)) bad("stride 0 or over 512", x.stride);
        if (x.rt.data && !Ram(x.rt.data)) bad("render target outside RAM", x.rt.data);
        if (x.zs.data && !Ram(x.zs.data)) bad("depth buffer outside RAM", x.zs.data);
        for (int s = 0; s < 4; s++)
            if (x.stages[s].tex.data && !Ram(x.stages[s].tex.data)) bad("texture outside RAM (stage, address)", uint32_t(s), x.stages[s].tex.data);
        if (!show) {
            const float* ms[3] = {x.world, x.view, x.proj};
            static const char* const nm[3] = {"world", "view", "proj"};
            for (int m = 0; m < 3; m++)
                for (int i = 0; i < 16; i++)
                    if (BadF(ms[m][i], 1e8f)) {
                        DLOG("ERR check: f%u d%u %s matrix element %d is %g", f, g_draw_no, nm[m], i, ms[m][i]);
                        break;
                    }
        }
        if (vva && !Ram(vva)) bad("vertex data outside RAM", vva);
        uint32_t maxi = 0, nv = x.indices ? 0 : x.start + x.count;
        if (x.indices) {
            for (uint32_t i = 0; i < x.count && i < 1000000; i++) maxi = std::max<uint32_t>(maxi, x.indices[i]);
            nv = uint32_t(int32_t(maxi) + x.base_vertex) + 1;
        }
        if (vva && Ram(vva) && x.stride && !(x.vertex_shader & 1) && mem_alloc_of) {
            uint32_t at = 0;
            const uint32_t pa = vva & 0x03FFFFFFu, bytes = mem_alloc_of(pa, &at);
            if (bytes && uint64_t(pa) + uint64_t(nv) * x.stride > uint64_t(at) + bytes)
                DLOG("ERR check: f%u d%u %s: vertex %u (largest index %u, base %d) reads past its buffer's allocation "
                     "%08X+%X (stride %u)", f, g_draw_no, FnName(fn), nv - 1, maxi, x.base_vertex, at, bytes, x.stride);
        }
        if (x.vertices && x.stride >= 12 && !(x.vertex_shader & 1)) {
            const uint32_t first = x.indices ? 0 : x.start, n = std::min<uint32_t>(x.indices ? nv : x.count, 4096);
            for (uint32_t v = 0; v < n; v++) {
                const uint8_t* p = x.vertices + size_t(first + v) * x.stride;
                if (vva && !Ram(GuestOf(p), 12)) break;
                float pos[3];
                std::memcpy(pos, p, 12);
                if (BadF(pos[0], 1e7f) || BadF(pos[1], 1e7f) || BadF(pos[2], 1e7f)) {
                    DLOG("ERR check: f%u d%u %s: vertex %u position %g %g %g (NaN, infinite or huge: corrupted vertex "
                         "data?)", f, g_draw_no, FnName(fn), first + v, pos[0], pos[1], pos[2]);
                    break;
                }
            }
        }
    }
    g_prev = x;
}

}
