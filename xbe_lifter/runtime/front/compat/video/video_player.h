#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    int aspect;
    uint32_t fb_w, fb_h;
    int ov_on;
    const uint32_t *ov;
    uint32_t ov_w, ov_h;
    int ov_x, ov_y, ov_dw, ov_dh;
    uint32_t ov_version;
} XboxPresentInfo;
const char *const *xbox_FramebufferWindowVkExtensions(uint32_t *count);
int xbox_FramebufferWindowVkSurface(void *window, void *instance, void *surface_out);
void xbox_FramebufferWindowPixelSize(void *window, uint32_t *w, uint32_t *h);
void xbox_FramebufferWindowOverlayRead(void (*fn)(const XboxPresentInfo *pi, void *ctx), void *ctx);
void xbox_FramebufferWindowFlipped(void);
void xbox_FramebufferWindowSetPresenter(int (*fn)(void *, const XboxPresentInfo *));
#ifdef __cplusplus
}
#endif
