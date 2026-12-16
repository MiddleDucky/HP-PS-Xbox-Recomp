#pragma once
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include_next <windows.h>
#include <psapi.h>
#include <mmsystem.h>
#undef near
#undef far
#include <stdint.h>
#define GetClientRect front_GetClientRect
#define GetForegroundWindow front_GetForegroundWindow
#define ClipCursor front_ClipCursor
#define GetSystemMetrics front_GetSystemMetrics
#define RegisterRawInputDevices front_RegisterRawInputDevices
#define GetRawInputData front_GetRawInputData
#define MapWindowPoints front_MapWindowPoints
#define SetCursor front_SetCursor
#define GetAsyncKeyState front_GetAsyncKeyState
#define EnumDisplaySettingsA front_EnumDisplaySettingsA
#ifdef __cplusplus
extern "C" {
#endif
BOOL GetClientRect(HWND w, RECT *r);
HWND GetForegroundWindow(void);
BOOL ClipCursor(const RECT *r);
int GetSystemMetrics(int index);
BOOL RegisterRawInputDevices(const RAWINPUTDEVICE *d, UINT n, UINT size);
UINT GetRawInputData(HRAWINPUT h, UINT cmd, void *data, UINT *size, UINT header_size);
int MapWindowPoints(HWND from, HWND to, POINT *pts, UINT n);
void *SetCursor(void *cursor);
SHORT GetAsyncKeyState(int vk);
BOOL EnumDisplaySettingsA(const char *device, DWORD index, DEVMODEA *mode);
void xbe_sleep_ms(uint32_t ms);
#ifdef __cplusplus
}
#endif
#define Sleep(ms) xbe_sleep_ms(ms)
static inline BOOL lifter_no_protect(void *p, SIZE_T n, DWORD prot, DWORD *old) {
    (void)p, (void)n, (void)prot;
    if (old) *old = 0;
    return 0;
}
#define VirtualProtect lifter_no_protect
#else
#include <stddef.h>
#include <stdint.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

typedef uint32_t DWORD;
typedef int BOOL;
typedef int32_t LONG;
typedef unsigned int UINT;
typedef unsigned short USHORT;
typedef uint64_t ULONGLONG;
typedef void *HANDLE;
typedef void *HWND;
typedef void *HMODULE;
typedef void *HRAWINPUT;
typedef union { struct { uint32_t LowPart; int32_t HighPart; }; int64_t QuadPart; } LARGE_INTEGER;
typedef struct { LONG left, top, right, bottom; } RECT;
typedef struct { LONG x, y; } POINT;
#ifndef FALSE
#define FALSE 0
#define TRUE 1
#endif
#define MAX_PATH 260

#define WM_ACTIVATE 0x0006
#define WM_KILLFOCUS 0x0008
#define WM_INPUT 0x00FF
#define WM_KEYDOWN 0x0100
#define WM_KEYUP 0x0101
#define WM_SYSKEYDOWN 0x0104
#define WM_SYSKEYUP 0x0105
#define WM_LBUTTONDOWN 0x0201
#define WM_LBUTTONUP 0x0202
#define WM_RBUTTONDOWN 0x0204
#define WM_RBUTTONUP 0x0205
#define WM_MBUTTONDOWN 0x0207
#define WM_MBUTTONUP 0x0208
#define WM_MOUSEWHEEL 0x020A
#define WM_XBUTTONDOWN 0x020B
#define WM_XBUTTONUP 0x020C
#define WA_INACTIVE 0
#define XBUTTON1 1
#define XBUTTON2 2
#define WHEEL_DELTA 120
#define LOWORD(v) ((uint16_t)((uintptr_t)(v) & 0xFFFF))
#define HIWORD(v) ((uint16_t)(((uintptr_t)(v) >> 16) & 0xFFFF))
#define GET_WHEEL_DELTA_WPARAM(wp) ((short)HIWORD(wp))
#define WM_SETCURSOR 0x0020
#define HTCLIENT 1
#define WM_MOUSEMOVE 0x0200
#define WM_CHAR 0x0102
#define VK_BACK 0x08
#define VK_TAB 0x09
#define VK_RETURN 0x0D
#define VK_SHIFT 0x10
#define VK_CONTROL 0x11
#define VK_MENU 0x12
#define VK_ESCAPE 0x1B
#define VK_SPACE 0x20
#define VK_PRIOR 0x21
#define VK_NEXT 0x22
#define VK_END 0x23
#define VK_HOME 0x24
#define VK_LEFT 0x25
#define VK_UP 0x26
#define VK_RIGHT 0x27
#define VK_DOWN 0x28
#define VK_INSERT 0x2D
#define VK_DELETE 0x2E
#define VK_F1 0x70
#define VK_F4 0x73
#define VK_F2 0x71
#define VK_F3 0x72
#define VK_F5 0x74
#define VK_F6 0x75
#define VK_F7 0x76
#define VK_F8 0x77
#define VK_F9 0x78
#define VK_F10 0x79
#define VK_F11 0x7A
#define VK_F12 0x7B
#define SM_CXSCREEN 0
#define SM_CYSCREEN 1

typedef struct { DWORD dwLowDateTime, dwHighDateTime; } FILETIME;
typedef struct { DWORD cb, PageFaultCount; size_t PeakWorkingSetSize, WorkingSetSize, QuotaPeakPagedPoolUsage,
                 QuotaPagedPoolUsage, QuotaPeakNonPagedPoolUsage, QuotaNonPagedPoolUsage, PagefileUsage,
                 PeakPagefileUsage; } PROCESS_MEMORY_COUNTERS;
