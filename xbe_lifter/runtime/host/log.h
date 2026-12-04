#pragma once
#include <stdint.h>

enum { XLOG_CPU, XLOG_GPU, XLOG_APU, XLOG_N };

void xlog_open(void);
void xlog_close(void);
void xlog(int ch, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
int xlog_calls(void);

#define CPU_LOG(...) xlog(XLOG_CPU, __VA_ARGS__)
#define CPU_ERR(...) xlog(XLOG_CPU, "ERR " __VA_ARGS__)
#define GPU_LOG(...) xlog(XLOG_GPU, __VA_ARGS__)
#define GPU_ERR(...) xlog(XLOG_GPU, "ERR " __VA_ARGS__)
#define APU_LOG(...) xlog(XLOG_APU, __VA_ARGS__)
#define APU_ERR(...) xlog(XLOG_APU, "ERR " __VA_ARGS__)
