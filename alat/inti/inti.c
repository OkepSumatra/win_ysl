/* Lihat inti.h. Urutan dan angka register mengikuti driver Linux untuk chip yang sama (smem, qcom_smd, qcom_scm, spmi-pmic-arb). */
#include "inti.h"
#define SMEM_FISIK  0x86300000u
#define SMEM_UKURAN 0x00100000u
#define KUNCI_SMEM  (0x01905000u + 3 * 0x1000)
#define IPC         0x0B011008u

/* ---------------- memori bersama ---------------- */
static u8 *S, *kunci;
static struct { u8 *p; u32 n, baris; } bagian[8];

int smem_siap(void) {
    if (S) return 0;
    u8 *s = h_peta(SMEM_FISIK, SMEM_UKURAN); kunci = h_peta(KUNCI_SMEM, 4);
    if (!s || !kunci) return -1;
    if (rd(s + 0xC0) != 1) { h_log("smem: belum disiapkan (%x)\n", rd(s + 0xC0)); return -2; }
    u8 *t = s + SMEM_UKURAN - 4096;
    if (rd(t) == 0x434F5424) for (u32 i = 0, n = rd(t + 8); i < n && i < 40; i++) {
        u8 *e = t + 32 + 48 * i; u32 off = rd(e), uk = rd(e + 4), h = rd(e + 12), a = h & 0xFFFF, b = h >> 16, lain = a ? a : b;
        if ((a && b) || lain >= 8 || !uk || off + uk > SMEM_UKURAN || rd(s + off) != 0x54525024) continue;
        bagian[lain].p = s + off; bagian[lain].n = uk; bagian[lain].baris = rd(e + 16) ? rd(e + 16) : 32;
    }
    h_log("smem: versi %x, bagian audio %s, wifi %s, modem %s\n", rd(s + 0x40 + 7 * 4), bagian[2].p ? "ada" : "tidak", bagian[4].p ? "ada" : "tidak", bagian[1].p ? "ada" : "tidak");
    S = s; return 0;
}

static int kunci_ambil(void) {
    for (int i = 0; i < 100000; i++) { wr(kunci, 1); sinkron(); if (rd(kunci) == 1) return 1; h_tunda(10); }
    h_log("smem: kunci tidak didapat (dipegang %x)\n", rd(kunci)); return 0;
}
static void kunci_lepas(void) { sinkron(); wr(kunci, 0); sinkron(); }

void *smem_cari(u32 host, u32 benda, u32 *ukuran) {
    if (smem_siap()) return NULL;
    if (host < 8 && bagian[host].p) {
        u8 *p = bagian[host].p, *akhir = p + rd(p + 12), *e;
        for (e = p + 32; e < akhir;) {
            u32 a = rd(e), n = rd(e + 4), pad = rd(e + 8);
            if ((a & 0xFFFF) != 0xA5A5) return NULL;
            if (a >> 16 == benda) { if (ukuran) *ukuran = n - (pad & 0xFFFF); return e + 16 + (pad >> 16); }
            e += 16 + (pad >> 16) + n;
        }
        u32 kep = (16 + bagian[host].baris - 1) & ~(bagian[host].baris - 1); u8 *ujung = p + rd(p + 16);
        for (e = p + rd(p + 8) - kep; e > ujung;) {
            u32 a = rd(e), n = rd(e + 4), pad = rd(e + 8);
            if ((a & 0xFFFF) != 0xA5A5) return NULL;
            if (a >> 16 == benda) { if (ukuran) *ukuran = n - (pad & 0xFFFF); return e - n; }
            e -= n + kep;
        }
        return NULL;
    }
    u8 *t = S + 0xD0 + 16 * benda;
    if (!rd(t) || rd(t + 4) + rd(t + 8) > SMEM_UKURAN) return NULL;
    if (ukuran) *ukuran = rd(t + 8);
    return S + rd(t + 4);
}

