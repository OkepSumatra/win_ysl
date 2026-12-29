/* Lihat suara.h. Angka perintah mengikuti q6core/q6afe/q6adm/q6asm di kernel Linux, nilai register dari rekaman di HP ini (alat/suara/emas/emas2.txt). */
#include "suara.h"
enum { CORE = 3, AFE = 4, ASM = 7, ADM = 8 };
/* tiap arah: port AFE (PRIMARY_MI2S_RX / TERTIARY_MI2S_TX), clock bitnya, matriks dan jalur ADM; sesi ASM = arah + 1 */
static const struct { const char *nama; u32 port, clock, matriks, jalur, buka; } A[2] = {{"speaker", 0x1000, 0x100, 0, 1, 0x00010DD9}, {"mikrofon", 0x1005, 0x104, 1, 2, 0x00010DDA}};
#define PORT_ASM(a) (((a) + 1) << 8 | 1)
#define JAWAB 0x000110E8                     /* APR_BASIC_RSP_RESULT */
#define COBA(x) do { int hh = (x); if (hh) return hh; } while (0)
struct kepala { u16 jenis, panjang; u8 dari_svc, dari_dom; u16 dari_port; u8 ke_svc, ke_dom; u16 ke_port; u32 tanda, op; };
static struct smd K;
static u32 M[1024], *P = M + 5;              /* pesan masuk terakhir dan isinya; panjang kepalanya disebut di pesan itu sendiri (5 atau 8 kata) */
static u16 copp[2];
static int adm_buka[2], asm_buka[2], nyala_[2], dig = -1, ana = -1;
static u8 *D;                                /* chip suara digital di dalam SoC */

/* -1 tidak ada pesan, 0 pesan lain, 1 jawaban yang ditunggu */
static int ambil(u32 op, u32 balas, s32 *hasil) {
    int n = smd_terima(&K, M, sizeof M); if (n < 20) return -1;
    struct kepala *h = (void *)M; int nk = h->jenis >> 4 & 15, isi = (h->panjang < n ? h->panjang : n) / 4 - nk; u32 *p = P = M + nk;
    if (nk < 5 || isi < 0) { h_log("adsp: kepala pesan aneh %x\n", M[0]); return 0; }
    if (h->op == JAWAB && op && isi >= 2 && p[0] == op) { *hasil = (s32)p[1]; return !balas || p[1]; }
    if (balas && h->op == balas) { *hasil = 0; return 1; }
    h_log("adsp: pesan %x dari %d:%x: %x %x %x\n", h->op, h->dari_svc, h->dari_port, isi > 0 ? p[0] : 0, isi > 1 ? p[1] : 0, isi > 2 ? p[2] : 0);
    return 0;
}
static u32 batas_ms = 2000;
static int perintah2(const char *nama, u8 svc, u16 port, u16 tujuan, u32 op, u32 balas, const void *isi, u32 n) {
    struct kepala k = {0x250, (u16)(20 + n), svc, 5, port, svc, 4, tujuan, 0, op}; s32 h = 0;
    int r = smd_kirim(&K, &k, 20, isi, n);
    if (r) { h_log("%s: tidak terkirim (%d)\n", nama, r); return -100; }
    for (u64 b = h_waktu() + batas_ms * 1000ull; h_waktu() < b; h_tunda(100)) if (ambil(op, balas, &h) == 1) { if (h) h_log("%s: ditolak, kode %x\n", nama, h); return h; }
    h_log("%s: tidak dijawab\n", nama); return -101;
}
static int perintah(const char *nama, u8 svc, u16 port, u32 op, u32 balas, const void *isi, u32 n) { return perintah2(nama, svc, port, port, op, balas, isi, n); }
static void tutup_copp(int a) { perintah2("tutup pencampur", ADM, (u16)A[a].port, copp[a], 0x00010327, 0, NULL, 0); }
void suara_dengar(void) { s32 h; while (ambil(0, 0, &h) >= 0) ; }

