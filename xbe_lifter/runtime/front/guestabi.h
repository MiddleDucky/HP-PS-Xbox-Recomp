#pragma once
#include <stddef.h>
#include <stdint.h>
#include "host.h"

extern __thread uint32_t g_eax, g_ecx, g_edx, g_esp, g_ebx, g_esi, g_edi, g_ebp, g_fs_base;
extern __thread uint32_t g_seh_ebp;
extern ptrdiff_t g_xbox_mem_offset;
void guestabi_in(CPUContext *c);
void guestabi_out(CPUContext *c);
typedef void (*recomp_func_t)(void);
recomp_func_t recomp_lookup(uint32_t va);
