/* Uji di PC: a506.c dan inti.c yang asli melawan GPU, SMMU, pengatur clock, dan dunia aman tiruan. Tiruannya ketat:
   register GPU hanya menjawab kalau rel dan clocknya hidup (di HP yang asli bus macet dan HP mati), tiap paket diperiksa paritasnya, tiap alamat ditelusuri lewat tabel halaman seperti SMMU asli,
   dan terjemahan lama yang belum disegarkan dianggap salah. Pakai: uji_gpu.exe <a530_pm4.fw> <a530_pfp.fw> <zap.bin> [bicara]
   SPDX-License-Identifier: GPL-2.0-only */
#include "a506.h"
int printf(const char *, ...); int vprintf(const char *, __builtin_va_list); void exit(int); void *malloc(__SIZE_TYPE__); void *calloc(__SIZE_TYPE__, __SIZE_TYPE__); int rand(void); void srand(unsigned);
typedef struct _iobuf FILE; FILE *fopen(const char *, const char *); __SIZE_TYPE__ fread(void *, __SIZE_TYPE__, __SIZE_TYPE__, FILE *); int fclose(FILE *);
static int bicara, salah; static const char *langkah = "";
#define HARUS(x, ...) do { if (!(x)) { if (salah++ < 30) { printf("SALAH baris %d (%s): %s ", __LINE__, langkah, #x); printf("" __VA_ARGS__); printf("\n"); } } } while (0)
static u64 waktu = 1000000;
u64 h_waktu(void) { return waktu++; }
void h_tunda(u32 us) { waktu += us; }
void h_log(const char *f, ...) { if (!bicara) return; __builtin_va_list v; __builtin_va_start(v, f); printf("    "); vprintf(f, v); __builtin_va_end(v); }
u64 h_genting(void) { return 0; } void h_santai(u64 t) { (void)t; }
static int pintu; void h_dunia(int m) { HARUS(pintu == !m); pintu = m; }

/* ---- RAM: tiap balok punya alamat fisik palsu ---- */
static struct { u64 fisik; u32 n; u8 *va; } balok[512]; static int n_balok; static u64 fisik_baru = 0x40000000;
static void *ram(u32 n, u64 *f) { n = (n + 4095) & ~4095u; u8 *p = calloc(1, n + 4096); p = (u8 *)(((u64)p + 4095) & ~4095ull); balok[n_balok].fisik = *f = fisik_baru; balok[n_balok].n = n; balok[n_balok++].va = p; fisik_baru += n + 0x3000; return p; }
static u8 *fisik_ke_va(u64 f, u32 n) { for (int i = 0; i < n_balok; i++) if (f >= balok[i].fisik && f + n <= balok[i].fisik + balok[i].n) return balok[i].va + (f - balok[i].fisik); return NULL; }
static void *halaman(void *k, u64 *f) { (void)k; return ram(4096, f); }

/* ---- register ---- */
#define PALSU ((u8 *)0x500000000000ull)        /* alamat register: tidak bisa dibaca langsung, harus lewat rd/wr */
static u8 zap_ram[ZAP_LEBAR]; static int zap_terpetakan;
void *h_peta(u64 f, u32 n) { (void)n; return PALSU + f; }
void *h_ram(u64 f, u32 n) { HARUS(f == ZAP_FISIK && n <= ZAP_LEBAR); zap_terpetakan++; return zap_ram; }
void h_lepas(void *p, u32 n) { (void)n; HARUS(p == zap_ram); zap_terpetakan--; }
static u32 ldo[16] = {[7] = 0x80000240}, acc = 1, gcc[0x40], jepit = 1, pll[16], kripto[32], reg[0x10000], cb[0x400]; static u64 tlb[1 << 20];
static struct { int hidup, siap_, rahasia, zap, kunci_zap, kolam, aman, lindung, mode, chip_mati; u64 cincin; u32 baca; } C;
static const u8 *fw_pm4, *fw_pfp, *fw_zap; static u32 n_pm4, n_pfp, n_zap, blit, ib_jalan, galat_mmu; static u64 mulai_clock;
static int smmu_hidup(void) { return !(gcc[0x4C / 4] & 1) && gcc[0x28 / 4] & 1 && gcc[0x34 / 4] & 1; }
static int inti_hidup(void) { return smmu_hidup() && !(gcc[0x1C / 4] & 1) && gcc[0x20 / 4] & 1 && !(jepit & 1); }
static u32 mhz(void) { static const u32 S[8] = {19, 800, 0, 0, 0, 400}; u32 c = gcc[1], s = c >> 8 & 7; if (s == 2) return (u32)(((u64)pll[1] * 192 + ((((u64)pll[3] << 32 | pll[2]) * 192) >> 40)) / 10) * 2 / ((c & 31) + 1); return (c & 31) ? S[s] * 2 / ((c & 31) + 1) : S[s]; }

