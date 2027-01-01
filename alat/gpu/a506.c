/* Lihat a506.h.
   SPDX-License-Identifier: GPL-2.0-only
   Urutan nyala dan angka register mengikuti driver Linux untuk chip yang sama (a5xx_gpu.c, qcom_iommu.c, gcc-msm8953.c, gdsc.c; hak cipta The Linux Foundation, Red Hat, dan ARM). */
#include "a506.h"

static inline u32  g_rd(struct gpu *g, u32 reg) { return rd(g->r + 4 * reg); }
static inline void g_wr(struct gpu *g, u32 reg, u32 v) { wr(g->r + 4 * reg, v); }
static inline void g_wr64(struct gpu *g, u32 reg, u64 v) { g_wr(g, reg, (u32)v); g_wr(g, reg + 1, (u32)(v >> 32)); }
static inline void g_ubah(struct gpu *g, u32 reg, u32 hapus, u32 pasang) { g_wr(g, reg, (g_rd(g, reg) & ~hapus) | pasang); }
static int tunggu_bit(u8 *p, u32 bit, u32 mau, u32 us) {
    for (u64 b = h_waktu() + us;; h_tunda(1)) { if ((rd(p) & bit) == mau) return 0; if (h_waktu() > b) return (rd(p) & bit) == mau ? 0 : -1; }
}

/* ---------------- tabel halaman ---------------- */
#define PTE_TABEL  3ull
#define PTE_HAL    3ull
#define PTE_UMUM   (1ull << 6)                 /* bukan hanya untuk mode istimewa */
#define PTE_RO     (1ull << 7)
#define PTE_LUAR   (2ull << 8)
#define PTE_DALAM  (3ull << 8)
#define PTE_AF     (1ull << 10)
#define PTE_NG     (1ull << 11)
#define PTE_ALAMAT 0xFFFFFFF000ull
#define MAIR       0xF404FF44u                 /* 0 = RAM tanpa cache, 1 = dengan cache, 2 = perangkat */

int pt_siap(struct pt *t) {
    if (!(t->l1 = t->halaman(t->k, &t->l1_fisik))) return -1;
    for (int i = 0; i < 4; i++) { if (!(t->l2[i] = t->halaman(t->k, &t->l2_fisik[i]))) return -1; t->l1[i] = t->l2_fisik[i] | PTE_TABEL; }
    sinkron(); return 0;
}
int pt_petakan(struct pt *t, u32 gva, u64 fisik, u32 n, int sifat) {
    if ((gva | n) & 4095 || fisik & 4095 || !n || gva + (u64)n > 1ull << 32) return -1;
    u64 b = PTE_HAL | PTE_UMUM | PTE_AF | PTE_NG | (sifat & PT_TULIS ? 0 : PTE_RO) | (sifat & PT_CACHE ? 1ull << 2 | PTE_DALAM : PTE_LUAR);
    for (u32 i = 0; i < n; i += 4096) {
        u32 a = gva + i, d = a >> 21;
        if (!t->l3[d]) { u64 f; if (!(t->l3[d] = t->halaman(t->k, &f))) return -2; sinkron(); t->l2[a >> 30][d & 511] = f | PTE_TABEL; }
        t->l3[d][a >> 12 & 511] = (fisik + i) | b;
    }
    sinkron(); return 0;
}
void pt_lepas(struct pt *t, u32 gva, u32 n) {
    for (u32 i = 0; i < n; i += 4096) { u32 a = gva + i; if (t->l3[a >> 21]) t->l3[a >> 21][a >> 12 & 511] = 0; }
    sinkron();
}
u64 pt_cari(struct pt *t, u32 gva) { volatile u64 *l = t->l3[gva >> 21]; u64 e = l ? l[gva >> 12 & 511] : 0; return e & 1 ? (e & PTE_ALAMAT) | (gva & 4095) : 0; }

/* ---------------- clock dan rel daya ---------------- */
enum { G_RCG = 0x00, G_CFG = 0x04, G_GDSC_GX = 0x1C, G_INTI = 0x20, G_RETENSI = 0x24, G_AHB = 0x28, G_BIMC_GPU = 0x30, G_BIMC_GFX = 0x34, G_TIMER = 0x40, G_AON = 0x44, G_GDSC_CX = 0x4C };
static int cabang(struct gpu *g, u32 letak, int nyala) {
    u8 *p = g->gcc + letak; wr(p, nyala ? rd(p) | 1 : rd(p) & ~1u);
    if (!nyala) return 0;
    for (u64 b = h_waktu() + 500;; h_tunda(1)) { u32 v = rd(p); if (!(v >> 31) || (v >> 28 & 7) == 2) return 0; if (h_waktu() > b) { h_log("gpu: clock %x tidak hidup (%08x)\n", letak, v); return -1; } }
}
static int rel(struct gpu *g, u32 letak, int nyala) {
    u8 *p = g->gcc + letak; u32 v = (rd(p) & ~0x00FFF006u) | 2u << 20 | 8u << 16 | 2u << 12; wr(p, v); v = nyala ? v & ~1u : v | 1; wr(p, v);
    if (tunggu_bit(p, 1u << 31, nyala ? 1u << 31 : 0, 2000)) { h_log("gpu: rel %x macet (%08x)\n", letak, rd(p)); return -1; }
    return 0;
}
static void simpan_isi(struct gpu *g, u32 letak, int ya) { u8 *p = g->gcc + letak; wr(p, ya ? rd(p) | 3u << 13 : rd(p) & ~(3u << 13)); }      /* memori dalam ikut menyala bersama relnya */
static u8 *jepit(void) { return h_peta(GCC_JEPIT, 4); }

