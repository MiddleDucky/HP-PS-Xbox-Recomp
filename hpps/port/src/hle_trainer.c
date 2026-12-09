#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define RECOMP_GENERATED_CODE
#include "recomp/gen/recomp_types.h"
#include "input/xinput_xbox.h"
#include "trainer_shm.h"

#define ARG(i) MEM32(g_esp + 4 + 4 * (i))

enum {
    kPlayer = 0x3565B0, kHealth = 0x329B90, kHealthMax = 0x329B94, kSlots = 0x329DD5,
    kView = 0x1A2040, kFrameTime = 0x21B7BC, kCards = 0x329BD4, kCardCount = 101, kBeans = 0x329B8A,
    kBeansMax = 0x329B8C, kBigBag = 150, kSmallBag = 50, kHealthCap = 600, kHealthBar = 100,
    kInventory = 0x329B98, kInventorySlots = 17, kLevel = 0x329E6E, kLevelNow = 0x356CC4,
    kCurrentHealthName = 0x203D84, kMaxWatched = 2048, kLevelObject = 0x329E98,
    kDay5 = 23, kQuidditch = 24,
};

static struct {
    int kept;
    uint16_t cards[kCardCount], inventory[kInventorySlots];
    float health, health_max;
    uint16_t beans, beans_max;
    uint8_t slots[3];
} g_undo;
static uint8_t g_given[kCardCount];

extern void sub_0016B7C0(void);
extern void sub_0014FEB0(void);
extern void sub_000342E0(void);
extern void sub_0003E9A0(void);
extern void sub_00152160(void);
extern void sub_00146110(void);
extern void sub_00025060(void);
extern void sub_0014D1C0(void);
extern void sub_00041D20(void);
extern void hpps_StackDumpTo(const char *path);
extern void hpps_RequestCapture(void);
extern ptrdiff_t g_xbox_mem_offset;

extern XBOX_GAMEPAD hpps_last_pad;

static HppsTrainerShm *g_shm;

static HppsTrainerShm *shm(void)
{
    static int tried;
    if (!g_shm && !tried) {
        tried = 1;
        HANDLE m = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(HppsTrainerShm),
                                      HPPS_TRAINER_NAME);
        if (m) g_shm = (HppsTrainerShm *)MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(HppsTrainerShm));
        if (g_shm) {
            memset(g_shm, 0, sizeof(*g_shm));
            g_shm->version = HPPS_TRAINER_VERSION;
            g_shm->pid = GetCurrentProcessId();
            g_shm->mem_offset = (uint64_t)g_xbox_mem_offset;
            g_shm->magic = HPPS_TRAINER_MAGIC;
        }
    }
    return g_shm;
}

static uint32_t call_guest(void (*fn)(void), int n, const uint32_t *args)
{
    uint32_t s_esp = g_esp, s_ebx = g_ebx, s_esi = g_esi, s_edi = g_edi, s_ebp = g_ebp;
    uint32_t sp = s_esp;
    for (int i = n; i-- > 0;) {
        sp -= 4;
        MEM32(sp) = args[i];
    }
    sp -= 4;
    MEM32(sp) = 0;
    g_esp = sp;
    fn();
    g_esp = s_esp, g_ebx = s_ebx, g_esi = s_esi, g_edi = s_edi, g_ebp = s_ebp;
    return g_eax;
}

static uint32_t current_matrix(uint32_t obj)
{
    return obj + 0x40 + 64 * (MEM32(obj + 0x2C) & 1);
}

static void place(uint32_t obj, const float p[3])
{
    uint32_t s_esp = g_esp;
    uint32_t m = (g_esp - 64) & ~15u;
    g_esp = m;
    uint32_t cur = current_matrix(obj);
    for (int i = 0; i < 16; i++) MEM32(m + 4 * i) = MEM32(cur + 4 * i);
    MEMF(m + 48) = p[0], MEMF(m + 52) = p[1], MEMF(m + 56) = p[2];
    uint32_t a[3] = {obj, m, 0};
    call_guest(sub_0016B7C0, 3, a);
    g_esp = s_esp;
}

static float stick(short v)
{
    float f = v / 32767.0f;
    if (fabsf(f) < 0.24f) return 0;
    return f > 0 ? (f - 0.24f) / 0.76f : (f + 0.24f) / 0.76f;
}

static void fly(uint32_t obj, HppsTrainerShm *t)
{
    uint32_t cur = current_matrix(obj);
    float p[3] = {MEMF(cur + 48), MEMF(cur + 52), MEMF(cur + 56)};
    float r[3] = {MEMF(kView + 0), 0, MEMF(kView + 32)};
    float f[3] = {MEMF(kView + 8), 0, MEMF(kView + 40)};
    float rl = sqrtf(r[0] * r[0] + r[2] * r[2]), fl = sqrtf(f[0] * f[0] + f[2] * f[2]);
    if (rl > 1e-4f) r[0] /= rl, r[2] /= rl;
    if (fl > 1e-4f) f[0] /= fl, f[2] /= fl;
    XBOX_GAMEPAD g = hpps_last_pad;
    float x = stick(g.sThumbLX), y = stick(g.sThumbLY);
    float up = (g.bAnalogButtons[7] - g.bAnalogButtons[6]) / 255.0f;
    float dt = MEMF(kFrameTime);
    if (!(dt > 0 && dt < 0.25f)) dt = 1 / 60.0f;
    float speed = t->fly_speed > 0 ? t->fly_speed : 600.0f;
    if (g.bAnalogButtons[0] > 64) speed *= 4;
    float k = speed * dt;
    if (x == 0 && y == 0 && up == 0) return;
    p[0] += (r[0] * x + f[0] * y) * k;
    p[1] += up * k;
    p[2] += (r[2] * x + f[2] * y) * k;
    place(obj, p);
}

static void keep_for_undo(void)
{
    if (g_undo.kept) return;
    g_undo.kept = 1;
    for (int c = 0; c < kCardCount; c++) g_undo.cards[c] = MEM16(kCards + 2 * c);
    for (int i = 0; i < kInventorySlots; i++) g_undo.inventory[i] = MEM16(kInventory + 2 * i);
    g_undo.health = MEMF(kHealth), g_undo.health_max = MEMF(kHealthMax);
    g_undo.beans = MEM16(kBeans), g_undo.beans_max = MEM16(kBeansMax);
    for (int i = 0; i < 3; i++) g_undo.slots[i] = MEM8(kSlots + i);
}

static void put_spells(const uint8_t s[3])
{
    for (uint32_t i = 0; i < 3; i++) {
        uint32_t a[2] = {i, s[i]};
        call_guest(sub_0014FEB0, 2, a);
    }
    call_guest(sub_000342E0, 0, NULL);
}