void *smem_buat(u32 host, u32 benda, u32 ukuran) {
    void *h = smem_cari(host, benda, NULL);
    if (h || smem_siap() || !kunci_ambil()) return h;
    u32 n = (ukuran + 7) & ~7u;
    if ((h = smem_cari(host, benda, NULL)) != NULL) ;
    else if (host < 8 && bagian[host].p) {
        u8 *p = bagian[host].p, *e = p + rd(p + 12);
        if (e + 16 + n <= p + rd(p + 16)) {
            wr(e + 4, n); wr(e + 8, n - ukuran); wr(e + 12, 0); wr(e, 0xA5A5 | benda << 16); sinkron(); wr(p + 12, rd(p + 12) + 16 + n);
        }
    } else if (n <= rd(S + 0xC8)) {
        u8 *t = S + 0xD0 + 16 * benda;
        wr(t + 4, rd(S + 0xC4)); wr(t + 8, n); wr(t + 12, 0); sinkron(); wr(t, 1); wr(S + 0xC4, rd(S + 0xC4) + n); wr(S + 0xC8, rd(S + 0xC8) - n);
    }
    kunci_lepas();
    return smem_cari(host, benda, NULL);
}

/* ---------------- saluran pesan ---------------- */
enum { STATE, DSR, CTS, CD, RI, HEADF, TAILF, STATEF, BLOCK, TAIL, HEAD };
static const struct { u32 tabel, info, fifo; } TB[2] = {{13, 14, 338}, {266, 138, 202}};
static u32 cb(struct smd *k, u8 *i, int f) { return k->kata ? rd(i + 4 * f) : f == STATE ? rd(i) : f >= TAIL ? rd(i + 12 + 4 * (f - TAIL)) : *(volatile u8 *)(i + 3 + f); }
static void ct(struct smd *k, u8 *i, int f, u32 v) { if (k->kata) wr(i + 4 * f, v); else if (f == STATE) wr(i, v); else if (f >= TAIL) wr(i + 12 + 4 * (f - TAIL), v); else *(volatile u8 *)(i + 3 + f) = (u8)v; }

static u8 *ipc_reg;
void ipc_ketuk(u32 bit) { if (!ipc_reg) ipc_reg = h_peta(IPC, 4); sinkron(); wr(ipc_reg, 1u << bit); }

static void keadaan(struct smd *k, u32 s) {
    ct(k, k->tinfo, DSR, s == 2); ct(k, k->tinfo, CTS, s == 2); ct(k, k->tinfo, CD, s == 2); ct(k, k->tinfo, STATE, s); ct(k, k->tinfo, STATEF, 1); ipc_ketuk(k->bit);
}
static int tunggu_lawan(struct smd *k, u32 min, u32 ms) {
    for (u64 b = h_waktu() + ms * 1000ull; h_waktu() < b; h_tunda(200)) { u32 s = cb(k, k->rinfo, STATE); if (s >= min && s <= 2) return 0; }
    return -1;
}

void smd_daftar(u32 host) {
    for (int t = 0; t < 2; t++) { u32 uk; u8 *d = smem_cari(host, TB[t].tabel, &uk); if (!d) continue;
        for (u32 i = 0; i < 64 && 32 * i < uk; i++) { char nama[24]; for (int j = 0; j < 20; j += 4) { u32 w = rd(d + 32 * i + j); memcpy(nama + j, &w, 4); } nama[20] = 0;
            if (nama[0]) h_log("  saluran %d/%d \"%s\" cid %d sisi %x\n", t, i, nama, rd(d + 32 * i + 20), rd(d + 32 * i + 24)); } }
}

