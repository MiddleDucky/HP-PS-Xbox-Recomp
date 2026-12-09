#pragma once
#include <stdint.h>
#include <string.h>

#if !defined(__GNUC__) && !defined(__clang__)
#error "xbe_rt.h needs GCC or Clang (statement expressions, __builtin_*)"
#endif

typedef union {
    uint32_t d;
    uint16_t w;
    struct { uint8_t l, h; } b;
} XReg;

typedef union {
    float f[4];
    uint32_t u[4];
    int32_t i[4];
    uint64_t q[2];
} XmmReg;

typedef struct {
    uint8_t cf, pf, af, zf, sf, of;
} XFlags;

typedef struct CPUContext {
    XReg eax, ecx, edx, ebx, esp, ebp, esi, edi;
    XFlags fl;
    uint8_t df;
    XmmReg xmm[8];
    uint64_t mm[8];
    double st[8];
    uint8_t ftop;
    uint16_t fsw;
    uint16_t fcw;
    uint32_t fs_base;
    void *user;
} CPUContext;

typedef void (*XbeFunc)(CPUContext *);
typedef struct { uint32_t va; XbeFunc fn; } XbeFuncEntry;

extern const XbeFuncEntry xbe_func_table[];
extern const uint32_t xbe_func_count, xbe_entry_point, xbe_base_addr, xbe_kernel_thunk_addr;

extern uint8_t *xbe_membase;
extern __thread uint8_t xbe_tl8[16];
void xbe_dispatch(CPUContext *ctx, uint32_t va);
extern volatile int g_dsapi_on;
void xbe_dsapi_call(CPUContext *ctx, uint32_t target, uint32_t ret_to);
void xbe_dsapi_ret(CPUContext *ctx, uint32_t target);
void xbe_xmm_entry(CPUContext *ctx, uint32_t va, uint32_t regs);
int xbe_cs_enter(uint32_t *esp);
int xbe_cs_leave(uint32_t *esp);
void xbox_kernel_call(CPUContext *ctx, uint32_t ordinal);
void xbe_trap(CPUContext *ctx, uint32_t va, const char *what);
uint64_t xbe_rdtsc(CPUContext *ctx);
void xbe_cpuid(CPUContext *ctx);
uint32_t xbe_port_in(CPUContext *ctx, uint16_t port, int bits);
void xbe_port_out(CPUContext *ctx, uint16_t port, uint32_t v, int bits);
void xbe_priv(CPUContext *ctx, uint32_t va, const char *what);

int xbe_front(CPUContext *ctx, uint32_t va, XbeFunc gen, uint32_t nargs);
void xbe_hle(CPUContext *ctx, void (*hook)(void));
extern volatile uint32_t g_deep;
void xbe_hle_va(CPUContext *ctx, void (*hook)(void), uint32_t va);
void xbe_deep_hlecall(CPUContext *ctx, uint32_t va, int kind, int phase);
void xbe_deep_probe(CPUContext *ctx, uint32_t va, const char *fn);
void xk_deep_pre(CPUContext *ctx, uint32_t ordinal);
void xk_deep_post(CPUContext *ctx, uint32_t ordinal, uint32_t ra, int err, int miss, int missing);

#define TRAP(va, what)   xbe_trap(ctx, (va), (what))
#define UNIMPL(va, text) xbe_trap(ctx, (va), "unimplemented: " text)

static inline XbeFunc xbe_lookup(uint32_t va) {
    uint32_t lo = 0, hi = xbe_func_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (xbe_func_table[mid].va < va) lo = mid + 1; else hi = mid;
    }
    return lo < xbe_func_count && xbe_func_table[lo].va == va ? xbe_func_table[lo].fn : 0;
}

uint32_t xbe_mmio_read(uint32_t a, int size);
void xbe_mmio_write(uint32_t a, uint32_t v, int size);
#ifdef XBE_MMIO
#define XBE_MMIO_AT(a) __builtin_expect((a) >= 0xFE000000u, 0)
#else
#define XBE_MMIO_AT(a) 0
#endif
#if defined(XBE_MMIO) && defined(__x86_64__) && !defined(_WIN32)
static inline __attribute__((always_inline)) uint32_t xbe_mmio_rd(uint32_t a, int size) {
    uint32_t r;
    __asm__ volatile("lea -128(%%rsp), %%rsp\n\tcall xbe_mmio_read_saved@PLT\n\tlea 128(%%rsp), %%rsp"
                     : "=a"(r) : "D"(a), "S"(size) : "memory", "cc");
    return r;
}
static inline __attribute__((always_inline)) void xbe_mmio_wr(uint32_t a, uint32_t v, int size) {
    __asm__ volatile("lea -128(%%rsp), %%rsp\n\tcall xbe_mmio_write_saved@PLT\n\tlea 128(%%rsp), %%rsp"
                     : : "D"(a), "S"(v), "d"(size) : "memory", "cc");
}
#elif defined(XBE_MMIO) && defined(__x86_64__) && defined(_WIN32)
static inline __attribute__((always_inline)) uint32_t xbe_mmio_rd(uint32_t a, int size) {
    register uint32_t ra __asm__("r10") = a;
    register int rs __asm__("r11") = size;
    uint32_t r;
    __asm__ volatile("call xbe_mmio_read_saved" : "=a"(r) : "r"(ra), "r"(rs) : "memory", "cc");
    return r;
}
static inline __attribute__((always_inline)) void xbe_mmio_wr(uint32_t a, uint32_t v, int size) {
    register uint32_t ra __asm__("r10") = a;
    register uint32_t rv __asm__("r11") = v;
    register int rs __asm__("r9") = size;
    __asm__ volatile("call xbe_mmio_write_saved" : : "r"(ra), "r"(rv), "r"(rs) : "memory", "cc");
}
#else
#define xbe_mmio_rd xbe_mmio_read
#define xbe_mmio_wr xbe_mmio_write
#endif
typedef uint16_t xbe_u16u __attribute__((aligned(1), may_alias));
typedef uint32_t xbe_u32u __attribute__((aligned(1), may_alias));
typedef uint64_t xbe_u64u __attribute__((aligned(1), may_alias));
#define XBE_V8(a)  (*(volatile uint8_t *)(xbe_membase + (a)))
#define XBE_V16(a) (*(volatile xbe_u16u *)(xbe_membase + (a)))
#define XBE_V32(a) (*(volatile xbe_u32u *)(xbe_membase + (a)))
#define XBE_V64(a) (*(volatile xbe_u64u *)(xbe_membase + (a)))
#define XBE_HOT static inline __attribute__((always_inline))

