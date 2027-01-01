/* adu.exe: mengadu penjadwal Windows dengan driver yslgpu. Beberapa utas mengirim pekerjaan GPU bertubi-tubi, yang lain terus membuat dan membuang memori (pekerjaan halaman, prioritas lebih tinggi, memaksa pemotongan antrean).
   adu.exe [detik] [utas penggambar] [utas memori]      Selesai sendiri; kalau penjadwalnya buntu, angkanya berhenti naik lalu Windows ikut beku. SPDX-License-Identifier: MIT */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef LONG NTSTATUS;
#include <d3dkmthk.h>
#include "bersama.h"
#include "ysl_wddm.h"
static volatile LONG berhenti, kiriman, memori, salah; static volatile LONG hidup[16];
static unsigned ganjil(uint32_t v) { v ^= v >> 16; v ^= v >> 8; v ^= v >> 4; return ~0x6996u >> (v & 15) & 1; }
static uint32_t pkt7(uint32_t op, uint32_t n) { return 7u << 28 | n | ganjil(n) << 15 | op << 16 | ganjil(op) << 23; }
static DWORD WINAPI gambar(void *a) {
   int no = (int)(intptr_t)a; struct ysl_kmd *k = ysl_kmd_wddm_buka(NULL); if (!k) { InterlockedIncrement(&salah); printf("utas %d: driver tidak mau dibuka\n", no); return 1; } struct ysl_mem ib, t; if (k->minta(k, 65536, YSL_PERINTAH, &ib) || k->minta(k, 65536, 0, &t)) { InterlockedIncrement(&salah); return 1; }
   uint32_t *p = ib.va; for (int i = 0; i < 2048; i += 8) { p[i] = pkt7(0x10, 7); for (int j = 1; j < 8; j++) p[i + j] = 0; }      /* CP_NOP */
   const struct ysl_mem *m[2] = {&ib, &t}; uint8_t w[2] = {0, 1}; struct ysl_ib b = {ib.gva, 2048}; uint32_t f = 0; unsigned r = (unsigned)no * 7919;
   while (!berhenti) { r = r * 1103515245 + 12345; int n = 1 + (r >> 16) % 4; for (int i = 0; i < n; i++) { if (k->kirim(k, &b, 1, m, w, 2, &f)) { InterlockedIncrement(&salah); printf("utas %d: kiriman ditolak\n", no); return 1; } InterlockedIncrement(&kiriman); } if (k->tunggu(k, f, 20000000000ull)) { InterlockedIncrement(&salah); printf("utas %d: pagar %u tidak pernah selesai\n", no, f); return 1; } InterlockedIncrement(&hidup[no]); if ((r >> 20) % 5 == 0) Sleep((r >> 24) % 6); }
   k->lepas(k, &t); k->lepas(k, &ib); k->tutup(k); return 0;
}
static DWORD WINAPI halaman(void *a) {
   int no = (int)(intptr_t)a; struct ysl_kmd *k = ysl_kmd_wddm_buka(NULL); if (!k) { InterlockedIncrement(&salah); return 1; } struct ysl_mem ib; if (k->minta(k, 65536, YSL_PERINTAH, &ib)) return 1; uint32_t *p = ib.va; for (int i = 0; i < 512; i += 8) { p[i] = pkt7(0x10, 7); for (int j = 1; j < 8; j++) p[i + j] = 0; } unsigned r = (unsigned)no * 104729;
   while (!berhenti) { r = r * 1103515245 + 12345; struct ysl_mem z; if (k->minta(k, 4096u << (r >> 16) % 7, 0, &z)) { InterlockedIncrement(&salah); continue; } *(volatile uint32_t *)z.va = r; const struct ysl_mem *m[2] = {&ib, &z}; uint8_t w[2] = {0, 1}; struct ysl_ib b = {ib.gva, 512}; uint32_t f; if (k->kirim(k, &b, 1, m, w, 2, &f)) InterlockedIncrement(&salah); k->lepas(k, &z); InterlockedIncrement(&memori); InterlockedIncrement(&hidup[no]); if ((r >> 24) % 3 == 0) Sleep((r >> 26) % 4); }
   k->lepas(k, &ib); k->tutup(k); return 0;
}
int main(int n, char **v) {
   setvbuf(stdout, NULL, _IONBF, 0); int d = n > 1 ? atoi(v[1]) : 30, g = n > 2 ? atoi(v[2]) : 2, h = n > 3 ? atoi(v[3]) : 2; HANDLE t[16]; int u = 0; for (int i = 0; i < g && u < 16; i++, u++) t[u] = CreateThread(NULL, 0, gambar, (void *)(intptr_t)u, 0, NULL); for (int i = 0; i < h && u < 16; i++, u++) t[u] = CreateThread(NULL, 0, halaman, (void *)(intptr_t)u, 0, NULL);
   for (int i = 0; i < d; i++) { LONG a = kiriman, b = memori; Sleep(1000); if (i % 10 == 9 || i == d - 1 || kiriman == a) printf("detik %d: %ld kiriman (+%ld), %ld memori (+%ld), %ld salah\n", i + 1, kiriman, kiriman - a, memori, memori - b, salah); }
   berhenti = 1; DWORD s = WaitForMultipleObjects(u, t, TRUE, 20000); printf("%s: %ld kiriman, %ld memori, %ld kesalahan\n", salah || s == WAIT_TIMEOUT ? "ADA YANG GAGAL" : "SEMUA LULUS", kiriman, memori, salah); return salah || s == WAIT_TIMEOUT;
}
