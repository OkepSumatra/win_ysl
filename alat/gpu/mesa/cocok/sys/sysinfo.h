/* ukuran RAM untuk Mesa di Windows. SPDX-License-Identifier: MIT */
#pragma once
#include <windows.h>
struct sysinfo { unsigned long long totalram; };
static inline int sysinfo(struct sysinfo *s) { MEMORYSTATUSEX m = {sizeof m}; GlobalMemoryStatusEx(&m); s->totalram = m.ullTotalPhys; return 0; }
