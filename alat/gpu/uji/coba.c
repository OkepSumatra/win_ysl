/* coba.exe: menyuruh ujigpu.sys menguji GPU lalu menampilkan catatannya. Pakai: coba.exe [pilihan]   1 = gambar ke layar, 2 = kecepatan di tiap clock, 0 = hanya uji dasar. SPDX-License-Identifier: MIT */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "pintu.h"
int main(int n, char **v) {
    HANDLE h = CreateFileA("\\\\.\\YslGpu", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL); if (h == INVALID_HANDLE_VALUE) { printf("driver ujigpu belum jalan (%lu)\n", GetLastError()); return 2; }
    uint32_t p = n > 1 ? strtoul(v[1], NULL, 0) : 3; int32_t r = -1; DWORD d; if (!DeviceIoControl(h, Y_UJI, &p, 4, &r, 4, &d, NULL)) { printf("perintah uji gagal (%lu)\n", GetLastError()); return 3; }
    CloseHandle(h); char j[MAX_PATH]; GetWindowsDirectoryA(j, sizeof j - 32); lstrcatA(j, "\\Temp\\ujigpu.log"); FILE *f = fopen(j, "rb"); if (f) { char b[4096]; size_t k; while ((k = fread(b, 1, sizeof b, f))) fwrite(b, 1, k, stdout); fclose(f); }
    printf("\nHASIL UJI GPU: %s (%d)\n", r ? "GAGAL" : "BERHASIL", (int)r); return r != 0;
}