int suara_siap(void) {
    COBA(smd_buka(&K, 2, 1, "apr_audio_svc", 8, 10000));
    for (int i = 0; ; i++) {                 /* sesudah prosesornya dinyalakan ulang, pertanyaan pertama kadang tidak dijawab: tanya lagi */
        batas_ms = 100; int r = perintah("tanya keadaan", CORE, 0, 0x0001290C, 0x0001290D, NULL, 0); batas_ms = 2000;
        if (!r && P[0]) { h_log("adsp: layanan suara siap setelah %d kali tanya\n", i + 1); break; }
        if (i > 100) return r ? r : -102;
        h_tunda(50000);
    }
    if (!perintah("versi", CORE, 0, 0x0001292C, 0x0001292D, NULL, 0)) h_log("adsp: versi %d.%d.%d.%d, %d layanan\n", P[0], P[1], P[2], P[3], P[4]);
    dig = spmi_siap(1, 0xF0); ana = spmi_siap(1, 0xF1); D = h_peta(0x0C0F0000, 0x1000);
    if (dig < 0 || ana < 0 || !D) return -103;
    h_log("chip suara: jenis %x:%x revisi %x, saluran %d %d\n", spmi_baca(dig, 5), spmi_baca(ana, 5), spmi_baca(ana, 2), dig, ana);
    return 0;
}

/* reg 0xF0xx = bagian digital chip daya, 0xF1xx = analog; hanya bit dalam topeng yang diubah */
static void bit(u32 reg, u8 topeng, u8 v) {
    int s = reg >> 8 == 0xF0 ? dig : ana, lama = topeng == 0xFF ? 0 : spmi_baca(s, reg);
    int r = lama < 0 ? lama : spmi_tulis(s, reg, (u8)((lama & ~topeng) | (v & topeng)));
    if (r) h_log("spmi %x: gagal (%d)\n", reg, r);
}
static void dbit(u32 reg, u32 topeng, u32 v) { wr(D + reg, (rd(D + reg) & ~topeng) | v); }

static int clock(u32 id, u32 hz, int nyala) {
    u32 p[] = {12 + 20, 0, 0, 0, 0x0001028F, 0x00010290, 20, 1, id, nyala ? hz : 0, 1, nyala};
    return perintah(nyala ? "clock nyala" : "clock mati", AFE, 0, 0x000100F3, 0, p, sizeof p);
}

static int chip_siap;
static void chip_awal(void) {                /* cajon2p0_wcd_reg_defaults dan msm8x16_wcd_codec_reg_init_val */
    static const u16 r[][2] = {{0xF0D0, 0xA5}, {0xF0DA, 0x0F}, {0xF1D0, 0xA5}, {0xF1DA, 0x0F}, {0xF165, 0x4C}, {0xF1C0, 0xA2}, {0xF183, 0xA8}, {0xF185, 0xA4}, {0xF1B3, 0x41},
        {0xF1B2, 0x69}, {0xF1B7, 0x01}, {0xF1B4, 0xE1}, {0xF1B0, 0x03}, {0xF1A1, 0x10}, {0xF1C2, 0x18}, {0xF194, 0xFA}, {0xF046, 0x80}, {0xF191, 0x12}, {0xF192, 0xFF}};
    for (u32 i = 0; i < sizeof r / sizeof *r; i++) bit(r[i][0], 0xFF, (u8)r[i][1]);
    static const u8 pin[] = {69, 70, 71, 72, 73, 74};                        /* jalur PDM ke chip suara: fungsi cdc_pdm0, 8 mA */
    for (int i = 0; i < 6; i++) pin_atur(pin[i], (pin[i] >= 70 && pin[i] <= 72 ? 2 : 1) << 2 | 3 << 6);
    chip_siap = 1;
}