/* Catu daya inti GPU: LDO khusus (sampai 320 MHz) atau langsung dari jalur CX lewat saklar (400 MHz ke atas), dan waktu memori dalam GPU (1 = tegangan LDO, 0 = tegangan CX).
   Angka dan urutannya dari driver pabrik (msm_gfx_ldo.c) dan device tree HP ini. Di sini selalu langsung dari CX: saklarnya dikendalikan chip bersama rel GX. */
#define GFX_LDO 0x0185F000u
#define GFX_ACC 0x0194415Cu
static int rel_inti(struct gpu *g) {
    static const u32 T[][2] = {{0, 0x203}, {4, 0x05008600}, {8, 0}, {0xC, 0xC3FC}, {0x14, 0x004B1102}}; static const u8 U[][2] = {{4, 1}, {9, 0}, {30, 0}, {1, 0}, {2, 0}, {0, 0}};
    u8 *p = h_peta(GFX_LDO, 0x40), *c = p + 0x1C, *a = h_peta(GFX_ACC, 4); if (!p || !a) return -1;
    h_log("gpu: LDO kendali %08x status %08x acuan %08x, isi %08x %08x %08x %08x %08x, waktu memori %08x\n", rd(c), rd(p + 0x28), rd(p + 0x18), rd(p), rd(p + 4), rd(p + 8), rd(p + 0xC), rd(p + 0x14), rd(a));
    if (g->pilih & GPU_P_TANPA_LDO) return 0;
    wr(c, (rd(c) & ~(1u << 31)) | 1u << 29); for (u32 i = 0; i < sizeof T / sizeof *T; i++) wr(p + T[i][0], T[i][1]); sinkron();
    for (u32 i = 0; i < sizeof U / sizeof *U; i++) wr(c, U[i][1] ? rd(c) | 1u << U[i][0] : rd(c) & ~(1u << U[i][0]));
    wr(a, rd(a) & ~1u); sinkron(); h_log("gpu: LDO kendali sekarang %08x status %08x, waktu memori %08x\n", rd(c), rd(p + 0x28), rd(a)); return 0;
}

/* GPLL0 = 800 MHz dan selalu hidup; GPLL3 khusus GPU dan disetel sendiri (1 sampai 2 GHz). Pembagi RCG: nilai = 2 x bagi - 1 */
#define GPLL3 0x01822000u
static int gpll3(u32 mhz2) {      /* mhz2 = dua kali clock GPU */
    u8 *p = h_peta(GPLL3, 0x40); if (!p) return -1;
    u32 l = mhz2 * 10 / 192; u64 a = ((u64)(mhz2 * 10 % 192) << 40) / 192;
    wr(p, rd(p) & ~5u); sinkron(); h_tunda(1); wr(p, rd(p) & ~2u);                       /* keluaran, reset, lalu jalur pintas dimatikan */
    wr(p + 4, l); wr(p + 8, (u32)a); wr(p + 0xC, (u32)(a >> 32)); wr(p + 0x18, 0x4001055B);
    wr(p + 0x10, (rd(p + 0x10) & ~(0xF00u | 3u << 20)) | 1u << 24 | 1);                   /* pembagi akhir 1, VCO 0, pecahan dipakai, keluaran utama */
    wr(p, rd(p) | 2); sinkron(); h_tunda(5); wr(p, rd(p) | 4);
    if (tunggu_bit(p, 1u << 31, 1u << 31, 200)) { h_log("gpu: GPLL3 tidak mengunci (%08x)\n", rd(p)); return -2; }
    wr(p, rd(p) | 1); sinkron(); return 0;
}
static const struct { u16 mhz; u8 sumber, bagi; } T[] = {{19, 0, 1}, {133, 1, 11}, {160, 1, 9}, {200, 1, 7}, {267, 1, 5}, {320, 1, 4}, {400, 1, 3}, {510, 2, 3}, {560, 2, 3}, {650, 2, 3}};
u32 gpu_clock_dekat(u32 mhz) { u32 r = T[0].mhz; for (u32 i = 0; i < sizeof T / sizeof *T; i++) if (T[i].mhz <= mhz) r = T[i].mhz; return r; }
int gpu_clock(struct gpu *g, u32 mhz) {
    for (u32 i = 0; i < sizeof T / sizeof *T; i++) if (T[i].mhz == mhz) {
        if (T[i].sumber == 2) {
            if (g->mhz > 400) { int r = gpu_clock(g, 400); if (r) return r; }              /* jangan mengubah GPLL3 selagi dipakai */
            if (gpll3(2 * mhz)) return -3;
        }
        wr(g->gcc + G_CFG, (u32)T[i].sumber << 8 | (T[i].sumber ? T[i].bagi : 0)); sinkron(); wr(g->gcc + G_RCG, rd(g->gcc + G_RCG) | 1);
        if (tunggu_bit(g->gcc + G_RCG, 1, 0, 500)) { h_log("gpu: sumber clock tidak berpindah (%08x)\n", rd(g->gcc + G_RCG)); return -4; }
        g->mhz = mhz; return 0;
    }
    return -5;
}

