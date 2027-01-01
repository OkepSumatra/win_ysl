/* Inti GPU Adreno 506 (MSM8953), tidak bergantung sistem: daya dan clock, unit memori (SMMU), firmware, antrean perintah, dan laporan galat.
   Berkas yang sama dipakai driver Windows (win/) dan uji di PC (uji_gpu.c). Register dibaca dan ditulis lewat rd/wr di ../inti/inti.h.

   SPDX-License-Identifier: GPL-2.0-only
   Urutan nyala dan angka register mengikuti driver Linux: drivers/gpu/drm/msm/adreno/a5xx_gpu.c, drivers/iommu/arm/arm-smmu/qcom_iommu.c, drivers/clk/qcom/gcc-msm8953.c dan gdsc.c. */
#ifndef YSL_A506_H
#define YSL_A506_H
#include "../inti/inti.h"
#include "a5xx_reg.h"

/* ---- letak di memori fisik ---- */
#define GPU_FISIK    0x01C00000u
#define GPU_LEBAR    0x00040000u
#define SMMU_CB0     0x01C48000u               /* "gfx3d_user", satu-satunya bank yang boleh kita atur */
#define GCC_GPU      0x01859000u
#define GCC_JEPIT    0x0185B00Cu
/* ekor wilayah titipan firmware UEFI (firmware/baca_fw.h: 0x9A000000 + 0x01400000), tidak pernah dipakai Windows */
#define ZAP_FISIK    0x9B300000u               /* rata 1 MiB */
#define ZAP_LEBAR    0x00002000u
#define TZPT_FISIK   0x9B200000u               /* tabel halaman milik dunia aman */
#define TZPT_LEBAR   0x00100000u

/* ---- peta alamat GPU (32 bit) ---- */
#define GVA_GMEM     0x00100000u               /* jendela memori dalam chip, bukan RAM */
#define GMEM_LEBAR   0x00022000u               /* 136 KiB */
#define GVA_KERNEL   0x01000000u
#define GVA_AWAL     0x02000000u               /* mulai dari sini untuk aplikasi */
#define GVA_AKHIR    0xFFF00000u

/* ---- tabel halaman LPAE 3 tingkat, 4 KiB ---- */
enum { PT_BACA = 0, PT_TULIS = 1, PT_CACHE = 2 };          /* PT_CACHE: halaman yang dipetakan CPU dengan cache (GPU tidak mengintip cache CPU, jadi pemanggil harus membersihkannya) */
struct pt {
    volatile u64 *l1; u64 l1_fisik;                         /* 4 entri, 1 GiB masing-masing */
    volatile u64 *l2[4]; u64 l2_fisik[4];
    volatile u64 *l3[2048];                                 /* dibuat saat pertama dipakai */
    void *(*halaman)(void *k, u64 *fisik); void *k;         /* satu halaman 4 KiB kosong, terbaca chip tanpa cache */
};
int  pt_siap(struct pt *t);
int  pt_petakan(struct pt *t, u32 gva, u64 fisik, u32 n, int sifat);      /* n byte, semua rata 4096 */
void pt_lepas(struct pt *t, u32 gva, u32 n);
u64  pt_cari(struct pt *t, u32 gva);                        /* alamat fisik, 0 = tidak dipetakan */

/* ---- GPU ---- */
struct gpu_ram { volatile u32 *va; u64 fisik; u32 gva, n; };
struct gpu_fw { const void *pm4, *pfp; u32 npm4, npfp; const struct fw_kepala *zap; };      /* pm4, pfp: isi a530_pm4.fw dan a530_pfp.fw utuh */
struct gpu {
    u8 *r, *cb, *gcc;
    struct pt pt;
    struct gpu_ram cincin, catatan, pm4, pfp, meta;         /* disediakan pemanggil: berurutan, tanpa cache */
    u32 tulis;                                              /* letak tulis di cincin, dalam kata */
    u32 pagar;                                              /* nomor pagar terakhir yang dikirim */
    u32 mhz; int nyala, zap_jadi, aman_jadi, galat;
    u64 alamat_salah; u32 konteks;                          /* alamat terakhir yang ditolak unit memori (0 = tidak ada); banyaknya set register yang boleh dipakai bersamaan di chip, dikurangi satu (baku 3) */
    u32 pilih;                                              /* untuk mencari sebab galat: GPU_P_* */
};
enum { GPU_P_TANPA_LDO = 1, GPU_P_TANPA_HEMAT = 2, GPU_P_SMMU = 4, GPU_P_SEMUA_TLB = 8 };      /* catu daya dibiarkan seperti adanya; pemutusan clock otomatis tiap bagian dimatikan; setelan khusus unit memori dari device tree pabrik dipasang; seluruh TLB dibuang, bukan hanya nomor ruangnya */
#define CINCIN_N   0x8000u                                  /* sama dengan Linux */
#define CATATAN_N  0x1000u
enum { CT_PAGAR = 0, CT_WAKTU_A = 2, CT_WAKTU_Z = 4, CT_UJI = 16 };      /* isi halaman catatan, dalam kata */

