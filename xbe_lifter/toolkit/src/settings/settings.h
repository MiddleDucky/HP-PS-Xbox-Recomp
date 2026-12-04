#ifndef XBOXRECOMP_SETTINGS_H
#define XBOXRECOMP_SETTINGS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum setting_kind {
    SETTING_U32,
    SETTING_BOOL,
    SETTING_NAME,
    SETTING_KEY,
    SETTING_TEXT,
} setting_kind;

typedef struct setting {
    const char *key;
    const char *env;
    setting_kind kind;
    size_t offset;
    uint32_t lo, hi;
    const char *const *names;
    uint32_t n_names;
    const char *note;
    const uint32_t *values;
} setting;

typedef struct settings settings;

settings *settings_open(const char *path, const char *header, const setting *table, size_t count, void *data,
                        size_t size);

int settings_file_existed(const settings *s);

void settings_hold(settings *s, const char *key);
int settings_held(const settings *s, const char *key);

void settings_save(settings *s);

int settings_poll(settings *s);

const char *settings_format(const settings *s, const setting *e, const void *data, char *buf, size_t size);

#ifdef __cplusplus
}
#endif

#endif