/* sebelum prosesor bantu dinyalakan ulang: buang keadaan saluran dari nyala sebelumnya */
void smd_bersih(u32 host) {
    for (int t = 0; t < 2; t++) { u32 uk, ni; u8 *d = smem_cari(host, TB[t].tabel, &uk); if (!d) continue;
        for (u32 i = 0; i < 64 && 32 * i < uk; i++) { if (!rd(d + 32 * i) || !rd(d + 32 * i + 28)) continue;
            u8 *info = smem_cari(host, TB[t].info + rd(d + 32 * i + 20), &ni); for (u32 q = 0; info && q < ni; q += 4) wr(info + q, 0); } }
    sinkron();
}

static int tutup_rapi(struct smd *k) {       /* seperti bootloader: 4, tunggu lawan pergi, baru 0 (ditulis pemanggil, dan harus bertahan cukup lama untuk terlihat) */
    u64 a = h_waktu(); u32 s = 4; keadaan(k, 4);
    while (cb(k, k->rinfo, STATE) == 2 && h_waktu() - a < 1000000) { h_tunda(200); if (s && h_waktu() - a > 500000) keadaan(k, s = 0); }      /* 4 tidak digubris: langsung 0, seperti pihak yang hilang */
    h_log("smd: saluran lama ditutup, lawan %d dalam %d us\n", cb(k, k->rinfo, STATE), (u32)(h_waktu() - a)); return cb(k, k->rinfo, STATE) == 2 ? -5 : 0;
}

int smd_sambung(struct smd *k) {       /* mulai dari keadaan kosong, lalu buka dari sisi kita dan tunggu lawan */
    for (int i = 0; i < 3; i++) {
        if (cb(k, k->rinfo, STATE) == 2 && tutup_rapi(k)) return -5;      /* lawan masih tersambung dengan pemakai sebelumnya (driver diganti tanpa restart). Tanpa ditutup dulu hitungannya tetap yang lama dan permintaan kita dibaca dari tempat yang salah */
        ct(k, k->tinfo, STATE, 0); for (int f = DSR; f <= TAILF; f++) ct(k, k->tinfo, f, 0);
        ct(k, k->tinfo, STATEF, 1); ct(k, k->tinfo, BLOCK, 1); ct(k, k->tinfo, HEAD, 0); ct(k, k->rinfo, TAIL, 0); ipc_ketuk(k->bit);
        h_tunda(2000);                 /* lawan harus sempat melihat 0: kalau yang terlihat hanya 4 lalu 2, atau 2 lalu 2, prosesor daya berhenti di 1 selamanya (terukur di HP, 29 Des) */
        keadaan(k, 1);
        keadaan(k, 2);
        if (!tunggu_lawan(k, 2, i < 2 ? 200 : 3000)) return 0;
        h_log("smd: lawan berhenti di %d\n", cb(k, k->rinfo, STATE)); keadaan(k, 0); h_tunda(2000);
    }
    return -4;
}

int smd_buka(struct smd *k, u32 host, u32 sisi, const char *nama, u32 bit, u32 ms) {
    u32 nn = 0, cid = 0; while (nama[nn]) nn++;
    int t = -1;
    for (u64 b = h_waktu() + ms * 1000ull; t < 0 && h_waktu() < b; h_tunda(2000))
        for (int j = 0; t < 0 && j < 2; j++) { u32 uk; u8 *d = smem_cari(host, TB[j].tabel, &uk);
            for (u32 i = 0; d && t < 0 && i < 64 && 32 * i < uk; i++) { char ada[20]; for (int q = 0; q < 20; q += 4) { u32 w = rd(d + 32 * i + q); memcpy(ada + q, &w, 4); }
                if (!memcmp(ada, nama, nn + 1) && (rd(d + 32 * i + 24) & 0xFF) == sisi && rd(d + 32 * i + 28)) { cid = rd(d + 32 * i + 20); t = j; } } }
    if (t < 0) { h_log("smd: saluran \"%s\" tidak muncul\n", nama); return -1; }
    u32 ni = 0, nf = 0; u8 *info = NULL, *fifo = NULL;
    for (int i = 0; i < 100 && !(info && fifo); i++) { info = smem_cari(host, TB[t].info + cid, &ni); fifo = smem_cari(host, TB[t].fifo + cid, &nf); if (!(info && fifo)) h_tunda(2000); }
    if (!info || !fifo || (ni != 88 && ni != 40)) { h_log("smd: \"%s\" info %p (%d) fifo %p (%d)\n", nama, info, ni, fifo, nf); return -2; }
    k->kata = ni == 88; k->tinfo = info; k->rinfo = info + ni / 2; k->n = nf / 2; k->tx = fifo; k->rx = fifo + nf / 2; k->bit = bit;
    if (tunggu_lawan(k, 1, ms)) { h_log("smd: \"%s\" ada, tetapi lawan belum membukanya (%d)\n", nama, cb(k, k->rinfo, STATE)); return -3; }      /* membuka lebih dulu dari lawan membuat pesan pertama hilang */
    h_log("smd: \"%s\" cid %d, %d byte per arah, info %d, lawan %d\n", nama, cid, k->n, ni, cb(k, k->rinfo, STATE));
    return smd_sambung(k);
}

