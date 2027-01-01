/*
 * Jalur dari Mesa ke driver kernel GPU Redmi S2 di Windows. Dua pelaksana: ysl_kmd_uji.c (driver percobaan ujigpu.sys) dan ysl_kmd_wddm.c (driver layar yslgpu.sys).
 * SPDX-License-Identifier: MIT
 */
#ifndef YSL_KMD_H
#define YSL_KMD_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

struct ysl_info { uint32_t gpu_id, gmem, mhz; uint64_t chip_id; };
enum { YSL_BACA_GPU = 1, YSL_PERINTAH = 2, YSL_LAYAR = 4 };          /* sifat memori: GPU hanya membaca, isinya perintah, boleh jadi layar */
struct ysl_mem { uint32_t no, gva; void *va; uint64_t n; void *milik; uint32_t kmt; void *(*peta)(void *milik); };      /* no tidak pernah 0; kmt = pegangan milik Windows (WDDM); va kosong = dipetakan lewat peta(milik) saat pertama dibutuhkan */
struct ysl_ib  { uint32_t gva, kata; };

struct ysl_kmd {
   int  (*info)(struct ysl_kmd *k, struct ysl_info *i);
   int  (*minta)(struct ysl_kmd *k, uint64_t n, uint32_t sifat, struct ysl_mem *m);
   void (*lepas)(struct ysl_kmd *k, struct ysl_mem *m);
   /* semua memori yang dipakai perintah harus disebut di m[] */
   int  (*kirim)(struct ysl_kmd *k, const struct ysl_ib *ib, unsigned nib, const struct ysl_mem *const *m, const uint8_t *tulis, unsigned nm, uint32_t *pagar);      /* tulis[i]: kiriman ini menulisi memori i. Wajib benar untuk gambar yang dikenal Windows: pembaca yang mengaku penulis ditahan Windows selama gambar itu masih ditampilkan, dan DWM saling tunggu dengan dirinya sendiri */
   int  (*tunggu)(struct ysl_kmd *k, uint32_t pagar, uint64_t ns);   /* 0 = sudah sampai, -1 = waktu habis, -2 = GPU bermasalah */
   uint64_t (*waktu)(struct ysl_kmd *k);                             /* nanodetik */
   void (*tutup)(struct ysl_kmd *k);
   /* boleh kosong: memori bergambar untuk jendela (rata 64 titik), dan menampilkannya langsung lewat kernel grafis Windows */
   int  (*minta_layar)(struct ysl_kmd *k, uint32_t lebar, uint32_t tinggi, uint32_t pitch, uint32_t format /* D3DDDIFORMAT */, struct ysl_mem *m);
   int  (*tampilkan)(struct ysl_kmd *k, const struct ysl_mem *m, void *jendela, uint32_t lebar, uint32_t tinggi);
};

struct ysl_kmd *ysl_kmd_buka(void);                                 /* jalur terbaik yang ada */
struct ysl_kmd *ysl_kmd_uji_buka(void);
struct ysl_kmd *ysl_kmd_palsu_buka(void);
unsigned ysl_palsu_salah(unsigned *gambar, unsigned *kiriman);     /* hasil pemeriksaan kernel tiruan */
void ysl_palsu_kenalkan(struct ysl_kmd *k, void *va, uint64_t n, struct ysl_mem *m);      /* memori milik pihak lain ikut dikenal kernel tiruan */
void ysl_palsu_lupakan(struct ysl_kmd *k, struct ysl_mem *m);

struct fd_device;
struct fd_device *ysl_device_new(struct ysl_kmd *k);                 /* mengambil alih k */
struct fd_bo;
const struct ysl_mem *ysl_bo_mem(struct fd_bo *bo);
struct fd_bo *ysl_bo_dari_mem(struct fd_device *dev, const struct ysl_mem *m);      /* memori yang dibuat pihak lain, misalnya layar atau jendela bersama */

struct pipe_screen;
struct pipe_screen *ysl_screen_buat(struct ysl_kmd *k);              /* mengambil alih k; NULL = gagal */
#ifdef __cplusplus
}
#endif
#endif
