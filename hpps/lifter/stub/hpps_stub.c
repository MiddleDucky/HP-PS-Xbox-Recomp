#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "../../port/src/launcher/gamefiles.h"

#ifdef _WIN32
#include <windows.h>
#define EXE_SUFFIX ".exe"
#else
#include <unistd.h>
#define EXE_SUFFIX ""
#endif

static void exe_dir(char *out, size_t n) {
    out[0] = 0;
#ifdef _WIN32
    DWORD k = GetModuleFileNameA(NULL, out, (DWORD)n);
    if (!k || k >= n) { out[0] = 0; return; }
    char *s = strrchr(out, '\\');
#else
    ssize_t k = readlink("/proc/self/exe", out, n - 1);
    if (k <= 0) { out[0] = 0; return; }
    out[k] = 0;
    char *s = strrchr(out, '/');
#endif
    if (s) s[1] = 0;
    else out[0] = 0;
}

static int has_xbe(const char *dir) {
    char p[4096];
    snprintf(p, sizeof p, "%s/default.xbe", dir);
    FILE *f = fopen(p, "rb");
    if (f) fclose(f);
    return f != NULL;
}

static void xbe_dir(int argc, char **argv, const char *exe, char *out, size_t n) {
    if (argc > 1) {
        snprintf(out, n, "%s", argv[1]);
        char *s = strrchr(out, '/');
#ifdef _WIN32
        char *b = strrchr(out, '\\');
        if (b > s) s = b;
#endif
        if (s) *s = 0;
        else snprintf(out, n, ".");
        return;
    }
    if (has_xbe(".")) { snprintf(out, n, "."); return; }
    if (has_xbe("game")) { snprintf(out, n, "game"); return; }
    snprintf(out, n, "%s.", exe);
    if (has_xbe(out)) return;
    snprintf(out, n, "%sgame", exe);
}

int main(int argc, char **argv) {
    char exe[4096], dir[4096], prog[4200];
    exe_dir(exe, sizeof exe);
    xbe_dir(argc, argv, exe, dir, sizeof dir);
    wchar_t wdir[4096];
    if (mbstowcs(wdir, dir, sizeof wdir / sizeof *wdir) == (size_t)-1) wdir[0] = 0;
    const int ntsc = gamefiles_DetectEdition(wdir) == GAME_EDITION_NTSC;
    const char *name = ntsc ? "hpps_ntsc" EXE_SUFFIX : "hpps_pal" EXE_SUFFIX;
    snprintf(prog, sizeof prog, "%s%s", exe, name);
#ifdef _WIN32
    const wchar_t *cmd = GetCommandLineW(), *rest = cmd;
    if (*rest == L'"') { rest++; while (*rest && *rest != L'"') rest++; if (*rest) rest++; }
    else while (*rest && *rest != L' ' && *rest != L'\t') rest++;
    wchar_t wprog[4200], line[8192];
    MultiByteToWideChar(CP_UTF8, 0, prog, -1, wprog, 4200);
    swprintf(line, 8192, L"\"%ls\"%ls", wprog, rest);
    STARTUPINFOW si = {sizeof si};
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(wprog, line, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        wchar_t msg[4600];
        swprintf(msg, 4600, L"%ls could not be started (error %lu).\n\nIt is the game for the %ls edition in the 'game' "
                 L"folder, and belongs beside hpps.exe.", wprog, GetLastError(), ntsc ? L"NTSC-US" : L"PAL");
        MessageBoxW(NULL, msg, L"Harry Potter", MB_ICONERROR);
        return 1;
    }
    CloseHandle(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    return (int)code;
#else
    argv[0] = prog;
    execv(prog, argv);
    fprintf(stderr, "%s could not be started (%s): it is the game for the %s edition in %s, built beside hpps\n", prog,
            strerror(errno), ntsc ? "NTSC-US" : "PAL", dir);
    return 1;
#endif
}
