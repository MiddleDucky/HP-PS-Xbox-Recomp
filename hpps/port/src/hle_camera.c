#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <math.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define RECOMP_GENERATED_CODE
#include "recomp/gen/recomp_types.h"
#include "input/xinput_xbox.h"

extern void sub_00014ED0_gen(void);
extern void sub_00014420_gen(void);
extern void sub_00016450_gen(void);
extern void sub_000138E0(void);
extern int hpps_CameraGuard(void);
extern int hpps_CameraSlide(void);
extern void sub_00016240_gen(void);
extern void sub_00015E50_gen(void);
extern float app_MouseBoostX(void);
extern float app_MouseBoostY(void);
extern int app_MouseDrives(void);
extern float app_MouseTiltX(void);
extern float app_MouseTiltY(void);
#define ACT_CAM_X  0x00356BE0u

#define CAM_POS    0x00320358u
#define CAM_FOCUS  0x0032026Cu
#define PLAYER     0x003565B0u
#define FRAME_TIME 0x0021B7BCu
#define ACTIONS    0x00356520u

static unsigned g_spun, g_spun_close;
static int g_turning;
static unsigned g_held;
static float g_held_units;
static int g_guard_press;

static int guest_ptr(uint32_t p) { return p >= 0x80000000u && p < 0x84000000u; }

static uint32_t camera_rail(void)
{
    uint32_t r = MEM32(0x00320280u);
    return r >= 0x003202B8u && r < 0x003202B8u + 0x30u * 4 && (r - 0x003202B8u) % 0x30u == 0 ? r : 0;
}

static float frame_dt(void)
{
    float dt = MEMF(FRAME_TIME);
    return dt > 0 && dt < 0.25f ? dt : 1 / 60.0f;
}

static int camera_turnable(void)
{
    uint32_t player = MEM32(PLAYER), ctrl;
    if (MEM32(0x0031F5D0u) != 1 || !MEM8(0x0032038Eu) || MEM8(0x0032038Fu) || MEM8(0x00320378u)) return 0;
    if (!guest_ptr(player)) return 0;
    ctrl = MEM32(player + 0xDC);
    return guest_ptr(ctrl) && MEM32(ctrl + 0x2564) != 20;
}

static int line_test(void (*fn)(void), const float from[3], const float to[3], float out[3])
{
    uint32_t s_esp = g_esp, s_ebx = g_ebx, s_esi = g_esi, s_edi = g_edi, s_ebp = g_ebp, s_eax = g_eax;
    uint32_t a = (g_esp - 96) & ~15u, b = a + 16;
    for (int i = 0; i < 3; i++) MEMF(a + 4 * i) = from[i], MEMF(b + 4 * i) = to[i];
    MEMF(a + 12) = MEMF(b + 12) = MEMF(CAM_POS + 12);
    g_esp = a;
    g_esp -= 4, MEM32(g_esp) = b;
    g_esp -= 4, MEM32(g_esp) = a;
    g_esp -= 4, MEM32(g_esp) = 0;
    fn();
    int hit = (g_eax & 0xFFu) != 0;
    if (out) for (int i = 0; i < 3; i++) out[i] = MEMF(b + 4 * i);
    g_esp = s_esp, g_ebx = s_ebx, g_esi = s_esi, g_edi = s_edi, g_ebp = s_ebp, g_eax = s_eax;
    return hit;
}

static int probe_line(const float from[3], const float to[3]) { return line_test(sub_000138E0, from, to, NULL); }
static int probe_point(const float from[3], float to[3]) { return line_test(sub_000138E0, from, to, to); }

extern void sub_00013AF0(void);
#define SIGHT_CACHE 0x0031FAE8u
#define TRAIL       0x0031FB30u

static int sight_test(const float from[3], const float to[3], int *character)
{
    uint8_t cache_on = MEM8(0x0031FAE6u), chr = MEM8(0x0031FB28u), c1 = MEM8(0x003203C1u);
    uint32_t cache[12];
    for (int i = 0; i < 12; i++) cache[i] = MEM32(SIGHT_CACHE + 4 * i);
    MEM8(0x0031FB28u) = 0;
    int hit = line_test(sub_00013AF0, from, to, NULL);
    if (character) *character = hit && MEM8(0x0031FB28u);
    MEM8(0x0031FAE6u) = cache_on, MEM8(0x0031FB28u) = chr, MEM8(0x003203C1u) = c1;
    for (int i = 0; i < 12; i++) MEM32(SIGHT_CACHE + 4 * i) = cache[i];
    return hit;
}
static int sight_blocked(const float from[3], const float to[3]) { return sight_test(from, to, NULL); }

static float wall_turn(void)
{
    float c[3] = {MEMF(CAM_POS), MEMF(CAM_POS + 4), MEMF(CAM_POS + 8)};
    float f[3] = {MEMF(CAM_FOCUS), MEMF(CAM_FOCUS + 4), MEMF(CAM_FOCUS + 8)};
    float d[3] = {f[0] - c[0], f[1] - c[1], f[2] - c[2]};
    float sx = -d[2], sz = d[0], sl = sqrtf(sx * sx + sz * sz);
    if (sl < 1.0f) return 0;
    sx /= sl, sz /= sl;
    float mid[3] = {c[0] + d[0] * 0.5f, c[1] + d[1] * 0.5f, c[2] + d[2] * 0.5f};
    int hit[2];
    for (int k = 0; k < 2; k++) {
        float o = k ? -30.0f : 30.0f;
        float a[3] = {mid[0] + sx * o, mid[1], mid[2] + sz * o}, b[3] = {c[0] + sx * o, c[1], c[2] + sz * o};
        hit[k] = probe_line(a, b);
    }
    if (hit[0] == hit[1]) return 0;
    float o = hit[0] ? 5.0f : -5.0f;
    float a[3] = {mid[0] + sx * o, mid[1], mid[2] + sz * o}, b[3] = {c[0] + sx * o, c[1], c[2] + sz * o};
    int close = probe_line(a, b);
    float x = (hit[0] ? -1.0f : 1.0f) * (close ? 1.0f : 0.5f);
    g_spun++;
    g_spun_close += close;
    return MEM8(0x00356BC1u) ? -x : x;
}

#define TURN_SPEED 0x00320384u
#define CAM_RADIUS 0x00320170u
#define CLOSE      10.0f
#define NEAREST    3.0f
static int g_saw;
static int g_tick;
static unsigned g_kept, g_stopped, g_from_harry, g_through, g_round, g_close;
static float g_kept_most, g_kept_nearest;

