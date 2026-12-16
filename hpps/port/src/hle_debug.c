#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define RECOMP_GENERATED_CODE
#include "recomp/gen/recomp_types.h"

#define MAX_OBJS 512

typedef struct {
    uint32_t obj, f0, f4, f8, f28;
    char path[96];
    int open;
} FileObj;

static FileObj g_objs[MAX_OBJS];

static FileObj *slot(uint32_t obj, int make)
{
    FileObj *free_slot = NULL;
    for (int i = 0; i < MAX_OBJS; i++) {
        if (g_objs[i].obj == obj) return &g_objs[i];
        if (!free_slot && !g_objs[i].open) free_slot = &g_objs[i];
    }
    return make ? free_slot : NULL;
}

static void guest_chain(uint32_t sp)
{
    int n = 0;
    fprintf(stderr, "  [FILEOBJ]   chain:");
    for (uint32_t i = 0; i < 128 && n < 10; i++) {
        uint32_t v = MEM32(sp + 4 * i);
        if (v >= 0x11005 && v < 0x190714 && (MEM8(v - 5) == 0xE8 || MEM8(v - 2) == 0xFF || MEM8(v - 6) == 0xFF)) {
            fprintf(stderr, " %08X", v);
            n++;
        }
    }
    fprintf(stderr, "\n");
}

extern void sub_00159620_gen(void);
void sub_00159620(void)
{
    uint32_t path = MEM32(g_esp + 4), obj;
    char p[96] = "?";
    if (path) {
        for (int i = 0; i < 95; i++) {
            p[i] = (char)MEM8(path + i);
            if (!p[i]) break;
        }
        p[95] = 0;
    }
    sub_00159620_gen();
    obj = g_eax;
    if (obj) {
        FileObj *f = slot(obj, 1);
        if (f) {
            if (f->obj == obj && f->open)
                fprintf(stderr, "[FILEOBJ] open %08X (%s) returned an object still open as %s\n", obj, p, f->path);
            f->obj = obj;
            f->f0 = MEM32(obj);
            f->f4 = MEM32(obj + 4);
            f->f8 = MEM32(obj + 8);
            f->f28 = MEM32(obj + 0x28);
            strcpy(f->path, p);
            f->open = 1;
        }
    }
}

extern void sub_001597E0_gen(void);
void sub_001597E0(void)
{
    uint32_t obj = MEM32(g_esp + 4);
    FileObj *f = obj ? slot(obj, 0) : NULL;
    if (obj) {
        uint32_t f0 = MEM32(obj), f4 = MEM32(obj + 4), f8 = MEM32(obj + 8), f28 = MEM32(obj + 0x28);
        const char *why = !f ? "never opened" : !f->open ? "closed twice" :
                          (f0 != f->f0 || f4 != f->f4 || f8 != f->f8 || f28 != f->f28) ? "fields changed" : NULL;
        if (why) {
            fprintf(stderr, "[FILEOBJ] close %08X: %s (%s)\n", obj, why, f ? f->path : "?");
            if (f)
                fprintf(stderr, "  [FILEOBJ]   at open: +0 %08X +4 %08X +8 %08X +28 %08X\n", f->f0, f->f4, f->f8, f->f28);
            fprintf(stderr, "  [FILEOBJ]   now:     +0 %08X +4 %08X +8 %08X +28 %08X, header [-4] %08X\n", f0, f4, f8, f28,
                    MEM32(obj - 4));
            fprintf(stderr, "  [FILEOBJ]   bytes:");
            for (int i = -4; i < 0x30; i += 4) fprintf(stderr, " %08X", MEM32(obj + i));
            fprintf(stderr, "\n");
            guest_chain(g_esp);
        }
        if (f) f->open = 0;
    }
    sub_001597E0_gen();
}

static int crab_trace_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char *t = getenv("RECOMP_CRAB_TRACE");
        on = t && *t && *t != '0';
    }
    return on;
}

static int crab_ptr(uint32_t p) { return p >= 0x80000000u && p < 0x84000000u; }
static int arg_ptr_ok(uint32_t p) { return (p >= 0x00011000u && p < 0x04000000u) || crab_ptr(p); }

static int crab_pos(uint32_t ent, float out[3])
{
    uint32_t obj = MEM32(ent + 0x28);
    if (!crab_ptr(obj)) return 0;
    uint32_t m = obj + 0x40 * (MEM32(obj + 0x2C) + 1);
    for (int i = 0; i < 3; i++) out[i] = MEMF(m + 0x30 + 4 * i);
    return 1;
}

extern void sub_00067380_gen(void);
void sub_00067380(void)
{
    enum { kCrabs = 64 };
    static struct { uint32_t ent, state, last_ms; } seen[kCrabs];
    static int lines;
    uint32_t crab = MEM32(g_esp + 4);
    sub_00067380_gen();
    if (!crab_trace_on() || lines > 20000 || !crab_ptr(crab)) return;
    uint32_t ctrl = MEM32(crab + 0xDC), harry = MEM32(0x3565B0);
    if (!crab_ptr(ctrl) || !crab_ptr(harry)) return;
    int i = 0;
    while (i < kCrabs && seen[i].ent && seen[i].ent != crab) i++;
    if (i == kCrabs) return;
    if (!seen[i].ent) seen[i].ent = crab, seen[i].state = 0xFFFFFFFFu;
    float pc[3], ph[3], d = -1;
    if (crab_pos(crab, pc) && crab_pos(harry, ph))
        d = sqrtf((pc[0] - ph[0]) * (pc[0] - ph[0]) + (pc[1] - ph[1]) * (pc[1] - ph[1]) + (pc[2] - ph[2]) * (pc[2] - ph[2]));
    uint32_t st = MEM32(ctrl + 0x70), now = GetTickCount(), hctrl = MEM32(harry + 0xDC);
    int changed = st != seen[i].state;
    if (!changed && !(d >= 0 && d < 2000 && now - seen[i].last_ms >= 1000)) return;
    seen[i].state = st;
    seen[i].last_ms = now;
    lines++;
    uint32_t name = MEM32(crab + 0x0C);
    fprintf(stderr, "[CRAB] %9.2f s %-14s %s state %u | t74 %.2f tC0 %.2f | dist %.0f crab %.0f %.0f %.0f harry state 0x%X "
            "dt %.4f\n", now / 1000.0, crab_ptr(name) ? (const char *)XBOX_PTR(name) : "?", changed ? "->" : "  ", st,
            MEMF(ctrl + 0x74), MEMF(ctrl + 0xC0), d, d >= 0 ? pc[0] : 0, d >= 0 ? pc[1] : 0, d >= 0 ? pc[2] : 0,
            crab_ptr(hctrl) ? MEM32(hctrl + 0x2564) : 0, MEMF(0x21B7BC));
}

static int script_trace_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char *t = getenv("RECOMP_SCRIPT_TRACE");
        on = t && *t && *t != '0';
    }
    return on;
}

static const char *guest_str(uint32_t p)
{
    if (!((p >= 0x00011000u && p < 0x04000000u) || crab_ptr(p))) return 0;
    const char *c = (const char *)XBOX_PTR(p);
    int n = 0;
    while (n < 40 && c[n] >= 0x20 && c[n] < 0x7F) n++;
    return n > 0 && (n == 40 || c[n] == 0) ? c : 0;
}

extern void hpps_DiffCutscene(void) __attribute__((weak));

static int format_args(uint32_t entry, uint32_t argv, char *buf, int size)
{
    uint32_t n = MEM32(entry + 0x24);
    int k = 0;
    buf[0] = 0;
    for (uint32_t i = 0; i < n && i < 8 && k < size - 64; i++) {
        uint32_t a = MEM32(argv + 8 * i), pv = MEM32(argv + 8 * i + 4);
        const char *sep = i ? ", " : "";
        uint32_t v = (pv >= 0x00011000u && pv < 0x04000000u) || crab_ptr(pv) ? MEM32(pv) : 0;
        const char *str = guest_str(v);
        float f;
        memcpy(&f, &v, 4);
        if (crab_ptr(a) && MEM32(a + 8) == a && guest_str(MEM32(a + 0x0C))) {
            k += snprintf(buf + k, size - k, "%s%s", sep, guest_str(MEM32(a + 0x0C)));
            if (!pv || pv == a || v == a) continue;
            sep = "=";
        }
        if (str) k += snprintf(buf + k, size - k, "%s\"%s\"", sep, str);
        else if (v && v < 0x01000000u) k += snprintf(buf + k, size - k, "%s%u", sep, v);
        else k += snprintf(buf + k, size - k, "%s%g", sep, (double)f);
    }
    return k;
}

#define kCutsceneFlag 0x331161u
#define kSpeechState  0x331770u
#define kSpeechStream 0x331670u
#define kSpeechSound  0x33162Cu
#define kCutCounter   0x33FEFCu
#define kLevelNow     0x356CC4u

static char g_last_cut[96];
static char g_flag_cut[96];
static DWORD g_flag_since;

static int speech_trace_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char *t = getenv("RECOMP_SPEECH_TRACE"), *d = getenv("RECOMP_DEBUG_LOGS");
        on = (t && *t && *t != '0') || (d && !strcmp(d, "1"));
    }
    return on;
}

static void speech_state_text(char *buf, int size)
{
    uint32_t player = MEM32(0x3565B0), p2c = 0, hstate = 0;
    if (crab_ptr(player)) {
        p2c = MEM32(player + 0x2C);
        uint32_t ctrl = MEM32(player + 0xDC);
        if (crab_ptr(ctrl)) hstate = MEM32(ctrl + 0x2564);
    }
    snprintf(buf, size, "cutscene flag %u%s%s | speech state %u stream %08X sound %08X | counter %u level %u | "
             "player +2C 0x%X harry state 0x%X", MEM8(kCutsceneFlag), MEM8(kCutsceneFlag) ? " set by " : "",
             MEM8(kCutsceneFlag) ? g_flag_cut : "", MEM32(kSpeechState), MEM32(kSpeechStream), MEM32(kSpeechSound),
             MEM32(kCutCounter), MEM32(kLevelNow), p2c, hstate);
}

static DWORD WINAPI speech_watch(LPVOID unused)
{
    uint8_t flag = MEM8(kCutsceneFlag);
    uint32_t state = MEM32(kSpeechState), level = MEM32(kLevelNow);
    int warned = 0;
    (void)unused;
    for (;; Sleep(50)) {
        uint8_t f = MEM8(kCutsceneFlag);
        uint32_t s = MEM32(kSpeechState), l = MEM32(kLevelNow);
        DWORD now = GetTickCount();
        if (f != flag || s != state || l != level) {
            char st[256];
            if (f && !flag) {
                memcpy(g_flag_cut, g_last_cut, sizeof g_flag_cut);
                g_flag_since = now;
                warned = 0;
            }
            speech_state_text(st, sizeof st);
            fprintf(stderr, "[SPEECH] %9.2f s %s%s%s | %s\n", now / 1000.0,
                    f != flag ? (f ? "cutscene flag SET " : "cutscene flag cleared ") : "",
                    s != state ? "speech state changed " : "", l != level ? "level changed " : "", st);
            flag = f;
            state = s;
            level = l;
        }
        if (f && !warned && now - g_flag_since > 300000) {
            warned = 1;
            fprintf(stderr, "[SPEECH] %9.2f s cutscene flag set for %lu s by %s: ordinary speech is being skipped\n",
                    now / 1000.0, (unsigned long)((now - g_flag_since) / 1000), g_flag_cut);
        }
    }
    return 0;
}

