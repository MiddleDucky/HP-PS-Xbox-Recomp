#pragma once
#include <stdint.h>
#include "xbe_rt.h"

typedef int32_t NTSTATUS;
#define STATUS_SUCCESS              ((NTSTATUS)0x00000000)
#define STATUS_TIMEOUT              ((NTSTATUS)0x00000102)
#define STATUS_PENDING              ((NTSTATUS)0x00000103)
#define STATUS_OBJECT_NAME_EXISTS   ((NTSTATUS)0x40000000)
#define STATUS_NOT_IMPLEMENTED      ((NTSTATUS)0xC0000002)
#define STATUS_INVALID_HANDLE       ((NTSTATUS)0xC0000008)
#define STATUS_INVALID_PARAMETER    ((NTSTATUS)0xC000000D)
#define STATUS_NO_MEMORY            ((NTSTATUS)0xC0000017)
#define STATUS_OBJECT_NAME_NOT_FOUND ((NTSTATUS)0xC0000034)
#define STATUS_OBJECT_PATH_NOT_FOUND ((NTSTATUS)0xC000003A)

#define XK_IMPL(name) void xk_##name(CPUContext *ctx)
#define XK_DATA(name) uint32_t xk_data_##name(void)

#define XK_ARG(n) rd32(ctx->esp.d + 4u + 4u * (n))
#define XK_FARG0 (ctx->ecx.d)
#define XK_FARG1 (ctx->edx.d)
#define XK_FARG(n) rd32(ctx->esp.d + 4u + 4u * ((n) - 2))
#define XK_RETURN(v) do { ctx->eax.d = (uint32_t)(v); return; } while (0)

void xk_log_call(CPUContext *ctx, uint32_t ordinal, uint32_t ret_addr, uint32_t ecx, uint32_t edx, int missing);
void klock_enter(const char *why, uint32_t what);
void klock_leave(void);
void xk_call_timed(uint32_t ordinal, uint64_t t0);
void xk_call_counted(uint32_t ordinal, uint32_t ret_addr);
#define XK_NOLOCK(ordinal) ((ordinal) == 277   || (ordinal) == 294  )
#define XK_CALL(ordinal, fn, pop)                                                         \
    do {                                                                                  \
        uint32_t ra_ = rd32(ctx->esp.d), ecx_ = ctx->ecx.d, edx_ = ctx->edx.d;            \
        if (__builtin_expect(g_deep & 0x101u, 0)) xk_deep_pre(ctx, ordinal);              \
        if (XK_NOLOCK(ordinal)) {                                                         \
            fn(ctx);                                                                      \
            if (__builtin_expect(g_deep & 1u, 0)) xk_deep_post(ctx, ordinal, ra_, 0, 0, 0);    \
            xk_call_counted(ordinal, ra_);                                                \
            ctx->esp.d += (pop);                                                          \
            break;                                                                        \
        }                                                                                 \
        const uint64_t t0_ = __builtin_ia32_rdtsc();                                      \
        klock_enter(0, ordinal);                                                          \
        fn(ctx);                                                                          \
        klock_leave();                                                                    \
        xk_log_call(ctx, ordinal, ra_, ecx_, edx_, 0);                                    \
        xk_call_timed(ordinal, t0_);                                                      \
        ctx->esp.d += (pop);                                                              \
    } while (0)
void xk_missing(CPUContext *ctx, uint32_t ordinal, const char *name);