static float dist3(const float a[3], const float b[3])
{
    float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return sqrtf(x * x + y * y + z * z);
}

static int clear_of_harry(const float f[3], const float q[3])
{
    float l[3];
    for (int i = 0; i < 3; i++) l[i] = MEM8(0x003203A8u) ? (MEMF(0x00320220u + 4 * i) + f[i]) * 0.5f : f[i];
    return dist3(f, q) >= NEAREST && dist3(l, q) >= NEAREST;
}

static void set_camera(const float q[3]) { MEMF(CAM_POS) = q[0], MEMF(CAM_POS + 4) = q[1], MEMF(CAM_POS + 8) = q[2]; }

static int reachable(const float f[3], const float p[3], const float q[3])
{
    if (!probe_line(p, q)) return 1;
    float dp = dist3(f, p), dq = dist3(f, q);
    if (!(dq < dp - 1.0f)) return 0;
    float m[3];
    for (int i = 0; i < 3; i++) m[i] = f[i] + (p[i] - f[i]) * (dq / dp);
    return !probe_line(m, q);
}

static void keep_in_view(const float f[3], const float p0[3])
{
    float c[3] = {MEMF(CAM_POS), MEMF(CAM_POS + 4), MEMF(CAM_POS + 8)}, q[3] = {c[0], c[1], c[2]};
    int pulled = probe_point(f, q), ok = 1;
    if (!pulled && dist3(c, p0) < 0.01f) return;
    if (pulled) {
        float len = dist3(f, q), r = MEMF(CAM_RADIUS);
        if (!(r >= 1.0f && r <= 48.0f)) r = 24.0f;
        float d = fmaxf(len - r, fminf(len * 0.5f, CLOSE));
        ok = len >= 2.0f * NEAREST;
        if (ok) {
            for (int i = 0; i < 3; i++) q[i] = f[i] + (q[i] - f[i]) * (d / len);
            ok = clear_of_harry(f, q) && !sight_blocked(q, f);
            if (ok && d < 80.0f) g_close++;
        }
    }
    if (ok && reachable(f, p0, q)) {
        if (pulled) {
            set_camera(q);
            float moved = dist3(c, q), near = dist3(f, q);
            if (moved > g_kept_most) g_kept_most = moved;
            if (!g_kept || near < g_kept_nearest) g_kept_nearest = near;
            g_kept++;
        }
        return;
    }
    if (ok) {
        static const float k[] = {0.85f, 0.7f, 0.55f};
        g_through++;
        for (unsigned i = 0; i < sizeof k / sizeof k[0]; i++) {
            float s[3];
            for (int j = 0; j < 3; j++) s[j] = f[j] + (q[j] - f[j]) * k[i];
            if (!clear_of_harry(f, s)) break;
            if (sight_blocked(s, f) || !reachable(f, p0, s)) continue;
            set_camera(s);
            g_round++;
            return;
        }
    }
    set_camera(p0);
    MEMF(TURN_SPEED) = 0;
    g_stopped++;
}

extern int hpps_CameraAutoCenter(void);
static unsigned g_fol_ticks, g_fol_still_ticks, g_fol_held;
static float g_fol_units, g_fol_turn_still, g_fol_turn_stick;
static float cam_angle(const float c[3], const float f[3]) { return atan2f(c[0] - f[0], c[2] - f[2]) * 57.29578f; }
static float angle_diff(float a, float b)
{
    float d = a - b;
    while (d > 180.0f) d -= 360.0f;
    while (d < -180.0f) d += 360.0f;
    return d;
}
static void follow_report(const float f[3])
{
    static DWORD last;
    DWORD now = GetTickCount();
    if (now - last < 1000) return;
    last = now;
    float c[3] = {MEMF(CAM_POS), MEMF(CAM_POS + 4), MEMF(CAM_POS + 8)};
    fprintf(stderr, "[CAMFOLLOW] %s: followed %u ticks, %.0f units with Harry | angle %.0f | turned %.0f deg in %u "
            "ticks with the turn still, %.0f deg turning | swing behind him held %u ticks | Harry %.0f %.0f\n",
            hpps_CameraAutoCenter() ? "off (the console's)" : "on", g_fol_ticks, g_fol_units, cam_angle(c, f),
            g_fol_turn_still, g_fol_still_ticks, g_fol_turn_stick, g_fol_held, f[0], f[2]);
    g_fol_ticks = g_fol_still_ticks = g_fol_held = 0;
    g_fol_units = g_fol_turn_still = g_fol_turn_stick = 0;
}
int hpps_camera_hold_swing(void)
{
    if (hpps_CameraAutoCenter() || !camera_turnable() || MEM32(0x00320398u) == 0) return 0;
    g_fol_held++;
    return 1;
}
static void follow_harry(const float f[3])
{
    static float last[3];
    static int have;
    if (hpps_CameraAutoCenter() || !camera_turnable()) {
        have = 0;
        return;
    }
    float dx = f[0] - last[0], dz = f[2] - last[2];
    if (have && dx * dx + dz * dz < 100.0f * 100.0f) {
        MEMF(0x0031FA90u) += dx;
        MEMF(0x0031FA98u) += dz;
        if (dx != 0 || dz != 0) g_fol_ticks++, g_fol_units += sqrtf(dx * dx + dz * dz);
    }
    last[0] = f[0], last[1] = f[1], last[2] = f[2];
    have = 1;
}

void sub_00016240(void)
{
    float f[3] = {MEMF(CAM_FOCUS), MEMF(CAM_FOCUS + 4), MEMF(CAM_FOCUS + 8)};
    float p0[3] = {MEMF(CAM_POS), MEMF(CAM_POS + 4), MEMF(CAM_POS + 8)};
    follow_harry(f);
    g_saw = hpps_CameraSlide() && camera_turnable() && !probe_line(f, p0);
    g_tick = 1;
    const float a0 = cam_angle(p0, f);
    const int still = MEMF(TURN_SPEED) == 0.0f;
    sub_00016240_gen();
    if (g_saw) keep_in_view(f, p0);
    if (camera_turnable()) {
        float c[3] = {MEMF(CAM_POS), MEMF(CAM_POS + 4), MEMF(CAM_POS + 8)};
        const float d = fabsf(angle_diff(cam_angle(c, f), a0));
        if (still) g_fol_turn_still += d, g_fol_still_ticks++;
        else g_fol_turn_stick += d;
        follow_report(f);
    }
}

#define BLOCKED 0x0031FAE5u
#define SPRING  0x003202A4u
static unsigned g_unblocked;

