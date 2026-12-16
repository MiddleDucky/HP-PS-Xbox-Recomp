#ifndef HOST_AUDIO_H
#define HOST_AUDIO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HOST_AUDIO_RATE 48000

typedef struct host_audio_config {
    const char *who;
    int channels;
    int period_frames;
    int latency_ms;
    int start_frames;
} host_audio_config;

typedef struct host_audio_stream host_audio_stream;

host_audio_stream *host_audio_open(const host_audio_config *cfg);
void host_audio_close(host_audio_stream *s);

int host_audio_has_device(const host_audio_stream *s);
int host_audio_channels(const host_audio_stream *s);
int host_audio_period_frames(const host_audio_stream *s);

void host_audio_write_f32(host_audio_stream *s, const float *frames, int count);
void host_audio_write_s16(host_audio_stream *s, const int16_t *frames, int count);

int host_audio_room(host_audio_stream *s);

void host_audio_set_volume(float gain);

int host_audio_list_devices(void (*cb)(const char *name, void *user), void *user);

int host_audio_set_device(const char *name);

int host_audio_list_resamplers(void (*cb)(const char *name, void *user), void *user);
int host_audio_set_resampler(const char *name);

int host_audio_list_hrtfs(void (*cb)(const char *name, void *user), void *user);
int host_audio_set_hrtf(const char *name);

uint64_t host_audio_played(host_audio_stream *s);
uint64_t host_audio_consumed(host_audio_stream *s);
uint64_t host_audio_written(const host_audio_stream *s);
uint32_t host_audio_underruns(const host_audio_stream *s);

#ifdef __cplusplus
}
#endif

#endif