/* ---------------- unit memori ---------------- */
enum { CB_SCTLR = 0, CB_RESUME = 8, CB_TCR2 = 0x10, CB_TTBR0 = 0x20, CB_TTBR1 = 0x28, CB_TCR = 0x30, CB_MAIR0 = 0x38, CB_MAIR1 = 0x3C, CB_FSR = 0x58, CB_FAR = 0x60, CB_FSYNR0 = 0x68, CB_FSYNR1 = 0x6C, CB_TLBIASID = 0x610, CB_TLBIALL = 0x618, CB_TLBSYNC = 0x7F0, CB_TLBSTATUS = 0x7F4 };
#define FSR_SALAH 0xC00001FEu
static void cb_wr64(struct gpu *g, u32 o, u64 v) { wr(g->cb + o, (u32)v); wr(g->cb + o + 4, (u32)(v >> 32)); }
void smmu_segarkan(struct gpu *g) {
    if (!g->nyala) return;
    sinkron(); if (g->pilih & GPU_P_SEMUA_TLB) wr(g->cb + CB_TLBIALL, 0); else wr(g->cb + CB_TLBIASID, 0); wr(g->cb + CB_TLBSYNC, 0);
    if (tunggu_bit(g->cb + CB_TLBSTATUS, 1, 0, 100000)) { h_log("smmu: penyegaran macet\n"); g->galat = 1; }
}
/* Setelan khusus unit memori GPU: "attach-impl-defs" di device tree pabrik HP ini. Kernel pabrik memasangnya selagi unitnya dihentikan. */
#define SMMU_FISIK 0x01C40000u
static void smmu_khusus(struct gpu *g) {
    static const u32 T[][2] = {{0x6000, 0x270}, {0x6060, 0x1055}, {0x6800, 6}, {0x6900, 0x3FF}, {0x6924, 0x204}, {0x6928, 0x10800}, {0x6930, 0x400}, {0x6960, 0xFFFFFFFF}, {0x6B64, 0xA0000}, {0x6B68, 0xAAAB92A}};
    if (!(g->pilih & GPU_P_SMMU)) return; u8 *p = h_peta(SMMU_FISIK, 0x8000); if (!p) return;
    h_log("smmu: bawaan"); for (u32 i = 0; i < 10; i++) h_log(" %x=%08x", T[i][0], rd(p + T[i][0])); h_log("\n");
    wr(p + 0x6000, rd(p + 0x6000) | 4); sinkron(); if (tunggu_bit(p + 0x6000, 8, 8, 1000)) h_log("smmu: tidak mau berhenti (%08x)\n", rd(p + 0x6000));
    for (u32 i = 0; i < 10; i++) wr(p + T[i][0], T[i][1]); sinkron(); wr(p + 0x6000, rd(p + 0x6000) & ~4u); sinkron();
    h_log("smmu: sekarang"); for (u32 i = 0; i < 10; i++) h_log(" %x=%08x", T[i][0], rd(p + T[i][0])); h_log("\n");
}
static int smmu_mulai(struct gpu *g) {
    static int kolam; u64 h = 0; s32 r; u32 perlu = 0;
    h_dunia(1);
    if (!kolam) {      /* sekali sejak HP menyala: dunia aman minta RAM untuk tabel halamannya sendiri */
        r = scm(0xC, 3, 1, 0, 0, 0, &h); perlu = (u32)h; h_log("smmu: dunia aman butuh %d byte (%d)\n", perlu, r);
        if (!r && perlu && perlu <= TZPT_LEBAR) { r = scm(0xC, 4, 0x23, TZPT_FISIK, perlu, 0, &h); h_log("smmu: kolam diserahkan %d/%d\n", r, (u32)h); }
        kolam = 1;
    }
    r = scm(0xC, 2, 2, 18, 0, 0, &h); h_dunia(0);                                         /* 18 = GPU */
    h_log("smmu: pengaturan aman dipulihkan %d/%d\n", r, (u32)h); if (r || (s32)h) return -1;
    smmu_khusus(g); wr(g->cb + CB_SCTLR, 0); cb_wr64(g, CB_FAR, 0); wr(g->cb + CB_FSR, FSR_SALAH);
    cb_wr64(g, CB_TTBR0, g->pt.l1_fisik); cb_wr64(g, CB_TTBR1, 0); wr(g->cb + CB_TCR2, 2 | 7u << 15); wr(g->cb + CB_TCR, 1u << 31 | 1u << 23 | 2u << 12 | 0x20);
    wr(g->cb + CB_MAIR0, MAIR); wr(g->cb + CB_MAIR1, 0); sinkron();
    wr(g->cb + CB_SCTLR, 1u << 12 | 1u << 8 | 1u << 6 | 1u << 5 | 1u << 2 | 1u << 1 | 1);      /* salah alamat = dibatalkan dan dicatat, bukan ditahan */
    sinkron(); u32 s = rd(g->cb + CB_SCTLR), t = rd(g->cb + CB_TTBR0); h_log("smmu: SCTLR %08x TTBR0 %08x TCR %08x\n", s, t, rd(g->cb + CB_TCR));
    return (s & 1) && t == (u32)g->pt.l1_fisik ? 0 : -2;
}

