/* Dijalankan menu pilihan sebelum UEFI, hanya kalau Windows yang dipilih: menyalakan daya yang dibutuhkan Windows dan menaikkan semua inti ke 1689,6 MHz.
   Dulu dikirim dari PC oleh jaga_windows.py (hp/nyalakan_l10.py dan hp/jam_cpu.py); urutan dan nilainya sama. Kalau salah satu gagal, UEFI tetap dijalankan. */
#include "../inti/inti.h"
#define PLL   0x0B116000u
#define K0    0x0B111050u
#define K1    0x0B011050u
#define CCI   0x0B1D1050u
#define APM   0x0B1112A8u
#define ACC   0x019461D4u
#define GIC   0x0B000000u                    /* penyalur interupsi; antarmuka CPU-nya di +0x2000 */
#define R(a)  h_peta(a, 4)

static int nyala(int s) { int v = spmi_baca(s, 8); return v > 0 && v & 0x80; }
int buka_daya(void) {        /* banyaknya yang baru dinyalakan, negatif = ada yang gagal; yang sudah menyala dibiarkan. Tegangannya dari device tree HP ini */
    static const struct { u32 blok, no, uv; } d[4] = {{0x49, 10, 2850000}, {0x4A, 11, 2950000}, {0x4B, 12, 2950000}, {0x4C, 13, 3125000}};      /* chip sentuh, kartu SD, jalur data kartu SD, USB */
    static struct smd k; static u32 r[64]; int jumlah = 0, gagal = 0; u8 *m = h_peta(0x00060000, 0x1000); if (!m) return -1;
    for (int i = 0; i < 4; i++) {
        int s = spmi_siap(1, d[i].blok), hasil = -3; if (nyala(s)) continue;
        if (!k.n) {
            k.tinfo = m; k.rinfo = m + 44; k.tx = m + 0x800; k.rx = m + 0xC00; k.n = 1024; k.bit = 0; k.kata = 1; h_log("rpm: saluran %d/%d\n", rd(k.tinfo), rd(k.rinfo));
            if (smd_sambung(&k)) { smd_lepas(&k); return -2; }
        }
        const u32 p[16] = {0x00716572, 56, 0x51 + i, 0, 0x616F646C, d[i].no, 36, 0x6E657773, 4, 1, 0x7675, 4, d[i].uv, 0x616D, 4, 40};      /* req, ldoa no: swen 1, uv, ma */
        if (!smd_kirim(&k, p, sizeof p, NULL, 0))
            for (u64 b = h_waktu() + 500000; hasil == -3 && h_waktu() < b; h_tunda(100)) { int n = smd_terima(&k, r, sizeof r); if (n < 8) continue;
                hasil = 0; for (int j = 2; 4 * j + 8 <= n; j += 2 + (int)(r[j + 1] + 3) / 4) if (r[j] == 0x00727265) hasil = -4; }
        for (int j = 0; !hasil && !nyala(s); j++) { if (j == 100) hasil = -5; else h_tunda(100); }
        h_log("rpm: ldoa %d = %d\n", d[i].no, hasil); if (hasil) gagal = hasil; else jumlah++;
    }
    smd_lepas(&k);           /* jalurnya dikembalikan tertutup, seperti yang ditinggalkan bootloader, supaya driver Wi-Fi Windows menemukannya seperti biasa */
    return gagal ? gagal : jumlah;
}
/* Bootloader menyalakan interupsi prosesor daya (nomor 200) dan tidak pernah mematikannya lagi, jadi jawaban atas buka_daya() menggantung di sini. UEFI mengizinkan interupsi sebelum punya
   penangannya, dan langsung jatuh (terlihat di HP 29 Des: ArmCpuDxe+0x4778). Linux dan Windows menata ulang pengatur ini sendiri. Panggil sesudah semua urusan dengan prosesor daya selesai. */
int diamkan_interupsi(void) {    /* 0 = tidak ada yang menunggu lagi, selain itu nomor interupsinya */
    wr(R(GIC), 0); u32 n = 4 * ((rd(R(GIC + 4)) & 31) + 1);
    for (u32 i = 0; i < n; i += 4) { wr(R(GIC + 0x180 + i), ~0u); wr(R(GIC + 0x280 + i), ~0u); wr(R(GIC + 0x380 + i), ~0u); }
    sinkron();
    for (int i = 0; i < 100; i++) { u64 v; __asm__ volatile("isb; mrs %0, isr_el1" : "=r"(v)); if (!(v & 0xC0)) return 0; h_tunda(10); }
    return (int)(rd(R(GIC + 0x2018)) & 0x3FF) + 1;
}
static int pindah(u32 a, u32 cfg) {
    wr(R(a + 4), cfg); wr(R(a), rd(R(a)) | 1);
    for (int i = 0; i < 1000; i++) { if (!(rd(R(a)) & 1)) return rd(R(a + 4)) == cfg ? 0 : -1; h_tunda(1); }
    return -1;
}
int buka_cpu(void) {         /* 1 = sudah cepat, 0 = baru dinaikkan, negatif = dibiarkan */
    if (rd(R(PLL)) & 7) return rd(R(PLL + 8)) == 88 ? 1 : -1;
    int v = spmi_baca(spmi_siap(1, 0x20), 0x41), mv = 80 + 5 * v; if (v < 0 || mv < 780 || mv > 1000 || rd(R(APM)) || rd(R(ACC)) || rd(R(ACC + 4))) return -2;      /* chip ini butuh paling banyak 780 mV di 1689,6 MHz; bawaannya 870 */
    static const u32 isi[7][2] = {{0x18, 0x10F}, {0x10, 0}, {0x20, 0x200D4828}, {0x24, 6}, {0x30, 0x1C000000}, {0x34, 0x4000}, {8, 88}};
    for (int i = 0; i < 7; i++) wr(R(PLL + isi[i][0]), isi[i][1]);
    sinkron(); wr(R(PLL), 2); sinkron(); h_tunda(100); wr(R(PLL), 6); sinkron(); h_tunda(100);
    int kunci = 0; for (int i = 0; i < 200 && kunci < 3; i++) { kunci = rd(R(PLL)) >> 31 ? kunci + 1 : 0; h_tunda(50); }
    if (kunci < 3) { wr(R(PLL), 0); return -3; }
    wr(R(PLL), 7); sinkron(); h_tunda(10);
    if (pindah(K1, 0x501)) return -4;
    if (pindah(CCI, 0x504)) return -5;
    return pindah(K0, 0x501) ? -6 : 0;
}
