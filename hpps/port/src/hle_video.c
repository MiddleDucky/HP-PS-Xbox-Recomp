#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

#define RECOMP_GENERATED_CODE
#include "recomp/gen/recomp_types.h"

#define ARG(i)  MEM32(g_esp + 4 + 4 * (i))

extern uint32_t xbox_Nv2aVblankCount(void);

static int d3d_hle(void)
{
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("RECOMP_HLE_D3D");
        on = !(e && *e == '0');
    }
    return on;
}

static int trace_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char *t = getenv("RECOMP_XMV_TRACE");
        on = t && *t && *t != '0';
    }
    return on;
}

#define XMV_FIELD_POLL_RET 0x001C449Eu

static int xmv_wait_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("RECOMP_XMV_WAIT");
        on = !(e && *e == '0');
    }
    return on;
}

static uint32_t xmv_field_wait(void)
{
    static uint32_t last = 0xFFFFFFFFu;
    uint32_t v = xbox_Nv2aVblankCount();
    int ms;
    for (ms = 0; v == last && ms < 20; ms++) {
        Sleep(1);
        v = xbox_Nv2aVblankCount();
    }
    last = v;
    return v;
}

extern void sub_001934C0_gen(void);
void sub_001934C0(void)
{
    static DWORD t0;
    uint32_t p = ARG(0);
    if (d3d_hle() && p) {
        MEM32(p + 4) = MEM32(g_esp) == XMV_FIELD_POLL_RET && xmv_wait_on()
                           ? xmv_field_wait() : xbox_Nv2aVblankCount();
        MEM32(p) = 3;
        g_esp += 8;
    } else {
        sub_001934C0_gen();
    }
    if (trace_on() && p) {
        DWORD now = GetTickCount();
        if (now - t0 >= 1000) {
            fprintf(stderr, "[XMV] field status: field=%u vblank=%u\n", MEM32(p), MEM32(p + 4));
            t0 = now;
        }
    }
}

extern void sub_0019D910_gen(void);
void sub_0019D910(void)
{
    if (!d3d_hle()) {
        sub_0019D910_gen();
        return;
    }
    g_eax = 1;
    g_esp += 4;
}

extern int hpps_Widescreen(void);
extern uint32_t hpps_FovPercent(void);
extern int hpps_CutsceneBarsShown(void);
static volatile DWORD g_cut_frame_ms;
extern void sub_0016A4A0_gen(void);
void sub_0016A4A0(void)
{
    uint32_t cam = ARG(0);
    float xs = MEMF(g_esp + 8), ys = MEMF(g_esp + 12);
    {
        static uint32_t seen[64][2];
        static int n;
        uint32_t caller = MEM32(g_esp);
        int i = 0;
        while (i < n && !(seen[i][0] == cam && seen[i][1] == caller)) i++;
        if (i == n && n < 64) {
            seen[n][0] = cam, seen[n][1] = caller, n++;
            fprintf(stderr, "[CAM] cam %08X from %08X xs %g ys %g\n", cam, caller, xs, ys);
        }
    }
    int menu_cam = cam && (cam == MEM32(0x34F998) || cam == MEM32(0x34F944));
    int menu_scale = fabsf(xs - 2.4f) < 0.001f || fabsf(xs - 3.2f) < 0.001f;
    const uint32_t cam_mode = MEM32(0x31F5D0u);
    const int cut_playing = g_cut_frame_ms && GetTickCount() - g_cut_frame_ms < 200;
    int cutscene = MEM8(0x331161u) != 0 || (cam_mode != 1 && cam_mode != 2) || hpps_CutsceneBarsShown() || cut_playing;
    int effect_cam = (cam && cam == MEM32(0x347804u)) || !(xs > 0.0f) || fabsf(ys / xs - 4.0f / 3.0f) > 0.01f;
    float fov_k = (menu_cam || menu_scale || effect_cam) ? 1.0f
                : cutscene                               ? 0.8f
                                                         : (float)hpps_FovPercent() / 100.0f;
    {
        static int last = -1;
        const int now = menu_cam || menu_scale || effect_cam ? 0 : cutscene ? 1 : 2;
        if (now != last && now != 0) {
            static int n;
            if (n++ < 300)
                fprintf(stderr, "[FOV] %s: %.0f %% (cutscene flag %u, camera mode %u, bars %d, cut file %d, caller %08X, xs %g)\n",
                        now == 1 ? "cutscene" : "player's camera", fov_k * 100.0f, MEM8(0x331161u), cam_mode,
                        hpps_CutsceneBarsShown(), cut_playing, MEM32(g_esp), xs);
            last = now;
        }
    }
    if (!d3d_hle() || !hpps_Widescreen() || !(xs > 0.0f) || fabsf(ys / xs - 4.0f / 3.0f) > 0.01f) {
        if (fov_k == 1.0f || !(xs > 0.0f) || !(ys > 0.0f)) {
            sub_0016A4A0_gen();
            return;
        }
        MEMF(cam + 0xE4) = xs / fov_k;
        MEMF(cam + 0xE8) = ys / fov_k;
        g_esp += 4;
        return;
    }
    if (cam && (cam == MEM32(0x34F998) || cam == MEM32(0x34F944))) {
        MEMF(cam + 0xE4) = nextafterf(nextafterf(xs, INFINITY), INFINITY);
        MEMF(cam + 0xE8) = ys;
        g_esp += 4;
        return;
    }
    MEMF(cam + 0xE4) = xs * 0.75f / fov_k;
    MEMF(cam + 0xE8) = ys / fov_k;
    g_esp += 4;
}

