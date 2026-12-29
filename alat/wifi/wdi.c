/* Lihat wdi.h. Nomor pesan dan isian mengikuti dot11wificxintf.h dan WiFiCxModel.xml dari WDK, untuk versi 2.0.2. */
#include "wdi.h"
enum { P_CARI = 4, P_SAMBUNG = 6, P_ULANG = 7, P_PUTUS = 8, P_RADIO = 11, P_DAYA = 19, P_BEBAS = 28, P_TAMBAH_KUNCI = 29, P_HAPUS_KUNCI = 30, P_KUNCI_UTAMA = 31, P_MUTU = 32, P_STATISTIK = 34, P_SARINGAN = 36, P_DAFTAR_BSS = 47,
       P_BATAL = 75, P_SIARAN = 81, P_SETELAN = 85, P_MODE = 90, P_LUPAKAN = 97, P_KET_GABUNG = 99, P_PINDAH = 100, P_AKHIR_DIAM = 125, P_LOKASI = 138,
       K_PUTUS_SELESAI = 21, K_RADIO_SELESAI = 22, K_PUTUS = 51, K_TAUTAN = 53, K_CARI_SELESAI = 60, K_BSS = 62, K_ULANG_SELESAI = 63, K_SAMBUNG_SELESAI = 64, K_RADIO = 67, K_HASIL = 76, K_MODE_SELESAI = 91, K_PINDAH_SELESAI = 101 };
enum { A_POLOS = 1, A_WPA2 = 7, S_CCMP = 4, S_TKIP = 2 };