static u8 *lewat_smmu(u32 gva, int tulis) {      /* telusuri tabel halaman seperti perangkat aslinya */
    if (gva >= GVA_GMEM && gva < GVA_GMEM + GMEM_LEBAR) { HARUS(!"GMEM belum ditiru"); return NULL; }
    HARUS(cb[0] & 1); HARUS(cb[0x30 / 4] == 0x80802020 && cb[0x10 / 4] == 0x38002 && cb[0x38 / 4] == 0xF404FF44);
    u64 a = (u64)cb[0x24 / 4] << 32 | cb[0x20 / 4], e[3] = {0}; HARUS(!(a & 31)); u32 idx[3] = {gva >> 30, gva >> 21 & 511, gva >> 12 & 511};
    for (int t = 0; t < 3; t++) { u8 *p = fisik_ke_va(a + 8 * idx[t], 8); if (!p) { HARUS(!"tabel halaman di luar RAM", "%x tingkat %d", gva, t); return NULL; } e[t] = *(u64 *)p; if ((e[t] & 3) != 3) break; a = e[t] & 0xFFFFFFF000ull; }
    u64 *l = &tlb[gva >> 12]; if (*l && *l != e[2]) { HARUS(!"terjemahan lama dipakai: smmu_segarkan belum dipanggil", "%x", gva); *l = 0; }
    if ((e[2] & 3) != 3 || !(e[2] & 1 << 10) || !(e[2] & 1 << 6) || (tulis && e[2] & 1 << 7)) { cb[0x58 / 4] |= (e[2] & 3) != 3 ? 2 : 8; cb[0x60 / 4] = gva; galat_mmu++; return NULL; }
    *l = e[2]; u8 *p = fisik_ke_va((e[2] & 0xFFFFFFF000ull) | (gva & 4095), 4); HARUS(p, "halaman %x menunjuk ke luar RAM", gva); return p;
}
static u32 g_baca(u32 gva) { u8 *p = lewat_smmu(gva, 0); return p ? *(u32 *)p : 0; }
static void g_tulis(u32 gva, u32 v) { HARUS(!C.rahasia, "menulis RAM biasa dalam mode rahasia"); u8 *p = lewat_smmu(gva, 1); if (p) *(u32 *)p = v; }
static int dilindungi(u32 r) { for (int i = 0; i < 32; i++) { u32 v = reg[0x880 + i], a = (v & 0xFFFFF) >> 2, n = 1u << (v >> 24 & 31); if (v >> 30 & 1 && r >= a && r < a + n) return 1; } return 0; }