int gpu_daya(struct gpu *g, u32 mhz) {
    g->r = h_peta(GPU_FISIK, GPU_LEBAR); g->cb = h_peta(SMMU_CB0, 0x1000); g->gcc = h_peta(GCC_GPU, 0x100); u8 *j = jepit(); g->galat = 0;
    if (!g->r || !g->cb || !g->gcc || !j) return -1;
    h_log("gpu: sebelum nyala rel %08x %08x, clock %08x %08x %08x\n", rd(g->gcc + G_GDSC_CX), rd(g->gcc + G_GDSC_GX), rd(g->gcc + G_RCG), rd(g->gcc + G_CFG), rd(g->gcc + G_INTI));
    if (rel(g, G_GDSC_CX, 1)) return -2;
    simpan_isi(g, G_INTI, 1); h_tunda(1);
    if (cabang(g, G_AHB, 1) || cabang(g, G_BIMC_GFX, 1)) return -3;
    if (gpu_clock(g, mhz)) return -4;
    wr(g->gcc + G_RCG, rd(g->gcc + G_RCG) | 2); h_tunda(1);                               /* sumber clock dipaksa hidup selama rel inti dinyalakan (seperti kernel pabrik) */
    (void)rel_inti(g); wr(j, rd(j) & ~1u); int r = rel(g, G_GDSC_GX, 1); simpan_isi(g, G_RCG, 1); simpan_isi(g, G_RETENSI, 1); h_tunda(1);
    wr(g->gcc + G_RCG, rd(g->gcc + G_RCG) & ~2u); if (r) return -5;
    if (cabang(g, G_INTI, 1) || cabang(g, G_BIMC_GPU, 1) || cabang(g, G_TIMER, 1) || cabang(g, G_AON, 1)) return -6;
    g->nyala = 1; if (smmu_mulai(g)) return -7;
    return 0;
}
void gpu_padam(struct gpu *g) {
    if (!g->gcc) return;
    if (g->nyala) {
        g_wr(g, A5XX_VBIF_XIN_HALT_CTRL0, 7);      /* tiga jalur ke RAM ditahan, lalu tunggu semua akses selesai */
        if (tunggu_bit(g->r + 4 * A5XX_VBIF_XIN_HALT_CTRL1, 7, 7, 10000)) h_log("gpu: jalur RAM tidak mau berhenti\n");
        g_wr(g, A5XX_VBIF_XIN_HALT_CTRL0, 0); wr(g->cb + CB_SCTLR, 0); sinkron();
    }
    g->nyala = 0; u8 *j = jepit();
    cabang(g, G_AON, 0); cabang(g, G_TIMER, 0); cabang(g, G_BIMC_GPU, 0); cabang(g, G_INTI, 0); h_tunda(2);
    simpan_isi(g, G_RCG, 0); simpan_isi(g, G_RETENSI, 0); (void)rel(g, G_GDSC_GX, 0); wr(j, rd(j) | 1);
    cabang(g, G_BIMC_GFX, 0); cabang(g, G_AHB, 0); h_tunda(2); simpan_isi(g, G_INTI, 0); (void)rel(g, G_GDSC_CX, 0);
}
u32 gpu_ukur(struct gpu *g) {
    u32 a = g_rd(g, A5XX_RBBM_PERFCTR_CP_0_LO); u64 m = h_waktu(); h_tunda(20000); u32 z = g_rd(g, A5XX_RBBM_PERFCTR_CP_0_LO); u64 l = h_waktu() - m;
    return l ? (u32)((z - a + l / 2) / l) : 0;
}

/* ---------------- register GPU ---------------- */
static const struct { u16 reg; u32 nilai; } hemat[] = {      /* pemutusan clock otomatis tiap bagian, untuk A505/A506/A508 */
    {A5XX_RBBM_CLOCK_CNTL_SP0, 0x02222222}, {A5XX_RBBM_CLOCK_CNTL2_SP0, 0x02222220}, {A5XX_RBBM_CLOCK_HYST_SP0, 0x0000F3CF}, {A5XX_RBBM_CLOCK_DELAY_SP0, 0x00000080},
    {A5XX_RBBM_CLOCK_CNTL_TP0, 0x22222222}, {A5XX_RBBM_CLOCK_CNTL2_TP0, 0x22222222}, {A5XX_RBBM_CLOCK_CNTL3_TP0, 0x00002222}, {A5XX_RBBM_CLOCK_HYST_TP0, 0x77777777},
    {A5XX_RBBM_CLOCK_HYST2_TP0, 0x77777777}, {A5XX_RBBM_CLOCK_HYST3_TP0, 0x00007777}, {A5XX_RBBM_CLOCK_DELAY_TP0, 0x11111111}, {A5XX_RBBM_CLOCK_DELAY2_TP0, 0x11111111},
    {A5XX_RBBM_CLOCK_DELAY3_TP0, 0x00001111}, {A5XX_RBBM_CLOCK_CNTL2_UCHE, 0x22222222}, {A5XX_RBBM_CLOCK_CNTL3_UCHE, 0x22222222},
    {A5XX_RBBM_CLOCK_CNTL4_UCHE, 0x00222222}, {A5XX_RBBM_CLOCK_CNTL_UCHE, 0x22222222}, {A5XX_RBBM_CLOCK_HYST_UCHE, 0x00FFFFF4}, {A5XX_RBBM_CLOCK_DELAY_UCHE, 0x00000002},
    {A5XX_RBBM_CLOCK_CNTL_RB0, 0x22222222}, {A5XX_RBBM_CLOCK_CNTL2_RB0, 0x00222222}, {A5XX_RBBM_CLOCK_CNTL_CCU0, 0x00022220}, {A5XX_RBBM_CLOCK_CNTL_RAC, 0x05522222},
    {A5XX_RBBM_CLOCK_CNTL2_RAC, 0x00505555}, {A5XX_RBBM_CLOCK_HYST_RB_CCU0, 0x04040404}, {A5XX_RBBM_CLOCK_HYST_RAC, 0x07444044},
    {A5XX_RBBM_CLOCK_DELAY_RB_CCU_L1_0, 0x00000002}, {A5XX_RBBM_CLOCK_DELAY_RAC, 0x00010011}, {A5XX_RBBM_CLOCK_CNTL_TSE_RAS_RBBM, 0x04222222},
    {A5XX_RBBM_CLOCK_MODE_GPC, 0x02222222}, {A5XX_RBBM_CLOCK_MODE_VFD, 0x00002222}, {A5XX_RBBM_CLOCK_HYST_TSE_RAS_RBBM, 0x00000000},
    {A5XX_RBBM_CLOCK_HYST_GPC, 0x04104004}, {A5XX_RBBM_CLOCK_HYST_VFD, 0x00000000}, {A5XX_RBBM_CLOCK_DELAY_HLSQ, 0x00000000},
    {A5XX_RBBM_CLOCK_DELAY_TSE_RAS_RBBM, 0x00004000}, {A5XX_RBBM_CLOCK_DELAY_GPC, 0x00000200}, {A5XX_RBBM_CLOCK_DELAY_VFD, 0x00002222},
};
static void hemat_clock(struct gpu *g, int ya) {
    for (u32 i = 0; i < sizeof hemat / sizeof *hemat; i++) g_wr(g, hemat[i].reg, ya ? hemat[i].nilai : 0);
    g_wr(g, A5XX_RBBM_CLOCK_CNTL, ya ? 0xAAA8AA00 : 0); g_wr(g, A5XX_RBBM_ISDB_CNT, ya ? 0x182 : 0x180);
}
#define LINDUNG(reg, pangkat) (1u << 30 | 1u << 29 | (u32)(pangkat) << 24 | (u32)(reg) << 2)      /* 2^pangkat register tidak boleh disentuh perintah dari aplikasi */
#define SELA_DIPAKAI (A5XX_RBBM_INT_0_MASK_RBBM_AHB_ERROR | A5XX_RBBM_INT_0_MASK_RBBM_TRANSFER_TIMEOUT | A5XX_RBBM_INT_0_MASK_RBBM_ME_MS_TIMEOUT | A5XX_RBBM_INT_0_MASK_RBBM_PFP_MS_TIMEOUT \
    | A5XX_RBBM_INT_0_MASK_RBBM_ETS_MS_TIMEOUT | A5XX_RBBM_INT_0_MASK_RBBM_ATB_ASYNC_OVERFLOW | A5XX_RBBM_INT_0_MASK_CP_HW_ERROR | A5XX_RBBM_INT_0_MASK_MISC_HANG_DETECT \
    | A5XX_RBBM_INT_0_MASK_CP_CACHE_FLUSH_TS | A5XX_RBBM_INT_0_MASK_UCHE_OOB_ACCESS)