static void guard_measure(void);
static void lost_check(void);
static void near_fit(void);
static void near_restore(void);

void sub_00015E50(void)
{
    uint32_t from_at = g_esp + 8, from_was = MEM32(from_at);
    int slide = hpps_CameraSlide() && camera_turnable(), from_harry = g_tick && g_saw && slide;
    float spring[4];
    for (int i = 0; i < 4; i++) spring[i] = MEMF(SPRING + 4 * i);
    g_tick = 0;
    if (slide) MEM8(BLOCKED) = 0;
    if (from_harry) MEM32(from_at) = CAM_FOCUS, g_from_harry++;
    sub_00015E50_gen();
    if (from_harry) MEM32(from_at) = from_was;
    if (slide && MEM8(BLOCKED)) {
        MEM8(BLOCKED) = 0;
        for (int i = 0; i < 4; i++) MEMF(SPRING + 4 * i) = spring[i];
        g_unblocked++;
    }
    if (slide) near_fit();
    else near_restore();
    lost_check();
    guard_measure();
}

static unsigned g_lost_ticks, g_lost_cool, g_lost_seen, g_lost_resets;

static void lost_check(void)
{
    if (g_lost_cool) g_lost_cool--;
    uint32_t player = MEM32(PLAYER), ctrl = guest_ptr(player) ? MEM32(player + 0xDC) : 0;
    uint32_t state = guest_ptr(ctrl) ? MEM32(ctrl + 0x2564) : 0x14, k = MEM32(0x00320354u);
    if (!hpps_CameraSlide() || MEM32(0x0031F5D0u) != 1 || MEM8(0x0032038Eu) || MEM8(0x0032038Fu) ||
        MEM8(0x00320378u) || state == 0x14 || state == 0x12 || state == 0x26 || state == 0x2A || k >= 100) {
        g_lost_ticks = 0;
        return;
    }
    float cam[3] = {MEMF(CAM_POS), MEMF(CAM_POS + 4), MEMF(CAM_POS + 8)};
    float t[3] = {MEMF(TRAIL + 16 * k), MEMF(TRAIL + 16 * k + 4), MEMF(TRAIL + 16 * k + 8)};
    int character = 0;
    if (!sight_test(cam, t, &character) || character) {
        g_lost_ticks = 0;
        return;
    }
    g_lost_seen++;
    if (++g_lost_ticks < 25 || g_lost_cool) return;
    fprintf(stderr, "[CAMSLIDE] the camera lost Harry and his trail for 1 s: the game's reset (camera %.0f %.0f %.0f, "
            "focus %.0f %.0f %.0f, trail point %u at %.0f %.0f %.0f)\n", cam[0], cam[1], cam[2], MEMF(CAM_FOCUS),
            MEMF(CAM_FOCUS + 4), MEMF(CAM_FOCUS + 8), k, t[0], t[1], t[2]);
    g_guard_press = 3;
    g_lost_cool = 50;
    g_lost_ticks = 0;
    g_lost_resets++;
}

static unsigned g_stick_ticks, g_wall_ticks;

void sub_00014ED0(void)
{
    uint32_t table = MEM32(ACTIONS), x_at = 0;
    float x_was = 0, k = app_MouseBoostX();
    float x_raw = guest_ptr(table) && guest_ptr(MEM32(table + 16)) ? MEMF(MEM32(table + 16) + 24 * MEM32(ACT_CAM_X))
                                                                   : 0.0f;
    if (k > 1.0f && guest_ptr(table) && guest_ptr(MEM32(table + 16))) {
        x_at = MEM32(table + 16) + 24 * MEM32(ACT_CAM_X);
        x_was = MEMF(x_at);
        MEMF(x_at) = x_was * k;
    }
    uint8_t side_l = MEM8(0x0032038Cu), side_r = MEM8(0x0032038Du);
    int slide = hpps_CameraSlide();
    if (fabsf(x_raw) >= 0.1f && camera_turnable()) g_turning = 12;
    else if (g_turning > 0) g_turning--;
    uint32_t spin_at = 0;
    float spin_was = 0;
    if (slide && fabsf(x_raw) < 0.1f && camera_turnable()) {
        float x = wall_turn();
        if (x != 0 && guest_ptr(table) && guest_ptr(MEM32(table + 16))) {
            spin_at = MEM32(table + 16) + 24 * MEM32(ACT_CAM_X);
            spin_was = MEMF(spin_at);
            MEMF(spin_at) = x;
        }
    }
    if (slide) MEM8(0x0032038Cu) = 0, MEM8(0x0032038Du) = 0;
    if (hpps_CameraSlide() && !spin_at && camera_turnable() && guest_ptr(table) && guest_ptr(MEM32(table + 16))) {
        float x = MEMF(MEM32(table + 16) + 24 * MEM32(ACT_CAM_X));
        MEMF(0x00320384u) = 1.5f * (MEM8(0x00356BC1u) ? x : -x);
    }
    if (slide && camera_turnable()) g_stick_ticks++;
    sub_00014ED0_gen();
    if (slide) MEM8(0x0032038Cu) = side_l, MEM8(0x0032038Du) = side_r;
    if (spin_at) MEMF(spin_at) = spin_was;
    if (x_at) MEMF(x_at) = x_was;
}

static int keep_repel(void)
{
    static int v = -1;
    if (v < 0) {
        const char *e = getenv("RECOMP_CAMERA_REPEL");
        v = e && e[0] == '1';
    }
    return v;
}

void sub_00014420(void)
{
    if (camera_turnable()) g_wall_ticks++;
    if (!hpps_CameraSlide() || g_turning <= 0 || keep_repel()) {
        sub_00014420_gen();
        return;
    }
    float mx = MEMF(0x0031FA90u), mz = MEMF(0x0031FA98u);
    sub_00014420_gen();
    float dx = MEMF(0x0031FA90u) - mx, dz = MEMF(0x0031FA98u) - mz;
    if (dx != 0 || dz != 0) {
        MEMF(0x0031FA90u) = mx, MEMF(0x0031FA98u) = mz;
        g_held++;
        g_held_units += sqrtf(dx * dx + dz * dz);
    }
}

extern int hpps_CamProbeBegin(void);
extern void hpps_CamProbeEnd(const float from[4], const float to[4], const float left[4]);

