/* sdbeban.exe <detik> [utas]: membaca kartu SD acak 4-64 KiB langsung dari perangkatnya (tanpa cache, tidak pernah menulis) dan melaporkan kecepatan, jeda terlama, dan pembacaan yang gagal atau tersendat. Untuk menguji kestabilan jalur kartu SD. */
#include <windows.h>
#include <winioctl.h>
#include <stdio.h>
static volatile LONG berhenti; static volatile LONG64 n, b, gagal, sendat, lama; static LONGLONG besar;
static DWORD WINAPI kerja(void *p)
{
   HANDLE h = CreateFileA("\\\\.\\PhysicalDrive0", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_FLAG_NO_BUFFERING, NULL); if (h == INVALID_HANDLE_VALUE) { printf("perangkat %lu\n", GetLastError()); return 1; }
   void *m = VirtualAlloc(NULL, 65536, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); unsigned long long x = 88172645463325252ull + (size_t)p * 7919; LARGE_INTEGER f, a, z; QueryPerformanceFrequency(&f);
   while (!berhenti) {
      x ^= x << 13; x ^= x >> 7; x ^= x << 17; DWORD u = 4096u << (x >> 60 & 3), d = 0; if (u == 32768) u = 65536; LARGE_INTEGER o; o.QuadPart = (LONGLONG)(x % (unsigned long long)((besar - 65536) / 4096)) * 4096; OVERLAPPED v = {.Offset = o.LowPart, .OffsetHigh = (DWORD)o.HighPart};
      QueryPerformanceCounter(&a); BOOL ok = ReadFile(h, m, u, &d, &v); QueryPerformanceCounter(&z); LONGLONG us = (z.QuadPart - a.QuadPart) * 1000000 / f.QuadPart;
      if (!ok || d != u) { InterlockedIncrement64(&gagal); printf("  gagal di %lld: galat %lu\n", o.QuadPart, GetLastError()); } if (us > 300000) { InterlockedIncrement64(&sendat); SYSTEMTIME t; GetLocalTime(&t); printf("  %02d:%02d:%02d tersendat %lld ms di %lld\n", t.wHour, t.wMinute, t.wSecond, us / 1000, o.QuadPart); fflush(stdout); }
      InterlockedIncrement64(&n); InterlockedExchangeAdd64(&b, d); LONG64 l; while ((l = lama) < us && InterlockedCompareExchange64(&lama, us, l) != l) { }
   }
   return 0;
}
int main(int c, char **v)
{
   int s = c > 1 ? atoi(v[1]) : 20, t = c > 2 ? atoi(v[2]) : 4; HANDLE h = CreateFileA("\\\\.\\PhysicalDrive0", 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL); DISK_GEOMETRY_EX g; DWORD d; if (!DeviceIoControl(h, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, NULL, 0, &g, sizeof g, &d, NULL)) { printf("ukuran %lu\n", GetLastError()); return 1; }
   besar = g.DiskSize.QuadPart; HANDLE u[16]; if (t > 16) t = 16; for (int i = 0; i < t; i++) u[i] = CreateThread(NULL, 0, kerja, (void *)(size_t)(i + 1), 0, NULL); Sleep(s * 1000); berhenti = 1; WaitForMultipleObjects(t, u, TRUE, 90000);
   printf("%lld pembacaan, %.1f MB/dtk, jeda terlama %lld ms, tersendat >300 ms: %lld, gagal: %lld\n", n, b / 1e6 / s, lama / 1000, sendat, gagal); return gagal || sendat;
}
