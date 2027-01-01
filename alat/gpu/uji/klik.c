/* klik.exe: menekan tombol dan mengetuk layar di sesi yang sedang aktif, untuk uji jarak jauh. klik.exe k:ctrl+shift+esc t:1500 c:120,300 d:120,300 r:120,300 g:200,900,200,300 (geser) x:teks   SPDX-License-Identifier: MIT */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static WORD kode(const char *n) { static const struct { const char *n; WORD v; } K[] = {{"ctrl", VK_CONTROL}, {"shift", VK_SHIFT}, {"alt", VK_MENU}, {"win", VK_LWIN}, {"esc", VK_ESCAPE}, {"enter", VK_RETURN}, {"tab", VK_TAB}, {"spasi", VK_SPACE}, {"atas", VK_UP}, {"bawah", VK_DOWN}, {"kiri", VK_LEFT}, {"kanan", VK_RIGHT}, {"end", VK_END}, {"home", VK_HOME}, {"f4", VK_F4}}; for (unsigned i = 0; i < sizeof K / sizeof *K; i++) if (!strcmp(n, K[i].n)) return K[i].v; return (WORD)(VkKeyScanA(n[0]) & 255); }
static void tombol(WORD v, int lepas) { INPUT i = {.type = INPUT_KEYBOARD}; i.ki.wVk = v; i.ki.dwFlags = lepas ? KEYEVENTF_KEYUP : 0; SendInput(1, &i, sizeof i); Sleep(20); }
static void tikus(int x, int y, DWORD f) { INPUT i = {.type = INPUT_MOUSE}; i.mi.dx = (LONG)((x * 65536LL + 32768) / GetSystemMetrics(SM_CXSCREEN)); i.mi.dy = (LONG)((y * 65536LL + 32768) / GetSystemMetrics(SM_CYSCREEN)); i.mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_MOVE | f; UINT n = SendInput(1, &i, sizeof i); if (!n) printf("SendInput gagal %lu\n", GetLastError()); Sleep(30); }
int main(int n, char **v) {
   HDESK d = OpenInputDesktop(0, FALSE, GENERIC_ALL); if (d) SetThreadDesktop(d); else printf("meja masukan tidak bisa dibuka: %lu\n", GetLastError());
   for (int i = 1; i < n; i++) {
      char *a = v[i], j = a[0]; int x = 0, y = 0, u = 0, w = 0; if (a[1] != ':') continue; a += 2;
      if (j == 't') Sleep((DWORD)atoi(a));
      else if (j == 'k') { WORD k[8]; int m = 0; for (char *t = strtok(a, "+"); t && m < 8; t = strtok(NULL, "+")) k[m++] = kode(t); for (int q = 0; q < m; q++) tombol(k[q], 0); while (m--) tombol(k[m], 1); }
      else if (j == 'x') for (; *a; a++) { SHORT s = VkKeyScanA(*a); if (s & 256) tombol(VK_SHIFT, 0); tombol((WORD)(s & 255), 0); tombol((WORD)(s & 255), 1); if (s & 256) tombol(VK_SHIFT, 1); }
      else if (sscanf(a, "%d,%d,%d,%d", &x, &y, &u, &w) >= 2) {
         DWORD t = j == 'r' ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN, l = j == 'r' ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP; tikus(x, y, 0); tikus(x, y, t);
         if (j == 'g') for (int q = 1; q <= 20; q++) tikus(x + (u - x) * q / 20, y + (w - y) * q / 20, 0), x += 0; if (j == 'g') tikus(u, w, l); else tikus(x, y, l); if (j == 'd') { tikus(x, y, t); tikus(x, y, l); } }
   }
   return 0;
}
