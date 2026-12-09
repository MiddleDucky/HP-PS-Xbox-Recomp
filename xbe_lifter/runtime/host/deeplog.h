#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    XDEEP_KERNEL = 1u << 0,
    XDEEP_FILE = 1u << 1,
    XDEEP_MEM = 1u << 2,
    XDEEP_HLE = 1u << 3,
    XDEEP_D3D = 1u << 4,
    XDEEP_DRAW = 1u << 5,
    XDEEP_PUSH = 1u << 6,
    XDEEP_XGPU = 1u << 7,
    XDEEP_CHECK = 1u << 8,
    XDEEP_CPU = XDEEP_KERNEL | XDEEP_FILE | XDEEP_MEM | XDEEP_HLE,
    XDEEP_GPU = XDEEP_D3D | XDEEP_DRAW | XDEEP_PUSH | XDEEP_XGPU,
    XDEEP_ALL = XDEEP_CPU | XDEEP_GPU | XDEEP_CHECK,
};

extern volatile uint32_t g_deep;

void xdeep_init(void);
uint32_t xdeep_get(void);
void xdeep_set(uint32_t parts);
void xdeep_gpu_frames(uint32_t frames);
void xdeep_frame(void);
uint32_t xdeep_frame_no(void);
const char *xdeep_part_list(uint32_t parts, char *out, unsigned n);
const char *xdeep_name(uint32_t va);
int xdeep_ram(uint32_t va, uint32_t n);
void xdeep_dwords(uint32_t va, unsigned n, char *out, unsigned outn);
int xdeep_string(uint32_t va, char *out, unsigned n);
uint64_t xdeep_hash(const void *p, uint32_t n);
int xdeep_budget(uint32_t bytes);

#ifdef __cplusplus
}
#endif