int  gpu_daya(struct gpu *g, u32 mhz);                      /* nyalakan rel, clock, dan unit memori */
void gpu_padam(struct gpu *g);
int  gpu_clock(struct gpu *g, u32 mhz);                     /* 160 200 267 320 400 (dari GPLL0) atau 510 560 650 (dari GPLL3) */
u32  gpu_clock_dekat(u32 mhz);                              /* clock yang tersedia, tidak lebih tinggi dari yang diminta */
u32  gpu_ukur(struct gpu *g);                               /* MHz sebenarnya, diukur dari penghitung GPU */
int  gpu_mulai(struct gpu *g, const struct gpu_fw *f);      /* dari baru dinyalakan sampai siap menerima perintah */
u32  gpu_ada_tempat(struct gpu *g);                         /* kata kosong di cincin */
void gpu_buka(struct gpu *g);                               /* awal satu kiriman */
void gpu_perintah(struct gpu *g, u32 gva, u32 kata);        /* jalankan perintah dari memori (IB) */
#define KIRIMAN_KATA 40u                                    /* kata cincin untuk buka + tutup; tiap perintah 4 kata lagi */
void gpu_dorong(struct gpu *g);                             /* kirim yang sudah ditulis di cincin tanpa menutupnya */
u32  gpu_tutup(struct gpu *g);                              /* akhiri dengan pagar + interupsi, kirim; hasilnya nomor pagar */
static inline u32 gpu_sampai(struct gpu *g) { return rd(g->catatan.va + CT_PAGAR); }
int  gpu_tunggu(struct gpu *g, u32 pagar, u32 us);
int  gpu_diam(struct gpu *g, u32 us);
u32  gpu_sela(struct gpu *g);                               /* dipanggil dari interupsi: hapus dan kembalikan sebabnya */
void gpu_lapor(struct gpu *g, const char *kapan);           /* keadaan lengkap ke catatan */
void smmu_segarkan(struct gpu *g);                          /* sesudah pemetaan berubah */

/* ---- menyusun paket ---- */
static inline u32 ganjil(u32 v) { v ^= v >> 16; v ^= v >> 8; v ^= v >> 4; return ~0x6996u >> (v & 15) & 1; }
static inline u32 pkt4(u32 reg, u32 n) { return 4u << 28 | n | ganjil(n) << 7 | (reg & 0x3FFFF) << 8 | ganjil(reg) << 27; }
static inline u32 pkt7(u32 op, u32 n) { return 7u << 28 | n | ganjil(n) << 15 | (op & 0x7F) << 16 | ganjil(op) << 23; }
static inline void cincin(struct gpu *g, u32 v) { g->cincin.va[g->tulis] = v; g->tulis = (g->tulis + 1) % (CINCIN_N / 4); }

/* ---- mesin 2D: menyalin kotak antar gambar lurus (dipakai uji dan cadangan tanpa Mesa) ---- */
struct gambar2d { u32 gva, lebar_baris; u8 format, urutan; u32 tinggi; };      /* format RB5_*, lebar_baris dalam byte (kelipatan 64), tinggi gambar seutuhnya */
enum { F2D_8888 = 48, F2D_8 = 3 };                          /* RB5_R8G8B8A8_UNORM, RB5_R8_UNORM */
u32 gpu_2d_salin(u32 *p, const struct gambar2d *dari, u32 dx, u32 dy, const struct gambar2d *ke, u32 kx, u32 ky, u32 l, u32 t);      /* -> jumlah kata */
u32 gpu_2d_siram(u32 *p, u32 gva, u32 nilai);               /* hasil mesin 2D sampai ke RAM, lalu tulis nilai ke gva */
#endif
