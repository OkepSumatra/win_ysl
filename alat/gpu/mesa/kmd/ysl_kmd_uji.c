/* Jalur ke driver percobaan ujigpu.sys (gpu/uji/pintu.h). SPDX-License-Identifier: MIT */
#include <windows.h>
#include <stdlib.h>
#include "ysl_kmd.h"
#include "pintu.h"

struct uji { struct ysl_kmd k; HANDLE h; LARGE_INTEGER f; };
static bool suruh(struct uji *u, DWORD kode, void *b, DWORD n) { DWORD d; return DeviceIoControl(u->h, kode, b, n, b, n, &d, NULL); }
static int info(struct ysl_kmd *k, struct ysl_info *i) { struct y_info y = {0}; if (!suruh((struct uji *)k, Y_INFO, &y, sizeof y)) return -1; i->gpu_id = 506; i->chip_id = y.chip; i->gmem = y.gmem; i->mhz = y.mhz; return 0; }
static int minta(struct ysl_kmd *k, uint64_t n, uint32_t sifat, struct ysl_mem *m) {
   struct y_minta y = {.ukuran = n, .sifat = sifat & YSL_BACA_GPU ? Y_BACA_GPU : 0}; if (!suruh((struct uji *)k, Y_MINTA, &y, sizeof y)) return -1;
   m->no = y.no; m->gva = y.gva; m->va = (void *)(uintptr_t)y.va; m->n = n; return 0;
}
static void lepas(struct ysl_kmd *k, struct ysl_mem *m) { struct y_lepas y = {m->no}; DWORD d; DeviceIoControl(((struct uji *)k)->h, Y_LEPAS, &y, sizeof y, NULL, 0, &d, NULL); m->no = 0; }
static int kirim(struct ysl_kmd *k, const struct ysl_ib *ib, unsigned n, const struct ysl_mem *const *m, const uint8_t *tulis, unsigned nm, uint32_t *pagar) {
   (void)tulis;
   struct y_kirim y; (void)m; (void)nm;
   for (unsigned i = 0; i < n || !i;) { y.n = 0; while (i < n && y.n < 62) { y.ib[y.n].gva = ib[i].gva; y.ib[y.n++].kata = ib[i++].kata; } if (!y.n) return -1; if (!suruh((struct uji *)k, Y_KIRIM, &y, sizeof y)) return -1; }
   *pagar = y.pagar; return 0;
}
static int tunggu(struct ysl_kmd *k, uint32_t pagar, uint64_t ns) { struct y_tunggu y = {.pagar = pagar, .us = ns / 1000 > 5000000 ? 5000000 : (uint32_t)(ns / 1000)}; if (!suruh((struct uji *)k, Y_TUNGGU, &y, sizeof y)) return -2; return y.hasil ? ns / 1000 > 5000000 ? -2 : -1 : 0; }
static uint64_t waktu(struct ysl_kmd *k) { LARGE_INTEGER c; QueryPerformanceCounter(&c); int64_t f = ((struct uji *)k)->f.QuadPart; return (uint64_t)(c.QuadPart / f) * 1000000000 + (uint64_t)(c.QuadPart % f) * 1000000000 / f; }
static void tutup(struct ysl_kmd *k) { CloseHandle(((struct uji *)k)->h); free(k); }
struct ysl_kmd *ysl_kmd_uji_buka(void) {
   HANDLE h = CreateFileA("\\\\.\\YslGpu", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL); if (h == INVALID_HANDLE_VALUE) return NULL;
   struct uji *u = calloc(1, sizeof *u); if (!u) { CloseHandle(h); return NULL; }
   u->k = (struct ysl_kmd){info, minta, lepas, kirim, tunggu, waktu, tutup}; u->h = h; QueryPerformanceFrequency(&u->f); return &u->k;
}
