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

#define ARG(i)  MEM32(g_esp + 4 + 4 * (i))
#define ARGF(i) MEMF(g_esp + 4 + 4 * (i))

static int trace_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char *t = getenv("RECOMP_ANIM_TRACE");
        on = t && *t && *t != '0';
    }
    return on;
}

static void trace(void)
{
    enum { kSeen = 4096 };
    static uint32_t seen[kSeen][5];
    static int n;
    uint32_t caller = MEM32(g_esp), anim = ARG(1), first = ARG(2), last = ARG(3), rate = ARG(4);
    for (int i = 0; i < n; i++) {
        if (seen[i][0] == caller && seen[i][1] == anim && seen[i][2] == first && seen[i][3] == last &&
            seen[i][4] == rate)
            return;
    }
    if (n < kSeen) {
        seen[n][0] = caller, seen[n][1] = anim, seen[n][2] = first, seen[n][3] = last, seen[n][4] = rate;
        n++;
    }
    uint32_t set = ARG(0);
    int named = set >= 0x80000000u && set < 0x84000000u;
    fprintf(stderr, "[ANIM] %8.2f s from %08X set %08X '%.24s' data %08X anim %u frames %u-%u rate %g blend %g\n",
            GetTickCount64() / 1000.0, caller, set, named ? (const char *)XBOX_PTR(set + 0x1C) : "?",
            named ? MEM32(set + 0x14) : 0, anim, first, last, ARGF(4), ARGF(5));
}

static float door_speed(void)
{
    static float k = -1;
    if (k < 0) {
        const char *e = getenv("RECOMP_DOOR_SPEED");
        k = e && *e ? (float)atof(e) : 1.8f;
        if (!(k > 0)) k = 1;
    }
    return k;
}

extern uint32_t hpps_BookOpenSpeed(void);
extern uint32_t hpps_PageTurnSpeed(void);

#define BOOK_OPEN      0x0032E94Cu
#define BOOK_CLOSE     0x0032E950u
#define PAGE_FORWARDS  0x0032E968u
#define PAGE_BACKWARDS 0x0032E96Cu

static uint32_t book_speed(uint32_t caller, uint32_t set, const char **what)
{
    if (caller < 0x00033000u || caller >= 0x00044000u || !set) return 100;
    if (set == MEM32(BOOK_OPEN)) return *what = "cover opening", hpps_BookOpenSpeed();
    if (set == MEM32(BOOK_CLOSE)) return *what = "cover closing", hpps_BookOpenSpeed();
    if (set == MEM32(PAGE_FORWARDS)) return *what = "page forwards", hpps_PageTurnSpeed();
    if (set == MEM32(PAGE_BACKWARDS)) return *what = "page backwards", hpps_PageTurnSpeed();
    return 100;
}

static void book_pose_trace(void)
{
    static uint32_t told;
    static float last[12];
    const uint32_t screen = MEM32(0x0032E974u);
    if (!screen || told >= 400) return;
    const uint32_t model = MEM32(0x0032E938u), pages = MEM32(0x0032E954u), set = MEM32(0x0032E94Cu);
    const uint32_t timer = MEM32(0x00356C5Cu);
    uint32_t inst = 0;
    if (set && MEM16(set + 0xC)) inst = MEM32(MEM32(set + 0x10));
    const float now[12] = {
        (float)screen, (float)(int16_t)MEM16(0x003307A8u), (float)(int16_t)MEM16(0x0033079Au), MEMF(0x0032E928u),
        model ? MEMF(model + 0x78) : 0.0f, model ? MEMF(model + 0xB8) : 0.0f, pages ? MEMF(pages + 0xB8) : 0.0f,
        inst ? (float)MEM32(inst + 0x10) : -1.0f, inst ? MEMF(inst + 0x20) : 0.0f, inst ? MEMF(inst + 0x24) : 0.0f,
        inst ? MEMF(inst + 0x1C) : 0.0f, timer ? (float)MEM8(timer + 0x20) : -1.0f};
    if (!memcmp(now, last, sizeof now)) return;
    memcpy(last, now, sizeof now);
    told++;
    fprintf(stderr, "[BOOKPOSE] screen %u sub %d/%d cam z %.1f | model z %.2f world %.2f pages %.2f | cover anim %08X "
            "mode %d frames %u-%u rate %.2f start %.3f pause %.3f | clock %.3f timer paused %d\n",
            screen, (int)now[1], (int)now[2], now[3], now[4], now[5], now[6], inst, (int)now[7],
            inst ? MEM16(inst + 0x18) : 0, inst ? MEM16(inst + 0x1A) : 0, now[10], now[8], now[9],
            MEMF(0x0036EA9Cu), (int)now[11]);
}

