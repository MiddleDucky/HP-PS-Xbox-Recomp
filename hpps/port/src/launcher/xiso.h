#pragma once
#include "win32_posix.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    volatile LONG64 done;
    LONG64 total;
    volatile LONG cancel;
    WCHAR error[320];
} XisoProgress;

BOOL xiso_Find(const WCHAR* dir, WCHAR* image);

BOOL xiso_FindAny(const WCHAR* dir, WCHAR* image);

BOOL xiso_Extract(const WCHAR* image, const WCHAR* dir, XisoProgress* p);

#ifdef __cplusplus
}
#endif