#define kSpeechCtxs 32
static struct { uint32_t ctx; char last[400]; } g_sctx[kSpeechCtxs];

static int speech_ctx(uint32_t ctx, int add)
{
    for (int i = 0; i < kSpeechCtxs; i++)
        if (g_sctx[i].ctx == ctx) return i;
    if (!add) return -1;
    for (int i = 0; i < kSpeechCtxs; i++)
        if (!g_sctx[i].ctx) {
            g_sctx[i].ctx = ctx;
            g_sctx[i].last[0] = 0;
            return i;
        }
    return -1;
}

static void speech_command(const char *name, uint32_t entry, uint32_t ctx, uint32_t argv)
{
    static LONG started;
    char args[256], st[256], line[400];
    if (!InterlockedExchange(&started, 1)) {
        speech_state_text(st, sizeof st);
        fprintf(stderr, "[SPEECH] trace on | %s\n", st);
        CloseHandle(CreateThread(NULL, 0, speech_watch, NULL, 0, NULL));
    }
    if (!strcmp(name, "StartCutScene")) {
        format_args(entry, argv, args, sizeof args);
        snprintf(g_last_cut, sizeof g_last_cut, "StartCutScene(%s)", args);
        return;
    }
    int speech = !strcmp(name, "PlaySpeech") || !strcmp(name, "Subtitle") || !strcmp(name, "FadeOutSpeech") ||
                 !strcmp(name, "WaitForSpeech");
    int i = speech_ctx(ctx, !strcmp(name, "PlaySpeech") || !strcmp(name, "Subtitle"));
    if (i < 0 && !speech) return;
    format_args(entry, argv, args, sizeof args);
    if (speech) {
        speech_state_text(st, sizeof st);
        snprintf(line, sizeof line, "%s(%s) ctx %08X | %s%s", name, args, ctx, st,
                 !strcmp(name, "PlaySpeech") && MEM8(kCutsceneFlag) ? " | SKIPPED: cutscene flag set" : "");
    } else {
        snprintf(line, sizeof line, "  ctx %08X %s(%s)", ctx, name, args);
    }
    if (i >= 0) {
        if (!strcmp(line, g_sctx[i].last)) return;
        memcpy(g_sctx[i].last, line, sizeof g_sctx[i].last);
    }
    fprintf(stderr, "[SPEECH] %9.2f s %s\n", GetTickCount() / 1000.0, line);
}

#define kCutState 0x33F980u
#define kCutOn    0x33FF10u
#define kCutSkip  0x33FF14u
#define kCutId    0x33FEF4u
#define kCutSeen  0x329D8Cu
#define kCutCount 0x2Cu

int hpps_HogCutsceneOn(void) { return MEM32(kCutState) == 1 && MEM8(kCutOn); }

int hpps_CutscenePlaying(void)
{
    uint32_t id = MEM32(kCutId);
    return MEM32(kCutState) == 1 && MEM8(kCutOn) && !MEM8(kCutSkip) && id < kCutCount;
}

extern int hpps_CutsceneSkipOn(void);
static DWORD g_movie_skip_ms;
static int g_troll_rubble;
extern void sub_000D1560_gen(void);
void sub_000D1560(void)
{
    static int skip40;
    sub_000D1560_gen();
    if (MEM8(kCutSkip)) g_movie_skip_ms = GetTickCount();
    if (MEM8(kCutSkip) && MEM8(kCutOn) && MEM32(kCutId) == 20) g_troll_rubble = 1;
    if (!MEM8(kCutOn) || MEM32(kCutId) != 0x28) {
        skip40 = 0;
        return;
    }
    if ((g_eax & 0xFF) && MEM8(kCutSeen + 0x28) && !MEM8(kCutSkip) && hpps_CutsceneSkipOn()) {
        MEM8(kCutSkip) = 1;
        skip40 = 1;
        fprintf(stderr, "[SKIP] cutscene 40 (the arrival at Hogwarts): A taken, the skip the game leaves out made\n");
    } else if (skip40 && !MEM8(kCutSkip)) {
        MEM8(kCutSkip) = 1;
        fprintf(stderr, "[SKIP] cutscene 40: part %u of %u skipped too\n", MEM32(0x33FEE0u) + 1, MEM32(0x33FEDCu));
    }
}

extern void sub_00180EE0_gen(void);
extern void sub_00180B70(void);
extern void sub_00180D20(void);
extern void sub_00180D70(void);
static void guest_call2(void (*fn)(void), uint32_t a0, uint32_t a1)
{
    const uint32_t s_esp = g_esp, s_eax = g_eax, s_ebx = g_ebx, s_ecx = g_ecx, s_edx = g_edx, s_esi = g_esi,
                   s_edi = g_edi, s_ebp = g_ebp;
    g_esp = (g_esp - 256u) & ~15u;
    g_esp -= 4, MEM32(g_esp) = a1;
    g_esp -= 4, MEM32(g_esp) = a0;
    g_esp -= 4, MEM32(g_esp) = 0;
    fn();
    g_esp = s_esp, g_eax = s_eax, g_ebx = s_ebx, g_ecx = s_ecx, g_edx = s_edx, g_esi = s_esi, g_edi = s_edi,
    g_ebp = s_ebp;
}
void sub_00180EE0(void)
{
    static uint32_t held;
    const uint32_t cut = MEM32(g_esp + 4);
    const uint32_t frames = crab_ptr(cut) ? MEM32(cut + 0xA4) : 0, step = frames ? MEM32(cut + 0xA8) : 0;
    if (!MEM8(kCutSkip) || !MEM8(kCutOn) || MEM32(kCutId) == 0x28 || !hpps_CutsceneSkipOn() || !step ||
        frames > 1000000u || MEM32(cut + 0xB0) > (frames - 1) / step) {
        held = 0;
        sub_00180EE0_gen();
        return;
    }
    const uint32_t last = (frames - 1) / step;
    const float at = (float)(frames - 1 - last * step);
    if (held != cut) {
        held = cut;
        const uint32_t cur = MEM32(cut + 0xB0);
        if (cur < last) {
            if (cur + 1 < last) guest_call2(sub_00180B70, cut, last);
            guest_call2(sub_00180B70, cut, last + 1);
            MEM32(cut + 0xB0) = last;
            guest_call2(sub_00180D20, cut, 0);
        }
        fprintf(stderr, "[SKIP] cutscene %u skipped at frame %.0f: its characters set to its last frame (%u)\n",
                MEM32(kCutId), MEMF(0x373CFCu), frames - 1);
    }
    uint32_t bits;
    memcpy(&bits, &at, 4);
    guest_call2(sub_00180D70, cut, bits);
    MEMF(0x373CFCu) = (float)(frames - 1);
    g_eax = (g_eax & ~0xFFu) | 1;
    g_esp += 4;
}

static const char *room_name(uint32_t r)
{
    uint32_t node = crab_ptr(r) ? MEM32(r) : 0, nm = crab_ptr(node) ? MEM32(node + 0x28) : 0;
    const char *s = crab_ptr(nm) ? guest_str(nm) : 0;
    return s ? s : "?";
}
static void near_report(void);
extern void sub_0014C130_gen(void);
void sub_0014C130(void)
{
    sub_0014C130_gen();
    static uint32_t last;
    uint32_t cur = MEM32(0x356F6Cu), n = MEM32(0x356F68u);
    if (cur == last || n > 128) return;
    last = cur;
    fprintf(stderr, "[ROOMS] Harry's room %08X '%.32s', %u rooms in the level:", cur, room_name(cur), n);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t r = MEM32(0x356D10u + 4 * i);
        if (!crab_ptr(r)) continue;
        uint32_t k = MEM32(r + 0xC);
        fprintf(stderr, " | '%.24s'%s%s list %u:", room_name(r), MEM8(r + 0x1A4) ? " loaded" : "",
                MEM8(r + 0x1A5) ? " wanted" : "", k);
        for (uint32_t j = 0; j < k && j < 16; j++) fprintf(stderr, " '%.20s'", room_name(MEM32(r + 0x10 + 8 * j)));
    }
    fprintf(stderr, "\n");
}

#define kRespawnMarker 0x356D0Cu
#define kRespawnAtStart 0x33E195u
#define kDeathState 0x33E224u
extern int hpps_RespawnFix(void);
static int marker_of_level(uint32_t m)
{
    if (!crab_ptr(m)) return 0;
    uint32_t n = MEM32(0x356F68u);
    for (uint32_t i = 0; i < n && i < 150; i++) {
        uint32_t r = MEM32(0x356D10u + 4 * i);
        if (crab_ptr(r) && MEM32(r + 0x204) == m) return 1;
    }
    const uint32_t k = MEM32(0x32DE24) > 4033 ? 4033 : MEM32(0x32DE24);
    for (uint32_t i = 0; i < k; i++)
        if (MEM32(0x329F20 + 4 * i) == m) return 2;
    return 0;
}
static void respawn_report(uint32_t m, int of_level)
{
    const char *mn = crab_ptr(m) ? guest_str(MEM32(m + 0x0C)) : 0;
    fprintf(stderr, "[RESPAWN] marker %08X '%.40s': %s | rooms' markers:", m, mn ? mn : "?",
            of_level == 1 ? "a room's marker, kept" : of_level == 2 ? "a level object, kept" : "not of this level");
    uint32_t n = MEM32(0x356F68u), shown = 0;
    for (uint32_t i = 0; i < n && i < 150 && shown < 24; i++) {
        uint32_t r = MEM32(0x356D10u + 4 * i), rm = crab_ptr(r) ? MEM32(r + 0x204) : 0;
        if (!crab_ptr(rm)) continue;
        const char *rn = guest_str(MEM32(rm + 0x0C));
        fprintf(stderr, " %s=%.32s", room_name(r), rn ? rn : "?"), shown++;
    }
    fprintf(stderr, " (%u rooms)\n", n);
}
extern void sub_0009C6C0_gen(void);
void sub_0009C6C0(void)
{
    uint32_t m = MEM32(kRespawnMarker);
    const int of_level = MEM32(kDeathState) == 1 && !MEM8(kRespawnAtStart) ? marker_of_level(m) : 1;
    if (MEM32(kDeathState) == 1 && !MEM8(kRespawnAtStart)) {
        static uint32_t told_m;
        if (told_m != m) told_m = m, respawn_report(m, of_level);
    }
    if (MEM32(kDeathState) != 1 || MEM8(kRespawnAtStart) || !hpps_RespawnFix() || of_level || MEM32(kLevelNow) != 9) {
        sub_0009C6C0_gen();
        return;
    }
    MEM8(kRespawnAtStart) = 1;
    sub_0009C6C0_gen();
    if (MEM8(kRespawnAtStart) == 1) MEM8(kRespawnAtStart) = 0;
    static uint32_t told;
    if (told != m) {
        told = m;
        fprintf(stderr, "[RESPAWN] the respawn marker %08X is not one of this level's (a save loaded in a room "
                        "without one): Harry goes back to where the level started\n", m);
    }
}

void hpps_CutsceneMarkSeen(void)
{
    if (!hpps_CutscenePlaying()) return;
    uint32_t id = MEM32(kCutId);
    if (!MEM8(kCutSeen + id)) {
        MEM8(kCutSeen + id) = 1;
        fprintf(stderr, "[SKIP] cutscene %u marked seen: the game's own skip (A) may end it\n", id);
    }
}