static volatile int g_menu_movie;

int hpps_MenuMovie(void)
{
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("RECOMP_MENU_MOVIE_CROP");
        on = !(e && *e == '0');
    }
    return on && g_menu_movie;
}

extern int hpps_SkipIntro(void);

static int intro_logo(const char *n)
{
    return _stricmp(n, "movies/splashwb.thp") == 0 || _strnicmp(n, "movies/ea_", 10) == 0;
}

extern void sub_00164450_gen(void);
void sub_00164450(void)
{
    uint32_t name = ARG(0);
    if (name && hpps_SkipIntro() && intro_logo((const char *)XBOX_PTR(name))) {
        fprintf(stderr, "[XMV] skipped %s (skip_intro)\n", (const char *)XBOX_PTR(name));
        g_eax = 0;
        g_esp += 4;
        return;
    }
    int menu = name && _stricmp((const char *)XBOX_PTR(name), "movies/frontend.thp") == 0;
    if (menu) g_menu_movie = 1;
    sub_00164450_gen();
    if (menu) g_menu_movie = 0;
}

extern int hpps_IntroOnNewGame(void);
#define LVL_WANT 0x00356BB4u
#define LVL_NOW 0x00356CC4u
#define FE_STATE 0x00325344u
#define FE_ATTRACT 0x003253A4u
static int g_intro_trailer, g_intro_pending, g_intro_seen_menu;
extern void sub_00149500_gen(void);
void sub_00149500(void)
{
    const uint32_t now = MEM32(LVL_NOW), want = MEM32(LVL_WANT);
    if (now != want && hpps_IntroOnNewGame()) {
        if (now == 1 && want == 0x20 && !g_intro_seen_menu) {
            MEM32(LVL_WANT) = 2, g_intro_trailer = 1;
            fprintf(stderr, "[INTRO] boot: the trailer in place of the opening cutscene (level 0x20 -> front end)\n");
        } else if (now == 2 && want == 6 && !MEM8(0x322D50)) {
            MEM32(LVL_WANT) = 0x20, g_intro_pending = 1;
            fprintf(stderr, "[INTRO] New Game: the opening cutscene (hpm01) first, then day0\n");
        } else if (now == 0x20 && g_intro_pending) {
            fprintf(stderr, "[INTRO] the opening cutscene is over: day0 (the game asked for level %u)\n", want);
            MEM32(LVL_WANT) = 6, g_intro_pending = 0;
        }
    }
    {
        static int lvl = -1, playing;
        if (lvl < 0) {
            lvl = 0;
            const char *e = getenv("RECOMP_PLAY_CUTSCENE");
            for (int l = 0x20; e && *e && l < 0x4B; l++) {
                const uint32_t np = MEM32(0x0021880Cu + 4u * (uint32_t)l);
                if (np && !_stricmp((const char *)XBOX_PTR(np), e)) lvl = l;
            }
            if (e && *e) fprintf(stderr, "[DEBUG] RECOMP_PLAY_CUTSCENE=%s: %s\n", e, lvl ? "level found" : "NO SUCH CUTSCENE");
        }
        const uint32_t n2 = MEM32(LVL_NOW), w2 = MEM32(LVL_WANT);
        if (lvl && n2 == 2 && w2 >= 6 && w2 != (uint32_t)lvl) {
            fprintf(stderr, "[DEBUG] RECOMP_PLAY_CUTSCENE: level %u asked for from the front end, cutscene level 0x%X played\n",
                    w2, lvl);
            MEM32(LVL_WANT) = (uint32_t)lvl, playing = 1, g_intro_pending = 0;
        } else if (playing && n2 == (uint32_t)lvl && w2 != n2) {
            fprintf(stderr, "[DEBUG] RECOMP_PLAY_CUTSCENE: the cutscene is over, back to the front end\n");
            MEM32(LVL_WANT) = 2, playing = 0;
        }
    }
    if (MEM32(LVL_WANT) == 2) g_intro_seen_menu = 1;
    sub_00149500_gen();
}

