#ifndef XBOXRECOMP_XAPI_PAD_H
#define XBOXRECOMP_XAPI_PAD_H

#include <stdint.h>
#include "../pad/pad.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XAPI_ERROR_SUCCESS              0u
#define XAPI_ERROR_INVALID_HANDLE       6u
#define XAPI_ERROR_IO_PENDING           997u
#define XAPI_ERROR_DEVICE_NOT_CONNECTED 1167u

typedef struct xapi_pad_config {
    uint32_t gamepad_type;
    uint32_t clear_types[8];
    uint32_t types_begin, types_end;

    int (*read)(int port, pad_state *s);
    void (*filter)(int port, pad_state *s);
    void (*rumble_filter)(int port, uint16_t *heavy, uint16_t *light);
    int (*rumble)(int port, uint16_t heavy, uint16_t light);
} xapi_pad_config;

void xapi_pad_setup(const xapi_pad_config *cfg);

int xapi_pad_enabled(void);

void     xapi_pad_init_devices(void);
uint32_t xapi_pad_open(uint32_t type, uint32_t port, uint32_t slot);
void     xapi_pad_close(uint32_t handle);
uint32_t xapi_pad_get_capabilities(uint32_t handle, uint32_t caps);
uint32_t xapi_pad_get_state(uint32_t handle, uint32_t state);
uint32_t xapi_pad_set_state(uint32_t handle, int port, uint32_t feedback, uint32_t caller);

int xapi_pad_handle_port(uint32_t handle);

int xapi_pad_last(int port, pad_state *s);

#ifdef __cplusplus
}
#endif

#endif