int hpps_CutsceneSkipTaken(void) { return MEM8(kCutSkip) != 0; }
int hpps_CutsceneOn(void) { return MEM8(kCutOn) != 0; }
uint32_t hpps_CutsceneId(void) { return MEM32(kCutId); }

#define kSpeechFade    0x33161Cu
#define kSpeechFadeLen 0x331774u
#define kGameTime      0x356598u

extern void sub_000486F0(void);

#define kSceneCtxs 24
static uint32_t g_open[kSceneCtxs], g_scene[kSceneCtxs];
static uint32_t g_scene_level;
static uint32_t g_cam_open[kSceneCtxs];
static DWORD g_cam_quiet;

static int in_list(const uint32_t *l, uint32_t c)
{
    for (int i = 0; i < kSceneCtxs; i++)
        if (l[i] == c) return 1;
    return 0;
}

static void list_add(uint32_t *l, uint32_t c)
{
    if (in_list(l, c)) return;
    for (int i = 0; i < kSceneCtxs; i++)
        if (!l[i]) {
            l[i] = c;
            return;
        }
}

static void list_del(uint32_t *l, uint32_t c)
{
    for (int i = 0; i < kSceneCtxs; i++)
        if (l[i] == c) l[i] = 0;
}

static int list_any(const uint32_t *l)
{
    for (int i = 0; i < kSceneCtxs; i++)
        if (l[i]) return 1;
    return 0;
}

static volatile LONG g_sskip_ask;
static DWORD g_sskip_tail;
#define kTailMs 1200
static int tail_open(void);
static int g_sskip_on;
static uint8_t g_sskip_flag;
static DWORD g_sskip_ms;
static float g_sskip_clock;

static uint32_t harry_state(void)
{
    uint32_t player = MEM32(0x3565B0);
    if (!crab_ptr(player)) return 0;
    uint32_t ctrl = MEM32(player + 0xDC);
    return crab_ptr(ctrl) ? MEM32(ctrl + 0x2564) : 0;
}

static void call_saved(void (*fn)(void), uint32_t a0, uint32_t a1)
{
    uint32_t r[9] = {g_eax, g_ecx, g_edx, g_ebx, g_esi, g_edi, g_ebp, g_seh_ebp, g_esp};
    uint32_t sp = g_esp - 64;
    MEM32(sp - 4) = a1;
    MEM32(sp - 8) = a0;
    MEM32(sp - 12) = 0;
    g_esp = sp - 12;
    fn();
    g_eax = r[0], g_ecx = r[1], g_edx = r[2], g_ebx = r[3], g_esi = r[4], g_edi = r[5], g_ebp = r[6];
    g_seh_ebp = r[7], g_esp = r[8];
}

#define kMusicNow  0x2116E8u
#define kMusicFade 0x2116ECu
#define kMusicBack 0x2116F4u
static int g_sting_seen;
static uint32_t g_sting_music;
static volatile uint32_t g_sting_end;
static DWORD g_sting_end_ms;
extern void sub_0002EF90(void);
extern void sub_0002F890_gen(void);

void sub_0002F890(void)
{
    const uint32_t want = g_sting_end;
    if (want) {
        const uint32_t now = MEM32(kMusicNow);
        if (now != want - 1) {
            g_sting_end = 0;
        } else if (MEM32(kMusicBack) == 0xFFFFFFFFu) {
            g_sting_end = 0;
        } else if (MEM32(kMusicFade) == 0xFFFFFFFFu && MEM32(0x2116F0u) == 0xFFFFFFFFu) {
            const uint32_t back = MEM32(kMusicBack);
            const float fade = 0.5f;
            uint32_t fbits;
            memcpy(&fbits, &fade, 4);
            MEM32(kMusicBack) = 0xFFFFFFFFu;
            call_saved(sub_0002EF90, back, fbits);
            g_sting_end = 0;
            fprintf(stderr, "[SKIP] the skipped scene's music sting (track %u) fades out with it; track %d back\n",
                    now, (int)back);
        } else if (GetTickCount() - g_sting_end_ms > 3000) {
            g_sting_end = 0;
        }
    }
    sub_0002F890_gen();
}

static int tutorial_level(void)
{
    static int allow = -1;
    if (allow < 0) {
        const char *e = getenv("RECOMP_SKIP_TUTORIALS");
        allow = !(e && *e == '0');
        if (!allow) fprintf(stderr, "[SKIP] RECOMP_SKIP_TUTORIALS=0: the tutorial levels' scenes are left as they are\n");
    }
    if (allow) return 0;
    uint32_t l = MEM32(kLevelNow);
    return l == 6 || l == 9 || l == 12 || l == 16 || l == 20;
}

static uint32_t g_noskip[kSceneCtxs];
static uint32_t g_crawl_skip[kSceneCtxs];

static uint32_t g_pw_ctx;
static DWORD g_pw_ms;

static int crawl_open(void)
{
    int any = 0;
    for (int i = 0; i < kSceneCtxs; i++)
        if (g_noskip[i]) {
            if (in_list(g_open, g_noskip[i])) any = 1;
            else g_noskip[i] = 0;
        }
    for (int i = 0; i < kSceneCtxs; i++)
        if (g_crawl_skip[i] && !in_list(g_open, g_crawl_skip[i])) g_crawl_skip[i] = 0;
    return any;
}

static int scene_on(void)
{
    return list_any(g_open) && (harry_state() == 0x1D || MEM32(0x31F5D0) == 3) && !tutorial_level() && !crawl_open();
}

void hpps_SkipWhyNot(void)
{
    fprintf(stderr, "[SKIP] Start down, no skippable cutscene%s: harry state 0x%X, open playercut %s, director cam "
            "%u/%u, .hog state %u on %u id %u, player +2C 0x%X\n",
            tutorial_level() ? " (a tutorial level: its scenes are left as they are)" : "", harry_state(), list_any(g_open) ? "yes" : "no",
            MEM32(0x31F5D0), MEM32(0x31F5DC), MEM32(kCutState), MEM8(kCutOn), MEM32(kCutId),
            crab_ptr(MEM32(0x3565B0)) ? MEM32(MEM32(0x3565B0) + 0x2C) : 0);
}

static uint32_t g_player_turn;
int hpps_ScriptCutPlaying(void) { return scene_on() && !g_sskip_on && !g_player_turn; }

int hpps_ScriptSkipRunning(void) { return g_sskip_on; }
int hpps_SkipClockFast(void) { return g_sskip_on && !MEM8(kCutOn); }

static uint32_t skip_speed(void)
{
    static int k = -1;
    if (k < 0) {
        const char *e = getenv("RECOMP_SKIP_SPEED");
        k = e && *e ? atoi(e) : 128;
        if (k < 1) k = 1;
        if (k > 128) k = 128;
        fprintf(stderr, "[SKIP] the game's clock runs %dx while a script cutscene is skipped\n", k);
    }
    return (uint32_t)k;
}

extern void sub_0018DD83_gen(void);
void sub_0018DD83(void)
{
    static volatile int lock;
    static uint64_t base_real, base_game, last;
    static uint32_t speed;
    uint32_t out = MEM32(g_esp + 4);
    sub_0018DD83_gen();
    uint64_t real = (uint64_t)MEM32(out) | (uint64_t)MEM32(out + 4) << 32;
    uint32_t k = g_sskip_on && !MEM8(kCutOn) ? skip_speed() : 1;
    while (__atomic_exchange_n(&lock, 1, __ATOMIC_ACQUIRE)) {
    }
    if (!speed) base_real = base_game = real, speed = 1;
    if (k != speed) {
        base_game = k < speed && last ? last : base_game + (real - base_real) * speed;
        base_real = real;
        speed = k;
    }
    uint64_t v = base_game + (real - base_real) * speed;
    if (v < last) v = last;
    last = v;
    __atomic_store_n(&lock, 0, __ATOMIC_RELEASE);
    MEM32(out) = (uint32_t)v;
    MEM32(out + 4) = (uint32_t)(v >> 32);
}

int hpps_ScriptCutPlayersTurn(void) { return g_player_turn != 0; }

static volatile DWORD g_scene_cmd_ms;

static void movie_walk_watch(void)
{
    static float last[3], walked;
    static int have;
    float ph[3];
    const uint32_t p = MEM32(0x3565B0);
    if (!g_movie_skip_ms || (MEM32(kCutState) == 1 && MEM8(kCutOn)) || !crab_ptr(p) || !crab_pos(p, ph)) {
        have = 0, walked = 0;
        return;
    }
    if (have) {
        const float dx = ph[0] - last[0], dz = ph[2] - last[2], d = sqrtf(dx * dx + dz * dz);
        if (d < 60.0f && harry_state() == 0x2) walked += d;
        if (walked >= 150.0f) {
            fprintf(stderr, "[SKIP] the player walked Harry %.0f units after the skipped movie: a crawl now is the "
                    "player's (not skipped)\n", walked);
            g_movie_skip_ms = 0;
            have = 0, walked = 0;
            return;
        }
    }
    memcpy(last, ph, sizeof last);
    have = 1;
}

int hpps_CutsceneInputLocked(void)
{
    movie_walk_watch();
    if (MEM32(kCutState) == 1 && MEM8(kCutOn)) return 1;
    if (g_sskip_on || g_sskip_ask) return 1;
    if (g_player_turn) return 0;
    if (GetTickCount() - g_scene_cmd_ms > 2000) return 0;
    return scene_on() || tail_open();
}

void hpps_ScriptSkipAsk(void)
{
    InterlockedExchange(&g_sskip_ask, 1);
    fprintf(stderr, "[SKIP] script cutscene: running its scripts through their waits:");
    for (int i = 0; i < kSceneCtxs; i++)
        if (g_scene[i]) fprintf(stderr, " %08X", g_scene[i]);
    fputc('\n', stderr);
}

static void overcast_left(void)
{
    uint32_t player = MEM32(0x3565B0);
    uint32_t ctrl = crab_ptr(player) ? MEM32(player + 0xDC) : 0;
    if (!crab_ptr(ctrl) || !(MEM8(ctrl + 0x255C) & 1)) return;
    fprintf(stderr, "[SKIP] the scene's over-charged cast left Harry rooted when targeting (spell state %u, spell %08X, "
            "object %08X): cleared\n", MEM32(ctrl + 0x252C), MEM32(ctrl + 0x2534), MEM32(ctrl + 0x2548));
    MEM8(ctrl + 0x255C) = 0;
}

static void director_shots_caught_up(void)
{
    const uint32_t n = MEM32(0x003203E0u);
    if (MEM32(0x0031F5D0u) != 3 || n < 1 || n > 16) return;
    const float left = MEMF(0x00320438u) + MEMF(0x0032043Cu) - MEMF(0x00356598u);
    for (uint32_t i = 0; i < n; i++) MEMF(0x0032043Cu + i * 0x34u) = 0.0f;
    MEMF(0x00320438u) = MEMF(0x00356598u) - 1.0f;
    fprintf(stderr, "[SKIP] the director camera: %u shot%s, the current one had %.1f s left: over now%s\n", n,
            n == 1 ? "" : "s", left, n > 1 ? ", on to the last one" : "");
}