extern void sub_00023D50_gen(void);
void sub_00023D50(void)
{
    if (g_intro_trailer && MEM32(FE_STATE) == 1) {
        g_intro_trailer = 0;
        MEM32(FE_STATE) = 9, MEM8(FE_ATTRACT) = 1;
        fprintf(stderr, "[INTRO] front end: the idle trailer first (attract state 9)\n");
    }
    sub_00023D50_gen();
}

static volatile int g_loading;

int hpps_LoadingScreen(void)
{
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("RECOMP_LOADING_CROP");
        on = !(e && *e == '0');
    }
    return on && g_loading;
}

static volatile int g_loads;
int hpps_LoadingCount(void) { return g_loads; }

int hpps_TextIcon(uint32_t tex)
{
    if (!tex) return 0;
    const uint32_t data = MEM32(tex + 4);
    for (uint32_t i = 0; i < 12; i++) {
        uint32_t rec = MEM32(0x331638 + 4 * i);
        if (rec && (rec + 0x20 == tex || (data && MEM32(rec + 0x20 + 4) == data))) return 1;
    }
    return 0;
}

int hpps_TextIconData(uint32_t pixels)
{
    if (!pixels) return 0;
    for (uint32_t i = 0; i < 12; i++) {
        uint32_t rec = MEM32(0x331638 + 4 * i);
        if (rec && ((MEM32(rec + 0x20 + 4) ^ pixels) & 0x0FFFFFFFu) == 0) return 1;
    }
    return 0;
}

void hpps_TextIconDump(void)
{
    fprintf(stderr, "[WIDE]   text icons:");
    for (uint32_t i = 0; i < 12; i++) {
        uint32_t rec = MEM32(0x331638 + 4 * i);
        fprintf(stderr, " %08X", rec ? rec + 0x20 : 0);
    }
    fprintf(stderr, "\n");
}

extern void sub_00148100_gen(void);
void sub_00148100(void)
{
    g_loads++;
    g_loading = 1;
    sub_00148100_gen();
    g_loading = 0;
}