XBE_HOT uint8_t  rd8 (uint32_t a) { if (XBE_MMIO_AT(a)) return (uint8_t)xbe_mmio_rd(a, 1); return XBE_V8(a); }
XBE_HOT uint16_t rd16(uint32_t a) { if (XBE_MMIO_AT(a)) return (uint16_t)xbe_mmio_rd(a, 2); return XBE_V16(a); }
XBE_HOT uint32_t rd32(uint32_t a) { if (XBE_MMIO_AT(a)) return xbe_mmio_rd(a, 4); return XBE_V32(a); }
XBE_HOT uint64_t rd64(uint32_t a) {
    if (XBE_MMIO_AT(a)) return xbe_mmio_rd(a, 4) | (uint64_t)xbe_mmio_rd(a + 4, 4) << 32;
    return XBE_V64(a);
}
XBE_HOT void wr8 (uint32_t a, uint8_t  v) { if (XBE_MMIO_AT(a)) { xbe_mmio_wr(a, v, 1); return; } XBE_V8(a) = v; }
XBE_HOT void wr16(uint32_t a, uint16_t v) { if (XBE_MMIO_AT(a)) { xbe_mmio_wr(a, v, 2); return; } XBE_V16(a) = v; }
XBE_HOT void wr32(uint32_t a, uint32_t v) { if (XBE_MMIO_AT(a)) { xbe_mmio_wr(a, v, 4); return; } XBE_V32(a) = v; }
XBE_HOT void wr64(uint32_t a, uint64_t v) {
    if (XBE_MMIO_AT(a)) { xbe_mmio_wr(a, (uint32_t)v, 4); xbe_mmio_wr(a + 4, (uint32_t)(v >> 32), 4); return; }
    XBE_V64(a) = v;
}
XBE_HOT uint8_t  rd8s (uint32_t a) { return XBE_V8(a); }
XBE_HOT uint16_t rd16s(uint32_t a) { return XBE_V16(a); }
XBE_HOT uint32_t rd32s(uint32_t a) { return XBE_V32(a); }
XBE_HOT uint64_t rd64s(uint32_t a) { return XBE_V64(a); }
XBE_HOT void wr8s (uint32_t a, uint8_t  v) { XBE_V8(a) = v; }
XBE_HOT void wr16s(uint32_t a, uint16_t v) { XBE_V16(a) = v; }
XBE_HOT void wr32s(uint32_t a, uint32_t v) { XBE_V32(a) = v; }
XBE_HOT void wr64s(uint32_t a, uint64_t v) { XBE_V64(a) = v; }

XBE_HOT void PUSH32(CPUContext *ctx, uint32_t v) { ctx->esp.d -= 4; wr32s(ctx->esp.d, v); }
XBE_HOT void PUSH16(CPUContext *ctx, uint16_t v) { ctx->esp.d -= 2; wr16s(ctx->esp.d, v); }
XBE_HOT uint32_t POP32(CPUContext *ctx) { uint32_t v = rd32s(ctx->esp.d); ctx->esp.d += 4; return v; }
XBE_HOT uint16_t POP16(CPUContext *ctx) { uint16_t v = rd16s(ctx->esp.d); ctx->esp.d += 2; return v; }
XBE_HOT void PUSH32R(XReg *sp, uint32_t v) { sp->d -= 4; wr32s(sp->d, v); }
XBE_HOT void PUSH16R(XReg *sp, uint16_t v) { sp->d -= 2; wr16s(sp->d, v); }
XBE_HOT uint32_t POP32R(XReg *sp) { uint32_t v = rd32s(sp->d); sp->d += 4; return v; }
XBE_HOT uint16_t POP16R(XReg *sp) { uint16_t v = rd16s(sp->d); sp->d += 2; return v; }

