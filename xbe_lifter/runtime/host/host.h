#pragma once
#include <pthread.h>
#include <setjmp.h>
#include <stdint.h>
#include "xk.h"

#define XRAM_SIZE        0x04000000u
#define XRAM_MIRROR      0x80000000u
#define XKSPACE_BASE     0xD0000000u
#define XKSPACE_SIZE     0x01000000u
#define XK_STUB_BASE     0xD1000000u
#define XPAGE            0x1000u

void mem_init(void);
int wtrack_fault(const void *addr);
void wtrack_unwatch(uint32_t guest, uint32_t n);
void wtrack_pin(uint32_t guest, uint32_t n);
void wtrack_unpin(uint32_t guest, uint32_t n);
uint32_t mem_alloc(uint32_t size, uint32_t align, int top);
uint32_t mem_alloc_range(uint32_t size, uint32_t align, uint32_t lo, uint32_t hi, int top);
void mem_free(uint32_t pa);
uint32_t mem_size_of(uint32_t pa);
uint32_t mem_alloc_of(uint32_t pa, uint32_t *start);
void mem_reserve(uint32_t pa, uint32_t size);
uint32_t mem_free_pages(void);
extern __thread uint32_t mem_site;
void mem_walk(void (*fn)(uint32_t pa, uint32_t pages, uint32_t site, void *user), void *user);
void mem_report(const char *why);
uint32_t kspace_alloc(uint32_t size);
static inline uint32_t phys(uint32_t va) {
    if (va >= XRAM_MIRROR && va < XRAM_MIRROR + XRAM_SIZE) return va - XRAM_MIRROR;
    if (va >= 0xF0000000u && va < 0xF0000000u + XRAM_SIZE) return va - 0xF0000000u;
    return va;
}

typedef struct {
    uint32_t base, image_size, entry, stack_size;
    uint32_t tls_raw_start, tls_raw_end, tls_index_addr, tls_zero_fill;
    uint32_t cert, title_id;
    char path[1024];
    char dir[1024];
} XbeInfo;
extern XbeInfo g_xbe;
const char *xbe_section_name(uint32_t va, char *out, size_t n);
void loader_load(const char *path);

typedef struct GuestThread {
    CPUContext ctx;
    uint32_t kpcr, kthread;
    uint32_t stack_base, stack_size;
    uint32_t id, handle;
    uint32_t routine, arg1, arg2;
    pthread_t host;
    jmp_buf exit_jmp;
    volatile int exited;
    uint32_t exit_status;
    volatile int32_t suspend;
    volatile uint32_t last_ordinal, last_caller, kernel_calls;
    uint64_t kc_tsc, kc_wait_tsc, kc_prev_tsc, kc_prev_wait;
    uint32_t kc_by[384], kc_prev_by[384], kc_prev_calls;
    uint64_t kc_tsc_by[384], fr_tsc_by[384], fr_tsc, fr_wait, kc_max_tsc;
    uint32_t kc_miss, fr_calls, fr_miss, kc_max_ord, kc_max_ra, fr_by[384];
    uint32_t cs_fast, cs_contended, cs_prev_fast, cs_prev_contended;
    volatile unsigned long cpu_ticket;
    volatile int64_t wait_until;
    volatile int in_kwait;
} GuestThread;
int thread_list(GuestThread **out, int max);

#define KPCR_EXCEPTION_LIST 0x00
#define KPCR_STACK_BASE     0x04
#define KPCR_STACK_LIMIT    0x08
#define KPCR_SELF_TIB       0x18
#define KPCR_SELF_PCR       0x1C
#define KPCR_PRCB           0x20
#define KPCR_IRQL           0x24
#define KPCR_CURRENT_THREAD 0x28
#define KPCR_SIZE           0x400
#define KTHREAD_TLS_DATA    0x28
#define KTHREAD_THREAD_ID   0x12C
#define KTHREAD_SIZE        0x200

extern __thread GuestThread *g_cur;
static inline uint64_t xk_tsc(void) { return __builtin_ia32_rdtsc(); }
void kcall_report(void);
GuestThread *thread_create(uint32_t routine, uint32_t arg1, uint32_t arg2, uint32_t stack_size, uint32_t tls_size,
                           int suspended);
void thread_start(GuestThread *t);
_Noreturn void thread_exit(CPUContext *ctx, uint32_t status);
GuestThread *thread_by_kthread(uint32_t kthread);

int sched_lock_mode(void);
void sched_guest_thread(const char *what);
void klock_enter(const char *why, uint32_t what);
void klock_leave(void);
int klock_depth(void);
void klock_counts(uint64_t *all, uint64_t *outer, uint64_t *wait_ns);
int cpu_give_up(void);
void cpu_take_back(int n);
void irq_enter(const char *why, uint32_t what);
void irq_leave(void);
void dpc_deliver(CPUContext *ctx);
void cpu_acquire(void);
void cpu_release(void);
void cpu_yield(void);
int cpu_waiters(void);
void cpu_preempt_point(void);

enum { XOB_THREAD = 1, XOB_EVENT, XOB_SEMAPHORE, XOB_MUTANT, XOB_TIMER, XOB_FILE, XOB_SYMLINK, XOB_DIRECTORY };
typedef struct XObject {
    int type;
    uint32_t guest;
    int refs;
    void *host;
} XObject;
uint32_t ob_insert(XObject *o);
XObject *ob_lookup(uint32_t handle);
XObject *ob_by_guest(uint32_t guest);
int ob_close(uint32_t handle);
XObject *ob_new(int type, uint32_t guest, void *host);
void ob_deref(XObject *o);

void guest_ansi(uint32_t pstring, char *out, size_t n);
