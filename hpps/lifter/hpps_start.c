#define _GNU_SOURCE 1
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <time.h>
#include "xbe_rt.h"
#include "single_instance.h"

extern void hpps_SettingsInit(void);
extern void hpps_TrainerInit(void);
extern int app_SkipMuted(void);
extern int app_SkipFast(void);
extern void xapu_set_mute(int (*muted)(void));
extern void xapu_set_mute_stale(int on);
extern void xapu_set_fast_forward(int (*active)(void));

#ifdef _WIN32
#include <windows.h>
#define setenv(k, v, o) _putenv_s(k, v)
#endif
static void load_debug_env(void) {
    char path[4096];
#ifdef _WIN32
    DWORD n = GetModuleFileNameA(NULL, path, sizeof path - 16);
    if (!n || n >= sizeof path - 16) return;
    path[n] = 0;
    char *slash = strrchr(path, '\\');
#else
    ssize_t n = readlink("/proc/self/exe", path, sizeof path - 16);
    if (n <= 0) return;
    path[n] = 0;
    char *slash = strrchr(path, '/');
#endif
    if (!slash) return;
    strcpy(slash + 1, "debug.env");
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n#")] = 0;
        char *eq = strchr(line, '=');
        if (!eq || eq == line || line[0] == ' ') continue;
        *eq = 0;
        if (getenv(line)) continue;
        setenv(line, eq + 1, 0);
        fprintf(stderr, "[DEBUG] %s=%s (debug.env)\n", line, eq + 1);
    }
    fclose(f);
}

#ifdef __linux__
#include <linux/hw_breakpoint.h>
#include <linux/perf_event.h>
#include <signal.h>
#include <sys/syscall.h>
#include <ucontext.h>

void game_start(void);
static uint32_t g_watch_va;
static volatile int g_watch_hits;

static void watch_trap(int sig, siginfo_t *si, void *uc_)
{
    (void)sig;
    if (si->si_code != 6  ) return;
    if (__atomic_fetch_add(&g_watch_hits, 1, __ATOMIC_RELAXED) >= 64) return;
    const ucontext_t *uc = (const ucontext_t *)uc_;
    const uintptr_t rip = (uintptr_t)uc->uc_mcontext.gregs[REG_RIP];
    const uint32_t va = g_watch_va;
    char line[300];
    const int n = snprintf(line, sizeof line,
                           "[WATCH] write in %08X..%08X: now %08X %08X %08X %08X %08X %08X %08X %08X, host thread %ld, rip game_start%+lld (rip %p)\n",
                           va, va + 31, rd32(va), rd32(va + 4), rd32(va + 8), rd32(va + 12), rd32(va + 16), rd32(va + 20),
                           rd32(va + 24), rd32(va + 28), (long)syscall(SYS_gettid),
                           (long long)(rip - (uintptr_t)&game_start), (void *)rip);
    if (n > 0) (void)!write(2, line, (size_t)n);
}

static void watch_arm(void)
{
    const char *e = getenv("RECOMP_WATCH");
    if (!e || !*e) return;
    g_watch_va = (uint32_t)strtoul(e, NULL, 16) & ~7u;
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = watch_trap;
    sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigaction(SIGTRAP, &sa, NULL);
    for (int i = 0; i < 4; i++) {
        struct perf_event_attr a;
        memset(&a, 0, sizeof a);
        a.type = PERF_TYPE_BREAKPOINT;
        a.size = sizeof a;
        a.bp_type = HW_BREAKPOINT_W;
        a.bp_addr = (uint64_t)(uintptr_t)(xbe_membase + g_watch_va + 8u * i);
        a.bp_len = HW_BREAKPOINT_LEN_8;
        a.sample_period = 1;
        a.exclude_kernel = 1, a.exclude_hv = 1;
        a.inherit = 1, a.remove_on_exec = 1, a.sigtrap = 1;
        const long fd = syscall(SYS_perf_event_open, &a, 0, -1, -1, 0);
        fprintf(stderr, "[WATCH] %08X..%08X: %s\n", g_watch_va + 8u * i, g_watch_va + 8u * i + 7,
                fd >= 0 ? "armed (every guest thread)" : strerror(errno));
    }
}
#else
static void watch_arm(void) {
    if (getenv("RECOMP_WATCH")) fprintf(stderr, "[WATCH] RECOMP_WATCH: Linux only (perf events)\n");
}
#endif

#include <cpuid.h>
#include "hpps_version.h"
#ifdef _WIN32
typedef LONG(WINAPI *RtlGetVersionFn)(OSVERSIONINFOW *);
#else
#include <sys/utsname.h>
#endif

