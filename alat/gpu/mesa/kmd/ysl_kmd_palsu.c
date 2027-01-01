/* Kernel tiruan untuk menguji Mesa di Windows mana pun tanpa GPU (YSL_GPU=palsu). Tidak menggambar apa pun, tetapi menelusuri semua perintah seperti pemroses perintah A5xx:
   paritas paket, kedalaman IB, alamat yang harus berada di memori yang disebut dalam kiriman, dan pagar yang ditulis ke memori. SPDX-License-Identifier: MIT */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ysl_wddm.h"
#define N 8192
struct palsu { struct ysl_kmd k; CRITICAL_SECTION c; struct { uint32_t gva, n; uint8_t *va; bool pakai, dipakai, asing; } b[N]; uint32_t gva, pagar, salah, gambar, tile, paket; LARGE_INTEGER f; bool rinci; };
static void keluh(struct palsu *p, const char *t, uint32_t a, uint32_t b) { if (p->salah++ < 40) fprintf(stderr, "[gpu palsu] SALAH: %s %08x %08x\n", t, a, b); }
static int cari(struct palsu *p, uint32_t a) { for (int i = 1; i < N; i++) if (p->b[i].pakai && a >= p->b[i].gva && a - p->b[i].gva < p->b[i].n) return i; return 0; }
static void *alamat(struct palsu *p, uint32_t a, uint32_t n, const char *untuk) {
   if (a >= 0x100000 && a < 0x122000) return NULL;      /* memori dalam GPU */
   int i = cari(p, a); if (!i) { keluh(p, untuk, a, 0); return NULL; } if (!p->b[i].dipakai) keluh(p, "memori tidak disebut dalam kiriman", a, i); if (a - p->b[i].gva + n > p->b[i].n) { keluh(p, "melewati ujung memori", a, n); return NULL; } return p->b[i].va + (a - p->b[i].gva);
}
static unsigned ganjil(uint32_t v) { v ^= v >> 16; v ^= v >> 8; v ^= v >> 4; return ~0x6996u >> (v & 15) & 1; }
static void jalan(struct palsu *p, uint32_t gva, uint32_t n, int dalam) {
   if (dalam > 3) { keluh(p, "IB terlalu dalam", gva, n); return; } if (!n) return;
   uint32_t *d = alamat(p, gva, n * 4, "IB di luar memori"); if (!d) return;
   for (uint32_t i = 0; i < n;) {
      uint32_t h = d[i++], j = h >> 28, c; p->paket++;
      if (j == 4) { c = h & 0x7F; uint32_t r = h >> 8 & 0x3FFFF; if ((h >> 7 & 1) != ganjil(c) || (h >> 27 & 1) != ganjil(r)) { keluh(p, "paritas paket 4", h, i); return; } if (r >= 0x800 && r < 0x840) keluh(p, "register terlindung", r, 0); i += c; }
      else if (j == 7) {
         c = h & 0x3FFF; uint32_t op = h >> 16 & 0x7F, *a = d + i; if ((h >> 15 & 1) != ganjil(c) || (h >> 23 & 1) != ganjil(op)) { keluh(p, "paritas paket 7", h, i); return; } i += c;
         switch (op) {
         case 0x3F: case 0x37: case 0x57: jalan(p, a[0], a[2] & 0xFFFFF, dalam + 1); if (a[1]) keluh(p, "alamat IB di atas 4 GiB", a[0], a[1]); break;
         case 0x46: if (c >= 4) { uint32_t *t = alamat(p, a[1], 4, "tulisan peristiwa"); if (t) *t = a[3]; } break;
         case 0x3D: { uint32_t *t = alamat(p, a[0], (c - 2) * 4, "CP_MEM_WRITE"); if (t) memcpy(t, a + 2, (c - 2) * 4); break; }
         case 0x38: case 0x22: case 0x28: case 0x29: case 0x2A: p->gambar++; break;
         case 0x30: if (c > 3 && (a[0] >> 16 & 3) == 2) alamat(p, a[1] & ~3u, 4, "status shader"); break;
         }
      } else { keluh(p, "jenis paket", h, i - 1); return; }
      if (i > n) { keluh(p, "paket terpotong", h, i); return; }
   }
}
static int info(struct ysl_kmd *k, struct ysl_info *i) { i->gpu_id = 506; i->chip_id = 0x05000600; i->gmem = 0x22000; i->mhz = 650; return 0; }
static int catat(struct palsu *p, uint64_t n, void *v, bool asing, struct ysl_mem *m) {
   EnterCriticalSection(&p->c); int i = 1; while (i < N && p->b[i].pakai) i++; n = (n + 4095) & ~4095ull; if (i == N) v = NULL; else if (!v) v = VirtualAlloc(NULL, n, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
   if (v) { p->b[i].asing = asing; p->b[i].gva = p->gva; p->b[i].n = (uint32_t)n; p->b[i].va = v; p->b[i].pakai = true; p->b[i].dipakai = false; p->gva += (uint32_t)n + 0x1000; if (p->gva > 0xE0000000) p->gva = 0x02000000; m->no = i; m->gva = p->b[i].gva; m->va = v; m->n = n; } LeaveCriticalSection(&p->c); return v ? 0 : -1;
}
static int minta(struct ysl_kmd *k, uint64_t n, uint32_t s, struct ysl_mem *m) { return catat((void *)k, n, NULL, false, m); }
void ysl_palsu_kenalkan(struct ysl_kmd *k, void *va, uint64_t n, struct ysl_mem *m) { catat((void *)k, n, va, true, m); }
void ysl_palsu_lupakan(struct ysl_kmd *k, struct ysl_mem *m) { struct palsu *p = (void *)k; EnterCriticalSection(&p->c); p->b[m->no].pakai = false; LeaveCriticalSection(&p->c); }
static void lepas(struct ysl_kmd *k, struct ysl_mem *m) { struct palsu *p = (void *)k; EnterCriticalSection(&p->c); if (!p->b[m->no].asing) VirtualFree(p->b[m->no].va, 0, MEM_RELEASE); p->b[m->no].pakai = false; LeaveCriticalSection(&p->c); }
static int kirim(struct ysl_kmd *k, const struct ysl_ib *ib, unsigned n, const struct ysl_mem *const *m, const uint8_t *tulis, unsigned nm, uint32_t *pagar) {
   (void)tulis;
   struct palsu *p = (void *)k; EnterCriticalSection(&p->c); for (unsigned i = 0; i < nm; i++) p->b[m[i]->no].dipakai = true;
   for (unsigned i = 0; i < n; i++) jalan(p, ib[i].gva, ib[i].kata, 1);
   for (unsigned i = 0; i < nm; i++) p->b[m[i]->no].dipakai = false; *pagar = ++p->pagar; if (p->rinci) fprintf(stderr, "[gpu palsu] kiriman %u: %u IB, %u memori, %u gambar, %u paket\n", p->pagar, n, nm, p->gambar, p->paket); LeaveCriticalSection(&p->c); return 0;
}
static int tunggu(struct ysl_kmd *k, uint32_t pagar, uint64_t ns) { return (int32_t)(((struct palsu *)k)->pagar - pagar) >= 0 ? 0 : -1; }
static uint64_t waktu(struct ysl_kmd *k) { LARGE_INTEGER c; QueryPerformanceCounter(&c); int64_t f = ((struct palsu *)k)->f.QuadPart; return (uint64_t)(c.QuadPart / f) * 1000000000 + (uint64_t)(c.QuadPart % f) * 1000000000 / f; }
static struct palsu *terakhir;
__declspec(dllexport) unsigned ysl_palsu_salah(unsigned *gambar, unsigned *kiriman) { if (!terakhir) return ~0u; *gambar = terakhir->gambar; *kiriman = terakhir->pagar; return terakhir->salah; }
static void tutup(struct ysl_kmd *k) { free(k); terakhir = NULL; }
struct ysl_kmd *ysl_kmd_palsu_buka(void) { struct palsu *p = calloc(1, sizeof *p); p->k = (struct ysl_kmd){info, minta, lepas, kirim, tunggu, waktu, tutup}; InitializeCriticalSection(&p->c); p->gva = 0x02000000; QueryPerformanceFrequency(&p->f); p->rinci = getenv("YSL_RINCI") != NULL; terakhir = p; return &p->k; }

/* jalur terbaik yang ada di Windows ini */
struct ysl_kmd *ysl_kmd_buka(void) { const char *e = getenv("YSL_GPU"); if (e && !strcmp(e, "palsu")) return ysl_kmd_palsu_buka(); struct ysl_kmd *k = e && !strcmp(e, "uji") ? NULL : ysl_kmd_wddm_buka(NULL); return k ? k : ysl_kmd_uji_buka(); }