static void atur_register(struct gpu *g) {
    /* A506 tidak punya pengatur daya sendiri (GPMU): clock pemroses shader ditahan dulu selagi pemutusan otomatisnya diisi */
    g_wr(g, A5XX_RBBM_CLOCK_CNTL, 0x55); hemat_clock(g, 1); g_ubah(g, A5XX_RBBM_CLOCK_CNTL, 0xFF, 0);

    g_wr(g, A5XX_VBIF_ROUND_ROBIN_QOS_ARB, 3); g_wr(g, A5XX_RBBM_PERFCTR_GPU_BUSY_MASKED, 0xFFFFFFFF); g_wr(g, A5XX_RBBM_AHB_CNTL0, 1);
    g_wr(g, A5XX_RBBM_INTERFACE_HANG_INT_CNTL, 1u << 30 | 0xFFFF); g_wr(g, A5XX_RBBM_PERFCTR_CNTL, 1); g_wr(g, A5XX_CP_PERFCTR_CP_SEL_0, 0); g_wr(g, A5XX_RBBM_PERFCTR_RBBM_SEL_0, 6);
    g_wr(g, A5XX_UCHE_CACHE_WAYS, 2); g_wr64(g, A5XX_UCHE_TRAP_BASE_LO, 0x0001FFFFFFFF0000ull); g_wr64(g, A5XX_UCHE_WRITE_THRU_BASE_LO, 0x0001FFFFFFFF0000ull);
    g_wr64(g, A5XX_UCHE_GMEM_RANGE_MIN_LO, GVA_GMEM); g_wr64(g, A5XX_UCHE_GMEM_RANGE_MAX_LO, GVA_GMEM + GMEM_LEBAR - 1);
    g_wr(g, A5XX_CP_MEQ_THRESHOLDS, 0x20); g_wr(g, A5XX_CP_MERCIU_SIZE, 0x400); g_wr(g, A5XX_CP_ROQ_THRESHOLDS_2, 0x40000030); g_wr(g, A5XX_CP_ROQ_THRESHOLDS_1, 0x20100D0A);
    g_wr(g, A5XX_PC_DBG_ECO_CNTL, 0x100u << 11 | 0x100u << 22 | 1u << 8);                 /* bit 8: gambar dua tahap selalu menunggu GPU diam */
    g_ubah(g, A5XX_RB_DBG_ECO_CNTL, 0, 1u << 9); g_wr(g, A5XX_UCHE_MODE_CNTL, 1u << 29); g_wr(g, A5XX_CP_CHICKEN_DBG, 0x02000000); g_wr(g, A5XX_RBBM_AHB_CNTL1, 0xA6FFFFFF);
    hemat_clock(g, 1); g_wr(g, A5XX_RBBM_AHB_CNTL2, 0x3F);
    g_wr(g, A5XX_TPL1_MODE_CNTL, 1u << 7); g_wr(g, A5XX_RB_MODE_CNTL, 1u << 1);           /* bit bank tertinggi RAM = 14 */
    g_ubah(g, A5XX_VPC_DBG_ECO_CNTL, 0, 1u << 10);

    static const u32 L[] = {LINDUNG(4, 2), LINDUNG(8, 3), LINDUNG(0x10, 4), LINDUNG(0x20, 5), LINDUNG(0x40, 6), LINDUNG(0x80, 6), LINDUNG(A5XX_RBBM_SECVID_TSB_TRUSTED_BASE_LO, 4), LINDUNG(A5XX_RBBM_SECVID_TRUST_CNTL, 1),
        LINDUNG(0x800, 6), LINDUNG(0x840, 3), LINDUNG(0x880, 5), LINDUNG(0xAA0, 0), LINDUNG(0xCC0, 0), LINDUNG(0xCF0, 1), LINDUNG(0xE68, 3), LINDUNG(0xE70, 4), LINDUNG(0xE80, 4), LINDUNG(0x10000, 15)};
    g_wr(g, A5XX_CP_PROTECT_CNTL, 7); for (u32 i = 0; i < sizeof L / 4; i++) g_wr(g, A5XX_CP_PROTECT + i, L[i]);
    g_wr(g, A5XX_RBBM_SECVID_TSB_CNTL, 0); g_wr64(g, A5XX_RBBM_SECVID_TSB_TRUSTED_BASE_LO, 0); g_wr(g, A5XX_RBBM_SECVID_TSB_TRUSTED_SIZE, 0);      /* tidak ada memori rahasia */

    static const u16 M[] = {A5XX_CP_ADDR_MODE_CNTL, A5XX_VSC_ADDR_MODE_CNTL, A5XX_GRAS_ADDR_MODE_CNTL, A5XX_RB_ADDR_MODE_CNTL, A5XX_PC_ADDR_MODE_CNTL, A5XX_HLSQ_ADDR_MODE_CNTL, A5XX_VFD_ADDR_MODE_CNTL,
        A5XX_VPC_ADDR_MODE_CNTL, A5XX_UCHE_ADDR_MODE_CNTL, A5XX_SP_ADDR_MODE_CNTL, A5XX_TPL1_ADDR_MODE_CNTL, A5XX_RBBM_SECVID_TSB_ADDR_MODE_CNTL};
    for (u32 i = 0; i < sizeof M / 2; i++) g_wr(g, M[i], 1);                              /* alamat 64 bit */
    g_ubah(g, A5XX_VPC_DBG_ECO_CNTL, 0, 1u << 23); g_ubah(g, A5XX_HLSQ_DBG_ECO_CNTL, 1u << 18, 0);
    if (g->pilih & GPU_P_TANPA_HEMAT) { hemat_clock(g, 0); h_log("gpu: pemutusan clock otomatis dimatikan\n"); }
}

