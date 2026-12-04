#ifndef XBOXRECOMP_PAD_KEYS_H
#define XBOXRECOMP_PAD_KEYS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PAD_KEYS 256

enum { PAD_KEY_MOUSE1 = 0x01, PAD_KEY_MOUSE2 = 0x02, PAD_KEY_MOUSE3 = 0x04, PAD_KEY_MOUSE4 = 0x05,
       PAD_KEY_MOUSE5 = 0x06, PAD_KEY_ESCAPE = 0x1B };

void pad_keys_key(unsigned key, int down);
void pad_keys_mouse_move(long dx, long dy);
void pad_keys_release_all(void);

int pad_keys_held(unsigned key);

void pad_keys_mouse_tilt(unsigned sensitivity, int invert_y, float *x, float *y);

void pad_keys_capture_start(int binding);
int  pad_keys_capture_binding(void);
void pad_keys_capture_offer(unsigned key);
int  pad_keys_capture_take(uint32_t *key);
void pad_keys_capture_cancel(void);

const char *pad_key_name(unsigned key);
int pad_key_from_name(const char *name);

#ifdef __cplusplus
}
#endif

#endif