void hpps_BookSlide(void)
{
    book_pose_trace();
    static float last = -195.0f;
    const float x = MEMF(0x32E928u), d = x - last;
    last = x;
    if (x <= -195.0f || x >= -107.0f || fabsf(fabsf(d) - 4.0f) > 0.01f) return;
    if (hpps_BookOpenSpeed() == 100) return;
    const uint32_t book = MEM32(0x32E934u);
    if (!book) return;
    const float end = d > 0 ? -107.0f : -195.0f;
    MEMF(0x32E928u) = end;
    MEMF(book + 0x78) = end;
    MEMF(book + 0xB8) = end;
    last = end;
    static int n;
    if (n++ < 40) fprintf(stderr, "[BOOK] slide %s: the book now %s at once, as the Folio Magi's\n",
                          d > 0 ? "in" : "out", d > 0 ? "in place" : "out of view");
}

extern void sub_00037B80_gen(void);
extern void sub_000462A0_gen(void);
static int32_t book_page_held = -1;
#define BOOK_SCREEN   MEM32(0x0032E974u)
#define BOOK_SUBSTATE MEM16(0x003307A8u)
void sub_00037B80(void)
{
    if (BOOK_SCREEN == 8 && BOOK_SUBSTATE <= 1) {
        book_page_held = (int16_t)ARG(0);
        fprintf(stderr, "[BOOK] page %d asked while the book still opens (sub-state %u, camera z %.0f): held until "
                "it is open\n", (int)book_page_held, (unsigned)BOOK_SUBSTATE, MEMF(0x0032E928u));
        g_esp += 4;
        return;
    }
    sub_00037B80_gen();
}
extern void sub_0016ACB0(void);
static void book_place_now(uint32_t obj, const char *what)
{
    if (!obj || !(MEM8(obj) & 2)) return;
    const uint32_t s_esp = g_esp, s_eax = g_eax, s_ebx = g_ebx, s_ecx = g_ecx, s_edx = g_edx, s_esi = g_esi,
                   s_edi = g_edi, s_ebp = g_ebp;
    g_esp = (g_esp - 256u) & ~15u;
    g_esp -= 4, MEM32(g_esp) = obj;
    g_esp -= 4, MEM32(g_esp) = 0;
    sub_0016ACB0();
    g_esp = s_esp, g_eax = s_eax, g_ebx = s_ebx, g_ecx = s_ecx, g_edx = s_edx, g_esi = s_esi, g_edi = s_edi,
    g_ebp = s_ebp;
    static int n;
    if (n++ < 40) fprintf(stderr, "[BOOK] the book's %s placed before the slide (screen %u): z %.2f\n", what,
                          BOOK_SCREEN, MEMF(obj + 0x78));
}

extern void hpps_InventoryActApply(int after);
void sub_000462A0(void)
{
    if (BOOK_SCREEN && MEM32(0x0032E934u) && MEMF(0x0032E928u) <= -195.0f) {
        book_place_now(MEM32(0x0032E938u), "model");
        book_place_now(MEM32(0x0032E954u), "pages");
    }
    hpps_InventoryActApply(0);
    sub_000462A0_gen();
    hpps_InventoryActApply(1);
    if (book_page_held < 0) return;
    if (BOOK_SCREEN != 8) {
        fprintf(stderr, "[BOOK] held page %d dropped: the book closed before it opened\n", (int)book_page_held);
        book_page_held = -1;
        return;
    }
    if (BOOK_SUBSTATE != 2) return;
    const uint32_t page = (uint32_t)book_page_held;
    book_page_held = -1;
    fprintf(stderr, "[BOOK] the book is open (camera z %.0f): held page %d now\n", MEMF(0x0032E928u), (int)page);
    const uint32_t s_esp = g_esp, s_eax = g_eax, s_ebx = g_ebx, s_ecx = g_ecx, s_edx = g_edx, s_esi = g_esi,
                   s_edi = g_edi, s_ebp = g_ebp;
    g_esp = (g_esp - 256u) & ~15u;
    g_esp -= 4, MEM32(g_esp) = page;
    g_esp -= 4, MEM32(g_esp) = 0;
    sub_00037B80_gen();
    g_esp = s_esp, g_eax = s_eax, g_ebx = s_ebx, g_ecx = s_ecx, g_edx = s_edx, g_esi = s_esi, g_edi = s_edi,
    g_ebp = s_ebp;
}