static void undo(void)
{
    if (!g_undo.kept) return;
    for (int c = 0; c < kCardCount; c++) MEM16(kCards + 2 * c) = g_undo.cards[c];
    for (int i = 0; i < kInventorySlots; i++) MEM16(kInventory + 2 * i) = g_undo.inventory[i];
    MEMF(kHealthMax) = g_undo.health_max;
    MEMF(kHealth) = g_undo.health < g_undo.health_max ? g_undo.health : g_undo.health_max;
    MEM16(kBeansMax) = g_undo.beans_max, MEM16(kBeans) = g_undo.beans;
    put_spells(g_undo.slots);
    memset(g_given, 0, sizeof g_given);
    g_undo.kept = 0;
    fprintf(stderr, "[TRAINER] undone: back to before the first trainer change\n");
}

static void remove_bar(void)
{
    float m = MEMF(kHealthMax) - kHealthBar;
    if (m < kHealthBar) return;
    MEMF(kHealthMax) = m;
    if (MEMF(kHealth) > m) MEMF(kHealth) = m;
}

static void clear_card(int c)
{
    MEM16(kCards + 2 * c) = 0;
    g_given[c] = 0;
}

static void drop_card_item_if_empty(void)
{
    for (int c = 0; c < kCardCount; c++)
        if (MEM16(kCards + 2 * c)) return;
    for (int i = 0; i < kInventorySlots; i++)
        if (MEM16(kInventory + 2 * i) == 3) MEM16(kInventory + 2 * i) = 0;
}

static int guest_ptr(uint32_t p) { return p >= 0x80000000u && p < 0x84000000u; }

static struct {
    uint32_t ent, hp, level;
    float last;
    int is_int;
} g_watch[kMaxWatched];
static int g_nwatch;
static SRWLOCK g_watch_lock = SRWLOCK_INIT;

static float health_value(uint32_t hp, int *is_int)
{
    uint32_t u = MEM32(hp);
    *is_int = u != 0 && u < 0x00800000u;
    return *is_int ? (float)u : MEMF(hp);
}

static void watch_add(uint32_t e, uint32_t hp);

extern void sub_00025060_gen(void);
void sub_00025060(void)
{
    uint32_t e = ARG(0), name = ARG(1);
    sub_00025060_gen();
    if (name != kCurrentHealthName || !guest_ptr(e) || e == MEM32(kPlayer)) return;
    uint32_t hp = g_eax, inst = MEM32(e + 0x20);
    if (!guest_ptr(hp) || !guest_ptr(inst) || hp < inst || hp >= inst + 0x4000) return;
    AcquireSRWLockExclusive(&g_watch_lock);
    watch_add(e, hp);
    ReleaseSRWLockExclusive(&g_watch_lock);
}

static void watch_add(uint32_t e, uint32_t hp)
{
    for (int i = 0; i < g_nwatch; i++)
        if (g_watch[i].hp == hp) {
            g_watch[i].ent = e, g_watch[i].level = MEM32(kLevelNow);
            g_watch[i].last = health_value(hp, &g_watch[i].is_int);
            return;
        }
    if (g_nwatch == kMaxWatched) return;
    g_watch[g_nwatch].ent = e;
    g_watch[g_nwatch].level = MEM32(kLevelNow);
    g_watch[g_nwatch].hp = hp;
    g_watch[g_nwatch].last = health_value(hp, &g_watch[g_nwatch].is_int);
    g_nwatch++;
}

static int watch_valid(int i)
{
    uint32_t e = g_watch[i].ent, hp = g_watch[i].hp, inst = MEM32(e + 0x20);
    return g_watch[i].level == MEM32(kLevelNow) && MEM32(e + 8) == e && hp >= inst && hp < inst + 0x4000;
}

static void instakill(void)
{
    AcquireSRWLockExclusive(&g_watch_lock);
    int n = 0;
    for (int i = 0; i < g_nwatch; i++)
        if (watch_valid(i)) g_watch[n++] = g_watch[i];
    g_nwatch = n;
    for (int i = 0; i < g_nwatch; i++) {
        uint32_t e = g_watch[i].ent, hp = g_watch[i].hp;
        int is_int;
        float v = health_value(hp, &is_int);
        if (v > 0 && v < g_watch[i].last) {
            MEM32(hp) = 0;
            uint32_t name = MEM32(e + 0x0C);
            fprintf(stderr, "[TRAINER] insta-kill: '%.32s' %08X health %g -> 0\n",
                    guest_ptr(name) ? (const char *)XBOX_PTR(name) : "?", e, v);
            v = 0;
        }
        g_watch[i].last = v;
    }
    ReleaseSRWLockExclusive(&g_watch_lock);
}

static int seen_changed(uint32_t ent)
{
    static uint32_t last;
    if (ent == last) return 0;
    last = ent;
    return 1;
}

static uint32_t hub_of(uint32_t level)
{
    static const uint8_t hub[HPPS_LEVEL_LAST + 1] = {
        [6] = 6, [7] = 7, [8] = 8, [9] = 8, [10] = 10, [11] = 11, [12] = 11, [13] = 13, [14] = 13, [15] = 15,
        [16] = 15, [17] = 17, [18] = 17, [19] = 19, [20] = 19, [21] = 21, [22] = 21, [23] = 23, [24] = 23,
        [25] = 25, [26] = 25, [27] = 25, [28] = 25, [29] = 25, [30] = 25,
    };
    return level <= HPPS_LEVEL_LAST ? hub[level] : 0;
}

static int is_night(uint32_t level)
{
    const char *name = (const char *)XBOX_PTR(MEM32(0x21BB70 + 4 * (level - HPPS_LEVEL_FIRST)));
    return strncmp(name, "night", 5) == 0;
}

static uint32_t g_hub_in;
static uint32_t g_pending;
static int g_quidditch;

static void load_level(uint32_t level);

static uint32_t level_script(const char *name)
{
    uint32_t lo = MEM32(kLevelObject), set = lo ? MEM32(lo + 0x1C) : 0;
    if (!set) return 0;
    uint32_t n = MEM32(set + 0x0C), tab = MEM32(set + 0x10);
    for (uint32_t i = 0; i < n && i < 4096; i++) {
        uint32_t s = MEM32(tab + 0x34 * i);
        if (s && !_stricmp((const char *)XBOX_PTR(s), name)) return tab + 0x34 * i;
    }
    return 0;
}

static void start_script(const char *name)
{
    uint32_t script = level_script(name);
    if (!script) {
        fprintf(stderr, "[TRAINER] level %u has no script %s\n", MEM32(kLevelNow), name);
        return;
    }
    uint32_t a[2] = {MEM32(kLevelObject), script};
    call_guest(sub_0014D1C0, 2, a);
    fprintf(stderr, "[TRAINER] %s started (script %08X)\n", name, script);
}