static void salin2d(const u32 *b) {
    u32 si = reg[0x2107], di = reg[0x2110], sp = (reg[0x210A] & 0xFFFF) << 6, dp = (reg[0x2113] & 0xFFFF) << 6, u = (si & 255) == 48 ? 4 : 1; HARUS((si & 0x3FF) == (di & 0x3FF) && ((si & 255) == 48 || (si & 255) == 3) && reg[0x2181] == si && reg[0x2182] == di);
    HARUS(!(reg[0x2108] & 63) && !(reg[0x2111] & 63) && !reg[0x2109] && !reg[0x2112], "alamat harus rata 64"); HARUS(C.mode == 5 && (b[0] & 15) == 1);
    u32 x1 = b[1] & 0x3FFF, y1 = b[1] >> 16, x2 = b[2] & 0x3FFF, y2 = b[2] >> 16, kx = b[3] & 0x3FFF, ky = b[3] >> 16; HARUS(x2 >= x1 && y2 >= y1 && (b[4] & 0x3FFF) - kx == x2 - x1 && (b[4] >> 16) - ky == y2 - y1);
    for (u32 y = 0; y <= y2 - y1; y++) for (u32 x = 0; x <= x2 - x1; x++) { u32 s = reg[0x2108] + (y1 + y) * sp + (x1 + x) * u, d = reg[0x2111] + (ky + y) * dp + (kx + x) * u; u8 *p = lewat_smmu(s, 0), *q = lewat_smmu(d, 1); if (p && q) for (u32 k = 0; k < u; k++) q[k] = p[k]; }
    blit++;
}
static void paket(u32 (*ambil)(u32), u32 n, int dalam) {
    for (u32 i = 0; i < n;) {
        u32 h = ambil(i++), j = h >> 28, c, b[128];
        if (j == 4) {
            c = h & 0x7F; u32 r = h >> 8 & 0x3FFFF; HARUS((h >> 7 & 1) == ganjil(c) && (h >> 27 & 1) == ganjil(r) && c, "paritas paket 4 %08x", h);
            for (u32 k = 0; k < c; k++) { u32 v = ambil(i++); HARUS(!(C.lindung && dilindungi(r + k)), "perintah menulis register terlindung %x", r + k); reg[r + k] = v; }
        } else if (j == 7) {
            c = h & 0x3FFF; u32 op = h >> 16 & 0x7F; HARUS((h >> 15 & 1) == ganjil(c) && (h >> 23 & 1) == ganjil(op) && c < 128, "paritas paket 7 %08x", h); for (u32 k = 0; k < c; k++) b[k] = ambil(i++);
            HARUS(C.siap_ || op == PM4_CP_ME_INIT);
            switch (op) {
            case PM4_CP_ME_INIT: HARUS(c == 8 && b[0] == 0x2F && b[1] == 3 && b[5] == 0xB); C.siap_ = 1; break;
            case PM4_CP_SET_SECURE_MODE: HARUS(c == 1 && !b[0] && !dalam); if (C.zap) C.rahasia = 0; else { C.chip_mati = 1; return; } break;
            case PM4_CP_SET_PROTECTED_MODE: HARUS(!dalam, "aplikasi mengubah perlindungan"); C.lindung = b[0]; break;
            case PM4_CP_INDIRECT_BUFFER_PFE: { HARUS(c == 3 && !b[1] && !(b[0] & 3) && b[2] < 1 << 20 && C.lindung && !dalam); extern u32 ib_dasar_; ib_dasar_ = b[0]; extern u32 ambil_ib_(u32); paket(ambil_ib_, b[2], 1); ib_jalan++; break; }
            case PM4_CP_EVENT_WRITE: HARUS(c == 1 || c == 4); if (c == 4) { HARUS(!(b[1] & 3) && !b[2]); g_tulis(b[1], b[3]); if (b[0] >> 31) reg[0x4E1] |= A5XX_RBBM_INT_0_MASK_CP_CACHE_FLUSH_TS; } break;
            case PM4_CP_SET_RENDER_MODE: HARUS(c == 1 || c == 5); C.mode = b[0] & 15; break;
            case PM4_CP_BLIT: HARUS(c == 5); salin2d(b); break;
            case PM4_CP_CONTEXT_SWITCH_YIELD: HARUS(c == 4 && !dalam); break;
            case PM4_CP_PREEMPT_ENABLE_GLOBAL: case PM4_CP_PREEMPT_ENABLE_LOCAL: case PM4_CP_YIELD_ENABLE: HARUS(c == 1 && !dalam); break;
            case PM4_CP_WAIT_FOR_IDLE: HARUS(c == 0); break; case PM4_CP_NOP: break;
            default: HARUS(!"perintah tidak dikenal", "%x", op);
            }
        } else { HARUS(!"jenis paket salah", "%08x di %d", h, i - 1); return; }
        HARUS(i <= n, "paket terpotong");
    }
}
u32 ib_dasar_; u32 ambil_ib_(u32 i) { return g_baca(ib_dasar_ + 4 * i); }
static u32 awal_cincin; static u32 ambil_cincin(u32 i) { return g_baca((u32)C.cincin + 4 * ((awal_cincin + i) % (CINCIN_N / 4))); }

