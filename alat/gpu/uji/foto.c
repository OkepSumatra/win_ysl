/* foto.exe <berkas.bmp>: memotret layar lewat GDI, untuk memeriksa hasil gambar dari PC. SPDX-License-Identifier: MIT */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
int main(int n, char **v) {
    SetProcessDPIAware(); int l = GetSystemMetrics(SM_CXSCREEN), t = GetSystemMetrics(SM_CYSCREEN), b = (l * 3 + 3) & ~3; HDC s = GetDC(NULL), m = CreateCompatibleDC(s); BITMAPINFO i = {{sizeof i.bmiHeader, l, t, 1, 24, BI_RGB}}; void *d; HBITMAP h = CreateDIBSection(s, &i, DIB_RGB_COLORS, &d, NULL, 0); SelectObject(m, h);
    LARGE_INTEGER a, z, f; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a); BOOL r = BitBlt(m, 0, 0, l, t, s, 0, 0, SRCCOPY | CAPTUREBLT); GdiFlush(); QueryPerformanceCounter(&z); CURSORINFO c = {sizeof c}; if (GetCursorInfo(&c) && c.flags & CURSOR_SHOWING) DrawIcon(m, c.ptScreenPos.x, c.ptScreenPos.y, c.hCursor);
    BITMAPFILEHEADER k = {0x4D42, (DWORD)(sizeof k + sizeof i.bmiHeader + b * t), 0, 0, sizeof k + sizeof i.bmiHeader}; FILE *o = fopen(n > 1 ? v[1] : "foto.bmp", "wb"); if (!o) return 1; fwrite(&k, 1, sizeof k, o); fwrite(&i.bmiHeader, 1, sizeof i.bmiHeader, o); fwrite(d, 1, (size_t)b * t, o); fclose(o);
    printf("%dx%d, %s, %.1f ms\n", l, t, r ? "ok" : "gagal", (double)(z.QuadPart - a.QuadPart) * 1000 / (double)f.QuadPart); return 0;
}