static void quidditch_start(uint32_t level)
{
    static ULONGLONG since;
    if (g_quidditch != 2 || level != kDay5 || g_pending) {
        since = 0;
        return;
    }
    if (!since) since = GetTickCount64();
    if (GetTickCount64() - since < 1000) return;
    g_quidditch = 0;
    start_script("HPE53Script");
}

static void load_level_via_hub(uint32_t level)
{
    if (level < HPPS_LEVEL_FIRST || level > HPPS_LEVEL_LAST) return;
    g_quidditch = level == kQuidditch;
    if (g_quidditch) {
        fprintf(stderr, "[TRAINER] level %u is day5's Quidditch match: day5, then its HPE53Script\n", level);
        level = kDay5;
    }
    uint32_t hub = hub_of(level);
    if (hub != level && !(g_hub_in && is_night(g_hub_in) == is_night(hub))) {
        fprintf(stderr, "[TRAINER] level %u needs its hub's archive: hub %u first\n", level, hub);
        g_pending = level;
        load_level(hub);
        return;
    }
    load_level(level);
}

static void load_level(uint32_t level)
{
    if (level < HPPS_LEVEL_FIRST || level > HPPS_LEVEL_LAST) return;
    if (level == MEM32(kLevelNow)) level = 5;
    uint32_t a[1] = {level};
    call_guest(sub_00146110, 1, a);
    fprintf(stderr, "[TRAINER] loading level %u\n", level);
}

static void snapshot(HppsTrainerShm *t, uint32_t level)
{
    for (uint32_t i = 0; i < HPPS_PROGRESS_SIZE; i++) t->snap_block[i] = MEM8(HPPS_PROGRESS_VA + i);
    t->snap_level = level;
    t->snap_seq++;
}

extern void hpps_RequestCapture(void);
extern void hpps_DiffSweep(void) __attribute__((weak));

static struct {
    int state;
    uint32_t level;
    uint8_t block[HPPS_PROGRESS_SIZE];
} g_boot;

static void boot_read(void)
{
    g_boot.state = -1;
    const char *path = getenv("RECOMP_BOOT_CHECKPOINT");
    if (!path || !*path) return;
    FILE *f = fopen(path, "rb");
    uint32_t hd[4];
    if (f && fread(hd, sizeof hd, 1, f) == 1 && hd[0] == 0x4B435048u && hd[3] == HPPS_PROGRESS_SIZE &&
        fread(g_boot.block, 1, HPPS_PROGRESS_SIZE, f) == HPPS_PROGRESS_SIZE && hd[2] >= HPPS_LEVEL_FIRST &&
        hd[2] <= HPPS_LEVEL_LAST) {
        g_boot.level = hd[2];
        g_boot.state = 1;
        fprintf(stderr, "[AUTO] boot checkpoint %s: level %u\n", path, g_boot.level);
    } else {
        fprintf(stderr, "[AUTO] boot checkpoint %s: not a checkpoint\n", path);
    }
    if (f) fclose(f);
}

static void load_level_via_hub(uint32_t level);

extern void sub_00023BD0_gen(void);
extern void hpps_TitleFrame(void);
void sub_00023BD0(void)
{
    hpps_TitleFrame();
    sub_00023BD0_gen();
}

typedef struct {
    float at;
    char cmd[16];
    char arg[240];
    int done;
} AutoStep;
static AutoStep g_auto[128];
static int g_nauto = -1;

static void auto_read(void)
{
    g_nauto = 0;
    const char *path = getenv("RECOMP_AUTOPLAY");
    if (!path || !*path) return;
    FILE *f = fopen(path, "r");
    char line[300];
    while (f && g_nauto < 128 && fgets(line, sizeof line, f)) {
        AutoStep *a = &g_auto[g_nauto];
        memset(a, 0, sizeof *a);
        if (line[0] == '#' || sscanf(line, "%f %15s %239[^\r\n]", &a->at, a->cmd, a->arg) < 2) continue;
        g_nauto++;
    }
    if (f) fclose(f);
    fprintf(stderr, "[AUTO] %d step(s) from %s\n", g_nauto, path);
}

static void dump_memory(const char *dir)
{
    char path[320];
    CreateDirectoryA(dir, NULL);
    static const struct { uint32_t va, size; const char *name; } parts[] = {
        {0x00000000u, 0x04000000u, "guest_00000000.bin"},
        {0x80000000u, 0x04000000u, "guest_80000000.bin"},
        {HPPS_PROGRESS_VA, HPPS_PROGRESS_SIZE, "progress_3253B0.bin"},
    };
    static uint8_t page[65536];
#ifndef _WIN32
    int mem = open("/proc/self/mem", O_RDONLY | O_CLOEXEC);
#define ReadProcessMemory(proc, src, dst, n, got) \
    (mem >= 0 && pread(mem, (dst), (n), (off_t)(uintptr_t)(src)) == (ssize_t)(n))
#endif
    for (int k = 0; k < 3; k++) {
        snprintf(path, sizeof path, "%s/%s", dir, parts[k].name);
        FILE *f = fopen(path, "wb");
        if (!f) continue;
        for (uint32_t o = 0; o < parts[k].size; o += sizeof page) {
            uint32_t n = parts[k].size - o < sizeof page ? parts[k].size - o : sizeof page;
            SIZE_T r = 0;
            memset(page, 0, n);
            if (!ReadProcessMemory(GetCurrentProcess(), (void *)XBOX_PTR(parts[k].va + o), page, n, &r))
                for (uint32_t q = 0; q < n; q += 4096)
                    ReadProcessMemory(GetCurrentProcess(), (void *)XBOX_PTR(parts[k].va + o + q), page + q, 4096, &r);
            fwrite(page, 1, n, f);
        }
        fclose(f);
    }
#ifndef _WIN32
    if (mem >= 0) close(mem);
#undef ReadProcessMemory
#endif
    fprintf(stderr, "[AUTO] memory written to %s\n", dir);
}

static void place(uint32_t obj, const float p[3]);

static float g_cap_every, g_quit_after;
static int g_cap_count;
static DWORD WINAPI timed_thread(LPVOID unused)
{
    (void)unused;
    ULONGLONG t0 = GetTickCount64(), next = 0;
    for (;;) {
        Sleep(50);
        ULONGLONG now = GetTickCount64();
        if (g_cap_count > 0 && !next) next = now + (ULONGLONG)(g_cap_every * 1000);
        if (g_cap_count > 0 && now >= next) {
            g_cap_count--;
            next += (ULONGLONG)(g_cap_every * 1000);
            hpps_RequestCapture();
            fprintf(stderr, "[AUTO] timed capture at %.2f s\n", (now - t0) / 1000.0);
        }
        if (g_quit_after > 0 && now - t0 >= (ULONGLONG)(g_quit_after * 1000)) {
            fflush(stdout), fflush(stderr);
            TerminateProcess(GetCurrentProcess(), 0);
        }
    }
    return 0;
}