u32 rd(const volatile void *p) {
    u64 f = (u64)((const u8 *)p - PALSU); if (f > 0x100000000ull) { for (int i = 0; i < n_balok; i++) if ((const u8 *)p >= balok[i].va && (const u8 *)p + 4 <= balok[i].va + balok[i].n) return *(const volatile u32 *)p; HARUS(!"rd bukan register atau RAM bersama"); return 0; }
    if (f >= GCC_GPU && f < GCC_GPU + 0x100) { u32 o = (u32)(f - GCC_GPU), v = gcc[o / 4]; if (o == 0x1C || o == 0x4C) return (v & ~(1u << 31)) | (v & 1 ? 0 : 1u << 31); if (o == 0x20 || o == 0x30) return v | ((v & 1) && !(gcc[0x1C / 4] & 1 && o == 0x20) ? 0 : 1u << 31); if (o >= 0x28 && o <= 0x44) return v | (v & 1 ? 0 : 1u << 31); return v; }
    if (f == GCC_JEPIT) return jepit; if (f >= 0x0185F000 && f < 0x0185F040) return ldo[(f & 63) / 4]; if (f == 0x0194415C) return acc;
    if (f >= 0x01822000 && f < 0x01822040) { u32 v = pll[(f & 63) / 4]; return (f & 63) == 0 && (v & 6) == 6 ? v | 1u << 31 : v; }
    if ((f >= 0x01816000 && f < 0x01816040) || f == 0x01845004) return kripto[f & 0x3F ? (f & 0x3F) / 4 : 0] & ~1u;
    if (f >= GPU_FISIK && f < GPU_FISIK + GPU_LEBAR) {
        if (!inti_hidup()) { HARUS(!"membaca register GPU yang padam: HP macet", "%x", (u32)(f - GPU_FISIK) / 4); return 0; } u32 r = (u32)(f - GPU_FISIK) / 4;
        if (r == A5XX_CP_RB_RPTR) return C.baca; if (r == A5XX_RBBM_STATUS) return C.chip_mati ? 0x80000001 : 1; if (r == A5XX_VBIF_XIN_HALT_CTRL1) return reg[A5XX_VBIF_XIN_HALT_CTRL0]; if (r == A5XX_RBBM_PERFCTR_CP_0_LO) return (u32)((waktu - mulai_clock) * mhz()); return reg[r]; }
    if (f >= SMMU_CB0 && f < SMMU_CB0 + 0x1000) { HARUS(smmu_hidup(), "membaca SMMU yang padam: HP macet"); u32 o = (u32)(f - SMMU_CB0); return o == 0x7F4 ? 0 : cb[o / 4]; }
    HARUS(!"register tidak dikenal", "%x", (u32)f); return 0;
}
void wr(volatile void *p, u32 v) {
    u64 f = (u64)((volatile u8 *)p - PALSU); if (f > 0x100000000ull) { HARUS(!"wr bukan register"); return; }
    if (f >= 0x0185F000 && f < 0x0185F040) { HARUS(gcc[0x1C / 4] & 1, "catu daya diganti selagi rel inti hidup"); ldo[(f & 63) / 4] = v; return; } if (f == 0x0194415C) { acc = v; return; }
    if (f >= GCC_GPU && f < GCC_GPU + 0x100) { if (f - GCC_GPU == 0x1C && !(v & 1)) HARUS((ldo[7] & 0xE0000217) == 0x20000010 && !(acc & 1) && ldo[0] == 0x203 && ldo[1] == 0x05008600 && !ldo[2] && ldo[3] == 0xC3FC && ldo[5] == 0x004B1102, "catu daya inti belum disiapkan (%x)", ldo[7]);
        u32 o = (u32)(f - GCC_GPU); if (o == 0) { if (v & 1) { v &= ~1u; mulai_clock = waktu; if ((gcc[1] >> 8 & 7) == 2) HARUS((pll[0] & 7) == 7, "sumber clock GPLL3 belum hidup"); } }
        if (o == 0x1C && !(v & 1) && gcc[0x1C / 4] & 1) { HARUS(!(jepit & 1), "penjepit masih terpasang"); HARUS(gcc[0] & 2, "sumber clock harus dipaksa hidup"); }
        if ((o == 0x1C || o == 0x4C) && v & 1) { HARUS(!(gcc[0x20 / 4] & 1), "rel dimatikan selagi clock inti hidup"); if (o == 0x1C) { memset(reg, 0, sizeof reg); C.hidup = C.siap_ = 0; C.rahasia = 1; C.baca = 0; C.lindung = 0; C.chip_mati = 0; } else { memset(cb, 0, sizeof cb); C.aman = 0; memset(tlb, 0, sizeof tlb); } }
        gcc[o / 4] = o >= 0x1C ? v & ~(1u << 31) : v; return; }      /* bit 31 = keadaan, hanya bisa dibaca */
    if (f == GCC_JEPIT) { jepit = v; return; }
    if (f >= 0x01822000 && f < 0x01822040) { if ((f & 63) >= 4 && (f & 63) <= 0xC) HARUS(!(pll[0] & 2), "GPLL3 diubah selagi jalan"); pll[(f & 63) / 4] = v; return; }
    if ((f >= 0x01816000 && f < 0x01816040) || f == 0x01845004) { kripto[f & 0x3F ? (f & 0x3F) / 4 : 0] = v; return; }
    if (f >= SMMU_CB0 && f < SMMU_CB0 + 0x1000) {
        u32 o = (u32)(f - SMMU_CB0); HARUS(smmu_hidup(), "menulis SMMU yang padam: HP macet"); HARUS(C.aman, "SMMU diatur sebelum dunia aman memulihkannya");
        if (o == 0x610) { HARUS(v == 0); memset(tlb, 0, sizeof tlb); } if (o == 0x58) { cb[o / 4] &= ~v; return; } cb[o / 4] = v; return; }
    if (f >= GPU_FISIK && f < GPU_FISIK + GPU_LEBAR) {
        u32 r = (u32)(f - GPU_FISIK) / 4; HARUS(inti_hidup(), "menulis register GPU yang padam: HP macet (%x)", r); if (!inti_hidup()) return;
        if (r == A5XX_RBBM_INT_CLEAR_CMD) { reg[0x4E1] &= ~v; return; } reg[r] = v; if (C.chip_mati) return;
        if (r == A5XX_CP_PFP_ME_CNTL && !v) {
            for (int j = 0; j < 2; j++) { const u8 *w = j ? fw_pfp : fw_pm4; u32 n = (j ? n_pfp : n_pm4) - 4, a = reg[j ? 0x835 : 0x838]; HARUS(!reg[(j ? 0x835 : 0x838) + 1]); for (u32 i = 0; i < n; i += 4) if (g_baca(a + i) != *(u32 *)(w + 4 + i)) { HARUS(!"firmware CP salah salin", "%d di %x", j, i); break; } }
            C.cincin = (u64)reg[0x801] << 32 | reg[0x800]; HARUS((reg[0x802] & 63) == 12 && reg[0x802] >> 27 & 1); HARUS(reg[0x860] == 1 && reg[0xE8D] == GVA_GMEM + GMEM_LEBAR - 1); C.hidup = 1; }
        if (r == A5XX_CP_RB_WPTR) { HARUS(C.hidup && v < CINCIN_N / 4); u32 n = (v + CINCIN_N / 4 - C.baca) % (CINCIN_N / 4); awal_cincin = C.baca; paket(ambil_cincin, n, 0); if (!C.chip_mati) C.baca = v; }
        return; }
    HARUS(!"register tidak dikenal", "%x", (u32)f);
}
/* ---- dunia aman ---- */
void h_smc(u64 r[8]) {
    HARUS(pintu); u32 f = (u32)r[0]; static u64 meta; static int tahap; static int potong; r[7] = 0;
    if (f == 1) f = (u32)r[6]; else if (++potong % 3 == 0) { r[6] = f; r[0] = 1; return; }      /* sesekali terpotong interupsi, seperti aslinya */
    #define JAWAB(a, b) do { r[0] = (u64)(s64_)(a); r[1] = (b); return; } while (0)
    typedef long long s64_;
    switch (f) {
    case 0x42000C03: HARUS(r[1] == 1); JAWAB(0, 0x24000);
    case 0x42000C04: HARUS(r[1] == 0x23 && r[2] == TZPT_FISIK && r[3] == 0x24000 && !C.kolam); C.kolam = 1; JAWAB(0, 0);
    case 0x42000C02: HARUS(r[1] == 2 && r[2] == 18 && r[3] == 0 && C.kolam); HARUS(smmu_hidup(), "dunia aman menyentuh SMMU yang padam: HP macet"); C.aman = 1; JAWAB(0, 0);
    case 0x42000206: HARUS(r[2] == 13); { int ada = C.kunci_zap; C.kunci_zap = 0; tahap = 0; C.zap = 0; JAWAB(0, ada ? 0 : 5); }
    case 0x42000207: JAWAB(0, r[2] == 13);
    case 0x42000201: { HARUS(r[1] == 0x82 && r[2] == 13 && kripto[1]); meta = r[3]; const struct fw_kepala *k = (void *)fw_zap; u8 *p = fisik_ke_va(meta, k->nmeta); HARUS(p && !memcmp(p, fw_zap + k->meta, k->nmeta), "kepala firmware salah"); tahap = 1; JAWAB(0, 0); }
    case 0x42000202: HARUS(tahap == 1 && r[2] == 13 && r[3] == ZAP_FISIK && r[4] == 0x2000 && !(r[3] & 0xFFFFF)); tahap = 2; JAWAB(0, 0);
    case 0x42000205: { const struct fw_kepala *k = (void *)fw_zap; HARUS(tahap == 2 && !zap_terpetakan, "wilayah masih terpetakan"); HARUS(!memcmp(zap_ram, fw_zap + k->b[0].letak, k->b[0].isi)); HARUS(inti_hidup(), "program pembuka dijalankan di GPU yang padam"); C.zap = C.kunci_zap = 1; JAWAB(0, 0); }
    default: HARUS(!"panggilan dunia aman tidak dikenal", "%x", f); JAWAB(-1, 0);
    }
}