static void probe_from_focus(float p[4])
{
    uint32_t s_esp = g_esp, s_ebx = g_ebx, s_esi = g_esi, s_edi = g_edi, s_ebp = g_ebp, s_eax = g_eax;
    uint32_t to = (g_esp - 64) & ~15u;
    for (int i = 0; i < 4; i++) MEMF(to + 4 * i) = p[i];
    g_esp = to;
    g_esp -= 4, MEM32(g_esp) = to;
    g_esp -= 4, MEM32(g_esp) = CAM_FOCUS;
    g_esp -= 4, MEM32(g_esp) = 0;
    float was[4] = {p[0], p[1], p[2], p[3]}, focus[4];
    for (int i = 0; i < 4; i++) focus[i] = MEMF(CAM_FOCUS + 4 * i);
    int traced = hpps_CamProbeBegin();
    sub_000138E0();
    for (int i = 0; i < 4; i++) p[i] = MEMF(to + 4 * i);
    if (traced) hpps_CamProbeEnd(focus, was, p);
    g_esp = s_esp, g_ebx = s_ebx, g_esi = s_esi, g_edi = s_edi, g_ebp = s_ebp, g_eax = s_eax;
}

#define CAM_OBJ   0x00356CCCu
#define CAM_HARRY 0x0031FA28u
#define NODE_LINK 0x10
#define ROOM_FLAG 8u
extern void sub_0016AEE0(void);
extern void sub_0016B7C0(void);
extern void sub_0016B420(void);
extern void sub_0016B480(void);
static int any_ptr(uint32_t p);

static int g_sight_new, g_sight_clear;
static float g_sight_at[3];
static unsigned g_room_ticks, g_room_fixed, g_room_other, g_room_lines, g_room_back;
static unsigned g_room_seq, g_room_fix_seq;
static uint32_t g_room_fix_from, g_room_fix_to;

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

static uint32_t room_of(uint32_t node)
{
    for (int i = 0; i < 8 && any_ptr(node); i++) {
        const uint32_t link = MEM32(node + NODE_LINK);
        node = any_ptr(link) ? MEM32(link) : 0;
        if (any_ptr(node) && (MEM8(node) & ROOM_FLAG)) return node;
    }
    return 0;
}

static const char *node_name(uint32_t node)
{
    const uint32_t s = any_ptr(node) ? MEM32(node + 0x28) : 0;
    return any_ptr(s) ? (const char *)XBOX_PTR(s) : "?";
}

static void room_from_harry(void)
{
    const int fresh = g_sight_new;
    g_sight_new = 0;
    g_room_seq++;
    if (!fresh || !g_sight_clear || !hpps_CameraSlide() || !camera_turnable()) return;
    const uint32_t cam = MEM32(CAM_OBJ), harry = MEM32(CAM_HARRY);
    if (!any_ptr(cam) || !any_ptr(harry)) return;
    const uint32_t link = MEM32(cam + NODE_LINK), parent = any_ptr(link) ? MEM32(link) : 0;
    const uint32_t mine = room_of(cam), his = room_of(MEM32(harry + 0x28));
    if (!any_ptr(parent) || !mine || !his) return;
    const uint32_t m = (g_esp - 256) & ~15u, at = m + 64, hm = m + 128;
    const uint32_t get[2] = {cam, m}, get_h[2] = {MEM32(harry + 0x28), hm};
    call_guest(sub_0016AEE0, m, 2, get);
    const float c[3] = {MEMF(m + 0x30), MEMF(m + 0x34), MEMF(m + 0x38)};
    if (dist3(c, g_sight_at) > 1.0f) return;
    call_guest(sub_0016AEE0, m, 2, get_h);
    for (int i = 0; i < 16; i++) MEM32(at + 4 * i) = MEM32(m + 4 * i);
    for (int i = 0; i < 3; i++) MEM32(at + 0x30 + 4 * i) = MEM32(hm + 0x30 + 4 * i);
    const uint32_t to_harry[3] = {cam, at, 0}, to_focus[3] = {cam, at, 1}, back[3] = {cam, m, 1};
    call_guest(sub_0016B7C0, m, 3, to_harry);
    if (parent != his) {
        const uint32_t off[2] = {parent, cam}, on[3] = {his, cam, 8};
        call_guest(sub_0016B420, m, 2, off);
        call_guest(sub_0016B480, m, 3, on);
    }
    for (int i = 0; i < 3; i++) MEMF(at + 0x30 + 4 * i) = MEMF(CAM_FOCUS + 4 * i);
    call_guest(sub_0016B7C0, m, 3, to_focus);
    call_guest(sub_0016B7C0, m, 3, back);
    const uint32_t now = room_of(cam);
    g_room_ticks++;
    if (now != his) g_room_other++;
    if (now == mine) return;
    g_room_fixed++;
    if (g_room_seq == g_room_fix_seq + 1 && mine == g_room_fix_to && now == g_room_fix_from) g_room_back++;
    g_room_fix_seq = g_room_seq, g_room_fix_from = mine, g_room_fix_to = now;
    if (g_room_lines++ < 5)
        fprintf(stderr, "[CAMROOM] the camera's room put right: it was in '%.40s', the line from Harry leads to "
                "'%.40s' (Harry's room '%.40s'; camera %.0f %.0f %.0f, focus %.0f %.0f %.0f)\n", node_name(mine),
                node_name(now), node_name(his), c[0], c[1], c[2], MEMF(CAM_FOCUS), MEMF(CAM_FOCUS + 4),
                MEMF(CAM_FOCUS + 8));
}

extern int hpps_CamWallCheck(const float cam[3], const float focus[3]);
extern void hpps_CamProbeTag(const char *tag);
extern void hpps_CamProbeEnd(const float from[4], const float to[4], const float left[4]);

static void wall_check(const float cam[3])
{
    const float f[3] = {MEMF(CAM_FOCUS), MEMF(CAM_FOCUS + 4), MEMF(CAM_FOCUS + 8)};
    if (!hpps_CamWallCheck(cam, f)) return;
    const float len = dist3(cam, f);
    float from[4] = {f[0], f[1], f[2], MEMF(CAM_POS + 12)}, to[4], was[4];
    for (int i = 0; i < 3; i++) to[i] = cam[i] + (cam[i] - f[i]) * (300.0f / len);
    to[3] = from[3];
    memcpy(was, to, sizeof was);
    hpps_CamProbeTag("[CAMWALL] the probe from Harry on through the camera, to 300 past it:");
    probe_point(f, to);
    hpps_CamProbeEnd(from, was, to);
    fprintf(stderr, "[CAMWALL] that probe stopped %.1f units past the camera (%.1f %.1f %.1f)\n", dist3(to, f) - len,
            to[0], to[1], to[2]);
}