static void bersama(int nyala) {             /* dipakai speaker dan mikrofon */
    if (nyala) { dbit(0x024, 1, 1); dbit(0x028, 3, 3); bit(0xF146, 0x30, 0x30); bit(0xF046, 0x80, 0x80); bit(0xF048, 0x0C, 0x0C); }
    else { dbit(0x028, 3, 0); dbit(0x024, 1, 0); bit(0xF048, 0x0C, 0); }
}
static void speaker(int nyala) {
    if (nyala) {
        dbit(0x0A4, 1, 1); wr(D + 0x00C, 0x33); dbit(0x01C, 4, 4);             /* 48 kHz, 16 bit */
        wr(D + 0x198, 0x03); wr(D + 0x090, 0x68); wr(D + 0x09C, 0);            /* saluran kiri masuk ke jalur RX3, 0 dB */
        bit(0xF04A, 0x80, 0x80); bit(0xF1B4, 0xE1, 0xE1);
        bit(0xF1C3, 0x40, 0); bit(0xF04A, 0x20, 0x20); bit(0xF1C3, 0x80, 0x80); h_tunda(500); bit(0xF1C3, 0x40, 0x40); h_tunda(500);    /* penaik tegangan */
        bit(0xF04A, 0x0C, 0x0C); dbit(0x000, 4, 4); dbit(0x000, 4, 0); dbit(0x020, 4, 4); wr(D + 0x094, 0x08);
        bit(0xF193, 0x88, 0x80); bit(0xF193, 0x01, 0x01);
        bit(0xF049, 0x10, 0x10); bit(0xF1AD, 0x20, 0x20); bit(0xF1AD, 0x80, 0x80); bit(0xF1AC, 0x08, 0x08); bit(0xF1AC, 0x40, 0x40); h_tunda(5000);
        bit(0xF1AC, 0x80, 0x80); bit(0xF1AC, 0x08, 0x00); bit(0xF1AD, 0x40, 0x40);
        return;
    }
    bit(0xF1AC, 0x80, 0); bit(0xF1AC, 0x40, 0); bit(0xF1AC, 0x08, 0); bit(0xF1AD, 0x80, 0); bit(0xF1AD, 0x40, 0); bit(0xF1AD, 0x20, 0); bit(0xF049, 0x10, 0);
    bit(0xF193, 0x01, 0); bit(0xF193, 0x80, 0); bit(0xF1C3, 0xDF, 0x5F); bit(0xF04A, 0xA4, 0); dbit(0x020, 4, 0); dbit(0x00C, 0x10, 0);
}
static void mikrofon(int nyala) {
    if (nyala) {
        wr(D + 0x010, 0x13); wr(D + 0x1A0, 0x01); wr(D + 0x288, 0x09); wr(D + 0x28C, 0x08); dbit(0x018, 1, 1); wr(D + 0x28C, 0); wr(D + 0x284, 0);   /* 48 kHz, 16 bit, mikrofon 1, masih bisu */
        bit(0xF141, 0xFF, 0x60); bit(0xF145, 0x02, 0x02); bit(0xF140, 0x80, 0x80);           /* catu mikrofon dari luar chip (MIC BIAS External) */
        bit(0xF049, 0x20, 0x20); bit(0xF04A, 0x10, 0x10); bit(0xF160, 0x33, 0x33); h_tunda(10000);
        bit(0xF163, 0x20, 0x20); bit(0xF050, 0x03, 0); h_tunda(1000); bit(0xF160, 0x80, 0x80); h_tunda(12000); bit(0xF163, 0x20, 0); h_tunda(20000);
        wr(D + 0x288, 0x08); return;
    }
    wr(D + 0x288, 0x09); bit(0xF160, 0x80, 0); bit(0xF04A, 0x10, 0); bit(0xF049, 0x20, 0); bit(0xF050, 0x03, 0x02); bit(0xF140, 0x80, 0); bit(0xF145, 0x02, 0);
    dbit(0x014, 1, 1); dbit(0x014, 1, 0); dbit(0x018, 1, 0); wr(D + 0x010, 0x03);
}