static void sskip_end(const char *why)
{
    if (!g_sskip_on && !g_sskip_ask) return;
    if (g_sskip_on) {
        if (MEM8(kCutsceneFlag) == 1) MEM8(kCutsceneFlag) = g_sskip_flag;
        else if (g_sskip_flag)
            fprintf(stderr, "[SKIP] the game cleared the cutscene flag during the skip: left cleared (it was %u before)\n",
                    g_sskip_flag);
    }
    fprintf(stderr, "[SKIP] script cutscene skip over after %lu ms: %s\n",
            g_sskip_on ? (unsigned long)(GetTickCount() - g_sskip_ms) : 0ul, why);
    if (g_sskip_on && GetTickCount() != g_sskip_ms)
        fprintf(stderr, "[SKIP]   the game ran %.2f s of its time in %lu ms (%.1fx)\n", MEMF(kGameTime) - g_sskip_clock,
                (unsigned long)(GetTickCount() - g_sskip_ms),
                (MEMF(kGameTime) - g_sskip_clock) * 1000.0 / (double)(GetTickCount() - g_sskip_ms));
    if (g_sskip_on) overcast_left();
    if (g_sskip_on) director_shots_caught_up();
    if (g_sskip_on && g_sting_seen && MEM32(kMusicNow) != 0xFFFFFFFFu && MEM32(kMusicNow) != g_sting_music) {
        g_sting_end_ms = GetTickCount();
        g_sting_end = MEM32(kMusicNow) + 1;
    }
    g_sting_seen = 0;
    g_sskip_on = 0;
    InterlockedExchange(&g_sskip_ask, 0);
    g_sskip_tail = (!strcmp(why, "every playercut closed") || !strncmp(why, "Harry given back", 16))
                       ? GetTickCount() + kTailMs : 0;
}

static int tail_open(void)
{
    if (!g_sskip_tail || (int)(GetTickCount() - g_sskip_tail) >= 0) return 0;
    if (harry_state() == 0x2) {
        g_sskip_tail = 0;
        fprintf(stderr, "[SKIP] Harry is the player's again: the skip is over, the next scene plays\n");
        return 0;
    }
    return 1;
}

static DWORD g_sskip_last_cmd;
static uint32_t g_sskip_last_ctx;

extern void app_SkipFlags(int *black, int *hush, int *skipping);
static DWORD WINAPI sound_watch(LPVOID unused)
{
    (void)unused;
    static char last[400], now[400];
    DWORD said = 0;
    for (;;) {
        Sleep(100);
        int black = 0, hush = 0, skipping = 0;
        app_SkipFlags(&black, &hush, &skipping);
        snprintf(now, sizeof now,
                 "vol music %.3f BC8 %.3f BCC %.3f | cut flag %u%s%s | speech state %u fade %u len %.2f | level %u | "
                 "ours: skipping %d black %d hush %d script skip %d ask %ld tail %d",
                 MEMF(0x356BC4u), MEMF(0x356BC8u), MEMF(0x356BCCu), MEM8(kCutsceneFlag),
                 MEM8(kCutsceneFlag) && g_flag_cut[0] ? " set by " : "", MEM8(kCutsceneFlag) ? g_flag_cut : "",
                 MEM32(kSpeechState), MEM8(kSpeechFade), MEMF(kSpeechFadeLen), MEM32(kLevelNow), skipping, black, hush,
                 g_sskip_on, (long)g_sskip_ask, g_sskip_tail != 0);
        const DWORD t = GetTickCount();
        const int changed = strcmp(now, last) != 0;
        if (changed || t - said >= 10000) {
            fprintf(stderr, "[SOUNDWATCH] %s%s\n", changed ? "" : "(same) ", now);
            strcpy(last, now);
            said = t;
        }
    }
    return 0;
}

void hpps_SoundWatchStart(void)
{
    static LONG started;
    const char *e = getenv("RECOMP_SOUND_WATCH");
    if ((e && *e == '0') || InterlockedExchange(&started, 1)) return;
    CloseHandle(CreateThread(NULL, 0, sound_watch, NULL, 0, NULL));
}

#define kStillMs 2000
int hpps_ScriptSkipActive(void)
{
    if (g_sskip_on && g_sskip_last_cmd && GetTickCount() - g_sskip_last_cmd > kStillMs) {
        g_sskip_last_cmd = 0;
        sskip_end("no script command for 2 s: the game waits for the player");
        g_player_turn = g_sskip_last_ctx;
    }
    static DWORD off_since;
    if (g_sskip_tail && !g_sskip_on && !g_sskip_ask) {
        if (tail_open()) return 1;
        if (g_sskip_tail) fprintf(stderr, "[SKIP] no further cut within %d ms: the scene is over\n", kTailMs);
        g_sskip_tail = 0;
    }
    if (!g_sskip_on && !g_sskip_ask) return off_since = 0, 0;
    if (g_sskip_on && MEM8(kCutOn)) {
        static uint32_t told = 0xFFFFFFFFu;
        if (told != MEM32(kCutId)) {
            told = MEM32(kCutId);
            fprintf(stderr, "[SKIP] the scene plays cutscene %u: the game's own skip (A) for it\n", told);
        }
        return off_since = 0, g_sskip_ms = GetTickCount(), 1;
    }
    if (!g_sskip_on || scene_on()) off_since = 0;
    else if (!off_since) off_since = GetTickCount();
    if (!list_any(g_open)) sskip_end("every playercut closed");
    else if (off_since && GetTickCount() - off_since > 300) sskip_end("Harry given back, the director camera stopped");
    else if (g_sskip_on && GetTickCount() - g_sskip_ms > 30000) sskip_end("gave up after 30 s");
    return g_sskip_on || g_sskip_ask;
}

static int cam_cut(const char *name) { return !strncmp(name, "StartDirectorCam", 16); }

static DWORD g_after_skip;

static uint32_t g_speech_ctx;
static char g_speech_id[48];

static int potions_pickup(uint32_t ctx)
{
    return g_speech_ctx == ctx && !strncmp(g_speech_id, "SV1__SNAPE_", 11);
}

extern int hpps_ShowHints(void);
static int hint_stops(void) { return hpps_ShowHints(); }
static void script_skip_command(const char *name, uint32_t ctx)
{
    g_scene_cmd_ms = GetTickCount();
    if (g_sskip_on) g_after_skip = GetTickCount();
    else if (g_after_skip) {
        static DWORD last;
        DWORD now = GetTickCount();
        if (now - g_after_skip > 5000) g_after_skip = 0;
        else if (now - last >= 1000) {
            last = now;
            uint32_t p = MEM32(0x3565B0);
            float ph[3] = {0, 0, 0};
            const char *pn = "?";
            if (crab_ptr(p)) {
                crab_pos(p, ph);
                if (guest_str(MEM32(p + 0x0C))) pn = guest_str(MEM32(p + 0x0C));
            }
            fprintf(stderr, "[SKIP] after the skip +%lu ms: player %08X '%.24s' at %.0f %.0f %.0f, state 0x%X, "
                    "camera [31F5D0] %u\n", (unsigned long)(now - g_after_skip), p, pn, ph[0], ph[1], ph[2],
                    harry_state(), MEM32(0x31F5D0));
        }
    }
    if (g_player_turn && ((g_player_turn == ctx && (!strcmp(name, "PlaySpeech") || !strcmp(name, "StartCutScene"))) ||
                          cam_cut(name))) {
        g_player_turn = 0;
        fprintf(stderr, "[SKIP] script %08X goes on with the scene (%s): A skips again\n", ctx, name);
    }
    {
        static uint32_t last_state = 0xFFFFFFFFu;
        uint32_t hs = harry_state();
        if (hs != last_state) {
            fprintf(stderr, "[SKIP] %9.2f s harry state 0x%X -> 0x%X (script %08X running %s)\n", GetTickCount() / 1000.0,
                    last_state, hs, ctx, name);
            last_state = hs;
        }
        if (cam_cut(name) || !strcmp(name, "playercut") || !strcmp(name, "playerendcut"))
            fprintf(stderr, "[SKIP] %9.2f s script %08X %s (harry state 0x%X)\n", GetTickCount() / 1000.0, ctx, name, hs);
    }
    if (MEM32(kLevelNow) != g_scene_level) {
        g_scene_level = MEM32(kLevelNow);
        memset(g_open, 0, sizeof g_open);
        memset(g_scene, 0, sizeof g_scene);
        memset(g_cam_open, 0, sizeof g_cam_open);
        sskip_end("level changed");
        g_player_turn = 0;
    }
    if (!strcmp(name, "playercut") && g_pw_ctx == ctx && GetTickCount() - g_pw_ms < 2000) {
        g_pw_ctx = 0;
        list_add(g_open, ctx);
        list_add(g_noskip, ctx);
        fprintf(stderr, "[SKIP] script %08X: Harry says a password, not skipped\n", ctx);
    } else if (!strcmp(name, "playercut")) {
        if (g_sskip_tail && !g_sskip_on && !g_sskip_ask && tail_open()) {
            g_sskip_tail = 0;
            InterlockedExchange(&g_sskip_ask, 1);
            fprintf(stderr, "[SKIP] the scene's next cut (script %08X): skipping it too\n", ctx);
        }
        if (!list_any(g_open)) memset(g_scene, 0, sizeof g_scene);
        list_add(g_open, ctx);
        list_add(g_scene, ctx);
    } else if (!list_any(g_open) && cam_cut(name)) {
        if (g_sskip_tail && !g_sskip_on && !g_sskip_ask && tail_open()) {
            g_sskip_tail = 0;
            InterlockedExchange(&g_sskip_ask, 1);
            fprintf(stderr, "[SKIP] the scene's next cut (script %08X, its camera): skipping it too\n", ctx);
        }
        memset(g_scene, 0, sizeof g_scene);
        list_add(g_open, ctx);
        list_add(g_scene, ctx);
        list_add(g_cam_open, ctx);
        g_cam_quiet = 0;
        fprintf(stderr, "[SKIP] script %08X starts a scene with its camera (no playercut)\n", ctx);
    } else if (list_any(g_open) &&
               (cam_cut(name) || !strcmp(name, "PlaySpeech") || !strcmp(name, "Subtitle"))) {
        if (!in_list(g_scene, ctx)) fprintf(stderr, "[SKIP] script %08X plays the scene (%s)\n", ctx, name);
        list_add(g_scene, ctx);
    }
    if (!strcmp(name, "playerendcut")) list_del(g_open, ctx);
    if ((in_list(g_noskip, ctx) || in_list(g_crawl_skip, ctx)) &&
        (!strcmp(name, "playerendcut") || !strcmp(name, "StopDirectorCam") || !strcmp(name, "ResetChaseCamera"))) {
        list_del(g_noskip, ctx);
        list_del(g_crawl_skip, ctx);
        fprintf(stderr, "[SKIP] script %08X: the crawl is over (%s), its next scene skips\n", ctx, name);
    }
    if (in_list(g_cam_open, ctx) && (!strcmp(name, "playerendcut") || !strcmp(name, "StopDirectorCam") ||
                                     !strcmp(name, "ResetChaseCamera"))) {
        list_del(g_open, ctx);
        list_del(g_cam_open, ctx);
    }
    if (list_any(g_open) && !g_sskip_on) {
        if (harry_state() == 0x1D || MEM32(0x31F5D0) == 3) g_cam_quiet = 0;
        else if (!g_cam_quiet) g_cam_quiet = GetTickCount();
        else if (GetTickCount() - g_cam_quiet > 2000) {
            int told = 0;
            for (int i = 0; i < kSceneCtxs; i++)
                if (g_open[i] && !in_list(g_cam_open, g_open[i])) {
                    if (!told++) fprintf(stderr, "[SKIP] playercut left open, closed (Harry his own for 2 s):");
                    fprintf(stderr, " %08X%s", g_open[i], in_list(g_noskip, g_open[i]) ? " (a crawl)" : "");
                }
            if (told) fputc('\n', stderr);
            memset(g_open, 0, sizeof g_open);
            memset(g_cam_open, 0, sizeof g_cam_open);
            g_cam_quiet = 0;
        }
    } else if (!list_any(g_open)) g_cam_quiet = 0;
    if (g_player_turn && !list_any(g_open)) {
        g_player_turn = 0;
        fprintf(stderr, "[SKIP] the scene that stopped for the player is over: A skips again\n");
    }
    if (in_list(g_scene, ctx) && g_sskip_on) {
        static uint32_t b_ctx[kSceneCtxs];
        static const char *b_name[kSceneCtxs];
        static DWORD b_ms[kSceneCtxs];
        static int b_told[kSceneCtxs];
        int k = 0;
        while (k < kSceneCtxs - 1 && b_ctx[k] && b_ctx[k] != ctx) k++;
        if (b_ctx[k] != ctx || b_name[k] != name) {
            if (b_ctx[k] == ctx && b_told[k])
                fprintf(stderr, "[SKIP] script %08X: %s blocked the skip %lu ms in all\n", ctx, b_name[k],
                        (unsigned long)(GetTickCount() - b_ms[k]));
            b_ctx[k] = ctx, b_name[k] = name, b_ms[k] = GetTickCount(), b_told[k] = 0;
        } else if (!b_told[k] && GetTickCount() - b_ms[k] > 500) {
            b_told[k] = 1;
            fprintf(stderr, "[SKIP] script %08X blocked on %s for over 500 ms\n", ctx, name);
        }
    }
    if (!strcmp(name, "playchesschallenge") && !g_sskip_on && !g_sskip_ask && !g_player_turn) {
        g_player_turn = ctx;
        fprintf(stderr, "[SKIP] script %08X hands the game of chess to the player: Start is the game's\n", ctx);
    }
    if (!g_sskip_on && !g_sskip_ask && !g_player_turn && in_list(g_scene, ctx) &&
        (!strcmp(name, "WaitForRemembrall") || (hint_stops() && !strcmp(name, "WaitForHint")) ||
         !strcmp(name, "QuizInventory") || !strcmp(name, "OpenTaskList") ||
         (hint_stops() && !strcmp(name, "OpenHintBox")) || !strcmp(name, "QuizWizardCard") ||
         !strcmp(name, "DisplayNoticeBoardQuest") || !strcmp(name, "CollectInventoryItem"))) {
        g_player_turn = ctx;
        fprintf(stderr, "[SKIP] script %08X waits for the player (%s): not a cutscene to skip until it goes on\n", ctx,
                name);
    }
    if (in_list(g_scene, ctx) && (g_sskip_on || g_sskip_ask)) {
        if (!g_sskip_on) {
            g_sskip_on = 1;
            InterlockedExchange(&g_sskip_ask, 0);
            g_sskip_ms = GetTickCount();
            g_sskip_clock = MEMF(kGameTime);
            g_sskip_flag = MEM8(kCutsceneFlag);
            g_sting_seen = 0, g_sting_music = MEM32(kMusicNow);
            MEM8(kCutsceneFlag) = 1;
            if (MEM32(kSpeechState)) MEM8(kSpeechFade) = 1, MEMF(kSpeechFadeLen) = 1.0f;
        }
        g_sskip_last_cmd = GetTickCount(), g_sskip_last_ctx = ctx;
        if (g_sskip_on && !strcmp(name, "PlayOnce")) g_sting_seen = 1;
        if (!strcmp(name, "CollectInventoryItem") && potions_pickup(ctx))
            fprintf(stderr, "[SKIP] script %08X CollectInventoryItem after Snape's %s: the skip goes on (potion class)\n",
                    ctx, g_speech_id);
        if (!strcmp(name, "WaitForRemembrall") || (hint_stops() && !strcmp(name, "WaitForHint")) ||
            !strcmp(name, "AddTask") || !strcmp(name, "OpenTaskList") || !strcmp(name, "QuizInventory") ||
            (hint_stops() && !strcmp(name, "OpenHintBox")) ||
            !strcmp(name, "QuizWizardCard") || !strcmp(name, "DisplayNoticeBoardQuest") ||
            (!strcmp(name, "CollectInventoryItem") && !potions_pickup(ctx)) || !strcmp(name, "playchesschallenge")) {
            sskip_end(name);
            g_player_turn = ctx;
        }
    }
    if (!list_any(g_open) && list_any(g_scene)) {
        sskip_end("every playercut closed");
        memset(g_scene, 0, sizeof g_scene);
    }
}