void smd_tutup(struct smd *k) { if (k->n) { keadaan(k, 0); k->n = 0; } }
void smd_lepas(struct smd *k) { if (k->n) { (void)tutup_rapi(k); keadaan(k, 0); k->n = 0; } }      /* menutup jalur yang masih dipakai pihak lain sesudah kita (prosesor daya) */

/* antrian saluran: per kata kalau rata, per byte kalau panjang paketnya ganjil (hanya saluran jenis byte yang boleh begitu) */
static u32 tulis_fifo(struct smd *k, u32 h, const u8 *p, u32 n) {
    for (u32 i = 0, l; i < n; i += l, h = (h + l) & (k->n - 1)) { l = (h & 3) || n - i < 4 ? 1 : 4; if (l == 1) *(volatile u8 *)(k->tx + h) = p[i]; else { u32 w; memcpy(&w, p + i, 4); wr(k->tx + h, w); } }
    return h;
}
static u32 baca_fifo(struct smd *k, u32 t, u8 *p, u32 n) {
    for (u32 i = 0, l; i < n; i += l, t = (t + l) & (k->n - 1)) { l = (t & 3) || n - i < 4 ? 1 : 4; if (l == 1) p[i] = *(volatile u8 *)(k->rx + t); else { u32 w = rd(k->rx + t); memcpy(p + i, &w, 4); } }
    return t;
}

int smd_kirim(struct smd *k, const void *a, u32 na, const void *b, u32 nb) {
    u32 kep[5] = {na + nb}, perlu = 20 + na + nb, h = cb(k, k->tinfo, HEAD);
    if ((k->kata && (na | nb) & 3) || perlu >= k->n) return -1;
    for (int i = 0; k->n - 1 - ((h - cb(k, k->tinfo, TAIL)) & (k->n - 1)) < perlu; i++) { if (i > 5000) return -2; h_tunda(100); }
    ct(k, k->tinfo, TAILF, 0);
    h = tulis_fifo(k, h, (u8 *)kep, 20); h = tulis_fifo(k, h, a, na); h = tulis_fifo(k, h, b, nb); sinkron();
    ct(k, k->tinfo, HEAD, h); ct(k, k->tinfo, HEADF, 1); ipc_ketuk(k->bit);
    return 0;
}

int smd_terima(struct smd *k, void *isi, u32 maks) {
    u32 t = cb(k, k->rinfo, TAIL), m = k->n - 1, ada = (cb(k, k->rinfo, HEAD) - t) & m;
    if (ada < 20) return 0;
    u32 n; baca_fifo(k, t, (u8 *)&n, 4); if (ada < 20 + n) return 0;
    ct(k, k->rinfo, STATEF, 0); ct(k, k->rinfo, HEADF, 0);
    t = (t + 20) & m;
    baca_fifo(k, t, isi, n < maks ? n : maks); t = (t + n) & m;
    sinkron(); ct(k, k->rinfo, TAIL, t); ct(k, k->rinfo, TAILF, 1);
    if (!cb(k, k->rinfo, BLOCK)) ipc_ketuk(k->bit);
    return (int)(n < maks ? n : maks);
}