/* ---------------- cincin ---------------- */
u32 gpu_ada_tempat(struct gpu *g) { u32 n = CINCIN_N / 4, b = g_rd(g, A5XX_CP_RB_RPTR); return (b + n - 1 - g->tulis) % n; }
static void kirim(struct gpu *g) { sinkron(); g_wr(g, A5XX_CP_RB_WPTR, g->tulis); }
void gpu_dorong(struct gpu *g) { kirim(g); }
int gpu_diam(struct gpu *g, u32 us) {
    for (u64 b = h_waktu() + us;;) {
        if (g_rd(g, A5XX_CP_RB_RPTR) == g->tulis && !(g_rd(g, A5XX_RBBM_STATUS) & ~A5XX_RBBM_STATUS_HI_BUSY)) return g_rd(g, A5XX_RBBM_INT_0_STATUS) & A5XX_RBBM_INT_0_MASK_MISC_HANG_DETECT ? -2 : 0;
        if (h_waktu() > b) return -1;
        h_tunda(us >= 100000 ? 50 : 1);
    }
}
static void satu(struct gpu *g, u32 op, u32 v) { cincin(g, pkt7(op, 1)); cincin(g, v); }
void gpu_buka(struct gpu *g) {      /* sama dengan a5xx_submit di Linux, dengan satu cincin dan tanpa penyela */
    satu(g, PM4_CP_PREEMPT_ENABLE_GLOBAL, 2);
    satu(g, PM4_CP_SET_PROTECTED_MODE, 0); cincin(g, pkt4(A5XX_CP_CONTEXT_SWITCH_SAVE_ADDR_LO, 2)); cincin(g, 0); cincin(g, 0); satu(g, PM4_CP_SET_PROTECTED_MODE, 1);      /* 1: perintah aplikasi tidak bisa menyentuh register yang dilindungi */
    satu(g, PM4_CP_PREEMPT_ENABLE_LOCAL, 0); satu(g, PM4_CP_YIELD_ENABLE, 2);
}
void gpu_perintah(struct gpu *g, u32 gva, u32 kata) { cincin(g, pkt7(PM4_CP_INDIRECT_BUFFER_PFE, 3)); cincin(g, gva); cincin(g, 0); cincin(g, kata); }
u32 gpu_tutup(struct gpu *g) {
    u32 p = ++g->pagar, a = g->catatan.gva + 4 * CT_PAGAR; if (!p) p = ++g->pagar;
    cincin(g, pkt7(PM4_CP_SET_RENDER_MODE, 5)); for (int i = 0; i < 5; i++) cincin(g, 0);
    satu(g, PM4_CP_YIELD_ENABLE, 1); cincin(g, pkt4(A5XX_CP_SCRATCH + 2, 1)); cincin(g, p);
    cincin(g, pkt7(PM4_CP_EVENT_WRITE, 4)); cincin(g, EV_CACHE_FLUSH_TS | 1u << 31); cincin(g, a); cincin(g, 0); cincin(g, p);
    kirim(g); return p;      /* Linux menutup dengan CP_CONTEXT_SWITCH_YIELD untuk penyela; di HP ini paket itu menulis ke alamat 0, dan penyela tidak dipakai */
}
int gpu_tunggu(struct gpu *g, u32 pagar, u32 us) {
    for (u64 b = h_waktu() + us; (s32)(gpu_sampai(g) - pagar) < 0;) { if (h_waktu() > b) return (s32)(gpu_sampai(g) - pagar) < 0 ? -1 : 0; h_tunda(us >= 100000 ? 20 : 1); }
    return 0;
}
u32 gpu_sela(struct gpu *g) {
    u32 s = g_rd(g, A5XX_RBBM_INT_0_STATUS); g_wr(g, A5XX_RBBM_INT_CLEAR_CMD, s & ~A5XX_RBBM_INT_0_MASK_RBBM_AHB_ERROR);
    if (s & A5XX_RBBM_INT_0_MASK_RBBM_AHB_ERROR) { g_wr(g, A5XX_RBBM_AHB_CMD, 1u << 4); g_wr(g, A5XX_RBBM_INT_CLEAR_CMD, A5XX_RBBM_INT_0_MASK_RBBM_AHB_ERROR); }      /* sumbernya dulu, baru interupsinya */
    if (s & A5XX_RBBM_INT_0_MASK_CP_HW_ERROR) { u32 c = g_rd(g, A5XX_CP_INTERRUPT_STATUS); static int n; if (n++ < 12) h_log("pemroses perintah mengeluh: %x, IB1 %08x+%x IB2 %08x+%x, hw %08x lindung %08x ahb %08x\n", c, g_rd(g, A5XX_CP_IB1_BASE), g_rd(g, A5XX_CP_IB1_BUFSZ), g_rd(g, A5XX_CP_IB2_BASE), g_rd(g, A5XX_CP_IB2_BUFSZ), g_rd(g, A5XX_CP_HW_FAULT), g_rd(g, A5XX_CP_PROTECT_STATUS), g_rd(g, A5XX_CP_AHB_FAULT)); }      /* membaca statusnya sekaligus memadamkannya; tanpa ini interupsinya membanjir */
    return s;
}
void gpu_lapor(struct gpu *g, const char *kapan) {
    if (!g->nyala) { h_log("gpu %s: padam\n", kapan); return; }
    h_log("gpu %s: status %08x %08x, sela %08x, cincin %d/%d, pagar %d/%d\n", kapan, g_rd(g, A5XX_RBBM_STATUS), g_rd(g, A5XX_RBBM_STATUS3), g_rd(g, A5XX_RBBM_INT_0_STATUS), g_rd(g, A5XX_CP_RB_RPTR), g_rd(g, A5XX_CP_RB_WPTR), g->catatan.va ? gpu_sampai(g) : 0, g->pagar);
    h_log("  perintah IB1 %08x+%x IB2 %08x+%x, CP sela %08x hw %08x ahb %08x lindung %08x, RBBM ahb %08x\n", g_rd(g, A5XX_CP_IB1_BASE), g_rd(g, A5XX_CP_IB1_BUFSZ), g_rd(g, A5XX_CP_IB2_BASE), g_rd(g, A5XX_CP_IB2_BUFSZ),
        g_rd(g, A5XX_CP_INTERRUPT_STATUS), g_rd(g, A5XX_CP_HW_FAULT), g_rd(g, A5XX_CP_AHB_FAULT), g_rd(g, A5XX_CP_PROTECT_STATUS), g_rd(g, A5XX_RBBM_AHB_ERROR_STATUS));
    u32 f = rd(g->cb + CB_FSR); h_log("  smmu FSR %08x alamat %08x%08x FSYNR %08x %08x\n", f, rd(g->cb + CB_FAR + 4), rd(g->cb + CB_FAR), rd(g->cb + CB_FSYNR0), rd(g->cb + CB_FSYNR1));
    g->alamat_salah = f & FSR_SALAH ? (u64)rd(g->cb + CB_FAR + 4) << 32 | rd(g->cb + CB_FAR) : 0; if (f & FSR_SALAH) wr(g->cb + CB_FSR, f);
}

