#pragma once
#ifdef _WIN32
#include "windows.h"
#else
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdlib.h>
#include "windows.h"

typedef void *HANDLE;
typedef void *LPVOID;
#define WINAPI
#define INFINITE 0xFFFFFFFFu
#define WAIT_OBJECT_0 0u
#define WAIT_TIMEOUT 0x102u
#define THREAD_PRIORITY_TIME_CRITICAL 15
#define THREAD_PRIORITY_HIGHEST 2

typedef pthread_mutex_t CRITICAL_SECTION;
static inline void InitializeCriticalSection(CRITICAL_SECTION *c) {
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(c, &a);
    pthread_mutexattr_destroy(&a);
}
static inline void EnterCriticalSection(CRITICAL_SECTION *c) { pthread_mutex_lock(c); }
static inline void LeaveCriticalSection(CRITICAL_SECTION *c) { pthread_mutex_unlock(c); }
static inline void DeleteCriticalSection(CRITICAL_SECTION *c) { pthread_mutex_destroy(c); }

typedef pthread_rwlock_t SRWLOCK;
#define SRWLOCK_INIT PTHREAD_RWLOCK_INITIALIZER
static inline void AcquireSRWLockExclusive(SRWLOCK *l) { pthread_rwlock_wrlock(l); }
static inline void ReleaseSRWLockExclusive(SRWLOCK *l) { pthread_rwlock_unlock(l); }
static inline void AcquireSRWLockShared(SRWLOCK *l) { pthread_rwlock_rdlock(l); }
static inline void ReleaseSRWLockShared(SRWLOCK *l) { pthread_rwlock_unlock(l); }

static inline LONG InterlockedIncrement(volatile LONG *p) { return __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedDecrement(volatile LONG *p) { return __atomic_sub_fetch(p, 1, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedExchange(volatile LONG *p, LONG v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedCompareExchange(volatile LONG *p, LONG x, LONG cmp) {
    __atomic_compare_exchange_n(p, &cmp, x, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return cmp;
}

typedef DWORD (*LPTHREAD_START_ROUTINE)(LPVOID);
typedef struct { pthread_t t; LPTHREAD_START_ROUTINE fn; LPVOID arg; } W32Thread;
static void *w32_thread_main(void *p) {
    W32Thread *w = (W32Thread *)p;
    w->fn(w->arg);
    return 0;
}
static inline HANDLE CreateThread(void *sa, size_t stack, LPTHREAD_START_ROUTINE fn, LPVOID arg, DWORD flags, DWORD *id) {
    (void)sa; (void)stack; (void)flags;
    W32Thread *w = (W32Thread *)calloc(1, sizeof *w);
    w->fn = fn, w->arg = arg;
    if (pthread_create(&w->t, 0, w32_thread_main, w)) { free(w); return 0; }
    if (id) *id = 0;
    return w;
}
static inline HANDLE GetCurrentThread(void) { return 0; }
static inline BOOL SetThreadPriority(HANDLE h, int p) { (void)h; (void)p; return 1; }
static inline DWORD timeBeginPeriod(DWORD p) { (void)p; return 0; }
static inline DWORD timeEndPeriod(DWORD p) { (void)p; return 0; }

typedef struct { int is_event; pthread_mutex_t m; pthread_cond_t c; int set, manual; } W32Event;
static inline HANDLE CreateEventA(void *sa, BOOL manual, BOOL initial, const char *name) {
    (void)sa; (void)name;
    W32Event *e = (W32Event *)calloc(1, sizeof *e);
    e->is_event = 1, e->manual = manual, e->set = initial;
    pthread_mutex_init(&e->m, 0);
    pthread_cond_init(&e->c, 0);
    return e;
}
static inline BOOL SetEvent(HANDLE h) {
    W32Event *e = (W32Event *)h;
    pthread_mutex_lock(&e->m);
    e->set = 1;
    pthread_cond_broadcast(&e->c);
    pthread_mutex_unlock(&e->m);
    return 1;
}
static inline BOOL ResetEvent(HANDLE h) {
    W32Event *e = (W32Event *)h;
    pthread_mutex_lock(&e->m);
    e->set = 0;
    pthread_mutex_unlock(&e->m);
    return 1;
}
static inline DWORD WaitForSingleObject(HANDLE h, DWORD ms) {
    W32Event *e = (W32Event *)h;
    if (!e) return WAIT_OBJECT_0;
    if (e->is_event != 1) {
        pthread_join(((W32Thread *)h)->t, 0);
        return WAIT_OBJECT_0;
    }
    pthread_mutex_lock(&e->m);
    if (ms == INFINITE) {
        while (!e->set) pthread_cond_wait(&e->c, &e->m);
    } else {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += ms / 1000;
        ts.tv_nsec += (long)(ms % 1000) * 1000000;
        if (ts.tv_nsec >= 1000000000) ts.tv_sec++, ts.tv_nsec -= 1000000000;
        while (!e->set && !pthread_cond_timedwait(&e->c, &e->m, &ts)) {}
    }
    DWORD r = e->set ? WAIT_OBJECT_0 : WAIT_TIMEOUT;
    if (e->set && !e->manual) e->set = 0;
    pthread_mutex_unlock(&e->m);
    return r;
}
static inline BOOL CloseHandle(HANDLE h) { (void)h; return 1; }

#define PAGE_NOACCESS 0x01
#define PAGE_READWRITE 0x04
static inline BOOL VirtualProtect(void *p, size_t n, DWORD prot, DWORD *old) { (void)p; (void)n; (void)prot; if (old) *old = 0; return 0; }
#endif