static void autoplay(HppsTrainerShm *t, uint32_t level, uint32_t obj)
{
    if (!g_boot.state) boot_read();
    if (g_boot.state == 1) {
        g_boot.state = 2;
        for (uint32_t i = 0; i < HPPS_PROGRESS_SIZE; i++) MEM8(HPPS_PROGRESS_VA + i) = g_boot.block[i];
        fprintf(stderr, "[AUTO] progress from the checkpoint (in level %u), loading level %u\n", level, g_boot.level);
        load_level_via_hub(g_boot.level);
        return;
    }
    if (g_nauto < 0) auto_read();
    if (!g_nauto) return;
    static ULONGLONG start;
    if (!start) {
        if (g_boot.state == 2 && (level != g_boot.level || g_pending)) return;
        start = GetTickCount64();
        fprintf(stderr, "[AUTO] clock starts in level %u\n", level);
    }
    float now = (GetTickCount64() - start) / 1000.0f;
    for (int i = 0; i < g_nauto; i++) {
        AutoStep *a = &g_auto[i];
        if (a->done || a->at > now) continue;
        a->done = 1;
        fprintf(stderr, "[AUTO] %7.2f s %s %s\n", now, a->cmd, a->arg);
        if (!strcmp(a->cmd, "god")) t->god = atoi(a->arg);
        else if (!strcmp(a->cmd, "noclip")) t->noclip = atoi(a->arg);
        else if (!strcmp(a->cmd, "instakill")) t->instakill = atoi(a->arg);
        else if (!strcmp(a->cmd, "capture")) hpps_RequestCapture();
        else if (!strcmp(a->cmd, "level")) load_level_via_hub((uint32_t)atoi(a->arg));
        else if (!strcmp(a->cmd, "dump")) dump_memory(a->arg);
        else if (!strcmp(a->cmd, "script")) start_script(a->arg);
        else if (!strcmp(a->cmd, "item")) {
            char *s = a->arg, *e;
            for (unsigned long id; (id = strtoul(s, &e, 0)), e != s; s = e) {
                uint32_t arg = (uint32_t)id;
                call_guest(sub_00041D20, 1, &arg);
                fprintf(stderr, "[TRAINER] item %lu given\n", id);
            }
        }
        else if (!strcmp(a->cmd, "diffsweep") && hpps_DiffSweep) hpps_DiffSweep();
        else if (!strcmp(a->cmd, "captures") || !strcmp(a->cmd, "quitafter")) {
            static int started;
            if (a->cmd[0] == 'c') sscanf(a->arg, "%f %d", &g_cap_every, &g_cap_count);
            else g_quit_after = (float)atof(a->arg);
            if (!started++) CreateThread(NULL, 0, timed_thread, NULL, 0, NULL);
        }
        else if (!strcmp(a->cmd, "tp") && obj) {
            float p[3];
            if (sscanf(a->arg, "%f %f %f", &p[0], &p[1], &p[2]) == 3) place(obj, p);
        } else if (!strcmp(a->cmd, "quit")) {
            fflush(stdout), fflush(stderr);
            TerminateProcess(GetCurrentProcess(), 0);
        }
    }
}

extern void sub_00095370_gen(void);
static void spell_probe(void)
{
    static int on = -1;
    if (on < 0) on = getenv("RECOMP_SPELL_PROBE") && *getenv("RECOMP_SPELL_PROBE") != '0';
    if (!on) return;
    static uint8_t last[64];
    static int first = 1;
    uint8_t now[64];
    for (int i = 0; i < 64; i++) now[i] = MEM8(0x329DC0 + i);
    if (!first && !memcmp(now, last, sizeof now)) return;
    first = 0;
    char line[64 * 3 + 1];
    for (int i = 0; i < 64; i++) sprintf(line + 3 * i, "%02X ", now[i]);
    fprintf(stderr, "[SPELLS] buttons %u %u %u | 329DC0: %s\n", now[0x15], now[0x16], now[0x17], line);
    memcpy(last, now, sizeof now);
}

static void harry_trace(uint32_t ent)
{
    static uint32_t last_ent, last_state = 0xFFFFFFFFu, lines;
    static float anchor[3];
    static ULONGLONG held_since;
    static int stuck_told;
    uint32_t ctrl = MEM32(ent + 0xDC), obj = MEM32(ent + 0x28);
    if (!ctrl || !obj || lines > 20000) return;
    uint32_t cur = current_matrix(obj), state = MEM32(ctrl + 0x2564);
    float p[3] = {MEMF(cur + 48), MEMF(cur + 52), MEMF(cur + 56)};
    XBOX_GAMEPAD g = hpps_last_pad;
    ULONGLONG now = GetTickCount64();
    if (ent != last_ent) last_ent = ent, last_state = 0xFFFFFFFFu, held_since = 0;
    {
        static ULONGLONG follow_until, next_at;
        static float last_y;
        static ULONGLONG last_t;
        static int on = -1;
        if (on < 0) {
            const char *e = getenv("RECOMP_JUMP_TRACE");
            on = !(e && e[0] == '0');
        }
        if (on && state != last_state) follow_until = now + 1500, next_at = 0;
        if (on && now < follow_until && now >= next_at) {
            float vy = last_t && now > last_t ? (p[1] - last_y) * 1000.0f / (float)(now - last_t) : 0.0f;
            fprintf(stderr, "[JUMP] %9.2f s state 0x%X y %.1f (%+.0f a second) at %.1f %.1f | stick %d %d buttons %04X "
                    "A %u\n", now / 1000.0, state, p[1], vy, p[0], p[2], g.sThumbLX, g.sThumbLY, g.wButtons,
                    g.bAnalogButtons[0]);
            next_at = now + 50;
            lines++;
        }
        last_y = p[1], last_t = now;
    }
    if (state != last_state) {
        fprintf(stderr, "[HARRY] %9.2f s state 0x%X -> 0x%X at %.1f %.1f %.1f | pad %04X stick %d %d | level %u\n",
                now / 1000.0, last_state, state, p[0], p[1], p[2], g.wButtons, g.sThumbLX, g.sThumbLY,
                MEM32(kLevelNow));
        if ((state == 0x12 || state == 0x13 || state == 0x14) && MEM32(kLevelNow) == 6) {
            static const float want[] = {-2386.7f, -1936.7f, -361.4f, -291.4f, -2611.7f, -1711.7f, -396.4f, -256.4f};
            char buf[1024];
            int len = 0;
            for (uint32_t o = 0; o < 0x5600 && len < 900; o += 4) {
                const float f = MEMF(ctrl + o);
                for (unsigned k = 0; k < sizeof(want) / sizeof(want[0]); k++)
                    if (fabsf(f - want[k]) < 1.5f) {
                        len += snprintf(buf + len, sizeof(buf) - len, " +%X=%.1f", o, f);
                        break;
                    }
            }
            fprintf(stderr, "[LEDGE] state 0x%X at %.1f %.1f %.1f: controller floats near the box:%s\n", state, p[0],
                    p[1], p[2], len ? buf : " none");
        }
        last_state = state;
        lines++;
    }
    int pushing = g.sThumbLX * g.sThumbLX + g.sThumbLY * g.sThumbLY > 12000 * 12000;
    float dx = p[0] - anchor[0], dy = p[1] - anchor[1], dz = p[2] - anchor[2];
    int moved = dx * dx + dy * dy + dz * dz > 1.0f;
    if (!pushing || moved || !held_since) {
        if (stuck_told && (moved || !pushing)) {
            fprintf(stderr, "[HARRY] %9.2f s free again (%s), state 0x%X at %.1f %.1f %.1f\n", now / 1000.0,
                    moved ? "moved" : "stick let go", state, p[0], p[1], p[2]);
            lines++;
        }
        stuck_told = 0;
        anchor[0] = p[0], anchor[1] = p[1], anchor[2] = p[2];
        held_since = pushing ? now : 0;
        return;
    }
    if (!stuck_told && now - held_since > 1000) {
        stuck_told = 1;
        lines++;
        fprintf(stderr, "[HARRY] %9.2f s stuck: stick %d %d held %.1f s, moved under a unit, state 0x%X at %.1f %.1f "
                "%.1f | pad %04X | controller %08X\n", now / 1000.0, g.sThumbLX, g.sThumbLY, (now - held_since) / 1000.0,
                state, p[0], p[1], p[2], g.wButtons, ctrl);
    }
}