#define COND_O  (fl.of)
#define COND_NO (!fl.of)
#define COND_B  (fl.cf)
#define COND_AE (!fl.cf)
#define COND_E  (fl.zf)
#define COND_NE (!fl.zf)
#define COND_BE (fl.cf || fl.zf)
#define COND_A  (!fl.cf && !fl.zf)
#define COND_S  (fl.sf)
#define COND_NS (!fl.sf)
#define COND_P  (fl.pf)
#define COND_NP (!fl.pf)
#define COND_L  (fl.sf != fl.of)
#define COND_GE (fl.sf == fl.of)
#define COND_LE (fl.zf || fl.sf != fl.of)
#define COND_G  (!fl.zf && fl.sf == fl.of)

XBE_HOT uint8_t xbe_parity(uint8_t v) { return !__builtin_parity(v); }

#define XBE_FLAGS(N, T)                                                                                       \
    XBE_HOT void flags_add##N(XFlags *fl, T a, T b, T r, uint8_t ci) {                                        \
        fl->cf = (uint64_t)a + b + ci > (T)~(T)0;                                                             \
        fl->of = (((a ^ r) & (b ^ r)) >> (N - 1)) & 1;                                                        \
        fl->af = ((a ^ b ^ r) >> 4) & 1;                                                                      \
        fl->zf = r == 0; fl->sf = (r >> (N - 1)) & 1; fl->pf = xbe_parity((uint8_t)r);                        \
    }                                                                                                         \
    XBE_HOT void flags_sub##N(XFlags *fl, T a, T b, T r, uint8_t ci) {                                        \
        fl->cf = (uint64_t)b + ci > a;                                                                        \
        fl->of = (((a ^ b) & (a ^ r)) >> (N - 1)) & 1;                                                        \
        fl->af = ((a ^ b ^ r) >> 4) & 1;                                                                      \
        fl->zf = r == 0; fl->sf = (r >> (N - 1)) & 1; fl->pf = xbe_parity((uint8_t)r);                        \
    }                                                                                                         \
    XBE_HOT void flags_logic##N(XFlags *fl, T r) {                                                            \
        fl->cf = fl->of = fl->af = 0;                                                                         \
        fl->zf = r == 0; fl->sf = (r >> (N - 1)) & 1; fl->pf = xbe_parity((uint8_t)r);                        \
    }
XBE_FLAGS(8, uint8_t)
XBE_FLAGS(16, uint16_t)
XBE_FLAGS(32, uint32_t)

#define XBE_SHIFTS(N, T, S)                                                                                   \
    XBE_HOT T shl##N(XFlags *fl, T a, uint8_t c) {                                                            \
        c &= 31; if (!c) return a;                                                                            \
        T r = c < N ? (T)(a << c) : 0;                                                                        \
        fl->cf = c <= N ? (a >> (N - c)) & 1 : 0;                                                             \
        fl->of = ((r >> (N - 1)) & 1) ^ fl->cf;                                                               \
        fl->zf = r == 0; fl->sf = (r >> (N - 1)) & 1; fl->pf = xbe_parity((uint8_t)r);                        \
        return r;                                                                                             \
    }                                                                                                         \
    XBE_HOT T shr##N(XFlags *fl, T a, uint8_t c) {                                                            \
        c &= 31; if (!c) return a;                                                                            \
        T r = c < N ? (T)(a >> c) : 0;                                                                        \
        fl->cf = c <= N ? (a >> (c - 1)) & 1 : 0;                                                             \
        fl->of = (a >> (N - 1)) & 1;                                                                          \
        fl->zf = r == 0; fl->sf = (r >> (N - 1)) & 1; fl->pf = xbe_parity((uint8_t)r);                        \
        return r;                                                                                             \
    }                                                                                                         \
    XBE_HOT T sar##N(XFlags *fl, T a, uint8_t c) {                                                            \
        c &= 31; if (!c) return a;                                                                            \
        uint8_t k = c < N ? c : N - 1;                                                                        \
        T r = (T)((S)a >> k);                                                                                 \
        fl->cf = ((S)a >> (k - (c < N ? 1 : 0))) & 1;                                                         \
        fl->of = 0;                                                                                           \
        fl->zf = r == 0; fl->sf = (r >> (N - 1)) & 1; fl->pf = xbe_parity((uint8_t)r);                        \
        return r;                                                                                             \
    }                                                                                                         \
    XBE_HOT T rol##N(XFlags *fl, T a, uint8_t c) {                                                            \
        c &= 31; if (!c) return a;                                                                            \
        uint8_t k = c % N;                                                                                    \
        T r = k ? (T)((a << k) | (a >> (N - k))) : a;                                                         \
        fl->cf = r & 1; fl->of = ((r >> (N - 1)) & 1) ^ fl->cf;                                               \
        return r;                                                                                             \
    }                                                                                                         \
    XBE_HOT T ror##N(XFlags *fl, T a, uint8_t c) {                                                            \
        c &= 31; if (!c) return a;                                                                            \
        uint8_t k = c % N;                                                                                    \
        T r = k ? (T)((a >> k) | (a << (N - k))) : a;                                                         \
        fl->cf = (r >> (N - 1)) & 1; fl->of = fl->cf ^ ((r >> (N - 2)) & 1);                                  \
        return r;                                                                                             \
    }
XBE_SHIFTS(8, uint8_t, int8_t)
XBE_SHIFTS(16, uint16_t, int16_t)
XBE_SHIFTS(32, uint32_t, int32_t)

