#pragma once
#ifdef _WIN32
#include <windows.h>
#else

#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>

typedef int BOOL;
typedef uint16_t WORD;
typedef uint32_t DWORD;
typedef int32_t LONG;
typedef int64_t LONG64;
typedef uint64_t ULONGLONG;
typedef wchar_t WCHAR;
typedef void* HANDLE;
typedef union {
    ULONGLONG QuadPart;
} ULARGE_INTEGER;
#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif
#define WINAPI
#define MAX_PATH 4096
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
#define FILE_ATTRIBUTE_DIRECTORY 0x10u
#define FILE_ATTRIBUTE_NORMAL 0x80u
#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define FILE_SHARE_READ 1u
#define FILE_SHARE_DELETE 4u
#define CREATE_ALWAYS 2u
#define OPEN_EXISTING 3u
#define FILE_FLAG_SEQUENTIAL_SCAN 0x08000000u
#define MOVEFILE_REPLACE_EXISTING 1u
#define FORMAT_MESSAGE_IGNORE_INSERTS 0x200u
#define FORMAT_MESSAGE_FROM_SYSTEM 0x1000u
#define ERROR_ALREADY_EXISTS EEXIST
#define CP_ACP 0u
#define CP_UTF8 65001u
#define INFINITE 0xFFFFFFFFu
#define WAIT_OBJECT_0 0u
#define WAIT_TIMEOUT 258u

typedef struct {
    DWORD Internal, InternalHigh, Offset, OffsetHigh;
    HANDLE hEvent;
} OVERLAPPED;
typedef enum { GetFileExInfoStandard } GET_FILEEX_INFO_LEVELS;
typedef struct {
    DWORD dwFileAttributes;
    DWORD nFileSizeHigh, nFileSizeLow;
} WIN32_FILE_ATTRIBUTE_DATA;
typedef struct {
    DWORD dwFileAttributes;
    WCHAR cFileName[256];
} WIN32_FIND_DATAW;
typedef struct {
    WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds;
} SYSTEMTIME;
typedef DWORD (*LPTHREAD_START_ROUTINE)(void*);

static __thread int w32_error;
static inline DWORD GetLastError(void) { return (DWORD)w32_error; }
static inline BOOL w32_fail(void) {
    w32_error = errno;
    return FALSE;
}

static inline int MultiByteToWideChar(unsigned cp, DWORD flags, const char* s, int n, WCHAR* out, int cap) {
    (void)cp, (void)flags, (void)n;
    int k = 0;
    const unsigned char* p = (const unsigned char*)s;
    for (;;) {
        uint32_t c = *p++;
        if (c >= 0xC0) {
            int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
            c &= 0x3F >> more;
            while (more-- && (*p & 0xC0) == 0x80) c = c << 6 | (*p++ & 0x3F);
        }
        if (out) {
            if (k >= cap) return 0;
            out[k] = (WCHAR)c;
        }
        k++;
        if (!c) return k;
    }
}

static inline int WideCharToMultiByte(unsigned cp, DWORD flags, const WCHAR* w, int n, char* out, int cap,
                                      const char* def, BOOL* used) {
    (void)cp, (void)flags, (void)n, (void)def, (void)used;
    int k = 0;
    for (;; w++) {
        uint32_t c = (uint32_t)*w;
        unsigned char b[4];
        int len = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
        if (len == 1) b[0] = (unsigned char)c;
        else {
            for (int i = len - 1; i > 0; i--, c >>= 6) b[i] = (unsigned char)(0x80 | (c & 0x3F));
            b[0] = (unsigned char)((0xF00u >> len) | c);
        }
        if (out && k + len > cap) return 0;
        for (int i = 0; i < len; i++, k++)
            if (out) out[k] = (char)b[i];
        if (!*w) return k;
    }
}