#define BLOCK_COUNT 0x0031FA80u
#define BLOCK_LIST  0x0031FA7Cu
#define BLOCK_TYPE  0x0031F630u
#define TRI_LIST    0x0036E9F0u
#define TRI_COUNT   0x0036E9F4u
#define TRI_MAX     1000u
#define CAM_NEAR    0xECu
#define NEAR_LEAST  1.0f
#define CLEAR_ROOM  1.0f
extern void sub_00174FE0(void);
extern void sub_001750B0(void);
extern void sub_001605B0(void);
extern void sub_00170100(void);
extern int hpps_WorldCamScales(float *xs, float *ys);

static float g_near_game = -1;
static float g_near_set = -1;
static ULONGLONG g_near_ms;
static unsigned g_clear_ticks, g_clear_in;
static float g_clear_least, g_clear_face;

static float corner_k(void)
{
    float xs = 0.75f, ys = 4.0f / 3.0f, a, b;
    if (hpps_WorldCamScales(&a, &b) && a > 0.1f && a < 10.0f && b > 0.1f && b < 10.0f) xs = a, ys = b;
    return sqrtf(1.0f + 1.0f / (xs * xs) + 1.0f / (ys * ys));
}

static float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static void nearest_on_tri(const float p[3], const float a[3], const float b[3], const float c[3], float out[3])
{
    float ab[3], ac[3], ap[3], bp[3], cp[3];
    for (int i = 0; i < 3; i++) ab[i] = b[i] - a[i], ac[i] = c[i] - a[i], ap[i] = p[i] - a[i];
    const float d1 = dot3(ab, ap), d2 = dot3(ac, ap);
    if (d1 <= 0 && d2 <= 0) { memcpy(out, a, 12); return; }
    for (int i = 0; i < 3; i++) bp[i] = p[i] - b[i];
    const float d3 = dot3(ab, bp), d4 = dot3(ac, bp);
    if (d3 >= 0 && d4 <= d3) { memcpy(out, b, 12); return; }
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) {
        const float v = d1 / (d1 - d3);
        for (int i = 0; i < 3; i++) out[i] = a[i] + ab[i] * v;
        return;
    }
    for (int i = 0; i < 3; i++) cp[i] = p[i] - c[i];
    const float d5 = dot3(ab, cp), d6 = dot3(ac, cp);
    if (d6 >= 0 && d5 <= d6) { memcpy(out, c, 12); return; }
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) {
        const float w = d2 / (d2 - d6);
        for (int i = 0; i < 3; i++) out[i] = a[i] + ac[i] * w;
        return;
    }
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) {
        const float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        for (int i = 0; i < 3; i++) out[i] = b[i] + (c[i] - b[i]) * w;
        return;
    }
    const float den = 1.0f / (va + vb + vc), v = vb * den, w = vc * den;
    for (int i = 0; i < 3; i++) out[i] = a[i] + ab[i] * v + ac[i] * w;
}

static float nearest_face(uint32_t tris, uint32_t count, const float q[3], float reach)
{
    float least = reach;
    for (uint32_t t = 0; t < count; t++) {
        const uint32_t at = tris + 0x40u * t;
        float v[3][3], e1[3], e2[3], nrm[3], qa[3], foot[3], away[3];
        for (int k = 0; k < 3; k++)
            for (int i = 0; i < 3; i++) v[k][i] = MEMF(at + 0x10u * k + 4 * i);
        for (int i = 0; i < 3; i++) e1[i] = v[1][i] - v[0][i], e2[i] = v[2][i] - v[0][i], qa[i] = q[i] - v[0][i];
        nrm[0] = e1[1] * e2[2] - e1[2] * e2[1], nrm[1] = e1[2] * e2[0] - e1[0] * e2[2];
        nrm[2] = e1[0] * e2[1] - e1[1] * e2[0];
        if (dot3(qa, nrm) <= 0) continue;
        nearest_on_tri(q, v[0], v[1], v[2], foot);
        for (int i = 0; i < 3; i++) away[i] = q[i] - foot[i];
        const float d = sqrtf(dot3(away, away));
        if (d < least) least = d;
    }
    return least;
}

static void near_restore(void)
{
    const uint32_t cam = MEM32(CAM_OBJ);
    if (g_near_set < 0 || !any_ptr(cam)) return;
    if (MEMF(cam + CAM_NEAR) == g_near_set) MEMF(cam + CAM_NEAR) = g_near_game;
    g_near_set = -1;
}

static void near_fit(void)
{
    const uint32_t cam = MEM32(CAM_OBJ), n = MEM32(BLOCK_COUNT), list = MEM32(BLOCK_LIST);
    if (!any_ptr(cam)) return;
    const float now = MEMF(cam + CAM_NEAR);
    if (g_near_set < 0 || now != g_near_set) g_near_game = now, g_near_set = -1;
    if (!(g_near_game > NEAR_LEAST && g_near_game < 1000.0f) || !any_ptr(list) || n > 1000) return;
    const float k = corner_k(), reach = g_near_game * k + CLEAR_ROOM;
    const float c[3] = {MEMF(CAM_POS), MEMF(CAM_POS + 4), MEMF(CAM_POS + 8)};
    const uint32_t top = (g_esp - 512) & ~15u, box = top, in_node = top + 64, nm = top + 128, ext = top + 192;
    for (int i = 0; i < 16; i++) MEMF(box + 4 * i) = i % 5 == 0 ? 1.0f : 0.0f;
    for (int i = 0; i < 3; i++) MEMF(box + 0x30 + 4 * i) = c[i], MEMF(ext + 4 * i) = reach;
    MEM32(box + 0x3C) = MEM32(CAM_POS + 12);
    uint32_t reach_bits;
    memcpy(&reach_bits, &reach, 4);
    const uint32_t open[3] = {1, TRI_MAX, 0};
    call_guest(sub_00174FE0, top, 3, open);
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t node = MEM32(list + 4 * i);
        if (MEM8(BLOCK_TYPE + i) || !any_ptr(node)) continue;
        const uint32_t get[2] = {node, nm}, place[3] = {in_node, box, nm}, gather[5] = {node, in_node, ext, reach_bits,
                                                                                        nm};
        call_guest(sub_0016AEE0, top, 2, get);
        call_guest(sub_001605B0, top, 3, place);
        call_guest(sub_00170100, top, 5, gather);
    }
    const uint32_t count = MEM32(TRI_COUNT), tris = MEM32(TRI_LIST);
    const float face = any_ptr(tris) && count <= TRI_MAX ? nearest_face(tris, count, c, reach) : reach;
    call_guest(sub_001750B0, top, 0, NULL);
    g_clear_ticks++;
    if (face >= reach) {
        near_restore();
        return;
    }
    const float want = fmaxf(NEAR_LEAST, (face - CLEAR_ROOM) / k);
    MEMF(cam + CAM_NEAR) = want;
    g_near_set = want, g_near_ms = GetTickCount64();
    g_clear_in++;
    if (g_clear_in == 1 || want < g_clear_least) g_clear_least = want, g_clear_face = face;
}

