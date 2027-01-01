/* Jalur ke driver layar yslgpu.sys lewat kernel grafis Windows. SPDX-License-Identifier: MIT */
#ifndef YSL_WDDM_H
#define YSL_WDDM_H
#include "ysl_kmd.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Yang disediakan pemakai: D3DKMT (OpenGL) atau panggilan balik runtime Direct3D. Semua mengembalikan 0 kalau berhasil. */
struct ysl_antre { void *perintah; unsigned n_perintah; void *daftar /* D3DDDI_ALLOCATIONLIST */; unsigned n_daftar; void *tambal; unsigned n_tambal; };
/* Driver WDDM 2.0: Windows tidak lagi memasang memori sendiri tiap kiriman. Tiap memori dipasang sekali sesudah dibuat atau dibuka, dan kiriman berikutnya menunggu pemasangannya selesai. */
struct ysl_halaman { uint32_t antrean; volatile uint32_t *pagar; uint64_t perlu; };
void ysl_halaman_tunggu(const struct ysl_halaman *h);
struct ysl_jalur {
   void *a;
   long (*alokasi)(void *a, void *memori, void *pribadi, unsigned n_pribadi, unsigned *pegangan);
   long (*bebas)(void *a, unsigned pegangan);
   long (*jalankan)(void *a, unsigned panjang, unsigned n_daftar, struct ysl_antre *q);      /* q diperbarui untuk kiriman berikutnya */
   int  (*hilang)(void *a);                                          /* GPU diatur ulang atau driver diganti */
   void (*tutup)(void *a);
   long (*tampil)(void *a, unsigned pegangan, void *jendela, unsigned lebar, unsigned tinggi);      /* boleh kosong */
   long (*pasang)(void *a, unsigned pegangan);                       /* kosong = tidak perlu (WDDM 1.2). jalankan dan tampil menunggu sendiri */
   struct ysl_antre q; uint32_t palsu, mhz;
};
struct ysl_kmd *ysl_kmd_wddm(const struct ysl_jalur *j);             /* mengambil alih; NULL = gagal */
struct ysl_kmd *ysl_kmd_wddm_buka(void *hdc);                        /* lewat D3DKMT; NULL kalau driver layarnya bukan yslgpu */
extern void (*ysl_keluhan)(const char *t);                           /* mode palsu: kesalahan perintah GPU; kalau kosong ke OutputDebugString */
#ifdef __cplusplus
}
#endif
#endif