static inline int swprintf_s(WCHAR* buf, size_t n, const WCHAR* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    int r = vswprintf(buf, n, fmt, a);
    va_end(a);
    return r;
}
static inline int wcscpy_s(WCHAR* d, size_t n, const WCHAR* s) {
    if (wcslen(s) >= n) return ERANGE;
    wcscpy(d, s);
    return 0;
}
static inline int wcscat_s(WCHAR* d, size_t n, const WCHAR* s) {
    if (wcslen(d) + wcslen(s) >= n) return ERANGE;
    wcscat(d, s);
    return 0;
}
#define _stricmp strcasecmp
#define _wcsicmp wcscasecmp

static inline DWORD FormatMessageW(DWORD flags, const void* src, DWORD err, DWORD lang, WCHAR* buf, DWORD n, void* a) {
    (void)flags, (void)src, (void)lang, (void)a;
    return (DWORD)(MultiByteToWideChar(CP_UTF8, 0, strerror((int)err), -1, buf, (int)n) ? wcslen(buf) : 0);
}

static inline void w32_path(const WCHAR* w, char* out) {
    char raw[MAX_PATH];
    if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, raw, MAX_PATH, NULL, NULL)) raw[0] = 0;
    for (char* c = raw; *c; c++)
        if (*c == '\\') *c = '/';
    size_t o = 0;
    out[0] = 0;
    for (const char* p = raw; *p;) {
        const char* e = strchr(p, '/');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        if (o + len + 2 >= MAX_PATH) break;
        memcpy(out + o, p, len);
        out[o + len] = 0;
        struct stat st;
        if (len && lstat(out, &st) != 0) {
            char dir[MAX_PATH];
            memcpy(dir, out, o);
            dir[o] = 0;
            DIR* d = opendir(o ? dir : ".");
            if (d) {
                for (struct dirent* de; (de = readdir(d));)
                    if (strlen(de->d_name) == len && !strncasecmp(de->d_name, p, len)) {
                        memcpy(out + o, de->d_name, len);
                        break;
                    }
                closedir(d);
            }
        }
        o += len;
        if (!e) break;
        out[o++] = '/';
        out[o] = 0;
        p = e + 1;
    }
}

typedef struct {
    int kind;
    int fd;
    pthread_t th;
    int done, joined;
    LPTHREAD_START_ROUTINE fn;
    void* arg;
} w32_handle;

static inline HANDLE CreateFileW(const WCHAR* path, DWORD access, DWORD share, void* sa, DWORD disp, DWORD flags,
                                 HANDLE tmpl) {
    (void)share, (void)sa, (void)flags, (void)tmpl;
    char p[MAX_PATH];
    w32_path(path, p);
    int mode = (access & GENERIC_WRITE) ? ((access & GENERIC_READ) ? O_RDWR : O_WRONLY) : O_RDONLY;
    if (disp == CREATE_ALWAYS) mode |= O_CREAT | O_TRUNC;
    int fd = open(p, mode | O_CLOEXEC, 0644);
    if (fd < 0) return w32_fail(), INVALID_HANDLE_VALUE;
    w32_handle* h = (w32_handle*)calloc(1, sizeof *h);
    h->kind = 1;
    h->fd = fd;
    return h;
}

static inline BOOL ReadFile(HANDLE hh, void* buf, DWORD len, DWORD* got, OVERLAPPED* ov) {
    w32_handle* h = (w32_handle*)hh;
    off_t at = ov ? (off_t)((uint64_t)ov->OffsetHigh << 32 | ov->Offset) : -1;
    DWORD n = 0;
    while (n < len) {
        ssize_t r = ov ? pread(h->fd, (char*)buf + n, len - n, at + n) : read(h->fd, (char*)buf + n, len - n);
        if (r < 0 && errno == EINTR) continue;
        if (r < 0) return *got = n, w32_fail();
        if (r == 0) break;
        n += (DWORD)r;
    }
    *got = n;
    return TRUE;
}