XBE_HOT uint16_t imul16(XFlags *fl, uint16_t a, uint16_t b) {
    int32_t r = (int32_t)(int16_t)a * (int16_t)b;
    fl->cf = fl->of = r != (int32_t)(int16_t)r;
    return (uint16_t)r;
}
XBE_HOT uint32_t imul32(XFlags *fl, uint32_t a, uint32_t b) {
    int64_t r = (int64_t)(int32_t)a * (int32_t)b;
    fl->cf = fl->of = r != (int64_t)(int32_t)r;
    return (uint32_t)r;
}
static inline void div8(CPUContext *ctx, uint8_t s) {
    if (!s) { xbe_trap(ctx, 0, "divide by zero"); return; }
    uint16_t n = ctx->eax.w;
    ctx->eax.b.l = (uint8_t)(n / s); ctx->eax.b.h = (uint8_t)(n % s);
}
static inline void div16(CPUContext *ctx, uint16_t s) {
    if (!s) { xbe_trap(ctx, 0, "divide by zero"); return; }
    uint32_t n = ((uint32_t)ctx->edx.w << 16) | ctx->eax.w;
    ctx->eax.w = (uint16_t)(n / s); ctx->edx.w = (uint16_t)(n % s);
}
static inline void div32(CPUContext *ctx, uint32_t s) {
    if (!s) { xbe_trap(ctx, 0, "divide by zero"); return; }
    uint64_t n = ((uint64_t)ctx->edx.d << 32) | ctx->eax.d;
    ctx->eax.d = (uint32_t)(n / s); ctx->edx.d = (uint32_t)(n % s);
}
static inline void idiv32(CPUContext *ctx, uint32_t s) {
    if (!s) { xbe_trap(ctx, 0, "divide by zero"); return; }
    int64_t n = (int64_t)(((uint64_t)ctx->edx.d << 32) | ctx->eax.d);
    if ((int32_t)s == -1 && n == INT64_MIN) { xbe_trap(ctx, 0, "divide overflow"); return; }
    ctx->eax.d = (uint32_t)(int32_t)(n / (int32_t)s); ctx->edx.d = (uint32_t)(int32_t)(n % (int32_t)s);
}

static inline uint32_t xbe_srd(uint32_t a, int n) { return n == 1 ? rd8(a) : n == 2 ? rd16(a) : rd32(a); }
static inline void xbe_swr(uint32_t a, int n, uint32_t v) {
    if (n == 1) wr8(a, (uint8_t)v); else if (n == 2) wr16(a, (uint16_t)v); else wr32(a, v);
}
static inline uint32_t xbe_sacc(CPUContext *ctx, int n) {
    return n == 1 ? ctx->eax.b.l : n == 2 ? ctx->eax.w : ctx->eax.d;
}
XBE_HOT void xbe_scmp(XFlags *fl, int n, uint32_t a, uint32_t b) {
    if (n == 1) flags_sub8(fl, (uint8_t)a, (uint8_t)b, (uint8_t)(a - b), 0);
    else if (n == 2) flags_sub16(fl, (uint16_t)a, (uint16_t)b, (uint16_t)(a - b), 0);
    else flags_sub32(fl, a, b, a - b, 0);
}
#define XBE_STEP(n) (ctx->df ? -(int32_t)(n) : (int32_t)(n))

static inline void str_movs(CPUContext *ctx, int n, int rep) {
    if (rep && !ctx->df) {
        uint32_t c = ctx->ecx.d;
        memmove(xbe_membase + ctx->edi.d, xbe_membase + ctx->esi.d, (size_t)c * n);
        ctx->esi.d += c * n; ctx->edi.d += c * n; ctx->ecx.d = 0;
        return;
    }
    do {
        if (rep && !ctx->ecx.d) break;
        xbe_swr(ctx->edi.d, n, xbe_srd(ctx->esi.d, n));
        ctx->esi.d += XBE_STEP(n); ctx->edi.d += XBE_STEP(n);
        if (rep) ctx->ecx.d--;
    } while (rep);
}
static inline void str_stos(CPUContext *ctx, int n, int rep) {
    uint32_t v = xbe_sacc(ctx, n);
    if (rep && !ctx->df && n == 1) {
        memset(xbe_membase + ctx->edi.d, (int)v, ctx->ecx.d);
        ctx->edi.d += ctx->ecx.d; ctx->ecx.d = 0;
        return;
    }
    do {
        if (rep && !ctx->ecx.d) break;
        xbe_swr(ctx->edi.d, n, v);
        ctx->edi.d += XBE_STEP(n);
        if (rep) ctx->ecx.d--;
    } while (rep);
}
static inline void str_lods(CPUContext *ctx, int n, int rep) {
    do {
        if (rep && !ctx->ecx.d) break;
        uint32_t v = xbe_srd(ctx->esi.d, n);
        if (n == 1) ctx->eax.b.l = (uint8_t)v; else if (n == 2) ctx->eax.w = (uint16_t)v; else ctx->eax.d = v;
        ctx->esi.d += XBE_STEP(n);
        if (rep) ctx->ecx.d--;
    } while (rep);
}
XBE_HOT void str_scas(CPUContext *ctx, XFlags *fl, int n, int rep) {
    do {
        if (rep && !ctx->ecx.d) break;
        xbe_scmp(fl, n, xbe_sacc(ctx, n), xbe_srd(ctx->edi.d, n));
        ctx->edi.d += XBE_STEP(n);
        if (rep) {
            ctx->ecx.d--;
            if (rep == 1 ? !fl->zf : fl->zf) break;
        }
    } while (rep);
}
XBE_HOT void str_cmps(CPUContext *ctx, XFlags *fl, int n, int rep) {
    do {
        if (rep && !ctx->ecx.d) break;
        xbe_scmp(fl, n, xbe_srd(ctx->esi.d, n), xbe_srd(ctx->edi.d, n));
        ctx->esi.d += XBE_STEP(n); ctx->edi.d += XBE_STEP(n);
        if (rep) {
            ctx->ecx.d--;
            if (rep == 1 ? !fl->zf : fl->zf) break;
        }
    } while (rep);
}