int gpu_mulai(struct gpu *g, const struct gpu_fw *f) {
    if (f->npm4 < 8 || f->npfp < 8 || f->npm4 - 4 > g->pm4.n || f->npfp - 4 > g->pfp.n || f->zap->nmeta > g->meta.n) return -1;
    const u32 *a = f->pm4, *b = f->pfp;                                                   /* kata pertama berkas dilewati, sama dengan Linux */
    for (u32 i = 0; i < f->npm4 / 4 - 1; i++) g->pm4.va[i] = a[i + 1];
    for (u32 i = 0; i < f->npfp / 4 - 1; i++) g->pfp.va[i] = b[i + 1];
    g->catatan.va[CT_PAGAR] = g->pagar; g->tulis = 0; g->aman_jadi = 0; sinkron();

    h_log("gpu: bawaan chip RB %08x PC %08x HLSQ %08x VPC %08x UCHE %08x SP %08x\n", g_rd(g, A5XX_RB_DBG_ECO_CNTL), g_rd(g, A5XX_PC_DBG_ECO_CNTL), g_rd(g, A5XX_HLSQ_DBG_ECO_CNTL), g_rd(g, A5XX_VPC_DBG_ECO_CNTL), g_rd(g, A5XX_UCHE_DBG_ECO_CNTL), g_rd(g, A5XX_SP_DBG_ECO_CNTL));
    atur_register(g);
    g_wr64(g, A5XX_CP_ME_INSTR_BASE_LO, g->pm4.gva); g_wr64(g, A5XX_CP_PFP_INSTR_BASE_LO, g->pfp.gva); g_wr64(g, A5XX_CP_RB_BASE, g->cincin.gva);
    g_wr(g, A5XX_CP_RB_CNTL, 12 | 2u << 8 | 1u << 27);                                    /* 32 KiB, letak baca dibaca dari register */
    g_wr(g, A5XX_RBBM_INT_0_MASK, SELA_DIPAKAI); g_wr(g, A5XX_CP_PFP_ME_CNTL, 0);          /* pemroses perintah mulai jalan */

    const u32 awal[8] = {0x2F, g->konteks, 0x20000000, 0, 0, 0xB, 0, 0};                    /* 0xB: tunggu diam sesudah tiap gambar langsung dan 2D mode 3 */
    cincin(g, pkt7(PM4_CP_ME_INIT, 8)); for (int i = 0; i < 8; i++) cincin(g, awal[i]);
    kirim(g); int r = gpu_diam(g, 200000);
    if (r) { gpu_lapor(g, "ME_INIT gagal"); return -2; }
    h_log("gpu: pemroses perintah hidup, chip %d MHz terukur\n", gpu_ukur(g));

    if (!g->zap_jadi) {      /* GPU menyala dalam mode rahasia; hanya program kecil bertanda tangan pabrik yang bisa mengeluarkannya. A506 mengingatnya walau relnya dimatikan */
        (void)pas_matikan(f->zap->pas); for (u32 i = 0; i < (f->zap->nmeta + 3) / 4; i++) { u32 w = 0; const u8 *s = (const u8 *)f->zap + f->zap->meta + 4 * i; for (u32 k = 0; k < 4 && 4 * i + k < f->zap->nmeta; k++) w |= (u32)s[k] << 8 * k; g->meta.va[i] = w; }
        sinkron(); r = pas_nyalakan(f->zap, g->meta.fisik); if (r) { h_log("gpu: program pembuka ditolak dunia aman (%d)\n", r); return -3; }
        g->zap_jadi = 1;
    }
    cincin(g, pkt7(PM4_CP_SET_SECURE_MODE, 1)); cincin(g, 0); kirim(g);
    if (gpu_diam(g, 200000)) { gpu_lapor(g, "keluar dari mode rahasia gagal"); return -4; }
    g->aman_jadi = 1; return 0;
}

