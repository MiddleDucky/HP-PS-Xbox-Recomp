#ifndef XBOXRECOMP_PAD_MAP_H
#define XBOXRECOMP_PAD_MAP_H

#include <stdint.h>
#include "../pad/pad.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    PAD_IN_A, PAD_IN_B, PAD_IN_X, PAD_IN_Y, PAD_IN_BLACK, PAD_IN_WHITE, PAD_IN_LT, PAD_IN_RT,
    PAD_IN_UP, PAD_IN_DOWN, PAD_IN_LEFT, PAD_IN_RIGHT, PAD_IN_START, PAD_IN_BACK, PAD_IN_LTHUMB, PAD_IN_RTHUMB,
    PAD_INPUTS,
    PAD_IN_NONE = PAD_INPUTS
};

#define PAD_MAP_SOURCES 3
#define PAD_DIGITAL_THRESHOLD 30

typedef struct pad_map {
    int use_pad;
    uint8_t from[PAD_INPUTS][PAD_MAP_SOURCES];
    unsigned deadzone[2];
    unsigned response[2];
    int invert_x, invert_y;
    int rumble;
    unsigned rumble_strength;
} pad_map;

void pad_map_default(pad_map *m);

void pad_inputs_get(const pad_state *s, uint8_t in[PAD_INPUTS]);
void pad_inputs_put(pad_state *s, const uint8_t in[PAD_INPUTS]);

void pad_map_buttons(const pad_map *m, const uint8_t in[PAD_INPUTS], uint8_t out[PAD_INPUTS]);

void pad_stick_shape(int16_t *x, int16_t *y, unsigned deadzone, unsigned response);

int16_t pad_axis(float v);

void pad_map_invert(const pad_map *m, pad_state *s);

void pad_map_rumble(const pad_map *m, uint16_t *heavy, uint16_t *light);

#ifdef __cplusplus
}
#endif

#endif
