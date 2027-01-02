/* Pembaca memori HP (eMMC di SDCC1, MSM8953) untuk YslFirmwareDxe. HANYA MEMBACA: tidak ada satu pun perintah tulis atau hapus di berkas ini. CMD6 hanya mengatur lebar bus dan kecepatan,
   yang hilang sendiri saat kartunya direset. Bootloader meninggalkan kartu dalam keadaan tidur dan pengendalinya mati, jadi semuanya disiapkan dari awal, dan sesudahnya ditidurkan lagi.
   Data dibaca lewat register (tanpa DMA), jadi tidak ada urusan cache. Urutan register: sdhci_msm.c, sdhci.c dan mmc_sdhci.c di LK (lk2nd), dan driver kartu SD di ../YslSdDxe yang sudah terbukti di HP.
   SPDX-License-Identifier: BSD-2-Clause-Patent */
#include "baca_fw.h"
#include "emmc.h"
#define INTI  0x07824000u      /* register Qualcomm: mode, jabat tangan daya */
#define HC    0x07824900u      /* SDHCI baku */
#define GCC   0x01842000u      /* clock SDCC1 */
#define DASAR 177770000u       /* GPLL0 / 4,5 */
#ifndef ALAMAT
#define ALAMAT(a) ((u64)(a))      /* di UEFI alamat register = alamat fisiknya; uji_hp.c memakai pemetaan Windows */
#endif
static inline u32 r32(u32 a) { u32 v = *(volatile u32 *)ALAMAT(a); __asm__ volatile("dmb osh" ::: "memory"); return v; }
static inline u32 r16(u32 a) { u32 v = *(volatile u16 *)ALAMAT(a); __asm__ volatile("dmb osh" ::: "memory"); return v; }
static inline u32 r8(u32 a) { return *(volatile u8 *)ALAMAT(a); }
static inline void w32(u32 a, u32 v) { __asm__ volatile("dmb osh" ::: "memory"); *(volatile u32 *)ALAMAT(a) = v; }
static inline void w16(u32 a, u32 v) { __asm__ volatile("dmb osh" ::: "memory"); *(volatile u16 *)ALAMAT(a) = (u16)v; }
static inline void w8(u32 a, u32 v) { __asm__ volatile("dmb osh" ::: "memory"); *(volatile u8 *)ALAMAT(a) = (u8)v; }
__attribute__((noinline)) void emmc_tunda(u32 us) { u64 t, f, b; __asm__ volatile("isb; mrs %0, cntvct_el0; mrs %1, cntfrq_el0" : "=r"(t), "=r"(f)); b = t + (f * us + 999999) / 1000000; do __asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(t)); while (t < b); }
static int sampai(u32 a, u32 topeng, u32 nilai, u32 us) { for (;; us -= 10) { if ((r32(a) & topeng) == nilai) return 0; if (us < 10) return -1; emmc_tunda(10); } }

static u32 jawab[4]; static int per_sektor; static u8 csd[512] __attribute__((aligned(8)));

static int reset(u32 bit) { w8(HC + 0x2F, bit); for (int i = 0; i < 1000; i++) { if (!(r8(HC + 0x2F) & bit)) return 0; emmc_tunda(100); } return -1; }
static void jabat_daya(u32 us) {      /* pengendali menunggu jawaban atas setiap perubahan daya */
    u32 m; while (!(m = r32(INTI + 0xDC) & 15)) { if (us < 100) return; us -= 100; emmc_tunda(100); }
    for (int i = 0; i < 10; i++) { w32(INTI + 0xE4, m); if (!(r32(INTI + 0xDC) & m)) break; emmc_tunda(10); }
    w32(INTI + 0xE8, (m & 3 ? 1 : 0) | (m & 12 ? 4 : 0));
}
static int laju(u32 hz) {
    u32 b = 1; while (b < 1023 && DASAR / (2 * b) > hz) b++;
    u32 v = (b & 255) << 8 | (b >> 8) << 6 | 1; w16(HC + 0x2C, 0); w16(HC + 0x2C, v); for (int i = 0; !(r16(HC + 0x2C) & 2); i++) { if (i == 5000) return -1; emmc_tunda(10); }
    w16(HC + 0x2C, v | 4); emmc_tunda(1000); return 0;
}
static int tunggu(u32 bit, u32 us) {
    for (;; us -= 10) { u32 s = r16(HC + 0x30); if (s & 0x8000 || us < 10) { reset(6); return -1; } if (s & bit) { w16(HC + 0x30, bit); return 0; } emmc_tunda(10); }
}
enum { TANPA, R1, R1B, R2, R3 };
static int perintah(u32 no, u32 arg, int jenis, u32 blok, u8 *t) {
    static const u8 bendera[5] = {0x00, 0x1A, 0x1B, 0x09, 0x02}; if (sampai(HC + 0x24, 3, 0, 200000)) { reset(6); return -1; }
    w32(HC + 0x30, ~0u); if (blok) { w16(HC + 4, 512); w16(HC + 6, blok); }
    w32(HC + 8, arg); w16(HC + 0xC, blok ? 0x10 | (blok > 1 ? 0x26 : 0) : 0); w16(HC + 0xE, no << 8 | bendera[jenis] | (blok ? 0x20 : 0));      /* baca; banyak blok: dihitung, CMD12 otomatis */
    if (tunggu(1, 300000)) return -1;
    for (u32 i = 0; i < 4; i++) jawab[i] = r32(HC + 0x10 + 4 * i);
    for (u32 b = 0; b < blok; b++) { if (tunggu(0x20, 1000000)) return -1; for (u32 i = 0; i < 128; i++, t += 4) *(u32 *)t = r32(HC + 0x20); }
    return (blok || jenis == R1B) && tunggu(2, 2000000) ? -1 : 0;
}
static int siap_transfer(void) { for (int i = 0; i < 400; i++) { if (!perintah(13, 1 << 16, R1, 0, 0)) { if (jawab[0] & 0x80) return -1; if ((jawab[0] >> 9 & 15) == 4 && jawab[0] & 0x100) return 0; } emmc_tunda(1000); } return -1; }
static int atur(u32 letak, u32 nilai) { return perintah(6, 3u << 24 | letak << 16 | nilai << 8, R1B, 0, 0) || siap_transfer() ? -1 : 0; }