extern void sub_00163AF0_gen(void);
extern void sub_00163BF0_gen(void);
static int page_end_sound(uint32_t ret)
{
    switch (ret) {
    case 0x0003A426u: case 0x0003A433u: case 0x0003A479u: case 0x0003A487u:
    case 0x0003CF46u: case 0x0003CF53u: case 0x0003CF99u: case 0x0003CFA7u:
        break;
    default:
        return 0;
    }
    static int n;
    if (n++ < 20) fprintf(stderr, "[BOOK] page sound again at the turn's end (from %08X): left out\n", ret);
    return 1;
}
void sub_00163AF0(void)
{
    if (page_end_sound(MEM32(g_esp))) { g_esp += 4; return; }
    sub_00163AF0_gen();
}
void sub_00163BF0(void)
{
    if (page_end_sound(MEM32(g_esp))) { g_esp += 4; return; }
    sub_00163BF0_gen();
}

extern void sub_00142DB0_gen(void);
extern int hpps_ParentStand(uint32_t set);
void sub_00142DB0(void)
{
    uint32_t caller = MEM32(g_esp);
    if (trace_on()) trace();
    if (caller == 0x000AB950u && hpps_ParentStand(ARG(0))) {
        g_esp += 4;
        return;
    }
    if ((caller >= 0x000D86D0u && caller < 0x000D9260u) || caller == 0x000D7332u) ARGF(4) *= door_speed();
    const char *what = 0;
    uint32_t pct = book_speed(caller, ARG(0), &what);
    if (pct != 100 && pct >= 25 && pct <= 1000) {
        fprintf(stderr, "[BOOK] %s at %d%%: %g -> %g frames a second (from %08X)\n", what, (int)pct, ARGF(4),
                ARGF(4) * (pct / 100.0f), caller);
        ARGF(4) *= pct / 100.0f;
    }
    sub_00142DB0_gen();
}

static int step_trace_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char *t = getenv("RECOMP_FOOTSTEP_TRACE");
        on = t && *t && *t != '0';
    }
    return on;
}

static int guest_ptr(uint32_t p) { return p >= 0x80000000u && p < 0x84000000u; }

extern int hpps_StairSteps(void);
#define STEP_SURFACE 0x00356704u

static uint32_t last_surface(uint32_t ent, uint32_t s)
{
    static struct { uint32_t ent, surface; ULONGLONG at; } seen[8];
    static unsigned next;
    ULONGLONG now = GetTickCount64();
    unsigned i;
    for (i = 0; i < 8 && seen[i].ent != ent; i++) {}
    if (s > 0 && s < 13) {
        if (i == 8) i = next++ & 7, seen[i].ent = ent;
        seen[i].surface = s, seen[i].at = now;
        return s;
    }
    if (s == 0 && i < 8 && now - seen[i].at < 1500) return seen[i].surface;
    return s;
}

extern void sub_000DDA80_gen(void);
void sub_000DDA80(void)
{
    static int lines;
    const uint32_t s_was = MEM32(STEP_SURFACE);
    const uint32_t s_use = hpps_StairSteps() ? last_surface(ARG(0), s_was) : s_was;
    if (s_use != s_was) MEM32(STEP_SURFACE) = s_use;
    if (step_trace_on() && lines < 4000) {
        uint32_t ent = ARG(0), s = MEM32(0x356704), name = guest_ptr(ent) ? MEM32(ent + 0x0C) : 0;
        uint32_t table = s > 0 && s < 13 ? MEM32(0x342E08 + 0x1C * s) : 0;
        lines++;
        fprintf(stderr, "[STEP] %8.2f s entity %08X '%.32s' surface %u table %08X%s\n", GetTickCount64() / 1000.0, ent,
                guest_ptr(name) ? (const char *)XBOX_PTR(name) : "?", s, table, s_use != s_was ? " (was 0: kept)" : "");
    }
    sub_000DDA80_gen();
    if (s_use != s_was) MEM32(STEP_SURFACE) = s_was;
}

