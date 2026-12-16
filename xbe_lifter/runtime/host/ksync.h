#pragma once
#include <stdint.h>
#include "host.h"

int64_t ktime_now(void);
int64_t ktimeout_deadline(uint32_t plarge);
int64_t kmono_ns(void);

int kwait(int (*ready)(void *arg), void *arg, int64_t deadline_ns);
void kwake(void);

enum {
    KOBJ_NOTIFICATION_EVENT = 0,
    KOBJ_SYNCHRONIZATION_EVENT = 1,
    KOBJ_MUTANT = 2,
    KOBJ_SEMAPHORE = 5,
    KOBJ_THREAD = 6,
    KOBJ_TIMER_NOTIFICATION = 8,
    KOBJ_TIMER_SYNCHRONIZATION = 9,
};
#define DH_TYPE(o) rd8(o)
#define DH_SIGNAL(o) ((int32_t)rd32((o) + 4))
#define DH_SET_SIGNAL(o, v) wr32((o) + 4, (uint32_t)(v))

NTSTATUS kwait_object(uint32_t obj, int64_t deadline_ns);
uint32_t khandle_object(uint32_t handle);