static inline BOOL WriteFile(HANDLE hh, const void* buf, DWORD len, DWORD* put, void* ov) {
    (void)ov;
    w32_handle* h = (w32_handle*)hh;
    DWORD n = 0;
    while (n < len) {
        ssize_t r = write(h->fd, (const char*)buf + n, len - n);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return *put = n, w32_fail();
        n += (DWORD)r;
    }
    *put = n;
    return TRUE;
}

static inline BOOL CloseHandle(HANDLE hh) {
    w32_handle* h = (w32_handle*)hh;
    if (!h || hh == INVALID_HANDLE_VALUE) return FALSE;
    if (h->kind == 1) close(h->fd);
    else if (!h->joined) pthread_detach(h->th);
    free(h);
    return TRUE;
}

static inline DWORD GetFileAttributesW(const WCHAR* path) {
    char p[MAX_PATH];
    struct stat st;
    w32_path(path, p);
    if (stat(p, &st) != 0) return w32_fail(), INVALID_FILE_ATTRIBUTES;
    return S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
}

static inline BOOL GetFileAttributesExW(const WCHAR* path, GET_FILEEX_INFO_LEVELS lvl, void* out) {
    (void)lvl;
    char p[MAX_PATH];
    struct stat st;
    w32_path(path, p);
    if (stat(p, &st) != 0) return w32_fail();
    WIN32_FILE_ATTRIBUTE_DATA* d = (WIN32_FILE_ATTRIBUTE_DATA*)out;
    d->dwFileAttributes = S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
    d->nFileSizeHigh = (DWORD)((uint64_t)st.st_size >> 32);
    d->nFileSizeLow = (DWORD)st.st_size;
    return TRUE;
}

static inline BOOL SetFileAttributesW(const WCHAR* path, DWORD attr) {
    (void)attr;
    char p[MAX_PATH];
    struct stat st;
    w32_path(path, p);
    if (stat(p, &st) != 0) return w32_fail();
    return chmod(p, st.st_mode | S_IWUSR) == 0 ? TRUE : w32_fail();
}

#define W32_PATH_OP(name, call)                    \
    static inline BOOL name(const WCHAR* path) {   \
        char p[MAX_PATH];                          \
        w32_path(path, p);                         \
        return call == 0 ? TRUE : w32_fail();      \
    }
W32_PATH_OP(DeleteFileW, unlink(p))
W32_PATH_OP(RemoveDirectoryW, rmdir(p))
#undef W32_PATH_OP

static inline BOOL CreateDirectoryW(const WCHAR* path, void* sa) {
    (void)sa;
    char p[MAX_PATH];
    w32_path(path, p);
    return mkdir(p, 0755) == 0 ? TRUE : w32_fail();
}

static inline BOOL MoveFileExW(const WCHAR* from, const WCHAR* to, DWORD flags) {
    (void)flags;
    char a[MAX_PATH], b[MAX_PATH];
    w32_path(from, a);
    w32_path(to, b);
    return rename(a, b) == 0 ? TRUE : w32_fail();
}
static inline BOOL MoveFileW(const WCHAR* from, const WCHAR* to) { return MoveFileExW(from, to, 0); }

static inline BOOL GetDiskFreeSpaceExW(const WCHAR* dir, ULARGE_INTEGER* avail, void* total, void* free_) {
    (void)total, (void)free_;
    char p[MAX_PATH];
    struct statvfs s;
    w32_path(dir, p);
    if (statvfs(p, &s) != 0) return w32_fail();
    avail->QuadPart = (ULONGLONG)s.f_bavail * s.f_frsize;
    return TRUE;
}

typedef struct {
    DIR* d;
    char dir[MAX_PATH];
    char pattern[256];
} w32_find;