extern double hpps_TitleFrameSeconds(void);

#define FOG_COUNT 160
#define FOG_VEL   0x0032EE7Cu

static void fog_frame_step(void (*gen)(void), uint32_t vel, LARGE_INTEGER *last)
{
    static LARGE_INTEGER freq;
    LARGE_INTEGER now;
    double frame = hpps_TitleFrameSeconds(), dt, k;
    float v[FOG_COUNT * 2];

    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    dt = last->QuadPart ? (double)(now.QuadPart - last->QuadPart) / (double)freq.QuadPart : 0.0;
    *last = now;
    if (frame <= 0.0 || dt <= 0.0 || dt > 0.25) {
        gen();
        return;
    }
    k = dt / frame;
    if (k > 4.0) k = 4.0;
    for (int i = 0; i < FOG_COUNT * 2; i++) {
        v[i] = MEMF(vel + 4 * i);
        MEMF(vel + 4 * i) = (float)(v[i] * k);
    }
    gen();
    for (int i = 0; i < FOG_COUNT * 2; i++) MEMF(vel + 4 * i) = v[i];
}

extern void sub_00036AF0_gen(void);
void sub_00036AF0(void)
{
    static LARGE_INTEGER last;
    if (MEM32(g_esp) != 0x00045A5Eu) {
        sub_00036AF0_gen();
        return;
    }
    fog_frame_step(sub_00036AF0_gen, FOG_VEL, &last);
}

#define MENU_FOG_VEL 0x003232D4u

extern void sub_0001D500_gen(void);
void sub_0001D500(void)
{
    static LARGE_INTEGER last;
    const uint32_t ret = MEM32(g_esp);
    if (ret != 0x0001F027u && ret != 0x000213DBu) {
        sub_0001D500_gen();
        return;
    }
    fog_frame_step(sub_0001D500_gen, MENU_FOG_VEL, &last);
}

#define RETICLE_TURN 0x0032036Cu

extern void sub_00012EB0_gen(void);
extern int hpps_camera_hold_swing(void);
void sub_00012EB0(void)
{
    if (hpps_camera_hold_swing()) return;
    static LARGE_INTEGER freq, t0;
    static uint32_t site_ret[2], ctr0;
    static unsigned calls[2], turned[2], why[4];
    static double rad;
    const uint32_t ret = MEM32(g_esp);
    const float before = MEMF(RETICLE_TURN);
    LARGE_INTEGER now;
    int i;

    const uint32_t ctl = MEM32(MEM32(0x003565B0u) + 0xDC);
    const uint32_t hstate = ctl ? MEM32(ctl + 0x2564) : 0;
    const int flag = MEM8(0x0032038Cu) || MEM8(0x0032038Du) || MEM8(0x0032038Fu) || MEM8(0x00320392u) ||
                     MEM8(0x00356588u) || MEM8(0x003203C8u);
    const int state = hstate == 0x12 || hstate == 0x2A || hstate == 0x14 || hstate == 0x26;
    const int no_target = MEM32(0x00320398u) == 0;

    sub_00012EB0_gen();
    const float step = MEMF(RETICLE_TURN) - before;
    if (step == 0.0f) why[flag ? 0 : state ? 1 : no_target ? 2 : 3]++;

    for (i = 0; i < 2 && site_ret[i] && site_ret[i] != ret; i++) {}
    if (i == 2) i = 1;
    site_ret[i] = ret;
    calls[i]++;
    if (step != 0.0f) turned[i]++, rad += step;

    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    if (!t0.QuadPart) { t0 = now; ctr0 = MEM32(0x003562E8u); }
    const double el = (double)(now.QuadPart - t0.QuadPart) / (double)freq.QuadPart;
    if (el > 3.0) {
        t0 = now;
        ctr0 = MEM32(0x003562E8u);
        calls[0] = calls[1] = turned[0] = turned[1] = why[0] = why[1] = why[2] = why[3] = 0;
        rad = 0.0;
        calls[i]++;
        if (step != 0.0f) turned[i]++, rad += step;
        else why[flag ? 0 : state ? 1 : no_target ? 2 : 3]++;
    } else if (el >= 1.0) {
        fprintf(stderr, "[RETICLE] %.2f s: site %05X x%u (turned %u, left early %u), site %05X x%u (turned %u, "
                        "left early %u) | early: flag %u, Harry's state %u (now %X), no target %u, past 100 units %u | "
                        "game %.2f rad/s | frames [0x3562E8] +%u\n", el, site_ret[0], calls[0], turned[0],
                calls[0] - turned[0], site_ret[1], calls[1], turned[1], calls[1] - turned[1], why[0], why[1], hstate,
                why[2], why[3], rad / el, MEM32(0x003562E8u) - ctr0);
        t0 = now;
        ctr0 = MEM32(0x003562E8u);
        calls[0] = calls[1] = turned[0] = turned[1] = why[0] = why[1] = why[2] = why[3] = 0;
        rad = 0.0;
    }
}

