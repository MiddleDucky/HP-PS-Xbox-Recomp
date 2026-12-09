#ifndef XGPU_H
#define XGPU_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct XgpuConfig {
    void *hwnd;
    void *hinstance;
    uint32_t guest_w;
    uint32_t guest_h;
    float scale;
    int vsync;
    int validation;
    const char *cache_dir;
    uint32_t aniso;
    const char *const *(*vk_extensions)(uint32_t *count);
    int (*vk_surface)(void *window, void *instance, void *surface_out);
    void (*pixel_size)(void *window, uint32_t *w, uint32_t *h);
    int (*mem_watch)(const void *p, size_t n);
    int (*mem_clean)(const void *p, size_t n);
    uint64_t (*mem_stamp)(const void *p, size_t n);
    uint32_t msaa;
    float scale_x;
} XgpuConfig;

typedef struct XgpuSurface {
    uint32_t data;
    uint32_t width;
    uint32_t height;
    const void *host;
} XgpuSurface;

typedef struct XgpuViewport {
    uint32_t x, y, w, h;
    float min_z, max_z;
} XgpuViewport;

enum {
    XGPU_CLEAR_ZBUFFER = 0x01,
    XGPU_CLEAR_STENCIL = 0x02,
    XGPU_CLEAR_TARGET_R = 0x10,
    XGPU_CLEAR_TARGET_G = 0x20,
    XGPU_CLEAR_TARGET_B = 0x40,
    XGPU_CLEAR_TARGET_A = 0x80,
    XGPU_CLEAR_TARGET = 0xF0,
};

typedef struct XgpuTexture {
    uint32_t data;
    const void *host;
    uint32_t format;
    uint32_t size;
    const uint32_t *palette;
} XgpuTexture;

typedef struct XgpuStage {
    XgpuTexture tex;
    uint32_t tss[32];
    float matrix[16];
} XgpuStage;

typedef struct XgpuAttr {
    const uint8_t *data;
    uint32_t stride;
    uint32_t format;
} XgpuAttr;

typedef struct XgpuProgram {
    uint32_t ninsn;
    const uint32_t *code;
    const float *consts;
    XgpuAttr attr[16];
} XgpuProgram;

typedef struct XgpuDraw {
    XgpuSurface rt, zs;
    XgpuViewport vp;
    uint32_t prim;
    uint32_t start, count;
    const uint16_t *indices;
    int32_t base_vertex;
    uint32_t vertex_shader;
    const uint8_t *vertices;
    uint32_t stride;
    uint32_t rs[166];
    XgpuStage stages[4];
    float world[16], view[16], proj[16];
    float material[17];
    uint32_t lights[8][26];
    uint32_t light_enable;
    float zscale;
    float ss_offset[2];
    uint32_t pixel_program;
    const XgpuProgram *program;
    float pos_scale[2];
    float squeeze;
    uint32_t squeeze_anchored;
    float squeeze_x_at, squeeze_y, squeeze_y_at;
    float clip[4];
} XgpuDraw;

int xgpu_draw(const XgpuDraw *d);

int xgpu_init(const XgpuConfig *cfg);
const char *xgpu_device_desc(void);
void xgpu_shutdown(void);

void xgpu_clear(const XgpuSurface *rt, const XgpuSurface *zs, const XgpuViewport *vp,
                uint32_t count, const int32_t *rects, uint32_t flags, uint32_t argb,
                float z, uint32_t stencil);

void xgpu_copy(const XgpuSurface *src, const XgpuSurface *dst, uint32_t count, const int32_t *rects,
               const int32_t *points);

void xgpu_native_layer(const XgpuSurface *rt, int on);

void xgpu_overlay(const uint32_t *xrgb, uint32_t w, uint32_t h, int32_t x, int32_t y, int32_t dw, int32_t dh,
                  uint32_t version);

void xgpu_gamma(const uint8_t *ramp);

typedef struct XgpuTexInfo {
    uint32_t data;
    uint32_t code;
    uint32_t width, height, levels;
    uint32_t cube;
    uint32_t linear;
    uint32_t dxt;
    const void *level0;
    uint32_t level0_bytes;
    const uint32_t *palette;
} XgpuTexInfo;
typedef struct XgpuTexImage {
    uint32_t width, height;
    const void *bgra;
} XgpuTexImage;
typedef struct XgpuTexHooks {
    const void *(*match)(const XgpuTexInfo *t);
    int (*replace)(const void *tag, const XgpuTexInfo *t, XgpuTexImage *out);
    void (*edit)(const void *tag, const XgpuTexInfo *t, uint32_t face, uint32_t level, uint32_t w, uint32_t h,
                 void *pixels, uint32_t bytes);
    uint32_t (*version)(const void *tag);
    uint32_t (*rematch)(void);
} XgpuTexHooks;
void xgpu_set_texture_hooks(const XgpuTexHooks *hooks);

void xgpu_texture_pack(const char *load_dir, const char *dump_dir, int load, int dump);
void xgpu_texture_pack_reload(void);
uint32_t xgpu_texture_pack_counts(uint32_t *found, uint32_t *dumped);
#define XGPU_HAS_TEXTURE_PACK 1

void xgpu_per_pixel_lighting(int on, float soften);

void xgpu_refraction_reject(int on);
void xgpu_reduce_partial_copies(int on);
void xgpu_water_keeps_sprites(float height);
#define XGPU_HAS_WATER_KEEPS_SPRITES 1

void xgpu_water_reflect_near(float margin);
void xgpu_water_no_reflection(int on);
#define XGPU_HAS_WATER_NO_REFLECTION 1
#define XGPU_HAS_WATER_REFLECT_NEAR 1
void xgpu_water_clean(float margin);
#define XGPU_HAS_WATER_CLEAN 1

typedef struct XgpuPost {
    float sharpen;
    float saturation;
    float vibrance;
    float warmth;
    float vignette;
    float grain;
    float brightness;
    float contrast;
    float colour[12];
    int smaa;
    int fsr;
    float fsr_sharpness;
} XgpuPost;
void xgpu_post(const XgpuPost *p);

void xgpu_capture(const char *dir);

typedef struct XgpuVkInfo {
    void *instance, *physical_device, *device, *queue, *descriptor_pool;
    uint32_t queue_family, window_format, image_count;
    void *(*proc)(const char *name);
} XgpuVkInfo;
int xgpu_vk_info(XgpuVkInfo *out);

typedef void (*XgpuUiFn)(void *command_buffer, void *ctx);
void xgpu_set_ui(XgpuUiFn fn, void *ctx);

typedef struct XgpuStats {
    double gpu_ms;
    uint32_t frames;
    float vram_mb, vram_budget_mb;
} XgpuStats;
int xgpu_stats(XgpuStats *out);

void xgpu_present(const XgpuSurface *front, int pillarbox);

void xgpu_set_vsync(int on);
void xgpu_present_crop(const float *xywh);
int xgpu_window_to_frame(float wx, float wy, float *fx, float *fy);
int xgpu_frame_to_window(float fx, float fy, float *wx, float *wy);

int xgpu_read_back(const XgpuSurface *rt, void *dst, uint32_t pitch);

void xgpu_set_scale(float scale);
void xgpu_set_scale_xy(float scale_x, float scale_y);
void xgpu_set_aniso(uint32_t aniso);
void xgpu_set_msaa(uint32_t samples);
enum { XGPU_DLOG_CALLS = 1, XGPU_DLOG_CHECK = 2 };
void xgpu_set_debug_log(uint32_t parts, void (*fn)(const char *line));
#define XGPU_HAS_DEBUG_LOG 1
#ifdef __cplusplus
}
#endif

#endif
