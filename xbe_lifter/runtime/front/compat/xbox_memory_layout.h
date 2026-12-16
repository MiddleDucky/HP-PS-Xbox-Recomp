#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
extern uint32_t g_xbox_image_lo, g_xbox_image_hi;
int xbox_PhysPassedThrough(uint32_t pa);
int xbox_ContiguousBlockOf(uint32_t va, uint32_t *start, uint32_t *size);
uint32_t xbox_HeapBlockSize(uint32_t va);
uint32_t xbox_worker_stack_top(int slot);
#define XBOX_WORKER_STACK_TOP(slot) xbox_worker_stack_top(slot)
#ifdef __cplusplus
}
#endif
