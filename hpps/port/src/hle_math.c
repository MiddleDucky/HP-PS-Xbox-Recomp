#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <stdint.h>
#include <xmmintrin.h>

#define RECOMP_GENERATED_CODE
#include "recomp/gen/recomp_types.h"

void sub_00158DAC(void)
{
    const uint32_t out = MEM32(g_esp + 4), a = MEM32(g_esp + 8), b = MEM32(g_esp + 12);
    const float *pa = (const float *)XBOX_PTR(a), *pb = (const float *)XBOX_PTR(b);
    const __m128 b0 = _mm_loadu_ps(pb), b1 = _mm_loadu_ps(pb + 4), b2 = _mm_loadu_ps(pb + 8), b3 = _mm_loadu_ps(pb + 12);
    __m128 r[4];
    for (int i = 0; i < 4; i++) {
        const __m128 ar = _mm_loadu_ps(pa + 4 * i);
        __m128 s = _mm_mul_ps(_mm_shuffle_ps(ar, ar, 0x00), b0);
        s = _mm_add_ps(s, _mm_mul_ps(_mm_shuffle_ps(ar, ar, 0x55), b1));
        s = _mm_add_ps(s, _mm_mul_ps(_mm_shuffle_ps(ar, ar, 0xAA), b2));
        s = _mm_add_ps(s, _mm_mul_ps(_mm_shuffle_ps(ar, ar, 0xFF), b3));
        r[i] = s;
    }
    float *po = (float *)XBOX_PTR(out);
    for (int i = 0; i < 4; i++) _mm_storeu_ps(po + 4 * i, r[i]);
    g_eax = out;
    g_ecx = out;
    g_esp += 4 + 12;
}