extern void sub_0004D1F0(void);
static void position_immediate(uint32_t ctx, const char *obj, const float v[6])
{
    const uint32_t s_esp = g_esp, s_eax = g_eax, s_ebx = g_ebx, s_ecx = g_ecx, s_edx = g_edx, s_esi = g_esi,
                   s_edi = g_edi, s_ebp = g_ebp;
    const uint32_t base = (g_esp - 1024u) & ~15u, slot = base + 64, fl = base + 80, argv = base + 128;
    size_t n = strlen(obj);
    for (size_t i = 0; i <= n; i++) MEM8(base + (uint32_t)i) = (uint8_t)obj[i];
    MEM32(slot) = base;
    for (int i = 0; i < 6; i++) MEMF(fl + 4u * i) = v[i];
    for (int i = 0; i < 7; i++) {
        MEM32(argv + 8u * i) = 0;
        MEM32(argv + 8u * i + 4) = i == 0 ? slot : fl + 4u * (i - 1);
    }
    g_esp = base;
    g_esp -= 4, MEM32(g_esp) = argv;
    g_esp -= 4, MEM32(g_esp) = ctx;
    g_esp -= 4, MEM32(g_esp) = 0;
    sub_0004D1F0();
    g_esp = s_esp, g_eax = s_eax, g_ebx = s_ebx, g_ecx = s_ecx, g_edx = s_edx, g_esi = s_esi, g_edi = s_edi,
    g_ebp = s_ebp;
}
static void troll_rubble(uint32_t ctx)
{
    static const float m5[6] = {0, 0, 0, 0, 0, 0};
    static const float m1[6] = {-328.346f, 3670.64f, -429.784f, -125.425f, 3.203f, -10.155f};
    g_troll_rubble = 0;
    position_immediate(ctx, "looroom02_Masonry_5", m5);
    position_immediate(ctx, "looroom02_Masonry_1", m1);
    fprintf(stderr, "[SKIP] hpm16b skipped: the rubble put where the fight leaves it (night2's save position 5 set-up, "
            "script %08X)\n", ctx);
}

extern int hpps_StopRunAtIdle(void);
extern void sub_0004B000(void);
extern void sub_000483F0(void);
static void script_call(void (*handler)(void), uint32_t ctx, uint32_t obj, const char *s, float f2, float f3)
{
    const uint32_t s_esp = g_esp, s_eax = g_eax, s_ebx = g_ebx, s_ecx = g_ecx, s_edx = g_edx, s_esi = g_esi,
                   s_edi = g_edi, s_ebp = g_ebp;
    const uint32_t base = (g_esp - 1024u) & ~15u, slot = base + 64, fl = base + 80, argv = base + 128;
    size_t n = strlen(s);
    for (size_t i = 0; i <= n; i++) MEM8(base + (uint32_t)i) = (uint8_t)s[i];
    MEM32(slot) = base;
    MEMF(fl) = f2, MEMF(fl + 4) = f3;
    MEM32(argv + 0) = obj, MEM32(argv + 4) = 0;
    MEM32(argv + 8) = 0, MEM32(argv + 12) = slot;
    MEM32(argv + 16) = 0, MEM32(argv + 20) = fl;
    MEM32(argv + 24) = 0, MEM32(argv + 28) = fl + 4;
    g_esp = base;
    g_esp -= 4, MEM32(g_esp) = argv;
    g_esp -= 4, MEM32(g_esp) = ctx;
    g_esp -= 4, MEM32(g_esp) = 0;
    handler();
    g_esp = s_esp, g_eax = s_eax, g_ebx = s_ebx, g_ecx = s_ecx, g_edx = s_edx, g_esi = s_esi, g_edi = s_edi,
    g_ebp = s_ebp;
}
extern int hpps_AntidoteRed(void);
extern void sub_00107800_gen(void);
void sub_00107800(void)
{
    uint32_t effect = MEM32(g_esp + 4), colour = MEM32(g_esp + 8), obj = g_ebp;
    const char *on = crab_ptr(obj) && MEM32(obj + 0x28) == effect ? guest_str(MEM32(obj + 0x0C)) : 0;
    if (on && colour == 2 && hpps_AntidoteRed()) {
        int anti = 0;
        for (size_t i = 0, n = strlen(on); i + 8 <= n && !anti; i++) {
            anti = 1;
            for (int k = 0; k < 8 && anti; k++) anti = (on[i + k] | 0x20) == "antidote"[k];
        }
        if (anti) {
            MEM32(g_esp + 8) = 0;
            fprintf(stderr, "[FX] cauldron '%.32s' given the Wiggenweld colour (2, purple): an antidote's red (0)\n", on);
        }
    }
    sub_00107800_gen();
}
extern void sub_00168890_gen(void);
void sub_00168890(void)
{
    static const char kPurple[] = "MUL_CauldronLiquid_AB.tga", kRed[] = "MUL_CauldronLiquid_AB_03.tga";
    static const uint32_t kCentre[3] = {0xC531C0C2u, 0x44D9A4C6u, 0x454C5020u};
    uint32_t name = MEM32(g_esp + 4);
    const char *s = MEM32(g_esp) == 0x0016CD05u && hpps_AntidoteRed() && arg_ptr_ok(name) ? guest_str(name) : 0;
    int match = s != 0;
    for (int i = 0; match && i < (int)sizeof kPurple; i++)
        match = (s[i] | 0x20) == (kPurple[i] | 0x20);
    if (match) {
        match = 0;
        for (uint32_t back = 0x40; back <= 0x400 && !match; back += 4) {
            uint32_t p = name - back;
            match = arg_ptr_ok(p) && MEM32(p) == kCentre[0] && MEM32(p + 4) == kCentre[1] && MEM32(p + 8) == kCentre[2];
        }
    }
    if (!match) { sub_00168890_gen(); return; }
    uint32_t esp0 = g_esp, str = (esp0 - 64) & ~15u, frame = str - 16;
    memcpy((void *)XBOX_PTR(str), kRed, sizeof kRed);
    MEM32(frame) = MEM32(esp0), MEM32(frame + 4) = str, MEM32(frame + 8) = MEM32(esp0 + 8);
    g_esp = frame;
    sub_00168890_gen();
    g_esp = esp0 + 4;
    fprintf(stderr, "[FX] antidote cauldron mesh: liquid %s (Wiggenweld purple) drawn with %s (red) -> texture %08X\n",
            kPurple, kRed, g_eax);
}

static uint32_t g_carry_obj;

static int stand_looped(uint32_t ctx, uint32_t obj, uint32_t ctrl, uint32_t anim, float blend)
{
    script_call(sub_0004B000, ctx, obj, "stand", 0, 0);
    script_call(sub_000483F0, ctx, obj, "stand", 24.0f, blend);
    return MEM32(ctrl + 0x20) != anim;
}