#define ARRIVAL_LEVEL 71u
extern void sub_00029250(void);

static uint32_t g_hall_plates_cut;

static uint32_t call_guest(void (*fn)(void), int n, const uint32_t *args)
{
    uint32_t s_esp = g_esp, s_ebx = g_ebx, s_esi = g_esi, s_edi = g_edi, s_ebp = g_ebp, s_ecx = g_ecx, s_edx = g_edx;
    uint32_t sp = s_esp;
    for (int i = n; i-- > 0;) sp -= 4, MEM32(sp) = args[i];
    sp -= 4, MEM32(sp) = 0;
    g_esp = sp;
    fn();
    const uint32_t r = g_eax;
    g_esp = s_esp, g_ebx = s_ebx, g_esi = s_esi, g_edi = s_edi, g_ebp = s_ebp, g_ecx = s_ecx, g_edx = s_edx;
    return r;
}

static uint32_t guest_str(uint32_t *sp, const char *s)
{
    const uint32_t n = (uint32_t)strlen(s) + 1;
    *sp = (*sp - n) & ~3u;
    memcpy((void *)XBOX_PTR(*sp), s, n);
    return *sp;
}

static void hall_plates(uint32_t cut)
{
    const uint32_t frames = MEM32(cut + 0xA4);
    if (MEM32(0x356CC4) != ARRIVAL_LEVEL || cut == g_hall_plates_cut || (frames != 32 && frames != 1367) ||
        !MEM32(0x32E1EC) || MEM32(0x32E168))
        return;
    g_hall_plates_cut = cut;
    uint32_t s_esp = g_esp, sp = (g_esp - 0x80) & ~15u;
    const uint32_t name = guest_str(&sp, "EntranceHall");
    sp = (sp - 0x30) & ~15u;
    const uint32_t node = sp, arg = sp + 0x2C;
    MEM32(node + 0x28) = name;
    MEM32(arg) = node;
    g_esp = sp;
    const uint32_t a[1] = {arg};
    call_guest(sub_00029250, 1, a);
    g_esp = s_esp;
    fprintf(stderr, "[HALL] points plates %s (part of %u frames)\n", MEM32(0x32E168) ? "on" : "NOT made", frames);
}

static SRWLOCK g_hog_lock = SRWLOCK_INIT;
static __thread int g_hog_depth;

static void hog_enter(void)
{
    if (g_hog_depth++ == 0) AcquireSRWLockExclusive(&g_hog_lock);
}

static void hog_leave(void)
{
    if (--g_hog_depth == 0) ReleaseSRWLockExclusive(&g_hog_lock);
}

extern void sub_00159280_gen(void), sub_001592D0_gen(void);
static int g_hall_digits;

static void hog_mount(void)
{
    if (MEM32(g_esp) == 0x00140BB1u && MEM32(0x356CC4) == ARRIVAL_LEVEL && !g_hall_digits) {
        const uint32_t tag = ARG(1);
        uint32_t s_esp = g_esp, sp = (g_esp - 0x40) & ~15u;
        const uint32_t path = guest_str(&sp, "resource/hognight.hog");
        g_esp = sp;
        const uint32_t a[2] = {path, tag};
        call_guest(sub_00159280_gen, 2, a);
        g_esp = s_esp;
        g_hall_digits = 1;
        fprintf(stderr, "[HALL] level 71: resource/hognight.hog mounted, searched last (the plates' digit sprites)\n");
    }
    sub_00159280_gen();
}

static void hog_unmount(void)
{
    const int more = MEM32(g_esp) == 0x00141BF0u && g_hall_digits;
    const uint32_t a[1] = {ARG(0)};
    sub_001592D0_gen();
    if (more) {
        const uint32_t ret = g_eax;
        call_guest(sub_001592D0_gen, 1, a);
        g_eax = ret;
        g_hall_digits = 0;
        fprintf(stderr, "[HALL] level 71 ends: hognight.hog unmounted\n");
    }
}