void sub_00095370(void)
{
    HppsTrainerShm *t = shm();
    uint32_t ent = ARG(0);
    if (ent && ent == MEM32(kPlayer)) spell_probe(), harry_trace(ent);
    if (!t || ent != MEM32(kPlayer) || !ent) {
        sub_00095370_gen();
        return;
    }
    static uint32_t seen;
    if (seen != ent) {
        seen = ent;
        fprintf(stderr, "[TRAINER] Harry's update: entity %08X object %08X\n", ent, MEM32(ent + 0x28));
    }
    uint32_t obj = MEM32(ent + 0x28);

    static ULONGLONG last_update;
    ULONGLONG now_ms = GetTickCount64();
    if (g_quidditch == 1 && last_update && now_ms - last_update > 500 && MEM32(kLevelNow) == kDay5 && !g_pending)
        g_quidditch = 2;
    last_update = now_ms;

    static uint32_t level_seen, snap_now_done, warp_done, restore_done;
    uint32_t level = MEM32(kLevelNow);
    if (level != level_seen || seen_changed(ent)) {
        level_seen = level;
        if (level >= HPPS_LEVEL_FIRST && level <= HPPS_LEVEL_LAST) {
            if (hub_of(level) == level) g_hub_in = level;
            snapshot(t, level);
            if (g_pending == level) g_pending = 0;
            if (g_pending && hub_of(g_pending) == level) {
                uint32_t to = g_pending;
                g_pending = 0;
                load_level(to);
            }
        }
    }
    t->level = level;
    if (t->snap_now_seq != snap_now_done) {
        snap_now_done = t->snap_now_seq;
        snapshot(t, level);
    }
    if (t->restore_seq != restore_done) {
        restore_done = t->restore_seq;
        for (uint32_t i = 0; i < HPPS_PROGRESS_SIZE; i++) MEM8(HPPS_PROGRESS_VA + i) = t->restore_block[i];
        fprintf(stderr, "[TRAINER] checkpoint restored\n");
        load_level_via_hub(t->restore_level);
    } else if (t->warp_seq != warp_done) {
        warp_done = t->warp_seq;
        load_level_via_hub(t->warp_level);
    }
    if (t->instakill) instakill();
    quidditch_start(level);
    autoplay(t, level, obj);

    if (t->god && MEMF(kHealthMax) > 0) MEMF(kHealth) = MEMF(kHealthMax);
    static uint32_t slots_done, tp_done;
    if (t->slots_seq != slots_done) {
        slots_done = t->slots_seq;
        keep_for_undo();
        uint8_t req[3] = {t->req_slots[0], t->req_slots[1], t->req_slots[2]};
        put_spells(req);
        fprintf(stderr, "[TRAINER] spells on the buttons: %u %u %u\n", MEM8(kSlots), MEM8(kSlots + 1),
                MEM8(kSlots + 2));
    }
    static uint32_t cards_done, bar_done, bars_max_done, beans_done, bag_done;
    if (t->cards_seq != cards_done) {
        cards_done = t->cards_seq;
        keep_for_undo();
        int n = 0;
        for (uint32_t c = 1; c <= kCardCount; c++) {
            if (MEM16(kCards + 2 * (c - 1))) continue;
            uint32_t a[1] = {c};
            call_guest(sub_0003E9A0, 1, a);
            g_given[c - 1] = 1;
            n++;
        }
        fprintf(stderr, "[TRAINER] %d wizard cards given, health max %.0f\n", n, MEMF(kHealthMax));
    }
    if (t->bar_seq != bar_done) {
        bar_done = t->bar_seq;
        keep_for_undo();
        call_guest(sub_00152160, 0, NULL);
    }
    if (t->bars_max_seq != bars_max_done) {
        bars_max_done = t->bars_max_seq;
        keep_for_undo();
        for (int i = 0; i < 8 && MEMF(kHealthMax) < kHealthCap; i++) call_guest(sub_00152160, 0, NULL);
    }
    if (t->bag_seq != bag_done) {
        bag_done = t->bag_seq;
        keep_for_undo();
        if ((int16_t)MEM16(kBeansMax) < kBigBag) MEM16(kBeansMax) = kBigBag;
    }
    if (t->beans_seq != beans_done) {
        beans_done = t->beans_seq;
        keep_for_undo();
        MEM16(kBeans) = MEM16(kBeansMax);
    }
    static uint32_t given_rm_done, all_rm_done, bar_rm_done, beans_set_done, bag_small_done, undo_done;
    if (t->cards_given_remove_seq != given_rm_done) {
        given_rm_done = t->cards_given_remove_seq;
        int n = 0;
        for (int c = 0; c < kCardCount; c++)
            if (g_given[c]) clear_card(c), n++;
        drop_card_item_if_empty();
        fprintf(stderr, "[TRAINER] %d given cards taken back\n", n);
    }
    if (t->cards_all_remove_seq != all_rm_done) {
        all_rm_done = t->cards_all_remove_seq;
        keep_for_undo();
        for (int c = 0; c < kCardCount; c++) clear_card(c);
        drop_card_item_if_empty();
    }
    if (t->bar_remove_seq != bar_rm_done) {
        bar_rm_done = t->bar_remove_seq;
        keep_for_undo();
        remove_bar();
    }
    if (t->beans_set_seq != beans_set_done) {
        beans_set_done = t->beans_set_seq;
        keep_for_undo();
        int v = t->beans_value, cap = (int16_t)MEM16(kBeansMax);
        MEM16(kBeans) = (uint16_t)(v < 0 ? 0 : v > cap ? cap : v);
    }
    if (t->bag_small_seq != bag_small_done) {
        bag_small_done = t->bag_small_seq;
        keep_for_undo();
        MEM16(kBeansMax) = kSmallBag;
        if ((int16_t)MEM16(kBeans) > kSmallBag) MEM16(kBeans) = kSmallBag;
    }
    if (t->undo_seq != undo_done) {
        undo_done = t->undo_seq;
        undo();
    }
    if (t->tp_seq != tp_done) {
        tp_done = t->tp_seq;
        float p[3] = {t->tp_pos[0], t->tp_pos[1], t->tp_pos[2]};
        if (obj) place(obj, p);
    }

    int noclip = t->noclip && obj;
    if (noclip) {
        fly(obj, t);
        g_esp += 4;
    } else {
        sub_00095370_gen();
    }

    t->noclip_on = (uint8_t)noclip;
    t->player = ent;
    if (obj) {
        uint32_t cur = current_matrix(obj);
        t->pos[0] = MEMF(cur + 48), t->pos[1] = MEMF(cur + 52), t->pos[2] = MEMF(cur + 56);
    }
    t->health = MEMF(kHealth), t->health_max = MEMF(kHealthMax);
    for (int i = 0; i < 3; i++) t->slots[i] = MEM8(kSlots + i);
    uint16_t cards = 0;
    for (int c = 0; c < kCardCount; c++) cards += MEM16(kCards + 2 * c) != 0;
    t->cards = cards;
    uint16_t given = 0;
    for (int c = 0; c < kCardCount; c++) given += g_given[c];
    t->cards_given = given;
    t->undo_ready = (uint8_t)g_undo.kept;
    t->beans = (int16_t)MEM16(kBeans), t->beans_max = (int16_t)MEM16(kBeansMax);
    t->frame++;
}