int suara_jalur(int a, int nyala) {
    u32 q[] = {A[a].port};
    if (nyala == nyala_[a]) return 0;
    if (nyala) {
        u8 *mux = h_peta(0x0C051000, 8); if (!mux) return -104;
        wr(mux + 4, rd(mux + 4) | 0x00010000); wr(mux, rd(mux) | 0x00200000);
        COBA(clock(A[a].clock, 1536000, 1));                                     /* clock bit: 48000 x 16 x 2 */
        if (!nyala_[!a]) COBA(clock(0x303, 9600000, 1));                        /* clock inti chip suara digital; sebelum ini registernya tidak boleh disentuh */
        if (!chip_siap) chip_awal();
        if (!nyala_[!a]) bersama(1);
        if (a) mikrofon(1); else speaker(1);
        u32 p[] = {A[a].port | (12 + 20) << 16, 0, 0, 0, 0x0001020C, 0x0001020D, 20, 1, 16 | 1 << 16, 0 | 1 << 16, 48000, 0};   /* 16 bit, jalur SD0, mono, kita yang memberi clock */
        COBA(perintah("setelan port", AFE, 0, 0x000100EF, 0, p, sizeof p));
        COBA(perintah("port nyala", AFE, 0, 0x000100E5, 0, q, 4));
        nyala_[a] = 1; return 0;
    }
    if (!a) suara_penguat(0);
    nyala_[a] = 0; int r = perintah("port mati", AFE, 0, 0x000100E6, 0, q, 4);
    h_tunda(20000); if (a) mikrofon(0); else speaker(0);
    if (!nyala_[!a]) { bersama(0); clock(0x303, 0, 0); }
    clock(A[a].clock, 0, 0);
    return r;
}

void suara_penguat(int nyala) {              /* AW8738: tiap naik satu kali = satu mode, kernel HP ini memberi dua */
    pin_atur(139, nyala ? 0x2C3 : 0x240); pin_nilai(139, 0); if (!nyala) return;
    h_tunda(2000); u64 t = h_genting(); pin_nilai(139, 1); h_tunda(2); pin_nilai(139, 0); h_tunda(2); pin_nilai(139, 1); h_santai(t); h_tunda(3000);
}

int suara_buka(int a, u64 cincin, u32 byte, u64 posisi, u32 laju, u32 sal) {
    if (!adm_buka[a]) {
        u32 p[] = {0x2000 | A[a].jalur << 16, A[a].port | 0xFFFFu << 16, 0x00010312, 1 | 16 << 16, 48000, 3, 0};      /* latensi rendah, tanpa efek, satu saluran tengah */
        COBA(perintah("pencampur", ADM, (u16)A[a].port, 0x00010326, 0x00010329, p, sizeof p));
        if (P[0]) { h_log("pencampur: kode %x\n", P[0]); return (int)P[0]; }
        copp[a] = (u16)P[1]; adm_buka[a] = 1; h_log("%s: pencampur nomor %x\n", A[a].nama, copp[a]);
    }
    u32 lo = (u32)cincin, hi = (u32)(cincin >> 32), pl = (u32)posisi, ph = (u32)(posisi >> 32);
    u32 p[] = {1u << 29, 16 << 16, 0x00010BE4, 0x00010DDC, pl, ph, 3 | 1 << 16, 0, lo, hi, byte, 3 | 1 << 16, 0, 0,
        sal | 16 << 16, laju, 1 | 16 << 16, sal == 1 ? 3 : 1 | 2 << 8, 0, pl, ph, 4096, lo, hi, (byte + 4095) & ~4095u};
    COBA(perintah("aliran", ASM, PORT_ASM(a), A[a].buka, 0, p, sizeof p)); asm_buka[a] = 1;
    u32 q[] = {A[a].matriks, 1, (u32)(a + 1) | 1 << 16, copp[a]};
    return perintah("rute", ADM, 0, 0x00010325, 0, q, sizeof q);
}
int suara_jalan(int a) { u32 p[] = {0, 0, 0}; return perintah("jalan", ASM, PORT_ASM(a), 0x00010DAA, 0, p, sizeof p); }
int suara_jeda(int a) { return perintah("jeda", ASM, PORT_ASM(a), 0x00010BD3, 0, NULL, 0); }
int suara_tutup(int a) {
    if (!asm_buka[a]) return 0;
    asm_buka[a] = 0; suara_jeda(a); perintah("kosongkan", ASM, PORT_ASM(a), 0x00010BCE, 0, NULL, 0);
    return perintah("tutup", ASM, PORT_ASM(a), 0x00010BCD, 0, NULL, 0);
}

/* tutup semuanya dengan rapi sebelum prosesor audio dimatikan atau driver dilepas */
void suara_lepas(void) {
    for (int a = 0; a < 2; a++) { suara_tutup(a); suara_jalur(a, 0); if (adm_buka[a]) { tutup_copp(a); adm_buka[a] = 0; } }
    smd_tutup(&K);
}