extern void sub_00159350_gen(void);
static void hog_find(void)
{
    const uint32_t p = ARG(0);
    char s[128] = "";
    int moved = 0;
    const int on = MEM32(0x356CC4) == ARRIVAL_LEVEL && p;
    if (on) {
        size_t i = 0;
        for (; i < sizeof s - 1 && (s[i] = (char)MEM8(p + i)); i++) {}
        s[i] = 0;
        static const char *const sw[2][2] = {
            {"models/night0intro/night0introdoor_entrancehall_hogwartsexteriorshape.bmsh",
             "models/hogwartsn/hogwartsndoor_entrancehall_hogwartsexterior_1shape.bmsh"},
            {"models/night0intro/night0introdoor_hogwartsexterior_entrancehallshape.bmsh",
             "models/hogwartsn/hogwartsndoor_entrancehall_hogwartsexterior_2shape.bmsh"}};
        for (int k = 0; k < 2; k++)
            if (g_hall_digits && !_stricmp(s, sw[k][0])) {
                memcpy((void *)XBOX_PTR(p), sw[k][1], strlen(sw[k][1]) + 1);
                moved = k + 1;
            }
    }
    sub_00159350_gen();
    if (moved) fprintf(stderr, "[HALL] grounds door leaf %d: the castle's lit mesh %s\n", moved, g_eax ? "used" : "NOT FOUND");
}

void sub_00159280(void) { hog_enter(); hog_mount(); hog_leave(); }
void sub_001592D0(void) { hog_enter(); hog_unmount(); hog_leave(); }
void sub_00159350(void) { hog_enter(); hog_find(); hog_leave(); }

extern int hpps_HouseCupRobes(void);
extern void sub_0016D460_gen(void);
extern void sub_00159830_gen(void);
static int g_robe_pupil = -1;
void sub_0016D460(void)
{
    const uint32_t p = ARG(0);
    int n = -1;
    if (p && hpps_HouseCupRobes()) {
        char s[160];
        size_t i = 0;
        for (; i < sizeof s - 1 && (s[i] = (char)tolower(MEM8(p + i))); i++) {}
        s[i] = 0;
        const char *k = strstr(s, "hpm34_35pupil_");
        if (k && sscanf(k + 14, "%d", &n) == 1 &&
            !((n >= 0 && n <= 10) || (n >= 33 && n <= 43) || (n >= 44 && n <= 52) || (n >= 71 && n <= 79)))
            n = -1;
    }
    g_robe_pupil = n;
    sub_0016D460_gen();
    g_robe_pupil = -1;
}
void sub_00159830(void)
{
    const int n = g_robe_pupil;
    const uint32_t buf = ARG(1), len = ARG(2);
    sub_00159830_gen();
    if (n < 0 || !buf || len < 16 || len > 0x100000) return;
    uint8_t *b = (uint8_t *)XBOX_PTR(buf);
    int swapped = 0;
    for (uint32_t i = 0; i + 15 <= len; i++) {
        if (b[i] != '_' || memcmp(b + i, "_body_", 6) || memcmp(b + i + 11, ".tga", 4)) continue;
        if (!memcmp(b + i + 6, "Gryff", 5)) memcpy(b + i + 6, "Slyth", 5), swapped++;
        else if (!memcmp(b + i + 6, "Slyth", 5)) memcpy(b + i + 6, "Gryff", 5), swapped++;
    }
    if (swapped)
        fprintf(stderr, "[ROBES] house cup crowd: pupil_%d wears the %s robes\n", n,
                (n <= 10 || (n >= 44 && n <= 52)) ? "Slytherin" : "Gryffindor");
}

extern void sub_00180D70_gen(void);
void sub_00180D70(void)
{
    const uint32_t cut = ARG(0);
    g_cut_frame_ms = GetTickCount() | 1u;
    sub_00180D70_gen();
    hall_plates(cut);
}