static void write_state_to(FILE *f, HppsTrainerShm *t)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(f, "time %04u-%02u-%02u %02u:%02u:%02u, %.1f s since boot\n", st.wYear, st.wMonth, st.wDay, st.wHour,
            st.wMinute, st.wSecond, GetTickCount64() / 1000.0);
    fprintf(f, "guest -> host offset %+lld\n", (long long)g_xbox_mem_offset);
    fprintf(f, "Harry's updates %u (last player %08X)%s\n", t->frame, t->player, t->noclip_on ? ", noclip" : "");
    uint32_t pl = MEM32(kPlayer);
    fprintf(f, "player entity [0x3565B0] %08X", pl);
    if (pl) {
        uint32_t obj = MEM32(pl + 0x28);
        fprintf(f, " name '%.15s' object %08X controller %08X", (const char *)XBOX_PTR(MEM32(pl + 0x0C)), obj,
                MEM32(pl + 0xDC));
        if (MEM32(pl + 0xDC)) fprintf(f, " state 0x%X", MEM32(MEM32(pl + 0xDC) + 0x2564));
        if (obj) {
            uint32_t cur = current_matrix(obj);
            fprintf(f, " position %.2f %.2f %.2f", MEMF(cur + 48), MEMF(cur + 52), MEMF(cur + 56));
        }
    }
    fprintf(f, "\nlevel word [0x329E6E] %d\n", (int16_t)MEM16(kLevel));
    fprintf(f, "health %.1f / %.1f, beans %d / %d, cards %u (trainer gave %u)\n", MEMF(kHealth), MEMF(kHealthMax),
            (int16_t)MEM16(kBeans), (int16_t)MEM16(kBeansMax), t->cards, t->cards_given);
    fprintf(f, "spell buttons %u %u %u\ninventory slots", MEM8(kSlots), MEM8(kSlots + 1), MEM8(kSlots + 2));
    for (int i = 0; i < kInventorySlots; i++) fprintf(f, " %d", (int16_t)MEM16(kInventory + 2 * i));
    XBOX_GAMEPAD g = hpps_last_pad;
    fprintf(f, "\npad buttons %04X analog", g.wButtons);
    for (int i = 0; i < 8; i++) fprintf(f, " %u", g.bAnalogButtons[i]);
    fprintf(f, " sticks %d %d %d %d\n", g.sThumbLX, g.sThumbLY, g.sThumbRX, g.sThumbRY);
    fprintf(f, "trainer: noclip %u god %u insta-kill %u undo kept %d, level now %u (%d watched)\n", t->noclip, t->god,
            t->instakill, g_undo.kept, MEM32(kLevelNow), g_nwatch);
}

static void write_state(const char *path, HppsTrainerShm *t)
{
    FILE *f = fopen(path, "w");
    if (!f) return;
    write_state_to(f, t);
    fclose(f);
}

void hpps_MarkState(int mark)
{
    HppsTrainerShm *t = shm();
    fprintf(stderr, "[MARK] %d state:\n", mark);
    if (t) write_state_to(stderr, t);
    else fprintf(stderr, "  (no trainer state: shared memory unavailable)\n");
    fprintf(stderr, "[MARK] %d state end\n", mark);
    fflush(stderr);
}

static DWORD WINAPI report_thread(LPVOID arg)
{
    HppsTrainerShm *t = (HppsTrainerShm *)arg;
    for (;; Sleep(100)) {
        uint32_t seq = t->report_seq;
        if (seq == t->report_done) continue;
        char dir[260], path[300];
        memcpy(dir, (const char *)t->report_dir, sizeof dir);
        dir[sizeof dir - 1] = 0;
        hpps_RequestCapture();
        snprintf(path, sizeof path, "%s/stacks.txt", dir);
        hpps_StackDumpTo(path);
        snprintf(path, sizeof path, "%s/game_state.txt", dir);
        write_state(path, t);
        fprintf(stderr, "[TRAINER] debug report written to %s\n", dir);
        t->report_done = seq;
    }
    return 0;
}

void hpps_TrainerInit(void)
{
    HppsTrainerShm *t = shm();
    if (!t) return;
    fprintf(stderr, "[TRAINER] shared block %s ready\n", HPPS_TRAINER_NAME);
    CloseHandle(CreateThread(NULL, 0, report_thread, t, 0, NULL));
}

extern void sub_0004F6B0_gen(void);
extern int hpps_BeanNames(void);
void sub_0004F6B0(void)
{
    if (MEM32(g_esp) == 0x00041E8Bu && !hpps_BeanNames()) {
        g_esp += 4;
        return;
    }
    sub_0004F6B0_gen();
}