#define MOTH_ON 0x17Cu
#define MOTH_COUNT 0x150u
#define MOTH_ARRAY 0x154u
#define MOTH_SIZE 0x30u

extern void sub_000F70E0_gen(void);
void sub_000F70E0(void)
{
    static LARGE_INTEGER freq;
    static struct { uint32_t obj; LARGE_INTEGER last; } clk[4];
    static int next;
    const uint32_t obj = MEM32(g_esp + 4);
    const int update = MEM8(g_esp + 0xC) != 0;
    LARGE_INTEGER now;
    double dt = -1.0, n, an;
    uint32_t count, arr, i;
    int c;

    if (update && obj && MEM32(obj + MOTH_ON) && (count = MEM32(obj + MOTH_COUNT)) != 0 &&
        (arr = MEM32(obj + MOTH_ARRAY)) != 0) {
        if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
        QueryPerformanceCounter(&now);
        for (c = 0; c < 4 && clk[c].obj != obj; c++) {}
        if (c == 4) { c = next; next = (next + 1) & 3; clk[c].last.QuadPart = 0; }
        else dt = (double)(now.QuadPart - clk[c].last.QuadPart) / (double)freq.QuadPart;
        clk[c].obj = obj;
        clk[c].last = now;
        if (dt >= 0.0 && dt <= 0.25 && count <= 256) {
            n = dt * 60000.0 / 1001.0;
            an = pow(0.95, n);
            for (i = 0; i < count; i++) {
                const uint32_t r = arr + i * MOTH_SIZE;
                for (int ax = 0; ax < 3; ax++) {
                    const double v = MEMF(r + 4 * ax), u = MEMF(r + 0x0C + 4 * ax), p = MEMF(r + 0x20 + 4 * ax);
                    const double v1 = u + an * (v - u);
                    const double p1 = p + n * u + (v - u) * 0.95 * (1.0 - an) / 0.05;
                    MEMF(r + 4 * ax) = (float)((v1 - 0.05 * u) / 0.95);
                    MEMF(r + 0x20 + 4 * ax) = (float)(p1 - v1);
                }
            }
        }
    }
    sub_000F70E0_gen();
}

extern void sub_000BA050_gen(void);
void sub_000BA050(void)
{
    if (step_trace_on())
        fprintf(stderr, "[QUAKE] %8.2f s from %08X for %g strength %g level %u flag %u\n", GetTickCount64() / 1000.0,
                MEM32(g_esp), ARGF(0), ARGF(1), MEM32(0x356CC4), MEM8(0x33ED38));
    sub_000BA050_gen();
}

void hpps_CircleDraw(float angle)
{
    static ULONGLONG since;
    static unsigned draws;
    static float last, turned, most;
    static int have;
    static char who[256];
    ULONGLONG now = GetTickCount64();
    if (have) {
        float d = angle - last;
        while (d > 3.14159265f) d -= 6.28318531f;
        while (d < -3.14159265f) d += 6.28318531f;
        turned += d;
        if (fabsf(d) > fabsf(most)) most = d;
    }
    last = angle, have = 1;
    if (!draws) {
        int n = 0;
        uint32_t ebp = g_ebp;
        n += snprintf(who + n, sizeof who - n, "frames");
        for (int k = 0; k < 6 && ebp >= 0x00010000u && ebp < 0x04000000u && n < 120; k++, ebp = MEM32(ebp))
            n += snprintf(who + n, sizeof who - n, " %08X", MEM32(ebp + 4));
        n += snprintf(who + n, sizeof who - n, " | stack");
        for (uint32_t p = g_esp, k = 0; k < 64 && n < 240; k++, p += 4) {
            uint32_t v = MEM32(p);
            if (v >= 0x00011000u && v < 0x001C0000u) n += snprintf(who + n, sizeof who - n, " %08X", v);
        }
    }
    draws++;
    if (!since) since = now;
    if (now - since >= 1000) {
        float s = (now - since) / 1000.0f;
        fprintf(stderr, "[CIRCLE] %u draws in %.2f s: turned %.0f deg/s, %.1f deg a draw (most %.1f) | %s\n", draws, s,
                turned * 57.29578f / s, draws > 1 ? turned * 57.29578f / (draws - 1) : 0.0f, most * 57.29578f, who);
        since = now, draws = 0, turned = 0, most = 0;
    }
}

