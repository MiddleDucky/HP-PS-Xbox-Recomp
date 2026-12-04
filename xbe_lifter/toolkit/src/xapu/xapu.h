#ifndef XAPU_H
#define XAPU_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XAPU_MMIO_BASE 0xFE800000u
#define XAPU_MMIO_SIZE 0x00080000u

int xapu_enabled(void);
int xapu_init(void);

int xapu_handle_trap(void *ctx, uint32_t xbox_va, int is_write);

void xapu_set_fast_forward(int (*active)(void));
void xapu_set_mute(int (*muted)(void));
void xapu_set_mute_stale(int on);
void xapu_rush_since(uint32_t t0_ms);

int xapu_spdif_supported(void);
int xapu_spdif_open_early(void);
const char *xapu_spdif_default_output(void);

uint32_t xapu_read(uint32_t off, int size);
void xapu_write(uint32_t off, uint32_t val, int size);

#ifdef __cplusplus
}
#endif

#endif
