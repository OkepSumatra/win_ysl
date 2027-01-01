/* ram.exe [nama proses]: pemakaian RAM dalam satu baris, lalu proses terbesar. SPDX-License-Identifier: MIT */
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <stdio.h>
struct p { char n[64]; SIZE_T ws, pv; DWORD id; } P[512];
static int b(const void *x, const void *y) { SIZE_T a = ((struct p *)x)->pv, c = ((struct p *)y)->pv; return a < c ? 1 : a > c ? -1 : 0; }
int main(void) {
   PERFORMANCE_INFORMATION i = {sizeof i}; GetPerformanceInfo(&i, sizeof i); SYSTEMTIME t; GetLocalTime(&t); double h = i.PageSize / 1048576.0;
   printf("%02d:%02d:%02d bebas %.0f MB, commit %.0f MB, kolam tetap %.0f MB, kolam halaman %.0f MB, cache %.0f MB, proses %lu\n", t.wHour, t.wMinute, t.wSecond, i.PhysicalAvailable * h, i.CommitTotal * h, i.KernelNonpaged * h, i.KernelPaged * h, i.SystemCache * h, i.ProcessCount);
   HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); PROCESSENTRY32 e = {sizeof e}; int n = 0; SIZE_T jp = 0, jw = 0;
   for (BOOL r = Process32First(s, &e); r && n < 512; r = Process32Next(s, &e)) { HANDLE q = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID); PROCESS_MEMORY_COUNTERS_EX m = {sizeof m}; if (q && GetProcessMemoryInfo(q, (void *)&m, sizeof m)) { lstrcpynA(P[n].n, e.szExeFile, 64); P[n].ws = m.WorkingSetSize; P[n].pv = m.PrivateUsage; P[n].id = e.th32ProcessID; jp += m.PrivateUsage; jw += m.WorkingSetSize; n++; } if (q) CloseHandle(q); }
   qsort(P, n, sizeof *P, b); printf("jumlah pribadi %.0f MB, jumlah kerja %.0f MB\n", jp / 1048576.0, jw / 1048576.0); for (int k = 0; k < n && k < 9; k++) printf("  %-28s %6lu  pribadi %5.0f MB  kerja %5.0f MB\n", P[k].n, P[k].id, P[k].pv / 1048576.0, P[k].ws / 1048576.0); return 0;
}