static uint32_t run_loop(uint32_t obj, uint32_t *ctrl_out)
{
    for (uint32_t node = MEM32(obj + 0xA0), n = 0; crab_ptr(node) && n < 256; node = MEM32(node), n++) {
        uint32_t anim = MEM32(node + 8), ctrl = crab_ptr(anim) ? MEM32(anim + 0x18) : 0;
        if (!crab_ptr(ctrl) || MEM32(ctrl + 0x20) != anim || MEM16(ctrl + 0x2A) != 2) continue;
        const char *an = guest_str(anim + 0x1C);
        if (!an || (an[0] | 0x20) != 'r' || (an[1] | 0x20) != 'u' || (an[2] | 0x20) != 'n') return 0;
        *ctrl_out = ctrl;
        return anim;
    }
    return 0;
}

static void idler_ends_run_loop(uint32_t ctx, uint32_t argv)
{
    uint32_t obj = MEM32(argv), ctrl = 0, anim;
    if (!hpps_StopRunAtIdle() || !crab_ptr(obj) || !(anim = run_loop(obj, &ctrl))) return;
    const char *an = guest_str(anim + 0x1C), *on = guest_str(MEM32(obj + 0x0C));
    const float now = MEMF(0x36EA9C), frame = 7.5f;
    uint32_t tracks = MEM32(anim + 0x10), count = MEM16(anim + 0xC), paused = 0;
    for (uint32_t i = 0; i < count && crab_ptr(tracks); i++) {
        uint32_t t = MEM32(tracks + 8u * i);
        if (!crab_ptr(t) || MEMF(t + 0x1C) <= 0.0f) continue;
        MEMF(t + 0x20) = now - frame / MEMF(t + 0x1C);
        MEMF(t + 0x24) = now > 0.0f ? now : 1e-6f;
        paused++;
    }
    if (paused) {
        g_carry_obj = obj;
        fprintf(stderr, "[ANIM] SetAIIdler(%.24s): its looped '%.24s' paused on frame %.1f (%u tracks) until it lets go "
                "of what it carries\n", on ? on : "?", an ? an : "?", frame, paused);
    } else if (stand_looped(ctx, obj, ctrl, anim, 0.2f)) {
        fprintf(stderr, "[ANIM] SetAIIdler(%.24s): its looped '%.24s' replaced by a looped 'stand'\n", on ? on : "?",
                an ? an : "?");
    }
}

extern int hpps_MirrorIdle(void);
static uint32_t g_vold_obj, g_vold_ctx;
static uint32_t anim_ctrl(uint32_t obj, uint32_t *looped)
{
    uint32_t ctrl = 0;
    *looped = 0;
    for (uint32_t node = MEM32(obj + 0xA0), n = 0; crab_ptr(node) && n < 256; node = MEM32(node), n++) {
        uint32_t anim = MEM32(node + 8), c = crab_ptr(anim) ? MEM32(anim + 0x18) : 0;
        if (!crab_ptr(c)) continue;
        ctrl = c;
        if (MEM32(c + 0x20) == anim && MEM16(c + 0x2A) == 2) *looped = anim;
    }
    return ctrl;
}
static void idle_stand(uint32_t ctx, uint32_t obj, float blend, const char *why)
{
    const char *on = guest_str(MEM32(obj + 0x0C));
    uint32_t looped, ctrl = anim_ctrl(obj, &looped), before = crab_ptr(ctrl) ? MEM32(ctrl + 0x20) : 0;
    if (looped) {
        const char *an = guest_str(looped + 0x1C);
        fprintf(stderr, "[ANIM] %s(%.24s): its own looped '%.24s' plays, left as it is\n", why, on ? on : "?",
                an ? an : "?");
        return;
    }
    script_call(sub_0004B000, ctx, obj, "stand", 0, 0);
    script_call(sub_000483F0, ctx, obj, "stand", 24.0f, blend);
    anim_ctrl(obj, &looped);
    fprintf(stderr, "[ANIM] %s(%.24s): blends into its looped 'stand' (%.1f s)%s\n", why, on ? on : "?", blend,
            looped && looped != before ? "" : " -- NOT TAKEN (no 'stand' loop playing)");
}
static int name_is(uint32_t obj, const char *want)
{
    const char *on = crab_ptr(obj) ? guest_str(MEM32(obj + 0x0C)) : 0;
    return on && !_stricmp(on, want);
}
static int obj_place(uint32_t obj, float *p)
{
    uint32_t node = crab_ptr(obj) ? MEM32(obj + 0x28) : 0;
    if (!crab_ptr(node) || MEM32(node + 0x2C) > 64) return 0;
    uint32_t m = node + (MEM32(node + 0x2C) + 1) * 64u;
    p[0] = MEMF(m + 0x30), p[1] = MEMF(m + 0x34), p[2] = MEMF(m + 0x38);
    return 1;
}
static const char *obj_name(uint32_t obj)
{
    const char *on = crab_ptr(obj) ? guest_str(MEM32(obj + 0x0C)) : 0;
    return on ? on : "?";
}
static void near_report(void)
{
    enum { kSeen = 128 };
    const float kNear = 300.0f;
    static DWORD next;
    static struct { uint32_t obj, anim, scan; } seen[kSeen];
    static uint32_t scan;
    static int lines;
    if (GetTickCount() - next >= 0x80000000u || lines > 4000) return;
    next = GetTickCount() + 500;
    uint32_t harry = MEM32(0x3565B0), n = MEM32(0x32DE24);
    float ph[3], po[3];
    if (!obj_place(harry, ph)) return;
    if (n > 4033) n = 4033;
    scan++;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t obj = MEM32(0x329F20 + 4 * i);
        if (!crab_ptr(obj) || obj == harry || !(MEM8(obj + 0x12) & 2) || !crab_ptr(MEM32(obj + 0xA0))) continue;
        if (!obj_place(obj, po)) continue;
        float dx = po[0] - ph[0], dy = po[1] - ph[1], dz = po[2] - ph[2], d = sqrtf(dx * dx + dy * dy + dz * dz);
        if (d > kNear) continue;
        uint32_t looped, ctrl = anim_ctrl(obj, &looped), cur = crab_ptr(ctrl) ? MEM32(ctrl + 0x20) : 0;
        if (!crab_ptr(cur)) cur = 0;
        int k = 0, free_k = -1;
        for (; k < kSeen && seen[k].obj != obj; k++)
            if (!seen[k].obj && free_k < 0) free_k = k;
        if (k < kSeen && seen[k].anim == cur) {
            seen[k].scan = scan;
            continue;
        }
        if (k == kSeen) {
            if (free_k < 0) memset(seen, 0, sizeof seen), free_k = 0;
            k = free_k;
        }
        seen[k].obj = obj, seen[k].anim = cur, seen[k].scan = scan;
        const char *an = cur ? guest_str(cur + 0x1C) : 0;
        lines++;
        fprintf(stderr, "[NEAR] %08X '%.32s' %.0f from Harry at %.0f %.0f %.0f: AI type %u, plays %s%.24s%s%s, has:",
                obj, obj_name(obj), d, po[0], po[1], po[2], MEM32(obj + 0x2C), cur ? "'" : "", cur ? (an ? an : "?") : "nothing (its rest pose)",
                cur ? "'" : "", cur && cur == looped ? " looped" : "");
        int m = 0;
        for (uint32_t node = MEM32(obj + 0xA0), c = 0; crab_ptr(node) && c < 64; node = MEM32(node), c++) {
            uint32_t a = MEM32(node + 8);
            const char *nm = crab_ptr(a) ? guest_str(a + 0x1C) : 0;
            if (nm && m++ < 12) fprintf(stderr, " '%.20s'", nm);
        }
        fprintf(stderr, m > 12 ? " (%d in all)\n" : "%.0d\n", m > 12 ? m : 0);
    }
    for (int k = 0; k < kSeen; k++)
        if (seen[k].obj && seen[k].scan != scan) seen[k].obj = 0;
}

extern void sub_00048390(void);
static int parent_stance(uint32_t ctx, uint32_t obj, int load, float blend)
{
    if (load) script_call(sub_0004B000, ctx, obj, "flinch", 0, 0);
    script_call(sub_00048390, ctx, obj, "flinch", 24.0f, blend);
    const float now = MEMF(0x36EA9C);
    uint32_t moved = 0;
    for (uint32_t node = MEM32(obj + 0xA0), n = 0; crab_ptr(node) && n < 256; node = MEM32(node), n++) {
        uint32_t anim = MEM32(node + 8), ctrl = crab_ptr(anim) ? MEM32(anim + 0x18) : 0;
        const char *an = crab_ptr(anim) ? guest_str(anim + 0x1C) : 0;
        if (!an || _stricmp(an, "flinch") || !crab_ptr(ctrl) || MEM32(ctrl + 0x20) != anim) continue;
        uint32_t tracks = MEM32(anim + 0x10), count = MEM16(anim + 0xC);
        for (uint32_t i = 0; i < count && crab_ptr(tracks); i++) {
            uint32_t t = MEM32(tracks + 8u * i);
            if (!crab_ptr(t) || MEMF(t + 0x1C) <= 0.0f) continue;
            MEMF(t + 0x20) = now - 10000.0f / MEMF(t + 0x1C);
            moved++;
        }
    }
    return moved != 0;
}
static uint32_t g_par[2], g_par_ctx[2];
static uint32_t g_pend[2], g_pend_ctx[2], g_tries[2];
static float g_pend_blend[2];
static void stance_queue(uint32_t obj, uint32_t ctx, float blend)
{
    for (int i = 0; i < 2; i++)
        if (g_pend[i] == obj) return;
    for (int i = 0; i < 2; i++)
        if (!g_pend[i]) {
            g_pend[i] = obj, g_pend_ctx[i] = ctx, g_tries[i] = 0, g_pend_blend[i] = blend;
            return;
        }
}
static void parent_seen(uint32_t obj, uint32_t ctx)
{
    for (int i = 0; i < 2; i++)
        if (g_par[i] == obj) {
            g_par_ctx[i] = ctx;
            return;
        }
    int k = g_par[0] ? 1 : 0;
    g_par[k] = obj, g_par_ctx[k] = ctx;
}
static int is_parent_name(uint32_t obj)
{
    return name_is(obj, "Lilly") || name_is(obj, "Lily") || name_is(obj, "James");
}
int hpps_ParentStand(uint32_t set)
{
    if (!hpps_MirrorIdle() || !crab_ptr(set)) return 0;
    for (int i = 0; i < 2; i++) {
        uint32_t o = g_par[i];
        if (!crab_ptr(o)) continue;
        for (uint32_t node = MEM32(o + 0xA0), n = 0; crab_ptr(node) && n < 256; node = MEM32(node), n++) {
            if (MEM32(node + 8) != set) continue;
            static int lines;
            if (lines++ < 20)
                fprintf(stderr, "[ANIM] the idler AI's 'stand' (an A-pose) on %.24s held back: its flinch's end "
                        "instead\n", guest_str(MEM32(o + 0x0C)) ? guest_str(MEM32(o + 0x0C)) : "?");
            stance_queue(o, g_par_ctx[i], 0.5f);
            return 1;
        }
    }
    return 0;
}
extern int hpps_IdlePupils(void);
extern void sub_00049740(void);
static const char *const kIdlePupils[] = {"GC1Floor3CorridorAmbientPupil", "GC2Floor3CorridorAmbientPupil"};
static void idle_pupils(const char *name, uint32_t ctx, uint32_t argv)
{
    if (!hpps_IdlePupils() || strcmp(name, "EnableObject")) return;
    uint32_t obj = MEM32(argv), pv = MEM32(argv + 8 + 4);
    if (!crab_ptr(obj) || !arg_ptr_ok(pv) || MEM32(pv) == 0 || MEM32(obj + 0x2C) > 1) return;
    for (size_t i = 0; i < sizeof kIdlePupils / sizeof *kIdlePupils; i++) {
        if (!name_is(obj, kIdlePupils[i])) continue;
        const uint32_t was = MEM32(obj + 0x2C);
        script_call(sub_00049740, ctx, obj, "", 0, 0);
        fprintf(stderr, "[ANIM] EnableObject(%s) with no AI (type %u): SetAIIdler run on it (AI type now %u); has:",
                kIdlePupils[i], was, MEM32(obj + 0x2C));
        for (uint32_t node = MEM32(obj + 0xA0), c = 0; crab_ptr(node) && c < 16; node = MEM32(node), c++) {
            uint32_t a = MEM32(node + 8);
            const char *nm = crab_ptr(a) ? guest_str(a + 0x1C) : 0;
            if (nm) fprintf(stderr, " '%.20s'", nm);
        }
        fprintf(stderr, "\n");
        return;
    }
}

