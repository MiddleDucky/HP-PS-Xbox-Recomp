#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RECOMP_GENERATED_CODE
#include "recomp/gen/recomp_types.h"

extern void sub_000D9DD0_gen(void);

#define Q_MATRIX   0x04
#define Q_LIST     0x14
#define Q_SIZE     0x28
#define L_COUNT    0x2334
#define L_STRIDE   12
#define L_MAX      (L_COUNT / L_STRIDE)
#define NODE_RADIUS 0x24
#define NODE_NAME   0x28
#define CAM_FOCUS  0x0032026Cu

static int any_ptr(uint32_t p)
{
    return (p >= 0x00010000u && p < 0x04000000u) || (p >= 0x80000000u && p < 0x84000000u);
}

static int trace_on(void)
{
    static int v = -1;
    if (v < 0) {
        const char *e = getenv("RECOMP_COLL_TRACE");
        v = e && e[0] == '1';
    }
    return v;
}

#define CALLERS 32
static struct {
    uint32_t ret, list, n, calls, sum;
    float pos[3], size;
} g_seen[CALLERS];
static int g_nseen;
static ULONGLONG g_last_ms;

static uint32_t list_sum(uint32_t list, uint32_t n)
{
    uint32_t s = n;
    for (uint32_t i = 0; i < n; i++) s = s * 31u + MEM32(list + i * L_STRIDE + 4);
    return s;
}

static void list_names(uint32_t ret, uint32_t list, uint32_t n)
{
    fprintf(stderr, "[COLL] list %08X (from %08X) %u nodes:", list, ret, n);
    for (uint32_t i = 0; i < n && i < 80; i++) {
        uint32_t node = MEM32(list + i * L_STRIDE + 4), extra = MEM32(list + i * L_STRIDE + 8);
        uint32_t name = any_ptr(node) ? MEM32(node + NODE_NAME) : 0;
        fprintf(stderr, " %u:'%.40s' r%.0f e%08X", i, any_ptr(name) ? (const char *)XBOX_PTR(name) : "?",
                any_ptr(node) ? MEMF(node + NODE_RADIUS) : 0.0f, extra);
    }
    fprintf(stderr, n > 80 ? " ...\n" : "\n");
}

static void note(uint32_t ret, uint32_t q)
{
    uint32_t list = MEM32(q + Q_LIST), mat = MEM32(q + Q_MATRIX);
    uint32_t n = any_ptr(list) ? MEM32(list + L_COUNT) : 0;
    if (n > L_MAX) n = 0;
    int i;
    for (i = 0; i < g_nseen; i++)
        if (g_seen[i].ret == ret && g_seen[i].list == list) break;
    if (i == g_nseen) {
        if (g_nseen == CALLERS) return;
        memset(&g_seen[i], 0, sizeof g_seen[i]);
        g_seen[i].ret = ret, g_seen[i].list = list;
        g_nseen++;
    }
    g_seen[i].calls++;
    g_seen[i].n = n;
    g_seen[i].size = MEMF(q + Q_SIZE);
    if (any_ptr(mat))
        for (int k = 0; k < 3; k++) g_seen[i].pos[k] = MEMF(mat + 0x30 + 4 * k);
    uint32_t sum = any_ptr(list) ? list_sum(list, n) : 0;
    if (sum != g_seen[i].sum) {
        g_seen[i].sum = sum;
        list_names(ret, list, n);
    }
}

static void report(void)
{
    ULONGLONG now = GetTickCount64();
    if (now - g_last_ms < 1000) return;
    g_last_ms = now;
    fprintf(stderr, "[COLL] camera focus %.0f %.0f %.0f; callers:", MEMF(CAM_FOCUS), MEMF(CAM_FOCUS + 4),
            MEMF(CAM_FOCUS + 8));
    for (int i = 0; i < g_nseen; i++) {
        if (!g_seen[i].calls) continue;
        fprintf(stderr, " [%08X x%u list %08X n%u size %.1f at %.0f %.0f %.0f]", g_seen[i].ret, g_seen[i].calls,
                g_seen[i].list, g_seen[i].n, g_seen[i].size, g_seen[i].pos[0], g_seen[i].pos[1], g_seen[i].pos[2]);
        g_seen[i].calls = 0;
    }
    fprintf(stderr, "\n");
}