/* ---------------- dunia aman ---------------- */
s32 scm(u32 svc, u32 cmd, u32 jenis, u64 a, u64 b, u64 c, u64 *hasil) {
    u64 r[8], x0 = 0x42000000u | svc << 8 | cmd, x6 = 0;
    for (int i = 0; i < 100; i++) {
        r[0] = x0; r[1] = jenis; r[2] = a; r[3] = b; r[4] = c; r[5] = 0; r[6] = x6; r[7] = 0;
        h_smc(r);
        while ((s32)r[0] == 1) { r[1] = jenis; r[2] = a; r[3] = b; r[4] = c; r[5] = r[7] = 0; h_smc(r); }      /* terpotong interupsi: lanjutkan dengan x0 = 1 dan x6 dari jawaban */
        if ((s32)r[0] != -12) break;                       /* sibuk, coba lagi */
        h_tunda(30000);
    }
    if (hasil) *hasil = r[1];
    return (s32)r[0];
}

static void jam_kripto(int nyala) {      /* dunia aman memeriksa tanda tangan firmware dengan mesin kripto, clocknya dari kita */
    static u8 *g, *v; if (!g) { g = h_peta(0x01816000, 0x40); v = h_peta(0x01845004, 4); }
    if (!nyala) { wr(v, rd(v) & ~7u); return; }
    wr(g + 8, 0x113); wr(g + 4, rd(g + 4) | 1); for (int i = 0; i < 500 && rd(g + 4) & 1; i++) h_tunda(1);     /* 80 MHz dari GPLL0 */
    wr(v, rd(v) | 7); for (int i = 0; i < 500 && (rd(g + 0x1C) | rd(g + 0x20) | rd(g + 0x24)) >> 31; i++) h_tunda(1);
    h_log("kripto: sumber %x %x, cabang %x %x %x\n", rd(g + 4), rd(g + 8), rd(g + 0x1C), rd(g + 0x20), rd(g + 0x24));
}

static void salin(u8 *t, const u8 *s, u32 n) {
    for (; n && ((u64)t & 7 || (u64)s & 7) && (((u64)t ^ (u64)s) & 7) == 0; n--) *(volatile u8 *)t++ = *s++;
    if ((((u64)t | (u64)s) & 7) == 0) for (; n >= 8; n -= 8, t += 8, s += 8) *(volatile u64 *)t = *(const u64 *)s;
    for (; n; n--) *(volatile u8 *)t++ = *s++;
}
static void nol(u8 *t, u32 n) { for (; n && (u64)t & 7; n--) *(volatile u8 *)t++ = 0; for (; n >= 8; n -= 8, t += 8) *(volatile u64 *)t = 0; for (; n; n--) *(volatile u8 *)t++ = 0; }