extern int hpps_NightPostPupils(void);
extern int hpps_Night(void), hpps_HubMounts(void);
extern void sub_0016AEE0(void), sub_0016B7C0(void), sub_0016AE70(void);
enum { kSink = 100000 };
static int sink_object(uint32_t obj)
{
    const uint32_t node = MEM32(obj + 0x28);
    if (!crab_ptr(node)) return 0;
    const uint32_t s_esp = g_esp, s_eax = g_eax, s_ebx = g_ebx, s_ecx = g_ecx, s_edx = g_edx, s_esi = g_esi,
                   s_edi = g_edi, s_ebp = g_ebp;
    const uint32_t m = (g_esp - 512u) & ~15u;
    g_esp = m - 16;
    g_esp -= 4, MEM32(g_esp) = m;
    g_esp -= 4, MEM32(g_esp) = node;
    g_esp -= 4, MEM32(g_esp) = 0;
    sub_0016AEE0();
    g_esp = m - 16;
    MEMF(m + 0x34) -= (float)kSink;
    g_esp -= 4, MEM32(g_esp) = 0;
    g_esp -= 4, MEM32(g_esp) = m;
    g_esp -= 4, MEM32(g_esp) = node;
    g_esp -= 4, MEM32(g_esp) = 0;
    sub_0016B7C0();
    g_esp = m - 16;
    g_esp -= 4, MEM32(g_esp) = node;
    g_esp -= 4, MEM32(g_esp) = 0;
    sub_0016AE70();
    g_esp = s_esp, g_eax = s_eax, g_ebx = s_ebx, g_ecx = s_ecx, g_edx = s_edx, g_esi = s_esi, g_edi = s_edi;
    g_ebp = s_ebp;
    return 1;
}
static const char *const kPostPupils[] = {"GCFloor1CloistersCorridorPupil", "GC1GroundStaircasePupil",
                                          "GC2GroundStaircasePupil"};
enum { kPostN = sizeof kPostPupils / sizeof *kPostPupils };
static int g_post_gen = -1, g_post_scripted[kPostN];
static DWORD g_post_since;
static void post_gen_sync(void)
{
    const int gen = hpps_HubMounts();
    if (gen == g_post_gen) return;
    g_post_gen = gen, g_post_since = GetTickCount();
    memset(g_post_scripted, 0, sizeof g_post_scripted);
}
static void night_post_pupils(const char *name, uint32_t argv)
{
    enum { kN = kPostN };
    static int done_gen = -1;
    int *const scripted = g_post_scripted;
    post_gen_sync();
    const int gen = g_post_gen;
    const DWORD since = g_post_since;
    if (!strcmp(name, "EnableObject")) {
        const uint32_t obj = MEM32(argv), pv = MEM32(argv + 8 + 4);
        if (crab_ptr(obj) && arg_ptr_ok(pv) && MEM32(pv) != 0)
            for (int i = 0; i < kN; i++)
                if (name_is(obj, kPostPupils[i])) scripted[i] = 1;
    }
    if (!hpps_NightPostPupils() || !hpps_Night() || done_gen == gen || GetTickCount() - since < 2000) return;
    done_gen = gen;
    const uint32_t n = MEM32(0x32DE24) > 4033 ? 4033 : MEM32(0x32DE24);
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t obj = MEM32(0x329F20 + 4 * i);
        if (!crab_ptr(obj)) continue;
        for (int k = 0; k < kN; k++) {
            if (!name_is(obj, kPostPupils[k])) continue;
            float po[3] = {0, 0, 0};
            obj_place(obj, po);
            if (scripted[k]) {
                fprintf(stderr, "[NIGHT] %s at %.0f %.0f %.0f: switched on by the script (quest hand-in), left as it is\n",
                        kPostPupils[k], po[0], po[1], po[2]);
            } else if (po[1] < -kSink / 2) {
                fprintf(stderr, "[NIGHT] %s: already below the castle\n", kPostPupils[k]);
            } else if (sink_object(obj)) {
                fprintf(stderr, "[NIGHT] %s at %.0f %.0f %.0f (%s): at its day post at night, moved below the castle\n",
                        kPostPupils[k], po[0], po[1], po[2], MEM8(obj + 0x12) & 2 ? "on" : "off");
            }
        }
    }
}

extern int hpps_CardPrefects(void);
extern void sub_00025060(void);
static const char *const kCardFlags[] = {"DADAPrefectChestOpened", "FourthFloorPrefectChestOpened"};
static uint32_t g_flag_at[2], g_flag_was[2];
static DWORD g_flags_since;
static uint32_t attr_ptr(uint32_t obj, const char *an)
{
    const uint32_t s_esp = g_esp, s_eax = g_eax, s_ebx = g_ebx, s_ecx = g_ecx, s_edx = g_edx, s_esi = g_esi,
                   s_edi = g_edi, s_ebp = g_ebp;
    const uint32_t base = (g_esp - 1024u) & ~15u;
    size_t n = strlen(an);
    for (size_t i = 0; i <= n; i++) MEM8(base + (uint32_t)i) = (uint8_t)an[i];
    g_esp = base;
    g_esp -= 4, MEM32(g_esp) = base;
    g_esp -= 4, MEM32(g_esp) = obj;
    g_esp -= 4, MEM32(g_esp) = 0;
    sub_00025060();
    const uint32_t r = g_eax;
    g_esp = s_esp, g_eax = s_eax, g_ebx = s_ebx, g_ecx = s_ecx, g_edx = s_edx, g_esi = s_esi, g_edi = s_edi;
    g_ebp = s_ebp;
    return arg_ptr_ok(r) ? r : 0;
}
static void card_flags_restore(const char *why)
{
    for (int i = 0; i < 2; i++) {
        if (!g_flag_at[i]) continue;
        MEM32(g_flag_at[i]) = g_flag_was[i];
        fprintf(stderr, "[NIGHT] %s back to its saved value (%s)\n", kCardFlags[i], why);
        g_flag_at[i] = 0;
    }
}
static void card_prefects(const char *name, uint32_t argv)
{
    if (g_flag_at[0] || g_flag_at[1]) {
        const uint32_t pv = MEM32(argv + 4);
        if (!strcmp(name, "SpawnScript") && arg_ptr_ok(pv) && guest_str(MEM32(pv)) &&
            !_stricmp(guest_str(MEM32(pv)), "FillPotionDummyScript"))
            card_flags_restore("the prefect checks are done");
        else if (GetTickCount() - g_flags_since > 5000)
            card_flags_restore("5 s, the checks' end never seen");
        return;
    }
    if (!hpps_CardPrefects() || !hpps_Night() || strcmp(name, "CallScript")) return;
    const uint32_t obj = MEM32(argv), pv = MEM32(argv + 4);
    if (!crab_ptr(obj) || !(name_is(obj, "PrefectOutside3") || name_is(obj, "HogwartsExtras.PrefectOutside3")) ||
        !arg_ptr_ok(pv) || !guest_str(MEM32(pv)) ||
        _stricmp(guest_str(MEM32(pv)), "SelectSkin"))
        return;
    uint32_t at[2] = {0, 0};
    int tried = 0;
    const uint32_t n = MEM32(0x32DE24) > 4033 ? 4033 : MEM32(0x32DE24);
    for (uint32_t i = 0; i < n && !(at[0] && at[1]); i++) {
        const uint32_t o = MEM32(0x329F20 + 4 * i);
        if (!crab_ptr(o) || !name_is(o, "HogwartsExtras")) continue;
        tried++;
        at[0] = attr_ptr(o, kCardFlags[0]), at[1] = attr_ptr(o, kCardFlags[1]);
    }
    if (!(at[0] && at[1])) {
        fprintf(stderr, "[NIGHT] card prefects: the chest flags not found (%d HogwartsExtras objects), left as it is\n",
                tried);
        return;
    }
    for (int i = 0; i < 2; i++) {
        const uint32_t p = at[i];
        if (!MEM32(p)) {
            fprintf(stderr, "[NIGHT] %s is 0 (card not taken): the script patrols them itself\n", kCardFlags[i]);
            continue;
        }
        g_flag_at[i] = p, g_flag_was[i] = MEM32(p);
        MEM32(p) = 0;
        fprintf(stderr, "[NIGHT] %s is set (0x%08X, the card taken): reads 0 through the prefect checks, they "
                "patrol\n", kCardFlags[i], g_flag_was[i]);
    }
    g_flags_since = GetTickCount();
}

extern int hpps_GroundPupil(void);
extern void sub_0004C740(void);
extern void sub_00048BB0(void);
static const char kGroundPupil[] = "GCFloor1CloistersCorridorPupil", kGroundDummy[] = "GC3InnerCourtyardHogwartsDummy",
                  kGroundPath[] = "GC1InnerCourtyardHogwartsPath";
