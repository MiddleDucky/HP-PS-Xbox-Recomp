#ifndef HPPS_SINGLE_INSTANCE_H
#define HPPS_SINGLE_INSTANCE_H

#include <wchar.h>

#include "edition.h"

#ifndef _WIN32
#include <fcntl.h>
#include <stdio.h>
#include <sys/file.h>
#include <unistd.h>
static inline int hpps_single_lock(int claim)
{
    static int fd = -1;
    int f;
    if (fd >= 0) return 1;
    f = open("hpps.lock", O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (f < 0) return 1;
    if (flock(f, LOCK_EX | LOCK_NB) != 0) { close(f); return 0; }
    if (claim) fd = f;
    else flock(f, LOCK_UN), close(f);
    return 1;
}
static inline void hpps_ReportAlreadyRunning(void)
{
    fprintf(stderr, HPPS_GAME_TITLE " is already running (hpps.lock is held).\n");
}
static inline int hpps_ClaimSingleInstance(void) { return hpps_single_lock(1); }
static inline int hpps_GameRunning(void) { return !hpps_single_lock(0); }
static inline int hpps_StartedByLauncher(void) { return 1; }
static inline void hpps_OfferLauncher(void) {}
#else
#include <windows.h>

#define HPPS_RUNNING_MUTEX L"Local\\hpps_game_running"
#define HPPS_GAME_WINDOW_CLASS "XboxRecompFramebuffer"

static inline void hpps_ReportAlreadyRunning(void)
{
    MessageBoxW(NULL, HPPS_GAME_TITLE_W L" is already running.",
                HPPS_GAME_TITLE_W, MB_OK | MB_ICONINFORMATION | MB_TOPMOST | MB_SETFOREGROUND);
    HWND w = FindWindowA(HPPS_GAME_WINDOW_CLASS, NULL);
    if (w) {
        if (IsIconic(w)) ShowWindow(w, SW_RESTORE);
        SetForegroundWindow(w);
    }
}

static inline int hpps_ClaimSingleInstance(void)
{
    HANDLE m = CreateMutexW(NULL, FALSE, HPPS_RUNNING_MUTEX);
    return !(m && GetLastError() == ERROR_ALREADY_EXISTS);
}

static inline int hpps_GameRunning(void)
{
    HANDLE m = OpenMutexW(SYNCHRONIZE, FALSE, HPPS_RUNNING_MUTEX);
    if (!m) return 0;
    CloseHandle(m);
    return 1;
}

#define HPPS_LAUNCHER_ENV L"HPPS_LAUNCHER"

static inline int hpps_StartedByLauncher(void)
{
    return GetEnvironmentVariableW(HPPS_LAUNCHER_ENV, NULL, 0) != 0;
}

static inline void hpps_OfferLauncher(void)
{
    const wchar_t *title = HPPS_GAME_TITLE_W;
    int r = MessageBoxW(NULL, L"Please start the game with hpps_launcher.exe.\n\nOpen the launcher now?", title,
                        MB_YESNO | MB_ICONINFORMATION | MB_TOPMOST | MB_SETFOREGROUND);
    if (r != IDYES) return;
    wchar_t dir[MAX_PATH], exe[MAX_PATH + 32];
    DWORD n = GetModuleFileNameW(NULL, dir, MAX_PATH);
    wchar_t *slash = n && n < MAX_PATH ? wcsrchr(dir, L'\\') : NULL;
    if (!slash) return;
    slash[1] = 0;
    lstrcpyW(exe, dir);
    lstrcatW(exe, L"hpps_launcher.exe");
    if (GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES && slash > dir) {
        wchar_t *up = slash - 1;
        while (up > dir && *up != L'\\') up--;
        if (*up == L'\\') {
            up[1] = 0;
            lstrcpyW(exe, dir);
            lstrcatW(exe, L"hpps_launcher.exe");
        }
    }
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    if (CreateProcessW(exe, NULL, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    } else {
        MessageBoxW(NULL, L"hpps_launcher.exe was not found.", title, MB_OK | MB_ICONWARNING | MB_TOPMOST);
    }
}

#endif

#endif
