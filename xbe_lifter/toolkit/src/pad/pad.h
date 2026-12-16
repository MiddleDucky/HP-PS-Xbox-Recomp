#ifndef XBOXRECOMP_PAD_H
#define XBOXRECOMP_PAD_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PAD_PORTS 4

typedef struct pad_state {
    uint16_t buttons;
    uint8_t  analog[8];
    int16_t  lx, ly;
    int16_t  rx, ry;
} pad_state;

#define PAD_DPAD_UP     0x0001
#define PAD_DPAD_DOWN   0x0002
#define PAD_DPAD_LEFT   0x0004
#define PAD_DPAD_RIGHT  0x0008
#define PAD_START       0x0010
#define PAD_BACK        0x0020
#define PAD_LEFT_THUMB  0x0040
#define PAD_RIGHT_THUMB 0x0080

enum { PAD_A, PAD_B, PAD_X, PAD_Y, PAD_BLACK, PAD_WHITE, PAD_LTRIGGER, PAD_RTRIGGER };

enum pad_backend { PAD_BACKEND_NONE, PAD_BACKEND_SDL3, PAD_BACKEND_XINPUT };

void pad_init(void);
enum pad_backend pad_backend(void);

int pad_read(int port, pad_state *s, uint32_t *packet);

int pad_rumble(int port, uint16_t heavy, uint16_t light);

uint32_t pad_connected(void);

const char *pad_name(int port);

#ifdef __cplusplus
}
#endif

#endif
