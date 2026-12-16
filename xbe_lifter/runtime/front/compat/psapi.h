#pragma once
#ifdef _WIN32
#include_next <psapi.h>
#else
#include "windows.h"
#endif