extern int hpps_FullHealPotion(void);
extern void sub_001521B0_gen(void);
void sub_001521B0(void)
{
    if (MEM32(g_esp) == 0x0008FD49u && hpps_FullHealPotion() && MEMF(g_esp + 4) > 0.0f) {
        float bolts = MEMF(kHealthMax) / kHealthBar;
        if (bolts > MEMF(g_esp + 4)) {
            fprintf(stderr, "[POTION] Wiggenweld: health %.0f of %.0f, healed by %.0f bolts instead of %.1f\n",
                    MEMF(kHealth), MEMF(kHealthMax), bolts, MEMF(g_esp + 4));
            MEMF(g_esp + 4) = bolts;
        }
    }
    sub_001521B0_gen();
}

extern int hpps_HealthBarEmpty(void);
extern void sub_001522F0_gen(void);
void sub_001522F0(void)
{
    float h = MEMF(kHealth);
    int i = (int)h;
    if (!hpps_HealthBarEmpty() || h <= 0.0f || i % kHealthBar || h == (float)i) {
        sub_001522F0_gen();
        return;
    }
    MEMF(kHealth) = (float)i;
    sub_001522F0_gen();
    if (MEMF(kHealth) == (float)i) MEMF(kHealth) = h;
    static int told;
    if (!told++)
        fprintf(stderr, "[HEALTH] health %.6f drawn as %d (a bolt run down to a hair over empty was drawn full)\n",
                h, i);
}

extern int hpps_JumpButton(void);
static uint32_t hpps_JumpHeld(void)
{
    return hpps_last_pad.bAnalogButtons[0] > 30;
}

extern int hpps_WalkCap(void);
static uint32_t walk_cap(uint32_t ctrl, float *keep_x, float *keep_y, uint32_t *ax, uint32_t *ay)
{
    uint32_t tab = MEM32(0x356520), base;
    if (tab < 0x80000000u || tab >= 0x84000000u) return 0;
    base = MEM32(tab + 0x10);
    if (base < 0x80000000u || base >= 0x84000000u) return 0;
    uint32_t ix = MEM32(0x356C94), iy = MEM32(0x356C28);
    if (ix >= 256 || iy >= 256) return 0;
    *ax = base + 24u * ix;
    *ay = base + 24u * iy;
    float walk = MEMF(ctrl + 0x550C), run = MEMF(ctrl + 0x5510);
    if (!(run > 0.05f && run < 1.0f)) return 0;
    float x = MEMF(*ax), y = MEMF(*ay), len = sqrtf(x * x + y * y);
    float cap = run - 0.02f;
    if (cap < walk + 0.01f) cap = (walk + run) * 0.5f;
    if (len <= cap) return 0;
    *keep_x = x, *keep_y = y;
    MEMF(*ax) = x * cap / len;
    MEMF(*ay) = y * cap / len;
    static unsigned lines;
    if (lines++ < 20)
        fprintf(stderr, "[WALK] push %.3f held to %.3f (Harry's walk start %.3f, run start %.3f)\n", len, cap, walk,
                run);
    return 1;
}

extern void sub_000854A0_gen(void);
void sub_000854A0(void)
{
    static int on = -1;
    static unsigned lines;
    if (on < 0) {
        const char *e = getenv("RECOMP_JUMP_TRACE");
        on = !(e && e[0] == '0');
    }
    uint32_t ent = MEM32(kPlayer), ctrl = ent >= 0x80000000u && ent < 0x84000000u ? MEM32(ent + 0xDC) : 0;
    int watch = on && ctrl >= 0x80000000u && ctrl < 0x84000000u;
    uint32_t before = watch ? MEM32(ctrl + 0x2564) : 0, ret = MEM32(g_esp), ebp = g_ebp, self = g_ecx;
    int gate = hpps_JumpButton() && !hpps_JumpHeld();
    uint8_t allowed = MEM8(0x33E139);
    if (gate) MEM8(0x33E139) = 0;
    float keep_x = 0, keep_y = 0;
    uint32_t ax = 0, ay = 0, wctrl = MEM32(g_esp + 8);
    int capped = hpps_WalkCap() && wctrl >= 0x80000000u && wctrl < 0x84000000u &&
                 walk_cap(wctrl, &keep_x, &keep_y, &ax, &ay);
    sub_000854A0_gen();
    if (capped) MEMF(ax) = keep_x, MEMF(ay) = keep_y;
    if (gate) MEM8(0x33E139) = allowed;
    if (!watch || lines > 2000) return;
    uint32_t after = MEM32(ctrl + 0x2564);
    if (after == before) return;
    lines++;
    fprintf(stderr, "[JUMP] 854A0 (this %08X, from %08X) set Harry's state 0x%X -> 0x%X; frames:", self, ret, before,
            after);
    for (int k = 0; k < 8 && ebp >= 0x00010000u && ebp < 0x04000000u; k++) {
        fprintf(stderr, " %08X", MEM32(ebp + 4));
        ebp = MEM32(ebp);
    }
    fprintf(stderr, "\n");
}

enum { kBuried = 100000 };
extern int hpps_EmptyChests(void);
static const char *guest_name(uint32_t p)
{
    return guest_ptr(p) ? (const char *)XBOX_PTR(p) : "?";
}

enum { kBuriedMax = 512 };
static uint32_t g_buried[kBuriedMax];
static int buried_find(uint32_t e)
{
    for (int i = 0; i < kBuriedMax; i++)
        if (g_buried[i] == e) return i;
    return -1;
}
static void buried_restore(uint32_t e, const char *why)
{
    const int i = buried_find(e);
    if (i < 0) return;
    g_buried[i] = 0;
    if (MEMF(e + 0xEC) < -kBuried / 2) MEMF(e + 0xEC) += kBuried;
    static int lines;
    if (lines++ < 60)
        fprintf(stderr, "[CHEST] %9.2f s pickup %08X '%.32s' is on (%s): back in place\n", GetTickCount64() / 1000.0, e,
                guest_name(MEM32(e + 0x0C)), why);
}
extern void sub_00025C70_gen(void);
void sub_00025C70(void)
{
    const uint32_t e = ARG(0);
    if (e && guest_ptr(e)) buried_restore(e, "switched on");
    sub_00025C70_gen();
}

