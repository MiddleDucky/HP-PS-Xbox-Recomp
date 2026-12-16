#pragma once
#ifdef _WIN32
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
uint8_t *xw_guest_reserve(uint32_t ram_size);
void xw_guest_map(uint32_t at, uint32_t size, int64_t ram_off);
int64_t xw_thread_cpu_ns(pthread_t t);
int xw_thread_stack(pthread_t t, void **frames, int max);
void xw_describe_pc(const void *pc, char *out, size_t n);
void xw_install_fault_handler(int (*on_write)(const void *addr), void (*on_fatal)(const char *what, const void *addr));
int xw_folder_ignores_case(const char *dir);
_Noreturn void xw_quit(int code);
#endif
