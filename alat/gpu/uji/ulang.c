/* ulang.exe: menyalakan ulang Windows langsung dari kernel (NtShutdownSystem), dipakai kalau shutdown biasa tertahan proses yang tidak bisa ditutup. Kernel tetap menulis isi cache ke disk dulu. Jalankan sebagai SYSTEM. */
#include <windows.h>
#include <stdio.h>
int main(void)
{
   HANDLE t; TOKEN_PRIVILEGES p = {.PrivilegeCount = 1}; OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &t); LookupPrivilegeValueA(NULL, SE_SHUTDOWN_NAME, &p.Privileges[0].Luid); p.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED; AdjustTokenPrivileges(t, FALSE, &p, 0, NULL, NULL);
   HANDLE v = CreateFileA("\\\\.\\C:", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL); if (v != INVALID_HANDLE_VALUE) { printf("simpan %d\n", FlushFileBuffers(v)); CloseHandle(v); } fflush(stdout);
   LONG (NTAPI *n)(int) = (void *)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtShutdownSystem"); printf("%08lx\n", n(1)); return 0;
}