static struct gpu G; static struct gpu_fw F; static u32 gva_baru = GVA_KERNEL;
static struct gpu_ram minta(u32 n, int sifat) { struct gpu_ram m; n = (n + 4095) & ~4095u; m.va = ram(n, &m.fisik); m.n = n; m.gva = gva_baru; gva_baru += n + 4096; HARUS(!pt_petakan(&G.pt, m.gva, m.fisik, n, sifat)); return m; }
static u8 *muat(const char *n, u32 *p) { FILE *f = fopen(n, "rb"); if (!f) { printf("tidak ada %s\n", n); exit(2); } u8 *b = malloc(1 << 20); *p = (u32)fread(b, 1, 1 << 20, f); fclose(f); return b; }
static void uji_salin(u32 u, u32 l, u32 t, u32 sx, u32 sy, u32 kx, u32 ky) {
    u32 baris = (4096 * u + 63) & ~63u, tinggi = 64; struct gpu_ram a = minta(baris * tinggi, PT_BACA), b = minta(baris * tinggi, PT_TULIS), c = minta(4096, PT_BACA); smmu_segarkan(&G); u8 *x = (u8 *)a.va, *y = (u8 *)b.va;
    for (u32 i = 0; i < baris * tinggi; i++) { x[i] = (u8)rand(); y[i] = 0xEE; }
    struct gambar2d s = {a.gva, baris, u == 4 ? F2D_8888 : F2D_8, 0, t + sy}, d = {b.gva, baris, u == 4 ? F2D_8888 : F2D_8, 0, t + ky}; u32 *p = (u32 *)c.va, n = gpu_2d_salin(p, &s, sx, sy, &d, kx, ky, l, t); n += gpu_2d_siram(p + n, G.catatan.gva + 4 * CT_UJI, 0x1234);
    HARUS(gpu_ada_tempat(&G) >= KIRIMAN_KATA + 4); u32 sebelum = G.tulis; gpu_buka(&G); gpu_perintah(&G, c.gva, n); u32 pagar = gpu_tutup(&G); HARUS((G.tulis + CINCIN_N / 4 - sebelum) % (CINCIN_N / 4) <= KIRIMAN_KATA + 4);
    HARUS(!gpu_tunggu(&G, pagar, 1000)); HARUS(G.catatan.va[CT_UJI] == 0x1234); HARUS(gpu_sela(&G) & A5XX_RBBM_INT_0_MASK_CP_CACHE_FLUSH_TS); HARUS(!gpu_sela(&G));
    u32 beda = 0; for (u32 j = 0; j < tinggi; j++) for (u32 i = 0; i < baris; i++) { int di = j >= ky && j < ky + t && i >= kx * u && i < (kx + l) * u; u8 mau = di ? x[(j - ky + sy) * baris + i - kx * u + sx * u] : 0xEE; beda += y[j * baris + i] != mau; } HARUS(!beda, "%d byte", beda);
}
int main(int n, char **v) {
    if (n < 4) return 2; fw_pm4 = muat(v[1], &n_pm4); fw_pfp = muat(v[2], &n_pfp); fw_zap = muat(v[3], &n_zap); bicara = n > 4; srand(7);
    F.pm4 = fw_pm4; F.pfp = fw_pfp; F.npm4 = n_pm4; F.npfp = n_pfp; F.zap = (void *)fw_zap; gcc[0x1C / 4] = gcc[0x4C / 4] = 1; C.rahasia = 1;
    langkah = "tabel halaman"; G.pt.halaman = halaman; HARUS(!pt_siap(&G.pt)); HARUS(pt_petakan(&G.pt, 0x1001, 0x40000000, 4096, 1) && pt_petakan(&G.pt, 0x1000, 0x40000010, 4096, 1) && pt_petakan(&G.pt, 0xFFFFF000, 0x40000000, 8192, 1));
    HARUS(!pt_petakan(&G.pt, 0x3FFFF000, 0x50000000, 0x3000, PT_TULIS) && pt_cari(&G.pt, 0x40001234) == 0x50002234 && pt_cari(&G.pt, 0x3FFFFFFF) == 0x50000FFF && !pt_cari(&G.pt, 0x40002000)); pt_lepas(&G.pt, 0x40000000, 0x1000); HARUS(!pt_cari(&G.pt, 0x40000000) && pt_cari(&G.pt, 0x40001000)); pt_lepas(&G.pt, 0x3FFFF000, 0x3000);
    G.cincin = minta(CINCIN_N, PT_BACA); G.catatan = minta(CATATAN_N, PT_TULIS); G.pm4 = minta(n_pm4, PT_BACA); G.pfp = minta(n_pfp, PT_BACA); G.meta = minta(8192, PT_BACA);
    for (int kali = 0; kali < 3; kali++) {
        langkah = "nyala"; static const u32 M[3] = {200, 133, 400}; HARUS(!(G.konteks = 3, gpu_daya(&G, M[kali]))); HARUS(!gpu_mulai(&G, &F)); HARUS(!C.rahasia && C.lindung == (kali ? C.lindung : 0)); u32 u = gpu_ukur(&G); HARUS(u + 2 >= M[kali] && u <= M[kali] + 2, "%d", u);
        langkah = "2D"; uji_salin(4, 720, 60, 0, 0, 0, 0); uji_salin(4, 33, 7, 5, 3, 17, 11); uji_salin(1, 4000, 1, 3, 0, 9, 0);
        langkah = "cincin berputar"; struct gpu_ram c = minta(4096, PT_BACA); smmu_segarkan(&G); u32 q = 0; c.va[q++] = pkt7(PM4_CP_NOP, 3); q += 3; for (int i = 0; i < 2000 && salah < 5; i++) { HARUS(gpu_ada_tempat(&G) >= KIRIMAN_KATA + 12); gpu_buka(&G); for (int k = 0; k < 1 + i % 3; k++) gpu_perintah(&G, c.gva, q); u32 p = gpu_tutup(&G); HARUS(!gpu_tunggu(&G, p, 100) && gpu_sampai(&G) == p); }
        langkah = "clock"; static const u32 Z[] = {160, 267, 320, 400, 510, 560, 650, 510, 200}; for (u32 i = 0; i < 9; i++) { HARUS(!gpu_clock(&G, Z[i])); u = gpu_ukur(&G); HARUS(u + 2 >= Z[i] && u <= Z[i] + 2, "%d bukan %d", u, Z[i]); } HARUS(gpu_clock(&G, 123));
        langkah = "alamat salah"; HARUS(!galat_mmu); gpu_buka(&G); gpu_perintah(&G, 0x70000000, 0); u32 *p = (u32 *)c.va; q = gpu_2d_siram(p, 0x70000000, 1); gpu_perintah(&G, c.gva, q); u32 w = gpu_tutup(&G); HARUS(!gpu_tunggu(&G, w, 100)); HARUS(galat_mmu == 1 && cb[0x60 / 4] == 0x70000000); gpu_lapor(&G, "uji"); HARUS(!(cb[0x58 / 4])); galat_mmu = 0;
        langkah = "padam"; gpu_padam(&G); HARUS(!G.nyala && gcc[0x1C / 4] & 1 && gcc[0x4C / 4] & 1 && jepit & 1 && !(gcc[0x20 / 4] & 1)); gpu_lapor(&G, "padam"); smmu_segarkan(&G);
    }
    langkah = "zap ditolak"; HARUS(C.zap); G.zap_jadi = 0; G.pagar = 0xFFFFFFFE; HARUS(!gpu_daya(&G, 200) && !gpu_mulai(&G, &F)); for (int i = 0; i < 5; i++) { gpu_buka(&G); u32 p = gpu_tutup(&G); HARUS(p && !gpu_tunggu(&G, p, 100)); }      /* driver dimuat ulang; nomor pagar melewati nol */
    langkah = "tanpa zap"; gpu_padam(&G); C.zap = 0; G.zap_jadi = 1; HARUS(!gpu_daya(&G, 200)); HARUS(gpu_mulai(&G, &F) == -4 && !G.aman_jadi);
    printf("%s: %d salinan 2D, %d perintah\n", salah ? "GAGAL" : "SEMUA LULUS", blit, ib_jalan); return salah != 0;
}