static int nyalakan(const struct fw_kepala *f, u64 fisik_meta) {
    u64 h = 0; s32 r;
    if (f->tanda != FW_TANDA || f->n > 16) { h_log("pas: berkas firmware salah\n"); return -1; }
    r = scm(2, 7, 1, f->pas, 0, 0, &h); h_log("pas %d: didukung? %d/%d\n", f->pas, r, (u32)h);
    jam_kripto(1);
    r = scm(2, 1, 2 | 2 << 6, f->pas, fisik_meta, 0, &h); h_log("pas %d: kepala firmware %d/%d\n", f->pas, r, (u32)h); if (r || h) goto gagal;
    r = scm(2, 2, 3, f->pas, f->dasar, f->ukuran, &h); h_log("pas %d: memori %08x + %x: %d/%d\n", f->pas, f->dasar, f->ukuran, r, (u32)h); if (r || h) goto gagal;
    u8 *t = h_ram(f->dasar, f->ukuran); if (!t) { jam_kripto(0); return -2; }
    u64 m = h_waktu();
    for (u32 i = 0; i < f->n; i++) { salin(t + f->b[i].tujuan, (const u8 *)f + f->b[i].letak, f->b[i].isi); nol(t + f->b[i].tujuan + f->b[i].isi, f->b[i].memori - f->b[i].isi); }
    sinkron(); h_lepas(t, f->ukuran);           /* sesudah diperiksa, memori ini terkunci: jangan sampai ada pemetaan yang tersisa */
    h_log("pas %d: %d bagian disalin dalam %d ms\n", f->pas, f->n, (u32)((h_waktu() - m) / 1000)); m = h_waktu();
    r = scm(2, 5, 1, f->pas, 0, 0, &h); h_log("pas %d: periksa dan nyalakan %d/%d dalam %d ms\n", f->pas, r, (u32)h, (u32)((h_waktu() - m) / 1000));
gagal:
    jam_kripto(0);
    return r ? r : (int)h;
}

int pas_nyalakan(const struct fw_kepala *f, u64 fisik_meta) { h_dunia(1); int r = nyalakan(f, fisik_meta); h_dunia(0); return r; }
int pas_matikan(u32 pas) { u64 h = 0; h_dunia(1); jam_kripto(1); s32 r = scm(2, 6, 1, pas, 0, 0, &h); jam_kripto(0); h_dunia(0); h_log("pas %d: matikan %d/%d\n", pas, r, (u32)h); return r ? r : (int)h; }

/* ---------------- chip daya dan pin ---------------- */
int spmi_siap(u32 sid, u32 blok) {
    static u8 *peta; if (!peta) peta = h_peta(0x0200F800, 0x400);
    for (int i = 0; peta && i < 256; i++) if ((rd(peta + 4 * i) >> 8 & 0xFFF) == (sid << 8 | blok)) return i;
    h_log("spmi: blok %x:%x tidak ada\n", sid, blok); return -1;
}
static int spmi_jalan(u8 *d, u32 perintah) {
    wr(d, perintah);
    for (int i = 0; i < 1000; i++) { u32 s = rd(d + 8); if (s & 1) return s & 0xE ? -1 : 0; h_tunda(1); }
    return -2;
}
#define SAL 32
static struct { int sal; u8 *baca, *tulis; } jalur[SAL];
static int jalur_cari(int sal) {
    for (int i = 0; i < SAL; i++) { if (jalur[i].baca && jalur[i].sal == sal) return i;
        if (!jalur[i].baca) { jalur[i].sal = sal; jalur[i].baca = h_peta(0x02C00000u + 0x8000u * sal, 0x40); jalur[i].tulis = h_peta(0x02400000u + 0x8000u * sal, 0x40); return i; } }
    return -1;
}
int spmi_baca(int sal, u32 reg) {
    int j = sal < 0 ? -1 : jalur_cari(sal); if (j < 0) return -1;
    int r = spmi_jalan(jalur[j].baca, 1u << 27 | (reg & 0xFF) << 4); return r ? r : (int)(rd(jalur[j].baca + 0x18) & 0xFF);
}
int spmi_tulis(int sal, u32 reg, u8 v) {
    int j = sal < 0 ? -1 : jalur_cari(sal); if (j < 0) return -1;
    wr(jalur[j].tulis + 0x10, v); return spmi_jalan(jalur[j].tulis, (reg & 0xFF) << 4);
}
void pin_atur(u32 pin, u32 cfg) { u8 *p = h_peta(0x01000000u + 0x1000 * pin, 16); if (p) wr(p, cfg); }
void pin_nilai(u32 pin, int v) { u8 *p = h_peta(0x01000000u + 0x1000 * pin, 16); if (p) { wr(p + 4, v ? 2 : 0); sinkron(); } }