static void cpu_name(char *out, size_t n) {
    unsigned r[12] = {0}, top = __get_cpuid_max(0x80000000u, NULL);
    snprintf(out, n, "unknown");
    if (top < 0x80000004u) return;
    for (unsigned i = 0; i < 3; i++) __get_cpuid(0x80000002u + i, &r[4 * i], &r[4 * i + 1], &r[4 * i + 2], &r[4 * i + 3]);
    char b[49];
    memcpy(b, r, 48);
    b[48] = 0;
    char *s = b, *e = b + strlen(b);
    while (*s == ' ') s++;
    while (e > s && e[-1] == ' ') *--e = 0;
    snprintf(out, n, "%s", s);
}

static void system_lines(void) {
    fprintf(stderr, "[SYSTEM] HPPS %s (commit %s, built %s), %s edition, lifter build\n", HPPS_VERSION, HPPS_COMMIT,
            HPPS_BUILT,
#ifdef HPPS_NTSC
            "NTSC-US (Sorcerer's Stone)"
#else
            "PAL (Philosopher's Stone)"
#endif
    );
    char cpu[64];
    cpu_name(cpu, sizeof cpu);
#ifdef _WIN32
    char os[160] = "Windows";
    RtlGetVersionFn get = (RtlGetVersionFn)(void *)GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlGetVersion");
    OSVERSIONINFOW v = {sizeof v};
    if (get && get(&v) == 0)
        snprintf(os, sizeof os, "Windows %lu.%lu build %lu", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);
    const char *(*wine)(void) = (const char *(*)(void))(void *)GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version");
    if (wine) snprintf(os + strlen(os), sizeof os - strlen(os), " (Wine %s)", wine());
    MEMORYSTATUSEX m = {sizeof m};
    GlobalMemoryStatusEx(&m);
    const double ram = (double)m.ullTotalPhys;
    const unsigned cpus = (unsigned)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
#else
    char os[200] = "Linux";
    struct utsname u;
    if (uname(&u) == 0) snprintf(os, sizeof os, "%s %s %s", u.sysname, u.release, u.machine);
    FILE *f = fopen("/etc/os-release", "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof line, f))
            if (!strncmp(line, "PRETTY_NAME=", 12)) {
                char *v = line + 12;
                v[strcspn(v, "\r\n")] = 0;
                if (*v == '"') {
                    v++;
                    size_t k = strlen(v);
                    if (k && v[k - 1] == '"') v[k - 1] = 0;
                }
                snprintf(os + strlen(os), sizeof os - strlen(os), ", %s", v);
                break;
            }
        fclose(f);
    }
    const double ram = (double)sysconf(_SC_PHYS_PAGES) * (double)sysconf(_SC_PAGESIZE);
    const unsigned cpus = (unsigned)sysconf(_SC_NPROCESSORS_ONLN);
#endif
    fprintf(stderr, "[SYSTEM] OS: %s\n", os);
    fprintf(stderr, "[SYSTEM] CPU: %s, %u logical CPUs\n", cpu, cpus);
    fprintf(stderr, "[SYSTEM] RAM: %.1f GB\n", ram / (1024.0 * 1024.0 * 1024.0));
}

void game_settings(void) {
    {
        const char *files = getenv("HPPS_FILES_LOG");
        if (files && *files) fputs(files, stderr);
    }
    system_lines();
    struct timespec t0, t1, t2;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    if (!hpps_ClaimSingleInstance()) {
        hpps_ReportAlreadyRunning();
        exit(0);
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    load_debug_env();
    hpps_SettingsInit();
    clock_gettime(CLOCK_MONOTONIC, &t2);
#define MS(a, b) (((b).tv_sec - (a).tv_sec) * 1e3 + ((b).tv_nsec - (a).tv_nsec) / 1e6)
    fprintf(stderr, "[START] one copy claimed in %.0f ms, debug.env and the settings in %.0f ms\n", MS(t0, t1), MS(t1, t2));
#undef MS
}

extern void hpps_SoundWatchStart(void);
void game_start(void) {
    uint32_t rate = rd32(0x0021BB68u);
    const char *e = getenv("RECOMP_TIMER_FIX");
    if (rate == 250 && !(e && *e == '0')) {
        wr32(0x0021BB68u, 3000);
        fprintf(stderr, "[BOOT] game timer 250 -> 3000 ticks/s\n");
    }
    xapu_set_fast_forward(app_SkipFast);
    xapu_set_mute(app_SkipMuted);
    hpps_TrainerInit();
    hpps_SoundWatchStart();
    watch_arm();
}