void sub_000D9DD0(void)
{
    if (trace_on()) {
        uint32_t ret = MEM32(g_esp), q = MEM32(g_esp + 4);
        if (any_ptr(q)) note(ret, q);
        report();
    }
    sub_000D9DD0_gen();
}

extern void sub_001701B0_gen(void);
extern void sub_00174B90_gen(void);

#define PROBE_NODES 48
static int g_cp_on;
static int g_cp_n;
static uint32_t g_cp_cur;
static const char *g_cp_tag;
static struct {
    uint32_t node;
    int box;
    int hit;
    float mid[3], half[3], line[3];
} g_cp[PROBE_NODES];

int hpps_CamProbeBegin(void)
{
    static ULONGLONG last;
    ULONGLONG now = GetTickCount64();
    if (now - last < 1000) return 0;
    last = now;
    g_cp_on = 1, g_cp_n = 0, g_cp_cur = 0;
    return 1;
}

void hpps_CamProbeTag(const char *tag)
{
    g_cp_on = 1, g_cp_n = 0, g_cp_cur = 0;
    g_cp_tag = tag;
}

void hpps_CamProbeEnd(const float from[4], const float to[4], const float left[4])
{
    g_cp_on = 0;
    fprintf(stderr, "%s from %.0f %.0f %.0f to %.0f %.0f %.0f left %.0f %.0f %.0f, %d nodes:",
            g_cp_tag ? g_cp_tag : "[CAMPROBE]", from[0], from[1], from[2], to[0], to[1], to[2], left[0], left[1],
            left[2], g_cp_n);
    g_cp_tag = NULL;
    for (int i = 0; i < g_cp_n; i++) {
        uint32_t b = g_cp[i].node, name = any_ptr(b) ? MEM32(b + NODE_NAME) : 0;
        fprintf(stderr, "\n  '%.40s' box %s mid %.0f %.0f %.0f half %.0f %.0f %.0f line %.0f %.0f %.0f hit %d",
                any_ptr(name) ? (const char *)XBOX_PTR(name) : "?",
                g_cp[i].box < 0 ? "-" : g_cp[i].box ? "in" : "OUT", g_cp[i].mid[0], g_cp[i].mid[1], g_cp[i].mid[2],
                g_cp[i].half[0], g_cp[i].half[1], g_cp[i].half[2], g_cp[i].line[0], g_cp[i].line[1], g_cp[i].line[2],
                g_cp[i].hit);
    }
    fprintf(stderr, "\n");
}

void sub_001701B0(void)
{
    uint32_t node = MEM32(g_esp + 4);
    int k = -1;
    if (g_cp_on && g_cp_n < PROBE_NODES) {
        k = g_cp_n++;
        memset(&g_cp[k], 0, sizeof g_cp[k]);
        g_cp[k].node = node, g_cp[k].box = -1;
        g_cp_cur = (uint32_t)k + 1;
    }
    sub_001701B0_gen();
    if (k >= 0) g_cp[k].hit = (int)(g_eax & 0xFF), g_cp_cur = 0;
}

void sub_00174B90(void)
{
    int k = g_cp_on && g_cp_cur ? (int)g_cp_cur - 1 : -1;
    if (k >= 0 && g_cp[k].box < 0) {
        for (int i = 0; i < 3; i++) {
            g_cp[k].mid[i] = any_ptr(g_esi) ? MEMF(g_esi + 4 * i) : 0;
            g_cp[k].half[i] = any_ptr(g_edi) ? MEMF(g_edi + 4 * i) : 0;
            g_cp[k].line[i] = any_ptr(g_eax) ? MEMF(g_eax + 4 * i) : 0;
        }
    }
    sub_00174B90_gen();
    if (k >= 0 && g_cp[k].box < 0) g_cp[k].box = (g_eax & 0xFF) != 0;
}

#define BLOCK_COUNT 0x0031FA80u
#define BLOCK_LIST  0x0031FA7Cu
#define BLOCK_TYPE  0x0031F630u
#define WALL_DEEP   5.0f
#define WALL_NODES  12
#define WALL_TRIS   4000
extern void sub_00173590(void);

static uint32_t g_wall_done[WALL_NODES];
static int g_wall_n;