typedef void *HANDLE_PROCESS;
#define ALL_PROCESSOR_GROUPS 0xFFFF

typedef struct { USHORT dmSize; DWORD dmPelsWidth, dmPelsHeight, dmDisplayFrequency, dmBitsPerPel; } DEVMODEA;

#define RID_INPUT 0x10000003
#define RIM_TYPEMOUSE 0
#define MOUSE_MOVE_ABSOLUTE 1
typedef struct { USHORT usUsagePage, usUsage; DWORD dwFlags; HWND hwndTarget; } RAWINPUTDEVICE;
typedef struct { DWORD dwType, dwSize; void *hDevice; uintptr_t wParam; } RAWINPUTHEADER;
typedef struct { USHORT usFlags; union { uint32_t ulButtons; struct { USHORT usButtonFlags, usButtonData; }; };
                 uint32_t ulRawButtons; LONG lLastX, lLastY; uint32_t ulExtraInformation; } RAWMOUSE;
typedef struct { RAWINPUTHEADER header; union { RAWMOUSE mouse; } data; } RAWINPUT;

#ifdef __cplusplus
extern "C" {
#endif
BOOL GetClientRect(HWND w, RECT *r);
HWND GetForegroundWindow(void);
BOOL ClipCursor(const RECT *r);
int GetSystemMetrics(int index);
BOOL RegisterRawInputDevices(const RAWINPUTDEVICE *d, UINT n, UINT size);
UINT GetRawInputData(HRAWINPUT h, UINT cmd, void *data, UINT *size, UINT header_size);
int MapWindowPoints(HWND from, HWND to, POINT *pts, UINT n);
void *SetCursor(void *cursor);
short GetAsyncKeyState(int vk);
BOOL EnumDisplaySettingsA(const char *device, DWORD index, DEVMODEA *mode);
HANDLE_PROCESS GetCurrentProcess(void);
BOOL GetProcessTimes(HANDLE_PROCESS p, FILETIME *creation, FILETIME *exit, FILETIME *kernel, FILETIME *user);
DWORD GetActiveProcessorCount(unsigned short group);
BOOL K32GetProcessMemoryInfo(HANDLE_PROCESS p, PROCESS_MEMORY_COUNTERS *c, DWORD size);
#ifdef __cplusplus
}
#endif

#define _stricmp strcasecmp
#define _strnicmp strncasecmp

static inline BOOL QueryPerformanceFrequency(LARGE_INTEGER *f) { f->QuadPart = 1000000000; return 1; }
static inline BOOL QueryPerformanceCounter(LARGE_INTEGER *c) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    c->QuadPart = (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
    return 1;
}
static inline uint64_t GetTickCount64(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static inline DWORD GetTickCount(void) { return (DWORD)GetTickCount64(); }
#ifdef __cplusplus
extern "C" void xbe_sleep_ms(uint32_t ms);
#else
void xbe_sleep_ms(uint32_t ms);
#endif
static inline void Sleep(DWORD ms) { xbe_sleep_ms(ms); }
#include <sys/stat.h>
static inline BOOL CreateDirectoryA(const char *path, void *sa) { (void)sa; return mkdir(path, 0755) == 0; }
typedef struct { uint16_t wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME;
static inline void GetLocalTime(SYSTEMTIME *t) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm lt;
    localtime_r(&ts.tv_sec, &lt);
    t->wYear = (uint16_t)(lt.tm_year + 1900), t->wMonth = (uint16_t)(lt.tm_mon + 1), t->wDayOfWeek = (uint16_t)lt.tm_wday;
    t->wDay = (uint16_t)lt.tm_mday, t->wHour = (uint16_t)lt.tm_hour, t->wMinute = (uint16_t)lt.tm_min;
    t->wSecond = (uint16_t)lt.tm_sec, t->wMilliseconds = (uint16_t)(ts.tv_nsec / 1000000);
}
#include <stdlib.h>
static inline int _putenv_s(const char *name, const char *value) { return setenv(name, value, 1); }
static inline HMODULE GetModuleHandleW(const void *name) { (void)name; return 0; }

#include "win32_compat.h"

typedef size_t SIZE_T;
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define PAGE_READWRITE 0x04
#define FILE_MAP_ALL_ACCESS 0xF001F
#include <fcntl.h>
#include <signal.h>
#include <sys/mman.h>
static inline DWORD GetCurrentProcessId(void) { return (DWORD)getpid(); }
static inline BOOL TerminateProcess(HANDLE_PROCESS p, UINT code) { (void)p; _exit((int)code); }
static inline HANDLE CreateFileMappingA(HANDLE file, void *sa, DWORD prot, DWORD hi, DWORD lo, const char *name) {
    (void)file, (void)sa, (void)prot, (void)hi;
    char n[256] = "/";
    size_t i = 1;
    for (; name && *name && i < sizeof n - 1; name++) n[i++] = (*name == '/' || *name == '\\') ? '_' : *name;
    n[i] = 0;
    int fd = shm_open(n, O_RDWR | O_CREAT, 0600);
    if (fd < 0) return NULL;
    if (ftruncate(fd, (off_t)lo)) { close(fd); return NULL; }
    return (HANDLE)(intptr_t)(fd + 1);
}
static inline void *MapViewOfFile(HANDLE m, DWORD access, DWORD hi, DWORD lo, size_t size) {
    (void)access, (void)hi, (void)lo;
    void *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, (int)(intptr_t)m - 1, 0);
    return p == MAP_FAILED ? NULL : p;
}
#endif