XBE_HOT float xbe_f32(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
XBE_HOT uint32_t xbe_u32(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
XBE_HOT double xbe_f64(uint64_t u) { double f; memcpy(&f, &u, 8); return f; }
XBE_HOT uint64_t xbe_u64(double f) { uint64_t u; memcpy(&u, &f, 8); return u; }
XBE_HOT XmmReg xbe_rd128(uint32_t a) { XmmReg r; memcpy(&r, xbe_membase + a, 16); return r; }
XBE_HOT void xbe_wr128(uint32_t a, XmmReg r) { memcpy(xbe_membase + a, &r, 16); }

XBE_HOT void xbe_fcmp_eflags(XFlags *fl, double a, double b) {
    fl->of = fl->sf = fl->af = 0;
    if (a != a || b != b) { fl->zf = fl->pf = fl->cf = 1; return; }
    fl->pf = 0; fl->zf = a == b; fl->cf = a < b;
}
static inline int32_t xbe_cvt_i32(double v) {
    return v != v || v >= 2147483648.0 || v < -2147483648.0 ? INT32_MIN : (int32_t)v;
}
static inline double xbe_round_mode(double v, int mode) {
    switch (mode & 3) {
    case 0: return __builtin_nearbyint(v);
    case 1: return __builtin_floor(v);
    case 2: return __builtin_ceil(v);
    default: return __builtin_trunc(v);
    }
}

#define ST(i) (ctx->st[(ctx->ftop + (i)) & 7])
static inline void FPUSH(CPUContext *ctx, double v) { ctx->ftop = (ctx->ftop - 1) & 7; ctx->st[ctx->ftop] = v; }
static inline void FPOP(CPUContext *ctx) { ctx->ftop = (ctx->ftop + 1) & 7; }
static inline double xbe_fround(CPUContext *ctx, double v) { return xbe_round_mode(v, (ctx->fcw >> 10) & 3); }
static inline int64_t xbe_fist(CPUContext *ctx, double v, int bits) {
    double r = xbe_fround(ctx, v);
    double lim = bits == 16 ? 32768.0 : bits == 32 ? 2147483648.0 : 9223372036854775808.0;
    if (r != r || r >= lim || r < -lim) return bits == 16 ? INT16_MIN : bits == 32 ? INT32_MIN : INT64_MIN;
    return (int64_t)r;
}
static inline void xbe_fcom(CPUContext *ctx, double a, double b) {
    uint16_t c = (a != a || b != b) ? 0x4500 : a < b ? 0x0100 : a == b ? 0x4000 : 0;
    ctx->fsw = (uint16_t)((ctx->fsw & ~0x4700) | c);
}
static inline uint16_t xbe_fnstsw(CPUContext *ctx) {
    return (uint16_t)((ctx->fsw & ~0x3800) | ((ctx->ftop & 7) << 11));
}
XBE_HOT uint8_t xbe_lahf(const XFlags *fl) {
    return (uint8_t)(fl->sf << 7 | fl->zf << 6 | fl->af << 4 | fl->pf << 2 | 2 | fl->cf);
}
XBE_HOT void xbe_sahf(XFlags *fl, uint8_t ah) {
    fl->sf = ah >> 7 & 1; fl->zf = ah >> 6 & 1; fl->af = ah >> 4 & 1; fl->pf = ah >> 2 & 1; fl->cf = ah & 1;
}

typedef union { uint64_t q; uint8_t b[8]; int8_t sb[8]; uint16_t w[4]; int16_t sw[4]; uint32_t d[2]; int32_t sd[2]; } XMm;
static inline int8_t xbe_sat_s8(int v) { return v > 127 ? 127 : v < -128 ? -128 : (int8_t)v; }
static inline uint8_t xbe_sat_u8(int v) { return v > 255 ? 255 : v < 0 ? 0 : (uint8_t)v; }
static inline int16_t xbe_sat_s16(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : (int16_t)v; }
static inline uint16_t xbe_sat_u16(int v) { return v > 65535 ? 65535 : v < 0 ? 0 : (uint16_t)v; }

#define XBE_MMX_LANES(name, lane, n, expr)                                                                  \
    static inline uint64_t mmx_##name(uint64_t qa, uint64_t qb) {                                         \
        XMm a = {.q = qa}, b = {.q = qb}, r;                                                               \
        for (int k = 0; k < n; k++) r.lane[k] = (expr);                                                    \
        (void)a; (void)b;                                                                                  \
        return r.q;                                                                                        \
    }
XBE_MMX_LANES(paddb, b, 8, (uint8_t)(a.b[k] + b.b[k]))
XBE_MMX_LANES(paddw, w, 4, (uint16_t)(a.w[k] + b.w[k]))
XBE_MMX_LANES(paddd, d, 2, a.d[k] + b.d[k])
XBE_MMX_LANES(psubb, b, 8, (uint8_t)(a.b[k] - b.b[k]))
XBE_MMX_LANES(psubw, w, 4, (uint16_t)(a.w[k] - b.w[k]))
XBE_MMX_LANES(psubd, d, 2, a.d[k] - b.d[k])
XBE_MMX_LANES(paddsb, sb, 8, xbe_sat_s8(a.sb[k] + b.sb[k]))
XBE_MMX_LANES(paddsw, sw, 4, xbe_sat_s16(a.sw[k] + b.sw[k]))
XBE_MMX_LANES(paddusb, b, 8, xbe_sat_u8(a.b[k] + b.b[k]))
XBE_MMX_LANES(paddusw, w, 4, xbe_sat_u16(a.w[k] + b.w[k]))
XBE_MMX_LANES(psubsb, sb, 8, xbe_sat_s8(a.sb[k] - b.sb[k]))
XBE_MMX_LANES(psubsw, sw, 4, xbe_sat_s16(a.sw[k] - b.sw[k]))
XBE_MMX_LANES(psubusb, b, 8, xbe_sat_u8(a.b[k] - b.b[k]))
XBE_MMX_LANES(psubusw, w, 4, xbe_sat_u16(a.w[k] - b.w[k]))
XBE_MMX_LANES(pmullw, w, 4, (uint16_t)(a.sw[k] * b.sw[k]))
XBE_MMX_LANES(pmulhw, w, 4, (uint16_t)((a.sw[k] * b.sw[k]) >> 16))
XBE_MMX_LANES(pmulhuw, w, 4, (uint16_t)(((uint32_t)a.w[k] * b.w[k]) >> 16))
XBE_MMX_LANES(pmaddwd, d, 2, (uint32_t)(a.sw[2 * k] * b.sw[2 * k]) + (uint32_t)(a.sw[2 * k + 1] * b.sw[2 * k + 1]))
XBE_MMX_LANES(pcmpeqb, b, 8, a.b[k] == b.b[k] ? 0xFF : 0)
XBE_MMX_LANES(pcmpeqw, w, 4, a.w[k] == b.w[k] ? 0xFFFF : 0)
XBE_MMX_LANES(pcmpeqd, d, 2, a.d[k] == b.d[k] ? 0xFFFFFFFFu : 0)
XBE_MMX_LANES(pcmpgtb, b, 8, a.sb[k] > b.sb[k] ? 0xFF : 0)
XBE_MMX_LANES(pcmpgtw, w, 4, a.sw[k] > b.sw[k] ? 0xFFFF : 0)
XBE_MMX_LANES(pcmpgtd, d, 2, a.sd[k] > b.sd[k] ? 0xFFFFFFFFu : 0)
XBE_MMX_LANES(pavgb, b, 8, (uint8_t)((a.b[k] + b.b[k] + 1) >> 1))
XBE_MMX_LANES(pavgw, w, 4, (uint16_t)((a.w[k] + b.w[k] + 1) >> 1))
XBE_MMX_LANES(pmaxsw, sw, 4, a.sw[k] > b.sw[k] ? a.sw[k] : b.sw[k])
XBE_MMX_LANES(pminsw, sw, 4, a.sw[k] < b.sw[k] ? a.sw[k] : b.sw[k])
XBE_MMX_LANES(pmaxub, b, 8, a.b[k] > b.b[k] ? a.b[k] : b.b[k])
XBE_MMX_LANES(pminub, b, 8, a.b[k] < b.b[k] ? a.b[k] : b.b[k])
XBE_MMX_LANES(punpcklbw, b, 8, (k & 1) ? b.b[k >> 1] : a.b[k >> 1])
XBE_MMX_LANES(punpckhbw, b, 8, (k & 1) ? b.b[4 + (k >> 1)] : a.b[4 + (k >> 1)])
XBE_MMX_LANES(punpcklwd, w, 4, (k & 1) ? b.w[k >> 1] : a.w[k >> 1])
XBE_MMX_LANES(punpckhwd, w, 4, (k & 1) ? b.w[2 + (k >> 1)] : a.w[2 + (k >> 1)])
XBE_MMX_LANES(punpckldq, d, 2, k ? b.d[0] : a.d[0])
XBE_MMX_LANES(punpckhdq, d, 2, k ? b.d[1] : a.d[1])
XBE_MMX_LANES(packsswb, sb, 8, xbe_sat_s8(k < 4 ? a.sw[k] : b.sw[k - 4]))
XBE_MMX_LANES(packuswb, b, 8, xbe_sat_u8(k < 4 ? a.sw[k] : b.sw[k - 4]))
XBE_MMX_LANES(packssdw, sw, 4, xbe_sat_s16(k < 2 ? (a.sd[k] > 32767 ? 32767 : a.sd[k] < -32768 ? -32768 : a.sd[k]) : (b.sd[k - 2] > 32767 ? 32767 : b.sd[k - 2] < -32768 ? -32768 : b.sd[k - 2])))
static inline uint64_t mmx_pand(uint64_t a, uint64_t b) { return a & b; }
static inline uint64_t mmx_pandn(uint64_t a, uint64_t b) { return ~a & b; }
static inline uint64_t mmx_por(uint64_t a, uint64_t b) { return a | b; }
static inline uint64_t mmx_pxor(uint64_t a, uint64_t b) { return a ^ b; }
static inline uint64_t mmx_psadbw(uint64_t qa, uint64_t qb) {
    XMm a = {.q = qa}, b = {.q = qb};
    uint32_t s = 0;
    for (int k = 0; k < 8; k++) s += a.b[k] > b.b[k] ? a.b[k] - b.b[k] : b.b[k] - a.b[k];
    return s;
}
#define XBE_MMX_SHIFT(name, lane, n, bits, expr)                                                            \
    static inline uint64_t mmx_##name(uint64_t qa, uint64_t c) {                                          \
        XMm a = {.q = qa}, r;                                                                              \
        for (int k = 0; k < n; k++) r.lane[k] = (expr);                                                    \
        return r.q;                                                                                        \
    }
