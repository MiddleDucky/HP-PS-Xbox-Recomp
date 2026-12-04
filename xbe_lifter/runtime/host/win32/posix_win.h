#pragma once
#ifdef _WIN32

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <errno.h>
#include <io.h>
#include <direct.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <time.h>
#include <dirent.h>
#include <pthread.h>
#include <sched.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef O_DIRECTORY
#define O_DIRECTORY 0x200000
#endif
#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif
int xw_open(const char *path, int flags, ...);
ssize_t xw_pread(int fd, void *buf, size_t n, int64_t off);
ssize_t xw_pwrite(int fd, const void *buf, size_t n, int64_t off);
int xw_ftruncate(int fd, int64_t size);
int xw_fsync(int fd);
int xw_rename(const char *from, const char *to);
int xw_fstat(int fd, struct stat *st);
int xw_close(int fd);
#define open xw_open
#define pread xw_pread
#define pwrite xw_pwrite
#define ftruncate xw_ftruncate
#define fsync xw_fsync
#define rename xw_rename
#define fstat xw_fstat
#define close xw_close
#define lstat stat
#define mkdir(p, m) _mkdir(p)

struct statvfs { unsigned long f_bsize, f_frsize; uint64_t f_blocks, f_bfree, f_bavail; };
int fstatvfs(int fd, struct statvfs *v);
int statvfs(const char *path, struct statvfs *v);

ssize_t xw_readlink(const char *path, char *buf, size_t n);
#define readlink xw_readlink

#ifndef CLOCK_MONOTONIC_COARSE
#define CLOCK_MONOTONIC_COARSE CLOCK_MONOTONIC
#endif
int xw_nanosleep(const struct timespec *req, struct timespec *rem);
#ifndef XW_IMPL
#define nanosleep xw_nanosleep
#endif
static inline struct tm *xw_localtime_r(const time_t *t, struct tm *out) { return localtime_s(out, t) ? NULL : out; }
#define localtime_r xw_localtime_r
long xw_gmtoff(void);

typedef struct { volatile long state; } xw_mutex_t;
typedef struct xw_waiter xw_waiter;
typedef struct { void *lock; xw_waiter *head, *tail; int clock; } xw_cond_t;
typedef struct { int clock; } xw_condattr_t;
int xw_mutex_init(xw_mutex_t *m, const void *attr);
int xw_mutex_destroy(xw_mutex_t *m);
int xw_mutex_lock(xw_mutex_t *m);
int xw_mutex_trylock(xw_mutex_t *m);
int xw_mutex_timedlock(xw_mutex_t *m, const struct timespec *abs);
int xw_mutex_unlock(xw_mutex_t *m);
int xw_condattr_init(xw_condattr_t *a);
int xw_condattr_destroy(xw_condattr_t *a);
int xw_condattr_setclock(xw_condattr_t *a, clockid_t clock);
int xw_cond_init(xw_cond_t *c, const xw_condattr_t *a);
int xw_cond_destroy(xw_cond_t *c);
int xw_cond_wait(xw_cond_t *c, xw_mutex_t *m);
int xw_cond_timedwait(xw_cond_t *c, xw_mutex_t *m, const struct timespec *abs);
int xw_cond_signal(xw_cond_t *c);
int xw_cond_broadcast(xw_cond_t *c);
#ifndef XW_IMPL
#undef PTHREAD_MUTEX_INITIALIZER
#define PTHREAD_MUTEX_INITIALIZER {0}
#undef PTHREAD_COND_INITIALIZER
#define PTHREAD_COND_INITIALIZER {0}
#define pthread_mutex_t xw_mutex_t
#define pthread_mutex_init xw_mutex_init
#define pthread_mutex_destroy xw_mutex_destroy
#define pthread_mutex_lock xw_mutex_lock
#define pthread_mutex_trylock xw_mutex_trylock
#define pthread_mutex_timedlock xw_mutex_timedlock
#define pthread_mutex_unlock xw_mutex_unlock
#define pthread_cond_t xw_cond_t
#define pthread_condattr_t xw_condattr_t
#define pthread_condattr_init xw_condattr_init
#define pthread_condattr_destroy xw_condattr_destroy
#define pthread_condattr_setclock xw_condattr_setclock
#define pthread_cond_init xw_cond_init
#define pthread_cond_destroy xw_cond_destroy
#define pthread_cond_wait xw_cond_wait
#define pthread_cond_timedwait xw_cond_timedwait
#define pthread_cond_signal xw_cond_signal
#define pthread_cond_broadcast xw_cond_broadcast
#endif

typedef struct { uint64_t bits; } cpu_set_t;
#define CPU_ZERO(s) ((s)->bits = 0)
#define CPU_SET(c, s) ((s)->bits |= 1ull << (c))
#define CPU_ISSET(c, s) (((s)->bits >> (c)) & 1)
int xw_setaffinity(pthread_t t, size_t size, const cpu_set_t *s);
#define pthread_setaffinity_np xw_setaffinity
int sched_getcpu(void);
long xw_gettid(void);
#define SYS_gettid 0
#define syscall(n) xw_gettid()
#ifndef _SC_NPROCESSORS_ONLN
#define _SC_NPROCESSORS_ONLN 84
#endif
#ifndef _SC_PAGESIZE
#define _SC_PAGESIZE 30
#endif
long xw_sysconf(int name);
#define sysconf xw_sysconf

#ifdef __cplusplus
}
#endif

#endif