static inline BOOL FindNextFileW(HANDLE hh, WIN32_FIND_DATAW* fd) {
    w32_find* f = (w32_find*)hh;
    for (struct dirent* de; (de = readdir(f->d));) {
        if (fnmatch(f->pattern, de->d_name, FNM_CASEFOLD) != 0) continue;
        char full[MAX_PATH + 256];
        struct stat st;
        snprintf(full, sizeof full, "%s/%s", f->dir, de->d_name);
        fd->dwFileAttributes = stat(full, &st) == 0 && S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
        if (!MultiByteToWideChar(CP_UTF8, 0, de->d_name, -1, fd->cFileName, 256)) continue;
        return TRUE;
    }
    return FALSE;
}

static inline HANDLE FindFirstFileW(const WCHAR* spec, WIN32_FIND_DATAW* fd) {
    char p[MAX_PATH];
    w32_path(spec, p);
    char* slash = strrchr(p, '/');
    w32_find* f = (w32_find*)calloc(1, sizeof *f);
    if (slash) {
        *slash = 0;
        snprintf(f->dir, sizeof f->dir, "%s", *p ? p : "/");
        snprintf(f->pattern, sizeof f->pattern, "%s", slash + 1);
    } else {
        strcpy(f->dir, ".");
        snprintf(f->pattern, sizeof f->pattern, "%s", p);
    }
    f->d = opendir(f->dir);
    if (!f->d || !FindNextFileW(f, fd)) {
        if (f->d) closedir(f->d);
        free(f);
        return INVALID_HANDLE_VALUE;
    }
    return f;
}

static inline BOOL FindClose(HANDLE hh) {
    w32_find* f = (w32_find*)hh;
    closedir(f->d);
    free(f);
    return TRUE;
}

#define InterlockedAdd64(p, v) __atomic_add_fetch((p), (v), __ATOMIC_SEQ_CST)
#define InterlockedExchange64(p, v) __atomic_exchange_n((p), (v), __ATOMIC_SEQ_CST)
#define InterlockedExchange(p, v) __atomic_exchange_n((p), (v), __ATOMIC_SEQ_CST)

static inline void* w32_thread_main(void* a) {
    w32_handle* h = (w32_handle*)a;
    h->fn(h->arg);
    __atomic_store_n(&h->done, 1, __ATOMIC_RELEASE);
    return NULL;
}

static inline HANDLE CreateThread(void* sa, size_t stack, LPTHREAD_START_ROUTINE fn, void* arg, DWORD flags, DWORD* id) {
    (void)sa, (void)stack, (void)flags, (void)id;
    w32_handle* h = (w32_handle*)calloc(1, sizeof *h);
    h->kind = 2;
    h->fn = fn;
    h->arg = arg;
    if (pthread_create(&h->th, NULL, w32_thread_main, h) != 0) {
        free(h);
        return NULL;
    }
    return h;
}

static inline DWORD WaitForSingleObject(HANDLE hh, DWORD ms) {
    w32_handle* h = (w32_handle*)hh;
    if (ms != INFINITE && !__atomic_load_n(&h->done, __ATOMIC_ACQUIRE)) return WAIT_TIMEOUT;
    if (!h->joined) pthread_join(h->th, NULL), h->joined = 1;
    return WAIT_OBJECT_0;
}

static inline void GetLocalTime(SYSTEMTIME* t) {
    struct timespec ts;
    struct tm tm;
    clock_gettime(CLOCK_REALTIME, &ts);
    localtime_r(&ts.tv_sec, &tm);
    t->wYear = (WORD)(tm.tm_year + 1900), t->wMonth = (WORD)(tm.tm_mon + 1), t->wDayOfWeek = (WORD)tm.tm_wday;
    t->wDay = (WORD)tm.tm_mday, t->wHour = (WORD)tm.tm_hour, t->wMinute = (WORD)tm.tm_min;
    t->wSecond = (WORD)tm.tm_sec, t->wMilliseconds = (WORD)(ts.tv_nsec / 1000000);
}

#endif