/* ---------------- mesin 2D ---------------- */
static u32 *isi4(u32 *p, u32 reg, u32 v) { *p++ = pkt4(reg, 1); *p++ = v; return p; }
static u32 *permukaan(u32 *p, u32 info, u32 gras, const struct gambar2d *s) {
    u32 i = s->format | (u32)s->urutan << 10; *p++ = pkt4(info, 9); *p++ = i; *p++ = s->gva; *p++ = 0; u32 lapis = s->lebar_baris / 64 * s->tinggi; *p++ = s->lebar_baris / 64 | (lapis < 0xFFFF ? lapis : 0xFFFF) << 16;      /* jarak antar lapisan harus ukuran gambarnya; kalau terlalu kecil, baris 1 sampai 3 tidak dibaca */
    for (int k = 0; k < 5; k++) *p++ = 0;
    return isi4(p, gras, i);
}
u32 gpu_2d_salin(u32 *q, const struct gambar2d *d, u32 dx, u32 dy, const struct gambar2d *k, u32 kx, u32 ky, u32 l, u32 t) {
    u32 *p = q;
    p = isi4(p, A5XX_RB_RENDER_CNTL, 8); p = isi4(p, A5XX_RB_2D_BLIT_CNTL, 0x86000000); p = isi4(p, A5XX_GRAS_2D_BLIT_CNTL, 0x86000000); p = isi4(p, 0x2184, 9); p = isi4(p, A5XX_RB_CNTL, 1u << 17);
    p = isi4(p, A5XX_RB_MODE_CNTL, 4); p = isi4(p, A5XX_SP_MODE_CNTL, 0xC); p = isi4(p, A5XX_TPL1_MODE_CNTL, 0x344); p = isi4(p, A5XX_HLSQ_MODE_CNTL, 2); p = isi4(p, A5XX_GRAS_CL_CNTL, 0x181);
    *p++ = pkt7(PM4_CP_SET_RENDER_MODE, 1); *p++ = 5;
    p = permukaan(p, A5XX_RB_2D_SRC_INFO, A5XX_GRAS_2D_SRC_INFO, d); p = permukaan(p, A5XX_RB_2D_DST_INFO, A5XX_GRAS_2D_DST_INFO, k);
    *p++ = pkt7(PM4_CP_BLIT, 5); *p++ = 1; *p++ = dx | dy << 16; *p++ = (dx + l - 1) | (dy + t - 1) << 16; *p++ = kx | ky << 16; *p++ = (kx + l - 1) | (ky + t - 1) << 16;
    *p++ = pkt7(PM4_CP_SET_RENDER_MODE, 1); *p++ = 8; *p++ = pkt7(PM4_CP_WAIT_FOR_IDLE, 0);
    return (u32)(p - q);
}
u32 gpu_2d_siram(u32 *q, u32 gva, u32 nilai) { u32 *p = q; *p++ = pkt7(PM4_CP_EVENT_WRITE, 4); *p++ = EV_PC_CCU_FLUSH_COLOR_TS; *p++ = gva; *p++ = 0; *p++ = nilai; return (u32)(p - q); }