XBE_MMX_SHIFT(psllw, w, 4, 16, c > 15 ? 0 : (uint16_t)(a.w[k] << c))
XBE_MMX_SHIFT(pslld, d, 2, 32, c > 31 ? 0 : a.d[k] << c)
XBE_MMX_SHIFT(psrlw, w, 4, 16, c > 15 ? 0 : (uint16_t)(a.w[k] >> c))
XBE_MMX_SHIFT(psrld, d, 2, 32, c > 31 ? 0 : a.d[k] >> c)
XBE_MMX_SHIFT(psraw, sw, 4, 16, (int16_t)(a.sw[k] >> (c > 15 ? 15 : c)))
XBE_MMX_SHIFT(psrad, sd, 2, 32, a.sd[k] >> (c > 31 ? 31 : c))
static inline uint64_t mmx_psllq(uint64_t a, uint64_t c) { return c > 63 ? 0 : a << c; }
static inline uint64_t mmx_psrlq(uint64_t a, uint64_t c) { return c > 63 ? 0 : a >> c; }
static inline uint64_t mmx_pshufw(uint64_t qa, uint8_t im) {
    XMm a = {.q = qa}, r;
    for (int k = 0; k < 4; k++) r.w[k] = a.w[(im >> (2 * k)) & 3];
    return r.q;
}
static inline uint32_t mmx_pmovmskb(uint64_t qa) {
    XMm a = {.q = qa};
    uint32_t m = 0;
    for (int k = 0; k < 8; k++) m |= (uint32_t)(a.b[k] >> 7) << k;
    return m;
}