static int wall_on(void)
{
    static int v = -1;
    if (v < 0) {
        const char *e = getenv("RECOMP_CAMWALL");
        v = !(e && e[0] == '0');
    }
    return v;
}

static const char *node_name(uint32_t node)
{
    const uint32_t s = any_ptr(node) ? MEM32(node + NODE_NAME) : 0;
    return any_ptr(s) ? (const char *)XBOX_PTR(s) : "?";
}

static void call_guest(void (*fn)(void), uint32_t top, int n, const uint32_t *args)
{
    const uint32_t s_esp = g_esp, s_eax = g_eax, s_ecx = g_ecx, s_edx = g_edx, s_ebx = g_ebx, s_esi = g_esi,
                   s_edi = g_edi, s_ebp = g_ebp;
    for (int i = n; i-- > 0;) top -= 4, MEM32(top) = args[i];
    top -= 4, MEM32(top) = 0;
    g_esp = top;
    fn();
    g_esp = s_esp, g_eax = s_eax, g_ecx = s_ecx, g_edx = s_edx, g_ebx = s_ebx, g_esi = s_esi, g_edi = s_edi;
    g_ebp = s_ebp;
}

static uint32_t coll_of(uint32_t node)
{
    const uint32_t res = MEM32(node + 0xE0);
    if (!any_ptr(res) || MEM8(res + 0x18) != 2) return 0;
    const uint32_t mesh = MEM32(res + 0x24), coll = any_ptr(mesh) ? MEM32(mesh + 0xC) : 0;
    return any_ptr(coll) && any_ptr(MEM32(coll)) && any_ptr(MEM32(coll + 0xC)) ? coll : 0;
}

static int node_matrix(uint32_t node, float m[16])
{
    if (MEM8(node) & 2) return 0;
    const uint32_t at = node + ((MEM32(node + 0x2C) & 1) + 1) * 0x40;
    for (int i = 0; i < 16; i++) m[i] = MEMF(at + 4 * i);
    return 1;
}

static void to_node(const float m[16], const float p[3], float out[3])
{
    const float d[3] = {p[0] - m[12], p[1] - m[13], p[2] - m[14]};
    for (int j = 0; j < 3; j++) {
        const float *row = m + 4 * j;
        const float l2 = row[0] * row[0] + row[1] * row[1] + row[2] * row[2];
        out[j] = l2 > 0 ? (d[0] * row[0] + d[1] * row[1] + d[2] * row[2]) / l2 : 0;
    }
}

static void to_world(const float m[16], const float p[3], float out[3])
{
    for (int i = 0; i < 3; i++) out[i] = p[0] * m[i] + p[1] * m[4 + i] + p[2] * m[8 + i] + m[12 + i];
}

static float inside_by(uint32_t box, const float p[3])
{
    float least = 1e30f;
    for (int i = 0; i < 3; i++) {
        const float d = MEMF(box + 0x10 + 4 * i) - fabsf(p[i] - MEMF(box + 4 * i));
        if (d < least) least = d;
    }
    return least;
}

