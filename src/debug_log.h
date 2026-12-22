#pragma once

#ifdef HID_MERGER_DEBUG
#include <stdio.h>
#define LOG(...) printf(__VA_ARGS__)
#else
#define LOG(...) ((void) 0)
#endif