static float g_guard_pulled;
static int g_guard_new;

static void guard_measure(void)
{
    if (!hpps_CameraGuard() || !camera_turnable()) return;
    float cam[4] = {MEMF(CAM_POS), MEMF(CAM_POS + 4), MEMF(CAM_POS + 8), MEMF(CAM_POS + 12)};
    float dx = cam[0] - MEMF(CAM_FOCUS), dy = cam[1] - MEMF(CAM_FOCUS + 4), dz = cam[2] - MEMF(CAM_FOCUS + 8);
    if (dx * dx + dy * dy + dz * dz <= 1.0f) return;
    float p[4] = {cam[0], cam[1], cam[2], cam[3]};
    probe_from_focus(p);
    float px = p[0] - cam[0], py = p[1] - cam[1], pz = p[2] - cam[2];
    g_guard_pulled = sqrtf(px * px + py * py + pz * pz);
    g_guard_new = 1;
    for (int i = 0; i < 3; i++) g_sight_at[i] = cam[i];
    g_sight_clear = g_guard_pulled < 0.01f;
    g_sight_new = 1;
    wall_check(cam);
}

static int g_lost_early;
#define FOLLOW_STILL  1.0f
#define LOST_STILL    0.5f
#define STUCK_FURTHER 80.0f
int hpps_CameraGuardPress(void)
{
    if (g_guard_press <= 0) return 0;
    g_guard_press--;
    return 1;
}

extern void sub_00018120_gen(void);
extern void sub_000180A0(void);
void sub_00018120(void)
{
    if (g_lost_early) {
        g_lost_early = 0;
        if (!MEM8(0x0032038Eu) && MEM32(0x0031F5D0u) == 1) {
            fprintf(stderr, "[CAMGUARD] the game's lost-camera reset run early (sub_000180A0; trail at %u, the "
                    "camera's point %u)\n", MEM32(0x00320268u), MEM32(0x00320354u));
            call_guest(sub_000180A0, g_esp, 0, NULL);
        }
    }
    sub_00018120_gen();
}

static void camera_guard(void)
{
    static float blocked_t, still_t, cool_t, cam0[3], foc0[3], dist0;
    float dt = frame_dt();
    float cam[4] = {MEMF(CAM_POS), MEMF(CAM_POS + 4), MEMF(CAM_POS + 8), MEMF(CAM_POS + 12)};
    float foc[3] = {MEMF(CAM_FOCUS), MEMF(CAM_FOCUS + 4), MEMF(CAM_FOCUS + 8)};
    float tick_pulled = g_guard_new ? g_guard_pulled : 0;
    g_guard_new = 0;
    if (cool_t > 0) cool_t -= dt;
    static float log_t;
    static int turnable_frames, frames;
    static float max_pulled, max_still, max_away;
    const int turnable = camera_turnable();
    frames++;
    turnable_frames += turnable;
    log_t += dt;
    if (log_t >= 1.0f) {
        uint32_t player = MEM32(PLAYER), ctrl = guest_ptr(player) ? MEM32(player + 0xDC) : 0;
        fprintf(stderr, "[CAMGUARD] %s: player's camera %d of %d frames ([31F5D0] %u, [32038E] %u, [32038F] %u, "
                "[320378] %u, Harry %X) | most this second: probe pulled %.0f, camera still %.1f s, Harry away %.0f | "
                "camera %.0f %.0f %.0f focus %.0f %.0f %.0f distance %.0f | rail near %.0f %.0f far %.0f %.0f, at %.2f x "
                "%.2f\n",
                hpps_CameraGuard() ? "on" : "off", turnable_frames,
                frames, MEM32(0x0031F5D0u), MEM8(0x0032038Eu), MEM8(0x0032038Fu), MEM8(0x00320378u),
                guest_ptr(ctrl) ? MEM32(ctrl + 0x2564) : 0xFFFFFFFFu, max_pulled, max_still, max_away, cam[0], cam[1],
                cam[2], foc[0], foc[1], foc[2], dist3(cam, foc),
                camera_rail() ? MEMF(camera_rail()) : 0.0f,
                camera_rail() ? MEMF(camera_rail() + 4) : 0.0f, camera_rail() ? MEMF(camera_rail() + 0x20) : 0.0f,
                camera_rail() ? MEMF(camera_rail() + 0x24) : 0.0f, MEMF(0x00320368u), MEMF(0x003202B4u));
        fprintf(stderr, "[CAMSLIDE] walls: left %u right %u, turned away %u ticks (%u close), push held back %u ticks "
                "(%.0f units) | kept in Harry's view %u ticks (most %.0f units in, nearest %.0f from him, %u under 80), "
                "through a wall from where it was %u (round its end %u), turn stopped %u, collision from Harry %u, over "
                "his head refused %u | after Harry's trail %u of %u ticks, lost him and his trail %u (reset %u)\n",
                MEM8(0x0032038Cu), MEM8(0x0032038Du), g_spun, g_spun_close, g_held, g_held_units, g_kept, g_kept_most,
                g_kept ? g_kept_nearest : 0.0f, g_close, g_through, g_round, g_stopped, g_from_harry, g_unblocked,
                g_stick_ticks > g_wall_ticks ? g_stick_ticks - g_wall_ticks : 0, g_stick_ticks, g_lost_seen,
                g_lost_resets);
        if (g_room_ticks)
            fprintf(stderr, "[CAMROOM] %u ticks given their room by the line from Harry: put right %u, in another room "
                    "than Harry's %u, put back the next tick %u\n", g_room_ticks, g_room_fixed, g_room_other,
                    g_room_back);
        g_room_ticks = g_room_fixed = g_room_other = g_room_lines = g_room_back = 0;
        if (g_clear_ticks)
            fprintf(stderr, "[CAMCLEAR] %u ticks, the near plane brought in from the game's %.1f in %u (least %.2f, a "
                    "wall %.1f away), the corners %.2f units out for each unit of it\n", g_clear_ticks, g_near_game,
                    g_clear_in, g_clear_in ? g_clear_least : g_near_game, g_clear_in ? g_clear_face : 0.0f, corner_k());
        g_clear_ticks = g_clear_in = 0;
        g_spun = g_spun_close = g_held = 0;
        g_kept = g_stopped = g_from_harry = g_through = g_round = g_close = g_unblocked = 0;
        g_lost_seen = g_lost_resets = 0;
        g_kept_most = 0;
        g_stick_ticks = g_wall_ticks = 0;
        g_held_units = 0;
        log_t = 0;
        turnable_frames = frames = 0;
        max_pulled = max_still = max_away = 0;
    }
    uint32_t pl = MEM32(PLAYER), pc = guest_ptr(pl) ? MEM32(pl + 0xDC) : 0;
    const uint32_t hs = guest_ptr(pc) ? MEM32(pc + 0x2564) : 0x14;
    const int lost = MEM32(0x0031F5D0u) == 1 && !MEM8(0x0032038Eu) && !MEM8(0x0032038Fu) && !MEM8(0x00320378u) &&
                     hs != 0x14 && hs != 0x12 && hs != 0x26 && hs != 0x2A;
    if (!lost) g_lost_early = 0;
    float dx = cam[0] - foc[0], dy = cam[1] - foc[1], dz = cam[2] - foc[2];
    float dist = sqrtf(dx * dx + dy * dy + dz * dz), pulled = turnable ? tick_pulled : 0;
    if (!hpps_CameraGuard() || !(turnable || lost) || cool_t > 0) {
        blocked_t = still_t = 0;
        for (int i = 0; i < 3; i++) cam0[i] = cam[i], foc0[i] = foc[i];
        dist0 = dist;
        return;
    }
    blocked_t = pulled > 20.0f && pulled > dist * 0.25f ? blocked_t + dt : 0;
    float mx = cam[0] - cam0[0], my = cam[1] - cam0[1], mz = cam[2] - cam0[2];
    if (mx * mx + my * my + mz * mz < 2.0f * 2.0f) {
        still_t += dt;
    } else {
        still_t = 0;
        for (int i = 0; i < 3; i++) cam0[i] = cam[i], foc0[i] = foc[i];
        dist0 = dist;
    }
    float fx = foc[0] - foc0[0], fy = foc[1] - foc0[1], fz = foc[2] - foc0[2];
    float away = sqrtf(fx * fx + fy * fy + fz * fz);
    if (pulled > max_pulled) max_pulled = pulled;
    if (still_t > max_still) max_still = still_t;
    if (away > max_away) max_away = away;
    const float further = dist - dist0;
    const char *why = blocked_t >= 0.5f ? "a wall between it and Harry for 0.5 s"
                      : lost && still_t >= LOST_STILL && further > STUCK_FURTHER
                          ? "the game's lost camera stayed put while Harry went off"
                      : still_t >= FOLLOW_STILL && further > STUCK_FURTHER ? "it stayed put while Harry went off"
                      : still_t >= 3.0f && away > 150.0f ? "it stayed put 3 s while Harry walked away"
                                                         : NULL;
    if (!why) return;
    const int lost_rule = lost && still_t >= LOST_STILL && further > STUCK_FURTHER && blocked_t < 0.5f;
    fprintf(stderr, "[CAMGUARD] camera back to Harry: %s (camera %.0f %.0f %.0f, focus %.0f %.0f %.0f, distance %.0f, "
            "probe pulled %.0f, Harry moved %.0f, %.0f further, still %.1f s, stick %u, [320374] %u)\n", why, cam[0],
            cam[1], cam[2], foc[0], foc[1], foc[2], dist, pulled, away, further, still_t, MEM8(0x0032038Eu),
            MEM32(0x00320374u));
    if (lost_rule) g_lost_early = 1;
    else g_guard_press = 3;
    cool_t = 2.0f;
    blocked_t = still_t = 0;
}

