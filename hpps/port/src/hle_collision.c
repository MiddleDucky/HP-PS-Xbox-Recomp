#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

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

void hpps_CamProbeEnd(const float from[4], const float to[4], const float left[4])
{
    g_cp_on = 0;
    fprintf(stderr, "[CAMPROBE] from %.0f %.0f %.0f to %.0f %.0f %.0f left %.0f %.0f %.0f, %d nodes:", from[0],
            from[1], from[2], to[0], to[1], to[2], left[0], left[1], left[2], g_cp_n);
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
