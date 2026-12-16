#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

extern __thread uint32_t g_eax, g_ecx, g_edx, g_esp, g_ebx, g_esi, g_edi, g_ebp, g_fs_base;
extern __thread uint32_t g_seh_ebp;
extern ptrdiff_t g_xbox_mem_offset;

#define XBOX_PTR(addr) ((uintptr_t)(uint32_t)(addr) + g_xbox_mem_offset)
#define MEM8(addr)  (*(volatile uint8_t *)XBOX_PTR(addr))
#define MEM16(addr) (*(volatile uint16_t *)XBOX_PTR(addr))
#define MEM32(addr) (*(volatile uint32_t *)XBOX_PTR(addr))
#define MEMF(addr)  (*(volatile float *)XBOX_PTR(addr))