static void wall_dump(uint32_t node, const float cam[3], const float focus[3], float in)
{
    const uint32_t coll = coll_of(node), res = MEM32(node + 0xE0);
    float m[16];
    if (!coll || !node_matrix(node, m)) return;
    MEM16(res + 0x2A) += 1;
    const uint32_t root = MEM32(coll), verts = MEM32(coll + 0xC);
    const uint32_t buf = (g_esp - 1024) & ~15u;
    float mid[3], wmid[3];
    for (int i = 0; i < 3; i++) mid[i] = MEMF(root + 4 * i);
    to_world(m, mid, wmid);
    fprintf(stderr, "[CAMWALL] the camera %.1f units inside '%.40s' (camera %.1f %.1f %.1f, focus %.1f %.1f %.1f): its "
            "collision, world space. Box middle %.1f %.1f %.1f half %.1f %.1f %.1f; matrix %.2f %.2f %.2f / %.2f %.2f "
            "%.2f / %.2f %.2f %.2f at %.1f %.1f %.1f; collision %08X: %08X %08X %08X %08X %08X\n", in, node_name(node),
            cam[0], cam[1], cam[2], focus[0], focus[1], focus[2], wmid[0], wmid[1], wmid[2], MEMF(root + 0x10),
            MEMF(root + 0x14), MEMF(root + 0x18), m[0], m[1], m[2], m[4], m[5], m[6], m[8], m[9], m[10], m[12], m[13],
            m[14], coll, MEM32(coll), MEM32(coll + 4), MEM32(coll + 8), MEM32(coll + 0xC), MEM32(coll + 0x10));
    uint32_t todo[64];
    int n = 0, leaves = 0, tris = 0, inside = 0, skipped = 0;
    todo[n++] = root;
    while (n > 0) {
        const uint32_t b = todo[--n], count = MEM32(b + 0xC) & 0x7FFFu;
        if (!count) {
            const uint32_t c = MEM32(b + 0x1C);
            if (any_ptr(c) && n <= 62) todo[n++] = c + 0x20, todo[n++] = c;
            else skipped++;
            continue;
        }
        if (count > 64 || !(MEM8(b + 0xD) & 0x80) || tris + (int)count > WALL_TRIS) {
            skipped++;
            continue;
        }
        const uint32_t args[2] = {b, buf};
        call_guest(sub_00173590, buf, 2, args);
        float lm[3], lw[3];
        for (int i = 0; i < 3; i++) lm[i] = MEMF(b + 4 * i);
        to_world(m, lm, lw);
        fprintf(stderr, "[CAMWALL] leaf %d: middle %.1f %.1f %.1f half %.1f %.1f %.1f, %u triangles, flags %04X\n",
                leaves++, lw[0], lw[1], lw[2], MEMF(b + 0x10), MEMF(b + 0x14), MEMF(b + 0x18), count, MEM16(b + 0xE));
        for (uint32_t t = 0; t < count; t++) {
            float w[3][3];
            int in_leaf = 1;
            for (int k = 0; k < 3; k++) {
                const uint32_t v = verts + 12u * MEM16(buf + 8 * t + 2 * k);
                float p[3];
                for (int j = 0; j < 3; j++) {
                    p[j] = MEMF(v + 4 * j);
                    if (fabsf(p[j] - MEMF(b + 4 * j)) > MEMF(b + 0x10 + 4 * j) + 0.5f) in_leaf = 0;
                }
                to_world(m, p, w[k]);
            }
            inside += in_leaf;
            fprintf(stderr, "[CAMWALL]   %.1f %.1f %.1f | %.1f %.1f %.1f | %.1f %.1f %.1f%s\n", w[0][0], w[0][1],
                    w[0][2], w[1][0], w[1][1], w[1][2], w[2][0], w[2][1], w[2][2],
                    in_leaf ? "" : "  (outside its leaf's box)");
            tris++;
        }
    }
    MEM16(res + 0x2A) -= 1;
    fprintf(stderr, "[CAMWALL] '%.40s': %d leaves, %d triangles, %d of them inside their leaf's box (the self-check)%s\n",
            node_name(node), leaves, tris, inside, skipped ? "; some of the tree skipped (too deep or too many)" : "");
}

int hpps_CamWallCheck(const float cam[3], const float focus[3])
{
    if (!wall_on() || g_wall_n >= WALL_NODES) return 0;
    const uint32_t n = MEM32(BLOCK_COUNT), list = MEM32(BLOCK_LIST);
    if (!any_ptr(list) || n > 1000) return 0;
    int wrote = 0;
    for (uint32_t i = 0; i < n && g_wall_n < WALL_NODES; i++) {
        const uint32_t node = MEM32(list + 4 * i);
        if (MEM8(BLOCK_TYPE + i) || !any_ptr(node)) continue;
        int done = 0;
        for (int k = 0; k < g_wall_n; k++) done |= g_wall_done[k] == node;
        const uint32_t coll = done ? 0 : coll_of(node);
        float m[16], pc[3], pf[3];
        if (!coll || !node_matrix(node, m)) continue;
        to_node(m, cam, pc);
        to_node(m, focus, pf);
        const float in = inside_by(MEM32(coll), pc);
        if (in <= WALL_DEEP || inside_by(MEM32(coll), pf) >= 0) continue;
        g_wall_done[g_wall_n++] = node;
        wall_dump(node, cam, focus, in);
        wrote = 1;
    }
    return wrote;
}