static int pengendali(void) {
    w32(GCC + 0x1C, r32(GCC + 0x1C) | 1); if (sampai(GCC + 0x1C, 1u << 31, 0, 10000)) return -1;      /* tanpa clock antarmuka, registernya tidak menjawab */
    w32(0x01845000, r32(0x01845000) | 1); w32(GCC + 8, 0x108); w32(GCC + 4, r32(GCC + 4) | 1); if (sampai(GCC + 4, 1, 0, 10000)) return -1;
    w32(GCC + 0x18, r32(GCC + 0x18) | 1); if (sampai(GCC + 0x18, 1u << 31, 0, 10000)) return -1;
    w32(HC + 0x10C, 0xA1C); w32(INTI + 0x78, r32(INTI + 0x78) | 1); w32(INTI + 0x78, r32(INTI + 0x78) | 1 << 13); emmc_tunda(200); if (reset(1)) return -1;
    jabat_daya(1000); w32(INTI + 0xE0, 15); u32 v = r32(INTI + 0x50); if (v >> 28 && (v & 255) != 0x11 && (v & 255) != 0x12) w32(HC + 0x11C, r32(HC + 0x40) | 1 << 26);      /* 1,8 V */
    w8(HC + 0x29, 0x0A); w8(HC + 0x29, 0x0B); jabat_daya(100000);
    w8(HC + 0x28, 0); w16(HC + 0x3E, 0); w16(HC + 0x34, 0xFF); w16(HC + 0x36, 0x3FF); w16(HC + 0x38, 0); w16(HC + 0x3A, 0); w8(HC + 0x2E, 14); return 0;      /* dilihat berkala, tanpa interupsi */
}
static int kartu(u32 lebar, int cepat, u32 hz, u64 *jumlah) {
    if (laju(400000)) return -1; emmc_tunda(2000); if (perintah(0, 0, TANPA, 0, 0)) return -1; emmc_tunda(3000);      /* CMD0 juga membangunkan kartu yang tidur */
    for (int i = 0;; i++) { if (perintah(1, 0x40FF8000, R3, 0, 0)) return -1; if (jawab[0] >> 31) break; if (i == 300) return -1; emmc_tunda(5000); }
    per_sektor = jawab[0] >> 30 & 1; if (perintah(2, 0, R2, 0, 0) || perintah(3, 1 << 16, R1, 0, 0) || perintah(7, 1 << 16, R1, 0, 0)) return -1; emmc_tunda(1000);
    if (perintah(8, 0, R1, 1, csd)) return -1; u32 n = csd[212] | csd[213] << 8 | csd[214] << 16 | (u32)csd[215] << 24; if (!n || csd[179] & 7) return -1;      /* hanya wilayah pemakai, bukan partisi boot perangkat kerasnya */
    if (lebar == 8) { if (atur(183, 2)) return -1; w8(HC + 0x28, 0x20); }
    if (cepat) { if (atur(185, 1)) return -1; w16(HC + 0x2C, 0); w16(HC + 0x3E, 1); }
    if (laju(hz) || perintah(8, 0, R1, 1, csd) || (csd[212] | csd[213] << 8 | csd[214] << 16 | (u32)csd[215] << 24) != n) return -1;      /* bus yang lebih cepat harus membaca angka yang sama */
    *jumlah = n; return 0;
}
int emmc_siap(u64 *jumlah) {
    static const struct { u32 lebar; int cepat; u32 hz; } cara[3] = {{8, 1, 50000000}, {8, 0, 25000000}, {1, 0, 12500000}};
    for (int i = 0; i < 3; i++) if (!pengendali() && !kartu(cara[i].lebar, cara[i].cepat, cara[i].hz, jumlah)) return 0;
    return -1;
}
int emmc_baca(void *k, u64 blok, u32 n, void *isi) {
    (void)k; if (blok >> 32 || !n || n > 0xFFFF) return -1;
    for (int i = 0; i < 3; i++) if (!perintah(n > 1 ? 18 : 17, per_sektor ? (u32)blok : (u32)blok * 512, R1, n, isi)) return 0; else if (siap_transfer()) (void)perintah(12, 0, R1B, 0, 0);
    return -1;
}
void emmc_tidur(void) { if (!perintah(7, 0, TANPA, 0, 0)) (void)perintah(5, 1 << 16 | 1 << 15, R1B, 0, 0); w16(HC + 0x2C, 0); }