static struct {
    uint32_t obj;
    DWORD at;
    int reports;
} g_gp;
static void pupil_log(uint32_t obj, const char *when)
{
    float p[3] = {0, 0, 0};
    obj_place(obj, p);
    fprintf(stderr, "[PUPIL] %s %s: at %.0f %.0f %.0f, AI type %u (%s)\n", kGroundPupil, when, p[0], p[1], p[2],
            MEM32(obj + 0x2C), MEM8(obj + 0x12) & 2 ? "on" : "off");
}
static void position_on(uint32_t ctx, uint32_t obj, uint32_t dummy)
{
    const uint32_t s_esp = g_esp, s_eax = g_eax, s_ebx = g_ebx, s_ecx = g_ecx, s_edx = g_edx, s_esi = g_esi,
                   s_edi = g_edi, s_ebp = g_ebp;
    const uint32_t argv = ((g_esp - 1024u) & ~15u) + 128;
    for (uint32_t i = 0; i < 32; i += 4) MEM32(argv + i) = 0;
    MEM32(argv + 0) = obj, MEM32(argv + 8) = dummy;
    g_esp = argv - 64;
    g_esp -= 4, MEM32(g_esp) = argv;
    g_esp -= 4, MEM32(g_esp) = ctx;
    g_esp -= 4, MEM32(g_esp) = 0;
    sub_00048BB0();
    g_esp = s_esp, g_eax = s_eax, g_ebx = s_ebx, g_ecx = s_ecx, g_edx = s_edx, g_esi = s_esi, g_edi = s_edi;
    g_ebp = s_ebp;
}
static void ground_pupil(const char *name, uint32_t ctx, uint32_t argv)
{
    static const DWORD kReport[3] = {1000, 5000, 20000};
    if (g_gp.obj && g_gp.reports < 3 && GetTickCount() - g_gp.at >= kReport[g_gp.reports]) {
        char when[32];
        snprintf(when, sizeof when, "%lu s on her path", (unsigned long)kReport[g_gp.reports] / 1000);
        if (crab_ptr(g_gp.obj) && name_is(g_gp.obj, kGroundPupil)) pupil_log(g_gp.obj, when);
        g_gp.reports++;
    }
    const int pos = !strcmp(name, "PositionObject"), path = !strcmp(name, "SetAIPathFollower");
    if (!(pos || path) || !hpps_GroundPupil()) return;
    const uint32_t obj = MEM32(argv), other = MEM32(argv + 8), pv = MEM32(argv + 8 + 4);
    if (!crab_ptr(obj) || !name_is(obj, kGroundPupil)) return;
    if (pos) {
        if (!crab_ptr(other) || !name_is(other, kGroundDummy)) return;
        pupil_log(obj, "moved outside by the script");
        script_call(sub_0004C740, ctx, obj, "", 0, 0);
        fprintf(stderr, "[PUPIL] SetAIDummy run on her first (AI type now %u), as Day2OutsideAmbientDisable does\n",
                MEM32(obj + 0x2C));
        return;
    }
    const char *pn = arg_ptr_ok(pv) ? guest_str(MEM32(pv)) : 0;
    if (!pn || _stricmp(pn, kGroundPath)) return;
    float p[3] = {0, 0, 0};
    obj_place(obj, p);
    pupil_log(obj, "given the courtyard path");
    if (p[1] > 450.0f) {
        uint32_t dummy = 0;
        const uint32_t n = MEM32(0x32DE24) > 4033 ? 4033 : MEM32(0x32DE24);
        for (uint32_t i = 0; i < n && !dummy; i++) {
            const uint32_t o = MEM32(0x329F20 + 4 * i);
            if (crab_ptr(o) && name_is(o, kGroundDummy)) dummy = o;
        }
        if (dummy) {
            position_on(ctx, obj, dummy);
            pupil_log(obj, "still up there: PositionObject run again");
        } else {
            fprintf(stderr, "[PUPIL] %s not found: left as it is\n", kGroundDummy);
        }
    }
    g_gp.obj = obj, g_gp.at = GetTickCount(), g_gp.reports = 0;
}

static void mirror_idle(const char *name, uint32_t ctx, uint32_t argv)
{
    enum { kTries = 300 };
    for (int i = 0; i < 2; i++) {
        if (!g_pend[i]) continue;
        const uint32_t o = g_pend[i];
        const char *on = crab_ptr(o) ? guest_str(MEM32(o + 0x0C)) : 0;
        if (!crab_ptr(o) || !strncmp(name, "PlayNamedAnimation", 18) && MEM32(argv) == o) {
            g_pend[i] = 0;
            continue;
        }
        if (parent_stance(g_pend_ctx[i], o, g_tries[i] == 0, g_pend_blend[i])) {
            g_pend[i] = 0;
            fprintf(stderr, "[ANIM] %.24s: its 'flinch' put on at its last frame: its standing pose (%.1f s blend; %u "
                    "command(s) waiting for it to load)\n", on ? on : "?", g_pend_blend[i], g_tries[i]);
        } else if (++g_tries[i] >= kTries) {
            g_pend[i] = 0;
            fprintf(stderr, "[ANIM] %.24s: its 'flinch' never loaded (%u commands): left as it is\n", on ? on : "?",
                    g_tries[i]);
        }
    }
    if (!hpps_MirrorIdle()) return;
    uint32_t obj = MEM32(argv);
    if (crab_ptr(obj) && is_parent_name(obj)) {
        parent_seen(obj, ctx);
        if (!strcmp(name, "SetAIIdler")) {
            stance_queue(obj, ctx, 0.5f);
            return;
        }
        if (!strcmp(name, "EnableObject")) {
            uint32_t pv = MEM32(argv + 8 + 4);
            if (arg_ptr_ok(pv) && MEM32(pv) != 0) stance_queue(obj, ctx, 0.0f);
            return;
        }
    }
    if (!strcmp(name, "EnableObject") && name_is(obj, "Quirrell2")) {
        uint32_t pv = MEM32(argv + 8 + 4);
        if (arg_ptr_ok(pv) && MEM32(pv) != 0) {
            g_vold_obj = obj;
            idle_stand(ctx, obj, 0.3f, name);
        }
    } else if (!strncmp(name, "PlayNamedAnimation", 18) && obj && obj == g_vold_obj) {
        uint32_t pv = MEM32(argv + 8 + 4);
        const char *an = arg_ptr_ok(pv) ? guest_str(MEM32(pv)) : 0;
        g_vold_ctx = an && !_stricmp(an, "LevitateBall") ? ctx : 0;
    } else if (!strcmp(name, "FXSpellObjectFinish") && g_vold_ctx == ctx && crab_ptr(g_vold_obj)) {
        g_vold_ctx = 0;
        idle_stand(ctx, g_vold_obj, 0.4f, "levitation over: FXSpellObjectFinish");
    }
}

static void carry_command(const char *name, uint32_t ctx, uint32_t argv)
{
    if (!g_carry_obj || MEM32(argv) != g_carry_obj) return;
    uint32_t obj = g_carry_obj, pv = MEM32(argv + 16 + 4);
    if (!strcmp(name, "EnableSubobject") && arg_ptr_ok(pv) && MEM32(pv) == 0) {
        g_carry_obj = 0;
        uint32_t ctrl = 0, anim = run_loop(obj, &ctrl);
        const char *on = guest_str(MEM32(obj + 0x0C));
        if (anim && stand_looped(ctx, obj, ctrl, anim, 0.4f))
            fprintf(stderr, "[ANIM] %.24s lets go of what it carries: blends into a looped 'stand' (0.4 s)\n",
                    on ? on : "?");
        else
            fprintf(stderr, "[ANIM] %.24s lets go of what it carries: no 'stand' taken, left as it is\n", on ? on : "?");
    } else if (!strncmp(name, "PlayNamedAnimation", 18) || !strncmp(name, "PlayAnimation", 13) ||
               !strncmp(name, "SetAIPathFollower", 17)) {
        g_carry_obj = 0;
    }
}

void hpps_ScriptCommand(uint32_t entry, uint32_t ctx, uint32_t argv)
{
    static int lines;
    if (!crab_ptr(entry)) return;
    const char *name = (const char *)XBOX_PTR(entry);
    if (g_troll_rubble && !MEM8(kCutOn)) troll_rubble(ctx);
    if (!_stricmp(name, "startlevel")) {
        static int want = -1;
        if (want < 0) {
            const char *e = getenv("RECOMP_HOUSE_CUP_SLYTHERIN");
            want = e && *e && *e != '0';
        }
        const uint32_t pv = MEM32(argv + 4);
        const uint32_t sp = arg_ptr_ok(pv) ? MEM32(pv) : 0;
        const char *lv = sp ? guest_str(sp) : 0;
        if (want && lv && !_stricmp(lv, "HPM34")) {
            MEM8(sp + 4) = '5';
            fprintf(stderr, "[DEBUG] RECOMP_HOUSE_CUP_SLYTHERIN: startlevel(\"HPM34\") played as \"%s\" (Slytherin wins)\n",
                    guest_str(sp));
        }
    }
    near_report();
    carry_command(name, ctx, argv);
    if (!strcmp(name, "SetAIIdler")) idler_ends_run_loop(ctx, argv);
    mirror_idle(name, ctx, argv);
    idle_pupils(name, ctx, argv);
    night_post_pupils(name, argv);
    card_prefects(name, argv);
    ground_pupil(name, ctx, argv);
    if (!strcmp(name, "LoadAnim") || !strncmp(name, "PlayNamedAnimation", 18)) {
        uint32_t pv = MEM32(argv + 8 + 4);
        const char *an = arg_ptr_ok(pv) ? guest_str(MEM32(pv)) : 0;
        if (an && !_stricmp(an, "saypassword") && !in_list(g_open, ctx)) {
            g_pw_ctx = ctx;
            g_pw_ms = GetTickCount();
        }
        if (an && (an[0] | 0x20) == 'c' && (an[1] | 0x20) == 'r' && (an[2] | 0x20) == 'a' && (an[3] | 0x20) == 'w' &&
            (an[4] | 0x20) == 'l' && !in_list(g_noskip, ctx) && !in_list(g_crawl_skip, ctx)) {
            if (g_movie_skip_ms && GetTickCount() - g_movie_skip_ms < 5000 && in_list(g_open, ctx)) {
                list_add(g_crawl_skip, ctx);
                list_add(g_scene, ctx);
                InterlockedExchange(&g_sskip_ask, 1);
                g_movie_skip_ms = 0;
                fprintf(stderr, "[SKIP] script %08X: Harry crawls (%.24s) right after a skipped movie: skipped too\n",
                        ctx, an);
            } else {
                list_add(g_noskip, ctx);
                fprintf(stderr, "[SKIP] script %08X: Harry crawls (%.24s), not skipped\n", ctx, an);
                if (g_sskip_on) sskip_end("Harry crawls");
            }
        }
    }
    if (!strcmp(name, "EnableObject")) {
        uint32_t obj = MEM32(argv), pv = MEM32(argv + 8 + 4), on = arg_ptr_ok(pv) ? MEM32(pv) : 1;
        if (crab_ptr(obj) && on == 0 && (MEM32(obj + 0x2C) == 7 || g_sskip_on)) {
            const char *on_name = guest_str(MEM32(obj + 0x0C)), *path = guest_str(MEM32(obj + 0x2DC));
            fprintf(stderr, "[AI] %s turns off %08X '%.24s': AI type %u%s%.32s%s\n",
                    g_sskip_on ? "a skipped scene" : "a scene", obj, on_name ? on_name : "?", MEM32(obj + 0x2C),
                    MEM32(obj + 0x2C) == 7 ? " (follows path '" : "", MEM32(obj + 0x2C) == 7 && path ? path : "",
                    MEM32(obj + 0x2C) == 7 ? "')" : "");
        }
    }
    if (!strcmp(name, "PlaySpeech")) {
        const uint32_t pv = MEM32(argv + 8 + 4);
        const char *id = (pv >= 0x00011000u && pv < 0x04000000u) || crab_ptr(pv) ? guest_str(MEM32(pv)) : 0;
        g_speech_ctx = ctx;
        snprintf(g_speech_id, sizeof g_speech_id, "%s", id ? id : "");
    }
    script_skip_command(name, ctx);
    if (hpps_DiffCutscene && !strcmp(name, "StartCutScene")) {
        static DWORD last;
        DWORD now = GetTickCount();
        if (!last || now - last > 60000) { last = now; hpps_DiffCutscene(); }
    }
    if (speech_trace_on()) speech_command(name, entry, ctx, argv);
    if (!script_trace_on() || lines > 400000) return;
    lines++;
    uint32_t harry = MEM32(0x3565B0);
    float ph[3] = {0, 0, 0};
    if (crab_ptr(harry)) crab_pos(harry, ph);
    char args[400];
    format_args(entry, argv, args, sizeof args);
    fprintf(stderr, "[SCRIPT] %9.2f s ctx %08X %.32s(%s) | harry %.0f %.0f %.0f\n", GetTickCount() / 1000.0, ctx, name,
            args, ph[0], ph[1], ph[2]);
}