void sub_00016450(void)
{
    camera_guard();
    sub_00016450_gen();
    room_from_harry();
}

extern int hpps_FreeLook(void);
extern int hpps_LookToggle(void);
extern void sub_00019950_gen(void);
extern void sub_00140330_gen(void);

#define LOOK_YAW    0x0032084Cu
#define LOOK_PITCH  0x00320848u
#define ACT_LOOK_X  0x00356C94u
#define ACT_LOOK_Y  0x00356C28u

static ULONGLONG g_look_ms;

static struct { unsigned tick, frame; float stick, boost, turned; ULONGLONG t0; } g_lk;
static int g_lk_frame;

static void free_look_step(void)
{
    static LARGE_INTEGER freq, last;
    static float yaw, pitch, vyaw, vpitch;
    LARGE_INTEGER now;
    uint32_t table = MEM32(ACTIONS);
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    double dt = last.QuadPart ? (double)(now.QuadPart - last.QuadPart) / (double)freq.QuadPart : 1.0;
    last = now;
    if (dt > 0.3) {
        yaw = MEMF(LOOK_YAW);
        pitch = MEMF(LOOK_PITCH);
        vyaw = vpitch = 0;
        dt = 0;
    }
    uint32_t ax = MEM32(table + 16) + 24 * MEM32(ACT_LOOK_X), ay = MEM32(table + 16) + 24 * MEM32(ACT_LOOK_Y);
    float sx = MEMF(ax), sy = MEMF(ay);
    if (app_MouseDrives()) {
        const float ease = dt > 0 ? 1.0f - expf(-(float)dt / 0.05f) : 0.0f;
        vyaw += ((sx + app_MouseTiltX()) * 2.5f - vyaw) * ease;
        vpitch += ((sy + app_MouseTiltY()) * 1.8f - vpitch) * ease;
    } else {
        const float ease = dt > 0 ? 1.0f - expf(-(float)dt / 0.1f) : 0.0f;
        vyaw += (sx * 2.5f * app_MouseBoostX() - vyaw) * ease;
        vpitch += (sy * 1.8f * app_MouseBoostY() - vpitch) * ease;
    }
    yaw += vyaw * (float)dt;
    pitch += vpitch * (float)dt;
    {
        ULONGLONG ms = GetTickCount64();
        if (g_lk_frame) g_lk.frame++;
        else g_lk.tick++;
        g_lk.stick = fabsf(sx) > g_lk.stick ? fabsf(sx) : g_lk.stick;
        g_lk.boost = app_MouseBoostX() > g_lk.boost ? app_MouseBoostX() : g_lk.boost;
        g_lk.turned += fabsf(vyaw * (float)dt);
        if (!g_lk.t0) g_lk.t0 = ms;
        if (ms - g_lk.t0 >= 1000) {
            float s = (ms - g_lk.t0) / 1000.0f;
            fprintf(stderr, "[LOOK] %.2f s: steps tick %u frame %u, stick %.2f boost %.2f, turned %.0f deg/s, "
                    "frame time %.1f ms, head %.0f %.0f %.0f\n", s, g_lk.tick, g_lk.frame, g_lk.stick, g_lk.boost,
                    g_lk.turned * 57.29578f / s, frame_dt() * 1000.0f, MEMF(CAM_POS), MEMF(CAM_POS + 4),
                    MEMF(CAM_POS + 8));
            memset(&g_lk, 0, sizeof g_lk);
        }
    }
    if (yaw > 3.14159265f) yaw -= 6.28318531f;
    if (yaw < -3.14159265f) yaw += 6.28318531f;
    if (pitch > 1.3f) pitch = 1.3f, vpitch = vpitch > 0 ? 0 : vpitch;
    if (pitch < -1.3f) pitch = -1.3f, vpitch = vpitch < 0 ? 0 : vpitch;
    MEMF(LOOK_YAW) = yaw, MEMF(LOOK_PITCH) = pitch;
    MEMF(ax) = yaw / 0.7f, MEMF(ay) = pitch / 0.7f;
    sub_00019950_gen();
    MEMF(ax) = sx, MEMF(ay) = sy;
}