extern void sub_001535E0_gen(void);

#define CIRCLE_ANGLE   0x0021BF5Cu
#define CIRCLE_TICKS   0x0021B7B8u
#define CIRCLE_TICKLEN 0x0021B7BCu
#define CIRCLE_K       0x001FAC6Cu

void sub_001535E0(void)
{
    static LARGE_INTEGER freq, last;
    LARGE_INTEGER now;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    double dt = last.QuadPart ? (double)(now.QuadPart - last.QuadPart) / (double)freq.QuadPart : 0.0;
    last = now;
    const float tick = MEMF(CIRCLE_TICKLEN);
    const float game_step = (float)MEM32(CIRCLE_TICKS) * tick * MEMF(CIRCLE_K);
    if (!(tick > 0.0f) || !(game_step > 0.0f) || game_step > 90.0f) {
        sub_001535E0_gen();
        return;
    }
    if (dt > 0.25) dt = 1.0 / 59.94;
    const float before = MEMF(CIRCLE_ANGLE);
    const float pre = before + game_step * (float)(dt * 59.94) - game_step;
    MEMF(CIRCLE_ANGLE) = pre;
    sub_001535E0_gen();
    if (MEMF(CIRCLE_ANGLE) == pre) MEMF(CIRCLE_ANGLE) = before;
}

extern void sub_000F63F0_gen(void);

#define FX_STEP     0x00351534u
#define FX_CLOCK    0x0036EA9Cu
#define CANDLE_RATE 15.0
#define RNG_STATE   0x00359FE8u
enum { kRngWords = 14, kHolders = 512 };

typedef struct { uint32_t obj; uint32_t rng[kRngWords]; } CandleHolder;

static void rng_save(uint32_t *to) { for (int i = 0; i < kRngWords; i++) if (i != 1) to[i] = MEM32(RNG_STATE + 4 * i); }
static void rng_load(const uint32_t *from) { for (int i = 0; i < kRngWords; i++) if (i != 1) MEM32(RNG_STATE + 4 * i) = from[i]; }

void sub_000F63F0(void)
{
    static uint32_t frame_clock;
    static double gathered;
    static int roll;
    static CandleHolder held[kHolders];
    const uint32_t obj = ARG(0);
    if (!(ARG(2) & 0xFF)) {
        sub_000F63F0_gen();
        return;
    }
    const uint32_t clock = MEM32(FX_CLOCK);
    if (clock != frame_clock) {
        frame_clock = clock;
        const float step = MEMF(FX_STEP);
        if (step > 0.0f) gathered += step;
        roll = gathered * CANDLE_RATE >= 1.0 - 1e-6;
        if (roll) {
            gathered -= floor(gathered * CANDLE_RATE + 1e-6) / CANDLE_RATE;
            if (gathered < 0.0) gathered = 0.0;
        }
    }
    CandleHolder *h = &held[(obj >> 4) % kHolders];
    if (roll || h->obj != obj) {
        h->obj = obj;
        rng_save(h->rng);
        sub_000F63F0_gen();
        return;
    }
    uint32_t now[kRngWords];
    rng_save(now);
    rng_load(h->rng);
    sub_000F63F0_gen();
    rng_load(now);
}