#define XBE_RC(N, T)                                                                                         \
    XBE_HOT T rcl##N(XFlags *fl, T a, uint8_t c) {                                                           \
        c = (c & 31) % (N + 1);                                                                              \
        for (; c; c--) { uint8_t out = (a >> (N - 1)) & 1; a = (T)((a << 1) | fl->cf); fl->cf = out; }      \
        fl->of = ((a >> (N - 1)) & 1) ^ fl->cf;                                                              \
        return a;                                                                                            \
    }                                                                                                        \
    XBE_HOT T rcr##N(XFlags *fl, T a, uint8_t c) {                                                           \
        c = (c & 31) % (N + 1);                                                                              \
        if (c) fl->of = ((a >> (N - 1)) & 1) ^ fl->cf;                                                       \
        for (; c; c--) { uint8_t out = a & 1; a = (T)((a >> 1) | ((T)fl->cf << (N - 1))); fl->cf = out; }   \
        return a;                                                                                            \
    }                                                                                                        \
    XBE_HOT T shld##N(XFlags *fl, T a, T b, uint8_t c) {                                                     \
        c &= 31; if (!c) return a;                                                                           \
        if (c > N) return a;                                                         \
        uint64_t w = ((uint64_t)a << N) | b;                                                                 \
        T r = (T)(w >> (N - c));                                                                             \
        fl->cf = (a >> (N - c)) & 1;                                                                         \
        fl->of = ((r ^ a) >> (N - 1)) & 1;                                                                   \
        fl->zf = r == 0; fl->sf = (r >> (N - 1)) & 1; fl->pf = xbe_parity((uint8_t)r);                       \
        return r;                                                                                            \
    }                                                                                                        \
    XBE_HOT T shrd##N(XFlags *fl, T a, T b, uint8_t c) {                                                     \
        c &= 31; if (!c) return a;                                                                           \
        if (c > N) return a;                                                                                 \
        uint64_t w = ((uint64_t)b << N) | a;                                                                 \
        T r = (T)(w >> c);                                                                                   \
        fl->cf = (a >> (c - 1)) & 1;                                                                         \
        fl->of = ((r ^ a) >> (N - 1)) & 1;                                                                   \
        fl->zf = r == 0; fl->sf = (r >> (N - 1)) & 1; fl->pf = xbe_parity((uint8_t)r);                       \
        return r;                                                                                            \
    }
XBE_RC(8, uint8_t)
XBE_RC(16, uint16_t)
XBE_RC(32, uint32_t)