static int free_look_ready(void)
{
    uint32_t table = MEM32(ACTIONS);
    return hpps_FreeLook() && guest_ptr(table) && guest_ptr(MEM32(table + 16));
}

void sub_00019950(void)
{
    g_look_ms = GetTickCount64();
    if (!free_look_ready()) {
        sub_00019950_gen();
        return;
    }
    free_look_step();
}

extern void hpps_FovFrame(void);
void sub_00140330(void)
{
    hpps_FovFrame();
    if (g_near_set >= 0 && GetTickCount64() - g_near_ms > 200) near_restore();
    if (free_look_ready() && MEM32(0x0031F5D0u) == 2 && GetTickCount64() - g_look_ms < 100) {
        uint32_t s_esp = g_esp, s_eax = g_eax, s_ebx = g_ebx, s_ecx = g_ecx, s_edx = g_edx, s_esi = g_esi,
                 s_edi = g_edi, s_ebp = g_ebp;
        g_esp -= 4;
        MEM32(g_esp) = 0;
        g_lk_frame = 1;
        free_look_step();
        g_lk_frame = 0;
        g_esp = s_esp, g_eax = s_eax, g_ebx = s_ebx, g_ecx = s_ecx, g_edx = s_edx, g_esi = s_esi, g_edi = s_edi;
        g_ebp = s_ebp;
    }
    sub_00140330_gen();
}

uint8_t hpps_LookWhite(uint8_t white)
{
    static int was, on;
    static ULONGLONG since;
    if (!hpps_LookToggle()) {
        on = 0;
        return white;
    }
    ULONGLONG now = GetTickCount64();
    int down = white > 30;
    if (down && !was) on = !on, since = now;
    was = down;
    if (on && now - since > 500 && now - g_look_ms > 500) on = 0;
    return on || down ? 255 : 0;
}

extern int hpps_CameraThroughObjects(void);
extern void sub_000138E0_gen(void);

#define BLOCK_MAX   128
#define NODE_RADIUS 0x24
#define NODE_NAME   0x28

static int any_ptr(uint32_t p) { return (p >= 0x00010000u && p < 0x04000000u) || guest_ptr(p); }

static float ignore_radius(void)
{
    static float v = -1;
    if (v < 0) {
        const char *e = getenv("RECOMP_CAMERA_IGNORE_RADIUS");
        v = e ? (float)atof(e) : 400.0f;
        if (v < 0) v = 0;
    }
    return v;
}

static int ignored(uint32_t i, uint32_t b)
{
    return MEM8(BLOCK_TYPE + i) == 0 && any_ptr(b) && MEMF(b + NODE_RADIUS) < ignore_radius();
}

static void blockers_log(uint32_t n, uint32_t list)
{
    static uint32_t last_n = 0xFFFFFFFFu, last_list, last_sum;
    uint32_t sum = 0;
    for (uint32_t i = 0; i < n; i++) sum = sum * 31u + MEM32(list + 4 * i);
    if (n == last_n && list == last_list && sum == last_sum) return;
    last_n = n, last_list = list, last_sum = sum;
    fprintf(stderr, "[CAMBLOCK] %u camera blockers (nodes under radius %.0f pass):", n, ignore_radius());
    for (uint32_t i = 0; i < n; i++) {
        uint32_t b = MEM32(list + 4 * i);
        if (MEM8(BLOCK_TYPE + i)) {
            fprintf(stderr, " %u:character", i);
            continue;
        }
        uint32_t name = any_ptr(b) ? MEM32(b + NODE_NAME) : 0;
        fprintf(stderr, " %u:'%.40s' r%.0f%s", i, any_ptr(name) ? (const char *)XBOX_PTR(name) : "?",
                any_ptr(b) ? MEMF(b + NODE_RADIUS) : 0.0f, ignored(i, b) ? " PASS" : "");
    }
    fprintf(stderr, "\n");
}

void sub_000138E0(void)
{
    uint32_t n = MEM32(BLOCK_COUNT), list = MEM32(BLOCK_LIST);
    if (!hpps_CameraThroughObjects() || !any_ptr(list) || n == 0 || n > BLOCK_MAX) {
        sub_000138E0_gen();
        return;
    }
    blockers_log(n, list);
    uint32_t keep_b[BLOCK_MAX], kept = 0;
    uint8_t keep_t[BLOCK_MAX];
    for (uint32_t i = 0; i < n; i++) keep_b[i] = MEM32(list + 4 * i), keep_t[i] = MEM8(BLOCK_TYPE + i);
    for (uint32_t i = 0; i < n; i++) {
        if (ignored(i, keep_b[i])) continue;
        MEM32(list + 4 * kept) = keep_b[i];
        MEM8(BLOCK_TYPE + kept) = keep_t[i];
        kept++;
    }
    if (kept == n) {
        sub_000138E0_gen();
        return;
    }
    MEM32(BLOCK_COUNT) = kept;
    sub_000138E0_gen();
    MEM32(BLOCK_COUNT) = n;
    for (uint32_t i = 0; i < n; i++) MEM32(list + 4 * i) = keep_b[i], MEM8(BLOCK_TYPE + i) = keep_t[i];
}