extern int hpps_CalmCrowd(void);
extern void sub_00138740_gen(void);
#define CROWD_RATE 30.0
void sub_00138740(void)
{
    static uint32_t frame_clock;
    static double gathered, last_host;
    if (!hpps_CalmCrowd()) {
        sub_00138740_gen();
        return;
    }
    const uint32_t clock = MEM32(FX_CLOCK);
    const double host = GetTickCount64() / 1000.0;
    double dt = 0.0;
    if (clock != frame_clock) {
        frame_clock = clock;
        dt = MEMF(FX_STEP);
    }
    if (!(dt > 0.0)) dt = last_host > 0.0 ? host - last_host : 1.0 / CROWD_RATE;
    last_host = host;
    if (dt > 0.25) dt = 1.0 / CROWD_RATE;
    gathered += dt;
    const uint32_t ret = MEM32(g_esp);
    int steps = 0;
    for (; gathered * CROWD_RATE >= 1.0 - 1e-6 && steps < 4; steps++) {
        gathered -= 1.0 / CROWD_RATE;
        if (steps) g_esp -= 4, MEM32(g_esp) = ret;
        sub_00138740_gen();
    }
    if (!steps) g_esp += 4;
    if (gathered * CROWD_RATE > 1.0) gathered = 0.0;
}

extern void sub_000FCA20_gen(void);
#define HATS_ARRAY 0x00352678u
#define HATS_BYTES 0x960u
void sub_000FCA20(void)
{
    static uint32_t frame_clock;
    static double gathered, last_host;
    static uint8_t saved[HATS_BYTES];
    const uint32_t arr = MEM32(HATS_ARRAY);
    if (!hpps_CalmCrowd() || !arr) {
        sub_000FCA20_gen();
        return;
    }
    const uint32_t clock = MEM32(FX_CLOCK);
    const double host = GetTickCount64() / 1000.0;
    double dt = 0.0;
    if (clock != frame_clock) {
        frame_clock = clock;
        dt = MEMF(FX_STEP);
    }
    if (!(dt > 0.0)) dt = last_host > 0.0 ? host - last_host : 1.0 / CROWD_RATE;
    last_host = host;
    if (dt > 0.25) dt = 1.0 / CROWD_RATE;
    gathered += dt;
    const int step = gathered * CROWD_RATE >= 1.0 - 1e-6;
    if (step) gathered -= 1.0 / CROWD_RATE;
    if (gathered * CROWD_RATE > 1.0) gathered = 0.0;
    static int told;
    if (!told++) fprintf(stderr, "[HATS] the house cup's thrown hats (60 sprites at %08X) move %.0f times a second\n", arr,
                         CROWD_RATE);
    if (!step) memcpy(saved, (const void *)XBOX_PTR(arr), HATS_BYTES);
    sub_000FCA20_gen();
    if (!step) memcpy((void *)XBOX_PTR(arr), saved, HATS_BYTES);
}

extern void sub_000299F0_gen(void);
extern void sub_00011420_gen(void);
extern void sub_0001A2D0_gen(void);
extern void sub_00052420_gen(void);
extern uint32_t hpps_FpsLimit(void);

#define HUD_STEP 0x001FAA10u

typedef struct { LARGE_INTEGER last; } HudTimer;

static void hud_timer_draw(void (*gen)(void), uint32_t timer, HudTimer *t)
{
    static LARGE_INTEGER freq;
    LARGE_INTEGER now;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    double dt = t->last.QuadPart ? (double)(now.QuadPart - t->last.QuadPart) / (double)freq.QuadPart : 0.0;
    t->last = now;
    const float step = MEMF(HUD_STEP), before = MEMF(timer);
    if (hpps_FpsLimit() == 0 || !(step > 0.0f) || !(before > 0.0f)) {
        gen();
        return;
    }
    if (!(dt > 0.0) || dt > 0.25) dt = 1.0 / 59.94;
    const float target = before - step * (float)(dt * 59.94);
    const float pre = target > 0.0f ? target + step : step * 0.5f;
    MEMF(timer) = pre;
    gen();
    if (MEMF(timer) == pre) MEMF(timer) = before;
}

void sub_000299F0(void) { static HudTimer t; hud_timer_draw(sub_000299F0_gen, 0x0032E1F0u, &t); }
void sub_00011420(void) { static HudTimer t; hud_timer_draw(sub_00011420_gen, 0x0031F2F4u, &t); }
void sub_0001A2D0(void) { static HudTimer t; hud_timer_draw(sub_0001A2D0_gen, 0x00322CD0u, &t); }
void sub_00052420(void) { static HudTimer t; hud_timer_draw(sub_00052420_gen, 0x003318DCu, &t); }
