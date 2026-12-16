#pragma once
#include <stddef.h>
#define PROT_NONE 0
#define PROT_READ 1
#define PROT_WRITE 2
#define PROT_EXEC 4
#ifdef __cplusplus
extern "C" {
#endif
int mprotect(void *addr, size_t len, int prot);
#ifdef __cplusplus
}
#endif