/* ---------------- isian TLV: jenis 2 byte, panjang 2 byte, isi ---------------- */
static const u8 *cari(const u8 *p, u32 n, u32 jenis, u32 *l) { for (u32 o = 0; o + 4 <= n;) { u32 j = p[o] | (u32)p[o + 1] << 8, k = p[o + 2] | (u32)p[o + 3] << 8; if (k > n - o - 4) break; if (j == jenis) { *l = k; return p + o + 4; } o += 4 + k; } *l = 0; return NULL; }
static u32 u32le(const u8 *p) { return p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static void tulis(struct wdi *d, const void *p, u32 n) { if (n && d->n_isi + n <= sizeof d->isi) memcpy(d->isi + d->n_isi, p, n); d->n_isi += n; }
static void angka(struct wdi *d, u32 v) { u8 b[4] = {(u8)v, (u8)(v >> 8), (u8)(v >> 16), (u8)(v >> 24)}; tulis(d, b, 4); }
static void satu(struct wdi *d, u32 v) { u8 b = (u8)v; tulis(d, &b, 1); }
static u32 buka(struct wdi *d, u32 jenis) { angka(d, jenis); return d->n_isi; }
static void tutup(struct wdi *d, u32 o) { u32 l = d->n_isi - o; if (d->n_isi <= sizeof d->isi) { d->isi[o - 2] = (u8)l; d->isi[o - 1] = (u8)(l >> 8); } }
static void isian(struct wdi *d, u32 jenis, const void *p, u32 n) { u32 o = buka(d, jenis); tulis(d, p, n); tutup(d, o); }
static void kabarkan(struct wdi *d, u32 pesan, const struct wdi_kepala *h, u32 status) {
    struct wdi_kepala k = h ? *h : (struct wdi_kepala){d->port, 0, 0, 0, 0}; k.status = status;
    if (d->n_isi > sizeof d->isi) h_log("wdi: kabar %d terlalu besar (%d)\n", pesan, d->n_isi); else d->lapor(d->k, (u16)pesan, &k, d->isi, d->n_isi); d->n_isi = 0;
}
static u32 mutu(s32 dbm) { return dbm >= -50 ? 100 : dbm <= -100 ? 0 : 2u * (u32)(dbm + 100); }

/* ---------------- mencari jaringan ---------------- */
static void isi_bss(struct wdi *d, const u8 *id, const u8 *badan, u32 n, int jawaban, s32 dbm, u32 kanal) {
    u32 o = buka(d, 0x08); isian(d, 0x02, id, 6); isian(d, jawaban ? 0x09 : 0x0A, badan, n);
    u32 p = buka(d, 0x0B); angka(d, (u32)dbm); angka(d, mutu(dbm)); tutup(d, p); p = buka(d, 0x3A); angka(d, kanal); angka(d, 1); tutup(d, p); tutup(d, o);
}
static void catat(struct wdi *d, const struct bingkai *b) {
    const u8 *p = b->isi; u32 n = b->panjang - 24, i; u8 jawaban = p[0] == 0x50; static struct wifi_ap a; if (n < 12 || n > sizeof d->bss[0].badan || sta_baca_suar(&a, p + 16, p + 24, n, b->kanal & 0xFF)) return;
    if (a.kanal > 14) return;
    for (i = 0; i < d->n_bss; i++) if (!memcmp(d->bss[i].id, p + 16, 6)) break;
    if (i == d->n_bss) { if (i == sizeof d->bss / sizeof *d->bss) return; d->n_bss++; d->bss[i].dbm = -128; d->bss[i].jawaban = 0; memcpy(d->bss[i].id, p + 16, 6); d->bss[i].n = 0; }
    struct wdi_bss *t = d->bss + i; if (b->dbm > t->dbm) t->dbm = b->dbm; if (t->n && t->jawaban > jawaban) return;      /* jawaban cari lebih lengkap (nama jaringan tersembunyi) */
    t->jawaban = jawaban; t->kanal = a.kanal; t->n = n; memcpy(t->badan, p + 24, n);
}
static void kerja_cari(struct wdi *d) {
    struct wifi *w = d->w; u64 t = h_waktu(); if (!d->cari.ada) return;
    if (w->cari) { if (t < d->cari.batas) return; h_log("wdi: pencarian macet\n"); w->cari = 0; d->cari.batal = 1; }
    if (!d->cari.batal && d->radio && d->cari.ke <= d->cari.n) {
        if (d->s.keadaan == ST_KENALAN || d->s.keadaan == ST_DAFTAR || (d->s.keadaan == ST_TERSAMBUNG && d->j.aman && !w->ap.terkunci && t < d->t_mutu + 4000000)) return;      /* jangan mengganggu penyambungan */
        const u8 *nama = d->cari.ke ? d->cari.nama[d->cari.ke - 1] : NULL; d->cari.ke++; d->cari.batas = t + 8000000;
        if (!wifi_cari(w, NULL, 0, nama ? nama + 1 : NULL, nama ? nama[0] : 0)) return; }
    for (u32 i = 0; i < d->n_bss; i++) { struct wdi_bss *b = d->bss + i; isi_bss(d, b->id, b->badan, b->n, b->jawaban, b->dbm, b->kanal); kabarkan(d, K_BSS, NULL, 0); }
    h_log("wdi: pencarian selesai, %d jaringan\n", d->n_bss); d->cari.ada = 0; kabarkan(d, K_CARI_SELESAI, &d->cari.h, d->cari.batal ? (u32)W_BATAL : 0); d->cari.batal = 0;
}
static int mulai_cari(struct wdi *d, const struct wdi_kepala *h, const u8 *p, u32 n) {
    if (d->cari.ada) return W_SIBUK; d->cari.h = *h; d->cari.ada = 1; d->cari.batal = d->cari.ke = d->cari.n = 0; d->n_bss = 0;
    for (u32 o = 0, l; d->cari.n < 4; ) { const u8 *q = cari(p + o, n - o, 0x3B, &l); if (!q) break; if (l && l <= 32) { u8 *t = d->cari.nama[d->cari.n++]; t[0] = (u8)l; memcpy(t + 1, q, l); } o = (u32)(q - p) + l; }
    return 0;
}

/* ---------------- menyambung ---------------- */
static int daftar_ada(const u8 *p, u32 n, u32 v) { for (u32 i = 0; p && i + 4 <= n; i += 4) if (u32le(p + i) == v) return 1; return 0; }
static int mulai_sambung(struct wdi *d, const struct wdi_kepala *h, const u8 *p, u32 n, int pindah) {
    static const u8 psk[4] = {0, 15, 0xAC, 2}, ccmp[4] = {0, 15, 0xAC, 4}; u32 l, lp, la, lk, lt, ln; const u8 *sp = cari(p, n, 0x33, &lp); if (!sp || d->sambung.ada) return sp ? W_SIBUK : W_SALAH;
    const u8 *auth = cari(sp, lp, 0x3C, &la), *pasangan = cari(sp, lp, 0x3E, &lk), *tambahan = cari(sp, lp, 0x40, &lt), *nama = cari(sp, lp, 0x3B, &ln);
    int wpa2 = daftar_ada(auth, la, A_WPA2) && daftar_ada(pasangan, lk, S_CCMP); if (!wpa2 && !daftar_ada(auth, la, A_POLOS)) { h_log("wdi: cara masuk %x tidak didukung\n", auth && la >= 4 ? u32le(auth) : 0); return W_TIDAK_DIDUKUNG; }
    d->sambung.h = *h; d->sambung.selesai = pindah ? K_PINDAH_SELESAI : K_SAMBUNG_SELESAI; d->sambung.auth = wpa2 ? A_WPA2 : A_POLOS; d->sambung.pasangan = wpa2 ? S_CCMP : 0; d->sambung.n = d->sambung.ke = d->sambung.hasil = d->sambung.batal = 0; d->port = h->port;
    for (u32 o = 0; d->sambung.n < 4;) {
        const u8 *e = cari(p + o, n - o, 0x34, &l); u32 li, ls, lj, lc, lt2; if (!e) break; o = (u32)(e - p) + l;
        const u8 *id = cari(e, l, 0x02, &li), *suar = cari(e, l, 0x0A, &ls), *jwb = cari(e, l, 0x09, &lj), *kanal = cari(e, l, 0x3A, &lc), *tambah2 = cari(e, l, 0x40, &lt2); if (!id || li < 6) continue;
        if (!suar || ls < 12) { suar = jwb; ls = lj; } if (!suar || ls < 12) continue;
        struct wdi_calon *c = d->sambung.c + d->sambung.n; if (sta_baca_suar(&c->ap, id, suar, ls, kanal && lc >= 4 ? u32le(kanal) : 0) || c->ap.kanal > 14) continue;
        if (jwb && lj > 12 && jwb != suar && !c->ap.nnama) { static struct wifi_ap a2; if (!sta_baca_suar(&a2, id, jwb, lj, c->ap.kanal)) { memcpy(c->ap.nama, a2.nama, 32); c->ap.nnama = a2.nnama; } }
        int samar = 1; for (u32 i = 0; i < c->ap.nnama; i++) if (c->ap.nama[i]) samar = 0; if (samar && nama && ln && ln <= 32) { memcpy(c->ap.nama, nama, ln); c->ap.nnama = (u8)ln; }      /* jaringan tersembunyi: namanya dari Windows */
        c->nie = 0; if (wpa2) { const u8 *rsn = sta_elemen(suar + 12, ls - 12, 48, NULL, 0); if (!(c->nie = sta_buat_rsn(c->ie, rsn, psk, ccmp))) { h_log("wdi: router tidak menawarkan WPA2 CCMP\n"); continue; } c->ap.sandi = c->ap.sandi_grup = 4; if (rsn[7] == 2) c->ap.sandi_grup = 3; }
        if (tambahan && lt && c->nie + lt <= sizeof c->ie) { memcpy(c->ie + c->nie, tambahan, lt); c->nie += lt; } if (tambah2 && lt2 && c->nie + lt2 <= sizeof c->ie) { memcpy(c->ie + c->nie, tambah2, lt2); c->nie += lt2; }
        c->nsuar = ls <= sizeof c->suar ? ls : 0; memcpy(c->suar, suar, c->nsuar); d->sambung.n++; }
    d->sambung.ada = 1; h_log("wdi: menyambung, %d calon, cara %d\n", d->sambung.n, d->sambung.auth); return 0;
}
static void lapor_hasil(struct wdi *d, const struct wdi_calon *c, u32 status, u32 kode, u32 ihv) {
    struct wifi_ap *a = &d->w->ap; int ya = !status; u32 siaran = d->sambung.auth == A_POLOS ? 0 : c->ap.sandi_grup == 3 ? S_TKIP : S_CCMP, o = buka(d, 0x35), p; isian(d, 0x02, c->ap.id, 6);
    p = buka(d, 0x2D); angka(d, status); angka(d, kode); satu(d, 0); angka(d, d->sambung.auth); angka(d, d->sambung.pasangan); angka(d, siaran); angka(d, 0); satu(d, 0); satu(d, 0); satu(d, ya && a->wmm); angka(d, 3); angka(d, 0); angka(d, 1); angka(d, ihv); angka(d, 0); tutup(d, p);
    if (d->s.nminta) isian(d, 0x2E, d->s.minta, d->s.nminta); if (d->s.njawab) isian(d, 0x2F, d->s.jawab, d->s.njawab);
    if (d->s.nsuar) isian(d, 0x30, d->s.suar, d->s.nsuar); else if (c->nsuar) isian(d, 0x30, c->suar, c->nsuar);
    p = buka(d, 0x19); angka(d, (ya ? a->ht : c->ap.ht) ? 7 : 6); tutup(d, p); tutup(d, o); kabarkan(d, K_HASIL, NULL, 0);
}
static void lapor_tautan(struct wdi *d) {
    struct wifi_ap *a = &d->w->ap; u32 v = a->ht ? 72200 : 54000, o = buka(d, 0x56); d->t_mutu = h_waktu(); d->mutu = mutu(d->s.dbm ? d->s.dbm : -60);
    tulis(d, a->id, 6); angka(d, v); angka(d, v); satu(d, d->mutu); tutup(d, o); o = buka(d, 0x3A); angka(d, a->kanal); angka(d, 1); tutup(d, o); kabarkan(d, K_TAUTAN, NULL, 0);
}
static void lapor_putus(struct wdi *d, const u8 *id, u32 sebab, u32 jenis, int kode) {
    u32 o = buka(d, 0xBC); tulis(d, id, 6); angka(d, sebab); tutup(d, o); u8 k[2] = {(u8)kode, (u8)(kode >> 8)}; if (jenis) isian(d, jenis, k, 2); kabarkan(d, K_PUTUS, NULL, 0); jalur_ulang(&d->j, 0);
}
static void kabar_sta(void *k, int jenis, int kode) { struct wdi *d = k; if (jenis == SK_PUTUS) { d->putus = 1; d->k_putus = kode; } else { d->sambung.hasil = (u8)jenis; d->sambung.kode = kode; } }
static void akhiri_sambung(struct wdi *d, u32 status) { d->sambung.ada = 0; kabarkan(d, d->sambung.selesai, &d->sambung.h, status); }
static void kerja_sambung(struct wdi *d) {
    if (d->putus) { d->putus = 0; int k = d->k_putus; lapor_putus(d, d->w->ap.id, !k ? 62 : d->s.jenis_putus == 0xA0 ? 14 : 13, !k ? 0 : d->s.jenis_putus == 0xA0 ? 0x38 : 0x37, k); }
    if (!d->sambung.ada) return; struct wdi_calon *c = d->sambung.c + d->sambung.ke;
    if (d->sambung.batal) { sta_putus(&d->s, 3); akhiri_sambung(d, (u32)W_BATAL); return; }
    if (d->sambung.hasil == SK_BERHASIL) { d->sambung.hasil = 0; jalur_buka(&d->j); lapor_hasil(d, c, 0, 0, 0); lapor_tautan(d); akhiri_sambung(d, 0);
        if (d->tahan.n) { struct bingkai b = {d->tahan.isi, d->tahan.n, 0, 0, 0, 0, 0, 0, 0}; d->tahan.n = 0; jalur_terima(&d->j, d->w, &b); } return; }
    if (d->sambung.hasil == SK_GAGAL) { int k = d->sambung.kode, kenal = d->s.gagal_di == ST_KENALAN; d->sambung.hasil = 0; lapor_hasil(d, c, k < 0 ? 1 : !k ? kenal ? 41 : 51 : kenal ? 44 : 54, k > 0 ? (u32)k : 0, k < 0 ? (u32)k : 0); d->sambung.ke++; }
    if (d->s.keadaan == ST_KENALAN || d->s.keadaan == ST_DAFTAR || d->w->cari) return;
    if (d->sambung.ke >= d->sambung.n || !d->radio) { h_log("wdi: tidak ada router yang menerima\n"); akhiri_sambung(d, (u32)W_GAGAL); return; }
    if (d->s.keadaan == ST_TERSAMBUNG) sta_putus(&d->s, 8);                      /* pindah router */
    d->tahan.n = 0; c = d->sambung.c + d->sambung.ke; jalur_ulang(&d->j, d->sambung.auth != A_POLOS); sta_mulai(&d->s, &c->ap, c->ie, c->nie);
}

/* ---------------- kunci ---------------- */
static int kunci_satu(struct wdi *d, const u8 *p, u32 n, int hapus) {
    u32 l, lj, lk = 0; const u8 *no = cari(p, n, 0x4D, &l), *jenis = cari(p, n, 0x4E, &lj), *kunci = NULL; if (!jenis || lj < 13) return W_SALAH; struct wifi *w = d->w; if (d->s.keadaan != ST_TERSAMBUNG) return hapus ? 0 : W_GAGAL;
    u32 sandi = u32le(jenis), tipe = u32le(jenis + 9), nomor = no && l >= 4 ? u32le(no) : 0; int pasangan = tipe == 1; u8 gab[32], s = sandi == S_CCMP ? 4 : sandi == S_TKIP ? 3 : 0; if (tipe > 2) return 0; if (!s || nomor > 3) return W_TIDAK_DIDUKUNG;      /* kunci bingkai atur (IGTK) tidak dipakai */
    if (hapus) { if (!pasangan) d->j.grup = 0; else if (!w->ap.terkunci) return 0; return wifi_kunci(w, pasangan, s, (u8)nomor, NULL, 0) ? W_GAGAL : 0; }
    if (s == 4) { kunci = cari(p, n, 0x50, &lk); if (lk != 16) kunci = NULL; }
    else { u32 lt, a, b; const u8 *t = cari(p, n, 0x4B, &lt), *x = t ? cari(t, lt, 0x49, &a) : NULL, *y = t ? cari(t, lt, 0x4A, &b) : NULL; if (x && y && a == 16 && b == 16) { memcpy(gab, x, 16); memcpy(gab + 16, y, 16); kunci = gab; lk = 32; } }
    if (!kunci) return W_SALAH;
    if (pasangan) for (int i = 0; i < 50 && wifi_ruang(w) < N_KIRIM_DATA; i++) h_tunda(1000);      /* jabat tangan terakhir harus berangkat dulu, polos */
    int r = wifi_kunci(w, pasangan, s, (u8)nomor, kunci, lk); memset(gab, 0, sizeof gab); if (!r && !pasangan) d->j.grup = 1; h_log("wdi: kunci %s %d nomor %d: %d\n", pasangan ? "berdua" : "siaran", s, nomor, r); return r ? W_GAGAL : 0;
}
static int kunci_semua(struct wdi *d, const u8 *p, u32 n, u32 jenis, int hapus) { int r = 0; for (u32 o = 0, l;;) { const u8 *q = cari(p + o, n - o, jenis, &l); if (!q) return r; int s = kunci_satu(d, q, l, hapus); if (s) r = s; o = (u32)(q - p) + l; } }

/* ---------------- perintah ---------------- */
static void delapan(struct wdi *d, u64 v) { angka(d, (u32)v); angka(d, (u32)(v >> 32)); }
static int statistik(struct wdi *d, u8 *t, u32 maks, u32 *jawab) {
    struct wifi *w = d->w; u32 o = buka(d, 0xA6), gagal = d->j.n_polos; tulis(d, w->ap.id, 6); delapan(d, w->n_kirim); delapan(d, w->n_terima); for (int i = 0; i < 9; i++) delapan(d, 0); delapan(d, d->j.n_naik); delapan(d, gagal); tutup(d, o);
    o = buka(d, 0xA7); angka(d, w->ap.ht ? 7 : 6); u64 v[18] = {w->n_kirim, 0, 0, 0, 0, 0, w->n_kirim, 0, 0, 0, w->n_terima, 0, 0, 0, d->j.n_dobel, w->n_terima, 0, w->n_rusak}; for (int i = 0; i < 18; i++) delapan(d, v[i]); tutup(d, o);
    *jawab = d->n_isi; d->n_isi = 0; if (*jawab > maks) return W_KURANG_BESAR; memcpy(t, d->isi, *jawab); return 0;
}
static int tugaskan(struct wdi *d, u16 pesan, const struct wdi_kepala *h, u32 nilai) { if (d->n_tugas == sizeof d->tugas / sizeof *d->tugas) return W_SIBUK; d->tugas[d->n_tugas].h = *h; d->tugas[d->n_tugas].pesan = pesan; d->tugas[d->n_tugas++].nilai = nilai; return 0; }
static void putuskan(struct wdi *d, u16 alasan, u32 sebab) { u8 id[6]; int ya = d->s.keadaan == ST_TERSAMBUNG; memcpy(id, d->w->ap.id, 6); jalur_ulang(&d->j, d->j.aman); sta_putus(&d->s, alasan); if (ya) lapor_putus(d, id, sebab, 0, 0); }
static void kerja_tugas(struct wdi *d) {
    while (d->n_tugas) {
        struct wdi_kepala h = d->tugas[0].h; u16 pesan = d->tugas[0].pesan; u32 v = d->tugas[0].nilai, o; d->n_tugas--; for (u32 i = 0; i < d->n_tugas; i++) d->tugas[i] = d->tugas[i + 1];
        if (pesan == P_PUTUS) { putuskan(d, (u16)v, 7); kabarkan(d, K_PUTUS_SELESAI, &h, 0); }
        else if (pesan == P_ULANG) { if (d->sambung.ada) { sta_putus(&d->s, 3); akhiri_sambung(d, (u32)W_BATAL); } putuskan(d, 3, 60); if (d->cari.ada) d->cari.batal = 1; kabarkan(d, K_ULANG_SELESAI, &h, 0); }
        else if (pesan == P_RADIO) { v = !!v; if (!v) { if (d->sambung.ada) { sta_putus(&d->s, 3); akhiri_sambung(d, (u32)W_GAGAL); } putuskan(d, 3, 3); }
            if (d->radio != v) { d->radio = (u8)v; o = buka(d, 0xA1); satu(d, 1); satu(d, v); tutup(d, o); kabarkan(d, K_RADIO, NULL, 0); } h_log("wdi: radio %d\n", v); kabarkan(d, K_RADIO_SELESAI, &h, 0); }
        else kabarkan(d, K_MODE_SELESAI, &h, 0); }
}
int wdi_perintah(struct wdi *d, u16 pesan, const struct wdi_kepala *h, u8 *isi, u32 n, u32 maks, u32 *jawab) {
    u32 l; const u8 *p; *jawab = 0;
    switch (pesan) {
    case P_CARI: return mulai_cari(d, h, isi, n);
    case P_SAMBUNG: case P_PINDAH: return mulai_sambung(d, h, isi, n, pesan == P_PINDAH);
    case P_PUTUS: p = cari(isi, n, 0x36, &l); if (d->sambung.ada) d->sambung.batal = 1; return tugaskan(d, pesan, h, p && l >= 8 ? p[6] | (u32)p[7] << 8 : 3);
    case P_RADIO: p = cari(isi, n, 0xA0, &l); return p && l ? tugaskan(d, pesan, h, p[0]) : W_SALAH;
    case P_ULANG: case P_MODE: return tugaskan(d, pesan, h, 0);
    case P_BATAL: p = cari(isi, n, 0x2B, &l); if (!p || l < 8) return W_SALAH; if (d->cari.ada && d->cari.h.transaksi == u32le(p + 4)) d->cari.batal = 1; if (d->sambung.ada && d->sambung.h.transaksi == u32le(p + 4)) d->sambung.batal = 1; return 0;
    case P_TAMBAH_KUNCI: return kunci_semua(d, isi, n, 0x52, 0);
    case P_HAPUS_KUNCI: return kunci_semua(d, isi, n, 0x53, 1);
    case P_STATISTIK: return statistik(d, isi, maks, jawab);
    case P_DAFTAR_BSS: if (d->s.keadaan == ST_TERSAMBUNG && d->s.nsuar) { isi_bss(d, d->w->ap.id, d->s.suar, d->s.nsuar, 0, d->s.dbm, d->w->ap.kanal); kabarkan(d, K_BSS, NULL, 0); } return 0;
    case P_DAYA: case P_BEBAS: case P_KUNCI_UTAMA: case P_MUTU: case P_SARINGAN: case P_SIARAN: case P_SETELAN: case P_LUPAKAN: case P_KET_GABUNG: case P_AKHIR_DIAM: case P_LOKASI: return 0;      /* diterima, tidak ada yang perlu dikerjakan */
    }
    h_log("wdi: perintah %d tidak didukung\n", pesan); return W_TIDAK_DIDUKUNG;
}
void wdi_mulai(struct wdi *d, struct wifi *w) { d->w = w; d->s.w = w; d->s.kabar = kabar_sta; d->s.k = d; d->radio = 1; w->ap.bss = 0xFF; jalur_ulang(&d->j, 0); }
void wdi_bingkai(struct wdi *d, const struct bingkai *b) {
    const u8 *p = b->isi; u32 n = b->panjang; int utuh = n >= 24 && (!b->a_msdu || b->akhir & 2);
    if (utuh) { sta_bingkai(&d->s, b); if ((p[0] & 0x0C) == 0) { if (d->cari.ada && (p[0] == 0x80 || p[0] == 0x50)) catat(d, b); return; } }
    if (d->s.keadaan == ST_TERSAMBUNG && !d->sambung.ada) { jalur_terima(&d->j, d->w, b); return; }
    if (utuh && d->s.keadaan >= ST_DAFTAR && (p[0] & 0x4F) == 8 && n <= sizeof d->tahan.isi && n > 34 && jalur_eapol(p + (p[0] & 0x80 ? 26 : 24), n - (p[0] & 0x80 ? 26 : 24))) { memcpy(d->tahan.isi, p, n); d->tahan.n = n; }
}
void wdi_kerja(struct wdi *d) {
    sta_kerja(&d->s); kerja_sambung(d); kerja_tugas(d); kerja_cari(d);
    if (d->s.keadaan == ST_TERSAMBUNG && !d->sambung.ada && h_waktu() > d->t_mutu + 2000000 && d->s.dbm) { u32 m = mutu(d->s.dbm); if (m > d->mutu + 5 || m + 5 < d->mutu) lapor_tautan(d); else d->t_mutu = h_waktu(); }
}