extern void sub_00079C60_gen(void);
void sub_00079C60(void)
{
    uint32_t e = ARG(0);
    const char *pn = guest_ptr(e) ? guest_name(MEM32(e + 0x0C)) : "";
    const int chest_pasty = MEM32(kLevelNow) == 17 && (!_stricmp(pn, "PumpkinPasty1") || !_stricmp(pn, "PumpkinPasty2"));
    if (hpps_EmptyChests() && guest_ptr(e) && (chest_pasty || buried_find(e) >= 0)) {
        const int off = !(MEM8(e + 0x12) & 0x02), buried = MEMF(e + 0xEC) < -kBuried / 2;
        if (off && !buried && buried_find(0) >= 0) {
            g_buried[buried_find(0)] = e;
            static int lines;
            if (lines++ < 40)
                fprintf(stderr, "[CHEST] %9.2f s pickup %08X '%.32s' bobs while off (flags 0x%02X): hidden until it is on\n",
                        GetTickCount64() / 1000.0, e, guest_name(MEM32(e + 0x0C)), MEM8(e + 0x12));
            MEMF(e + 0xEC) -= kBuried;
        } else if (!off && buried) {
            buried_restore(e, "seen on");
        }
    }
    sub_00079C60_gen();
}

extern void sub_0007ED20_gen(void);
extern void sub_000812F0_gen(void);
static void step_check_log(const char *what, uint32_t ret, uint32_t want)
{
    static int n;
    static uint32_t last_ok[2] = {2, 2};
    if (ret != want || MEM32(kLevelNow) != 6 || n > 400) return;
    const uint32_t ok = g_eax & 0xFFu ? 1u : 0u, k = want == 0x00092CC0u ? 0u : 1u;
    if (ok == last_ok[k] && ok) return;
    last_ok[k] = ok;
    const uint32_t ent = MEM32(0x3565B0u), obj = ent ? MEM32(ent + 0x28) : 0;
    const uint32_t m = obj ? current_matrix(obj) : 0;
    n++;
    fprintf(stderr, "[STEP] %s: %s at %.1f %.1f %.1f\n", what, ok ? "yes" : "NO (no step)", m ? MEMF(m + 0x30) : 0.0f,
            m ? MEMF(m + 0x34) : 0.0f, m ? MEMF(m + 0x38) : 0.0f);
}
extern int hpps_BroomLandHigher(void);
enum { kBroomExtra = 200 };
static int broom_ray(uint32_t ret)
{
    return ret == 0x0006AC93u || ret == 0x0006ACEEu || ret == 0x0006AD45u || ret == 0x0006AD91u;
}
static int vec_ok(uint32_t p) { return (p >= 0x00011000u && p < 0x04000000u) || guest_ptr(p); }
void sub_0007ED20(void)
{
    const uint32_t ret = MEM32(g_esp);
    const uint32_t m = ARG(0), half = ARG(1);
    const int broom = broom_ray(ret) && vec_ok(m) && vec_ok(half);
    float c0 = 0, h0 = 0;
    const int extend = broom && hpps_BroomLandHigher();
    if (broom) c0 = MEMF(m + 0x34), h0 = MEMF(half + 4);
    if (extend) {
        MEMF(m + 0x34) = c0 - kBroomExtra * 0.5f;
        MEMF(half + 4) = h0 + kBroomExtra * 0.5f;
    }
    sub_0007ED20_gen();
    if (extend) MEMF(m + 0x34) = c0, MEMF(half + 4) = h0;
    if (broom) {
        static ULONGLONG next;
        static int group;
        const ULONGLONG now = GetTickCount64();
        if (ret == 0x0006AC93u) {
            group = now >= next;
            if (group) next = now + 500;
        }
        if (group) {
            const uint32_t h = MEM32(0x3565B0u), node = guest_ptr(h) ? MEM32(h + 0x28) : 0;
            const uint32_t hm = node ? current_matrix(node) : 0;
            fprintf(stderr, "[BROOM] land ray %05X: y %.0f to %.0f%s (harry y %.0f) -> %s\n", ret, c0 + h0,
                    extend ? c0 - h0 - kBroomExtra : c0 - h0, extend ? " (extended)" : "",
                    hm ? MEMF(hm + 0x34) : 0.0f, g_eax & 0xFFu ? "hit" : "no hit");
            if (ret == 0x0006AD91u) group = 0;
        }
    }
    step_check_log("check 1 (sub_0007ED20)", ret, 0x00092CC0u);
}
void sub_000812F0(void)
{
    const uint32_t ret = MEM32(g_esp);
    sub_000812F0_gen();
    step_check_log("check 2 (sub_000812F0)", ret, 0x00092CE4u);
    if (ret != 0x00092CE4u || MEM32(kLevelNow) != 6) return;
    static float at_x, at_z;
    static ULONGLONG since;
    const uint32_t ent = MEM32(0x3565B0u), obj = ent ? MEM32(ent + 0x28) : 0;
    const uint32_t m = obj ? current_matrix(obj) : 0;
    if (!m) return;
    const float x = MEMF(m + 0x30), z = MEMF(m + 0x38);
    const ULONGLONG now = GetTickCount64();
    if (g_eax & 0xFFu) { since = 0; return; }
    if (!since || fabsf(x - at_x) > 2.0f || fabsf(z - at_z) > 2.0f) { since = now, at_x = x, at_z = z; return; }
    if (now - since < 3000) return;
    g_eax = (g_eax & ~0xFFu) | 1u;
    since = 0;
    fprintf(stderr, "[STEP] the ledge step refused for 3 s at %.1f %.1f (the wand boxes' column): taken\n", x, z);
}

extern void sub_00071490_gen(void);
void sub_00071490(void)
{
    const uint32_t h = ARG(0);
    const uint32_t c = guest_ptr(h) ? MEM32(h + 0xDC) : 0;
    if (!guest_ptr(c)) {
        sub_00071490_gen();
        return;
    }
    static uint32_t last_bits = 0xFFFFFFFFu;
    static ULONGLONG next;
    const int flying = (MEM32(c + 0x53B8) & 0x20) != 0;
    sub_00071490_gen();
    const uint32_t node = MEM32(h + 0x28);
    float x = 0, y = 0, z = 0;
    if (guest_ptr(node) && MEM32(node + 0x2C) <= 64) {
        const uint32_t m = node + (MEM32(node + 0x2C) + 1) * 64u;
        x = MEMF(m + 0x30), y = MEMF(m + 0x34), z = MEMF(m + 0x38);
    }
    const uint32_t bits = MEM32(c + 0x5448) & 0x18;
    const float speed = MEMF(c + 0x53BC);
    const ULONGLONG now = GetTickCount64();
    const int landed = flying && !(MEM32(c + 0x53B8) & 0x20);
    if (bits != last_bits || landed || (flying && now >= next)) {
        fprintf(stderr, "[BROOM] %9.2f s %s: near-ground bit 8 %s, land prompt 0x10 %s, speed %.2f (lands under 0.10) | "
                "harry %.0f %.0f %.0f level %u\n", now / 1000.0,
                landed ? "LANDED" : bits != last_bits ? "change" : "flying", bits & 8 ? "ON" : "off",
                bits & 0x10 ? "ON" : "off", speed, x, y, z, MEM32(0x356CC4));
        last_bits = bits, next = now + 500;
    }
}