XBE_HOT uint32_t xbe_bsf(XFlags *fl, uint32_t d, uint32_t s) { fl->zf = s == 0; return s ? (uint32_t)__builtin_ctz(s) : d; }
XBE_HOT uint32_t xbe_bsr(XFlags *fl, uint32_t d, uint32_t s) { fl->zf = s == 0; return s ? 31u - (uint32_t)__builtin_clz(s) : d; }
static inline void idiv8(CPUContext *ctx, uint8_t s) {
    if (!s) { xbe_trap(ctx, 0, "divide by zero"); return; }
    int16_t n = (int16_t)ctx->eax.w;
    ctx->eax.b.l = (uint8_t)(int8_t)(n / (int8_t)s); ctx->eax.b.h = (uint8_t)(int8_t)(n % (int8_t)s);
}
static inline void idiv16(CPUContext *ctx, uint16_t s) {
    if (!s) { xbe_trap(ctx, 0, "divide by zero"); return; }
    int32_t n = (int32_t)(((uint32_t)ctx->edx.w << 16) | ctx->eax.w);
    ctx->eax.w = (uint16_t)(n / (int16_t)s); ctx->edx.w = (uint16_t)(n % (int16_t)s);
}
extern __thread int xbe_cli;
void xbe_sti(CPUContext *ctx);
XBE_HOT uint32_t xbe_eflags(CPUContext *ctx, const XFlags *fl) {
    return (xbe_cli ? 0x002u : 0x202u) | fl->cf | fl->pf << 2 | fl->af << 4 | fl->zf << 6 | fl->sf << 7 | ctx->df << 10 | fl->of << 11;
}
XBE_HOT void xbe_set_eflags(CPUContext *ctx, XFlags *fl, uint32_t f) {
    fl->cf = f & 1; fl->pf = f >> 2 & 1; fl->af = f >> 4 & 1; fl->zf = f >> 6 & 1; fl->sf = f >> 7 & 1;
    ctx->df = f >> 10 & 1; fl->of = f >> 11 & 1;
    if ((f & 0x200u) && xbe_cli) xbe_sti(ctx);
}

XBE_HOT uint32_t xbe_cmpf(float a, float b, int p) {
    int r;
    switch (p & 7) {
    case 0: r = a == b; break;
    case 1: r = a < b; break;
    case 2: r = a <= b; break;
    case 3: r = a != a || b != b; break;
    case 4: r = !(a == b); break;
    case 5: r = !(a < b); break;
    case 6: r = !(a <= b); break;
    default: r = a == a && b == b; break;
    }
    return r ? 0xFFFFFFFFu : 0;
}
XBE_HOT float xbe_rsqrt(float v) { return 1.0f / __builtin_sqrtf(v); }
XBE_HOT uint32_t xbe_movmskps(XmmReg x) { return (x.u[0] >> 31) | (x.u[1] >> 31) << 1 | (x.u[2] >> 31) << 2 | (x.u[3] >> 31) << 3; }

static inline double xbe_f80_read(uint32_t a) {
    uint64_t m = rd64(a); uint16_t se = rd16(a + 8);
    int e = se & 0x7FFF; double sign = (se & 0x8000) ? -1.0 : 1.0;
    if (e == 0 && m == 0) return sign * 0.0;
    if (e == 0x7FFF) return (m << 1) ? __builtin_nan("") : sign * __builtin_inf();
    return sign * __builtin_ldexp((double)m, e - 16383 - 63);
}
static inline void xbe_f80_write(uint32_t a, double v) {
    uint16_t se = __builtin_signbit(v) ? 0x8000 : 0; uint64_t m = 0;
    if (v != v) { se |= 0x7FFF; m = 0xC000000000000000ull; }
    else if (__builtin_isinf(v)) { se |= 0x7FFF; m = 0x8000000000000000ull; }
    else if (v != 0) {
        int e; double f = __builtin_frexp(__builtin_fabs(v), &e);
        m = (uint64_t)__builtin_ldexp(f, 64); se |= (uint16_t)(e - 1 + 16383);
    }
    wr64(a, m); wr16(a + 8, se);
}
static inline void xbe_fxam(CPUContext *ctx) {
    double v = ST(0); uint16_t c;
    if (v != v) c = 0x0100; else if (__builtin_isinf(v)) c = 0x0500; else if (v == 0) c = 0x4000; else c = 0x0400;
    if (__builtin_signbit(v)) c |= 0x0200;
    ctx->fsw = (uint16_t)((ctx->fsw & ~0x4700) | c);
}
static inline void xbe_fnsave(CPUContext *ctx, uint32_t a) {
    memset(xbe_membase + a, 0, 28);
    wr16(a, ctx->fcw); wr16(a + 4, xbe_fnstsw(ctx)); wr16(a + 8, 0);
    for (int k = 0; k < 8; k++) xbe_f80_write(a + 28 + 10 * k, ST(k));
    ctx->fcw = 0x037F; ctx->fsw = 0; ctx->ftop = 0;
}
static inline void xbe_frstor(CPUContext *ctx, uint32_t a) {
    ctx->fcw = rd16(a); uint16_t sw = rd16(a + 4);
    ctx->ftop = (sw >> 11) & 7; ctx->fsw = sw & ~0x3800;
    for (int k = 0; k < 8; k++) ST(k) = xbe_f80_read(a + 28 + 10 * k);
}
