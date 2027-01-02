/* intip.exe <berkas>: menyimpan isi kernel Windows yang sedang berjalan ke <berkas> tanpa menjatuhkannya (live kernel dump). Dipakai untuk melihat kenapa antrean GPU berhenti. Jalankan sebagai SYSTEM. */
#include <windows.h>
#include <stdio.h>
struct kendali { ULONG versi, kode; ULONG_PTR p[4]; HANDLE berkas, batal; ULONG sifat, halaman; };
typedef LONG (NTAPI *ndc)(ULONG, PVOID, ULONG, PVOID, ULONG, PULONG);
int main(int c, char **v)
{
   if (c < 2) return 1;
   HANDLE t; TOKEN_PRIVILEGES p = {.PrivilegeCount = 1}; OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &t); LookupPrivilegeValueA(NULL, SE_DEBUG_NAME, &p.Privileges[0].Luid); p.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
   AdjustTokenPrivileges(t, FALSE, &p, 0, NULL, NULL); printf("hak %lu\n", GetLastError());
   HANDLE f = CreateFileA(v[1], GENERIC_ALL, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, NULL); if (f == INVALID_HANDLE_VALUE) { printf("berkas %lu\n", GetLastError()); return 2; }
   struct kendali k = {.versi = 1, .kode = 0x161, .berkas = f}; ULONG n = 0; ULONGLONG m = GetTickCount64(); ndc z = (ndc)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtSystemDebugControl");
   LONG r = z(37, &k, sizeof k, NULL, 0, &n); LARGE_INTEGER b = {0}; GetFileSizeEx(f, &b); CloseHandle(f); printf("hasil %08lx, %llu ms, %lld byte\n", r, GetTickCount64() - m, b.QuadPart); return r < 0;
}
