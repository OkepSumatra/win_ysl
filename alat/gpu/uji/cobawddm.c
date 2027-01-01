/* cobawddm.exe: menguji driver layar yslgpu.sys dari program biasa, tanpa Mesa: memori, alamat GPU, kiriman, pagar, dan pelepasan. Pakai: cobawddm.exe [putaran]. SPDX-License-Identifier: MIT */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef LONG NTSTATUS;
#include <d3dkmthk.h>
#include "bersama.h"
#include "ysl_wddm.h"
static int salah; static void cek(const char *n, int ok, unsigned a, unsigned b) { if (!ok) { salah++; printf("GAGAL %s: %x %x\n", n, a, b); } }
static unsigned ganjil(uint32_t v) { v ^= v >> 16; v ^= v >> 8; v ^= v >> 4; return ~0x6996u >> (v & 15) & 1; }
static uint32_t pkt7(uint32_t op, uint32_t n) { return 7u << 28 | n | ganjil(n) << 15 | op << 16 | ganjil(op) << 23; }
static double kini(void) { LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); return (double)c.QuadPart / (double)f.QuadPart; }
static void keadaan(void) {
   HDC d = GetDC(NULL); D3DKMT_OPENADAPTERFROMHDC o = {.hDc = d}; NTSTATUS s = D3DKMTOpenAdapterFromHdc(&o); ReleaseDC(NULL, d); if (s < 0) { printf("buka kartu: %08lx\n", s); return; }
   struct { struct ysl_escape e; struct ysl_keadaan k; } b = {{YSL_TANDA, YE_KEADAAN}}; D3DKMT_ESCAPE e = {.hAdapter = o.hAdapter, .Type = D3DKMT_ESCAPE_DRIVERPRIVATE, .pPrivateDriverData = &b, .PrivateDriverDataSize = sizeof b}; s = D3DKMTEscape(&e);
   if (s < 0) printf("tanya keadaan: %08lx\n", s); else printf("keadaan: versi %u, palsu %u, %u MHz, kirim %u, selesai %u, sela %u, vsync %u, galat %u, reset %u, balik %u, memori +%u -%u, salin %u\n", b.k.versi, b.k.palsu, b.k.mhz, b.k.kirim, b.k.selesai, b.k.sela, b.k.vsync, b.k.galat, b.k.reset, b.k.balik, b.k.peta, b.k.buang, b.k.salin);
   b.e.perintah = YE_CATATAN; D3DKMTEscape(&e); D3DKMT_CLOSEADAPTER c = {o.hAdapter}; D3DKMTCloseAdapter(&c);
}
int main(int n, char **v) {
   int putaran = n > 1 ? atoi(v[1]) : 200; setvbuf(stdout, NULL, _IONBF, 0); double t0 = kini(); struct ysl_kmd *k = ysl_kmd_wddm_buka(NULL); if (!k) { printf("GAGAL: driver layarnya bukan yslgpu atau tidak mau dibuka\n"); return 1; } struct ysl_info i; k->info(k, &i); printf("terbuka dalam %.1f ms: GPU %u, chip %08llx, %u MHz\n", (kini() - t0) * 1000, i.gpu_id, (unsigned long long)i.chip_id, i.mhz);
   struct ysl_mem ib, a[4]; uint64_t u[4] = {4096, 65536, 1 << 20, 16 << 20}; cek("memori perintah", !k->minta(k, 65536, YSL_PERINTAH, &ib), 0, 0); for (int j = 0; j < 4; j++) { cek("memori", !k->minta(k, u[j], 0, &a[j]), j, 0); printf("memori %llu KiB: gpu %08x, cpu %p\n", (unsigned long long)u[j] >> 10, a[j].gva, a[j].va); cek("alamat GPU", a[j].gva != 0, a[j].gva, 0); }
   const struct ysl_mem *m[5] = {&ib, &a[0], &a[1], &a[2], &a[3]}; uint32_t pagar = 0; double lama = 0, terlama = 0;
   for (int p = 0; p < putaran && salah < 10; p++) {      /* GPU menulis angka ke awal, tengah, dan ujung tiap memori */
      uint32_t *t = (uint32_t *)ib.va + (p % 16) * 1024 / 4 * 4, w = 0; struct ysl_ib x[1] = {{ib.gva + (uint32_t)((char *)t - (char *)ib.va), 0}}; for (int j = 0; j < 4; j++) for (int q = 0; q < 3; q++) { uint32_t o = q == 0 ? 0 : q == 1 ? a[j].n / 2 : a[j].n - 4; t[w++] = pkt7(0x46, 4); t[w++] = 4; t[w++] = a[j].gva + o; t[w++] = 0; t[w++] = p * 1000 + j * 10 + q; } x[0].kata = w;
      MemoryBarrier(); double b = kini(); int r = k->kirim(k, x, 1, m, 5, &pagar); cek("kiriman", !r, r, p); r = k->tunggu(k, pagar, 3000000000ull); cek("pagar", !r, r, pagar); b = kini() - b; lama += b; if (b > terlama) terlama = b; if (r) break;
      for (int j = 0; j < 4; j++) for (int q = 0; q < 3; q++) { uint32_t o = q == 0 ? 0 : q == 1 ? a[j].n / 2 : a[j].n - 4, y = *(volatile uint32_t *)((char *)a[j].va + o); cek("tulisan GPU", y == (uint32_t)(p * 1000 + j * 10 + q), y, p * 1000 + j * 10 + q); }
   }
   printf("%d kiriman bolak-balik: rata-rata %.3f ms, terlama %.3f ms\n", putaran, lama * 1000 / putaran, terlama * 1000);
   double b = kini(); for (int p = 0; p < putaran && salah < 10; p++) { struct ysl_mem z; cek("minta ulang", !k->minta(k, 4096 << (p % 6), 0, &z), p, 0); *(volatile uint32_t *)z.va = p; k->lepas(k, &z); } printf("%d kali minta dan lepas memori: %.3f ms tiap kali\n", putaran, (kini() - b) * 1000 / putaran);
   for (int j = 0; j < 4; j++) k->lepas(k, &a[j]); k->lepas(k, &ib); k->tutup(k); keadaan(); printf("%s (%d kesalahan)\n", salah ? "ADA YANG GAGAL" : "SEMUA LULUS", salah); return salah != 0;
}
