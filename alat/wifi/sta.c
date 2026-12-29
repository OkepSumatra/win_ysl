/* Lihat sta.h. */
#include "sta.h"
#define COBA 5
#define SABAR 200000                    /* mikrodetik menunggu jawaban router */
#define HILANG 8000000                  /* selama ini tidak mendengar router: putus */
enum { B_KENALAN = 1, B_DAFTAR = 2, B_PUTUS = 4 };
static const u8 laju_kita[12] = {2, 4, 11, 22, 12, 18, 24, 36, 48, 72, 96, 108}, wmm[] = {0x00, 0x50, 0xF2, 2};

const u8 *sta_elemen(const u8 *e, u32 n, u8 id, const void *awal, u32 nawal) {
    for (u32 o = 0; o + 2 <= n && o + 2 + e[o + 1] <= n; o += 2 + e[o + 1]) if (e[o] == id && e[o + 1] >= nawal && (!nawal || !memcmp(e + o + 2, awal, nawal))) return e + o;
    return NULL;
}
int sta_baca_suar(struct wifi_ap *a, const u8 *id, const u8 *p, u32 n, u32 kanal) {
    memset(a, 0, sizeof *a); a->bss = 0xFF; memcpy(a->id, id, 6); if (n < 12) return -1;
    a->jeda_suar = (u16)(p[8] | p[9] << 8); if (!a->jeda_suar) a->jeda_suar = 100;
    a->sifat = (u16)(p[10] | p[11] << 8); a->kanal = (u8)kanal; a->dtim = 1;
    for (u32 o = 12; o + 2 <= n && o + 2 + p[o + 1] <= n; o += 2 + p[o + 1]) { const u8 *d = p + o + 2; u32 l = p[o + 1];
        if (p[o] == 0 && l <= 32) { memcpy(a->nama, d, l); a->nnama = (u8)l; }
        else if (p[o] == 1 || p[o] == 50) for (u32 i = 0; i < l && a->nlaju < sizeof a->laju; i++) a->laju[a->nlaju++] = d[i];
        else if (p[o] == 3 && l) a->kanal = d[0];
        else if (p[o] == 5 && l >= 2) a->dtim = d[1] ? d[1] : 1;
        else if (p[o] == 45 && l >= 26) { a->ht = 1; a->ht_sifat = (u16)(d[0] | d[1] << 8); a->ht_ampdu = d[2]; memcpy(a->ht_mcs, d + 3, 10); }
        else if (p[o] == 61 && l >= 22) { a->ht_op = d[2]; if (d[0]) a->kanal = d[0]; }
        else if (p[o] == 221 && l >= 7 && !memcmp(d, wmm, 4) && d[4] <= 1) a->wmm = 1; }
    return a->kanal ? 0 : -2;
}
static int daftar_punya(const u8 *d, u32 n, const u8 *apa) { u32 k = d[0] | (u32)d[1] << 8; for (u32 i = 0; i < k && 6 + 4 * i <= n; i++) if (!memcmp(d + 2 + 4 * i, apa, 4)) return 1; return 0; }
u32 sta_buat_rsn(u8 *t, const u8 *rsn, const u8 *akm, const u8 *pasangan) {
    if (!rsn || rsn[0] != 48 || rsn[1] < 8 || rsn[2] != 1 || rsn[3]) return 0;
    const u8 *d = rsn + 8; u32 n = rsn[1] - 6u, k; if (!daftar_punya(d, n, pasangan)) return 0;
    k = 2 + 4 * (d[0] | (u32)d[1] << 8); if (k + 2 > n || !daftar_punya(d + k, n - k, akm)) return 0;
    static const u8 awal[] = {48, 20, 1, 0}; memcpy(t, awal, 4); memcpy(t + 4, rsn + 4, 4); t[8] = 1; t[9] = 0; memcpy(t + 10, pasangan, 4); t[14] = 1; t[15] = 0; memcpy(t + 16, akm, 4); t[20] = t[21] = 0; return 22;
}

/* ---------------- bingkai yang dikirim ---------------- */
static int kirim(struct sta *s, u8 jenis, const void *isi, u32 n) {
    u8 h[24] = {jenis}; memcpy(h + 4, s->w->ap.id, 6); memcpy(h + 10, s->w->mac, 6); memcpy(h + 16, s->w->ap.id, 6); if ((jenis & 0x0C) == 8) h[1] = 1;
    s->kirim_akhir = h_waktu(); return wifi_kirim(s->w, h, 24, isi, n, 0, 0);
}
static void buat_permintaan(struct sta *s) {
    struct wifi_ap *a = &s->w->ap; u8 *p = s->minta, l[12]; u32 nl = 0, n = 4; u16 sifat = (u16)(1 | (a->sifat & (1 << 4 | 1 << 5 | 1 << 10)));
    p[0] = (u8)sifat; p[1] = (u8)(sifat >> 8); p[2] = 10; p[3] = 0;
    p[n++] = 0; p[n++] = a->nnama; memcpy(p + n, a->nama, a->nnama); n += a->nnama;
    for (u32 i = 0; i < 12; i++) for (u32 j = 0; j < a->nlaju; j++) if ((a->laju[j] & 0x7F) == laju_kita[i]) { l[nl++] = a->laju[j]; break; }
    u32 b = nl < 8 ? nl : 8; p[n++] = 1; p[n++] = (u8)b; memcpy(p + n, l, b); n += b;
    if (nl > 8) { p[n++] = 50; p[n++] = (u8)(nl - 8); memcpy(p + n, l + 8, nl - 8); n += nl - 8; }
    memcpy(p + n, s->ie, s->nie); n += s->nie;
    if (a->ht) { static const u8 ht[28] = {45, 26, 0x2C, 0x00, 0x17, 0xFF, 0, 0, 0, 0, 0, 0, 0, 0, 0, 72, 0, 1}; memcpy(p + n, ht, 28); n += 28; }      /* 20 MHz, satu aliran, jeda pendek */
    if (a->wmm) { static const u8 w[9] = {221, 7, 0x00, 0x50, 0xF2, 2, 0, 1, 0}; memcpy(p + n, w, 9); n += 9; }
    s->nminta = n;
}

/* ---------------- urutan menyambung ---------------- */
static void gagal(struct sta *s, int kode) { h_log("sta: gagal di langkah %d, kode %d\n", s->keadaan, kode); s->gagal_di = s->keadaan; s->keadaan = ST_DIAM; wifi_lepas(s->w); if (s->kabar) s->kabar(s->k, SK_GAGAL, kode); }
void sta_mulai(struct sta *s, const struct wifi_ap *a, const u8 *ie, u32 nie) {
    u64 g = h_gembok(); s->w->ap = *a; s->w->ap.aid = 0; h_buka_gembok(g); a = &s->w->ap; if (nie > sizeof s->ie) nie = 0; memcpy(s->ie, ie, nie); s->nie = nie; if (!a->wmm) s->w->ap.ht = 0;
    s->keadaan = ST_KENALAN; s->coba = s->berita = 0; s->nba = s->njawab = s->nminta = s->nsuar = 0; s->batas = 0; s->dengar = h_waktu();
    int r = wifi_gabung(s->w); if (r) gagal(s, r > 0 ? -r : r);
}
void sta_bingkai(struct sta *s, const struct bingkai *b) {
    const u8 *p = b->isi, *i = p + 24; struct wifi_ap *a = &s->w->ap; if (s->keadaan == ST_DIAM || b->panjang < 24 || (b->a_msdu && !(b->akhir & 2)) || memcmp(p + 10, a->id, 6)) return;
    u32 n = b->panjang - 24; s->dengar = h_waktu(); if (p[0] & 0x0C) return; s->dbm = b->dbm;
    if (p[0] == 0x80 || p[0] == 0x50) { if (n >= 12 && n <= sizeof s->suar && !memcmp(p + 16, a->id, 6)) { memcpy(s->suar, i, n); s->nsuar = n; } return; }
    if (memcmp(p + 4, s->w->mac, 6) && !(p[4] & 1)) return;
    if (p[0] == 0xB0 && s->keadaan == ST_KENALAN && n >= 6 && !(i[0] | i[1]) && i[2] == 2) { s->k_kenalan = (u16)(i[4] | i[5] << 8); s->berita |= B_KENALAN; }
    else if (p[0] == 0x10 && s->keadaan == ST_DAFTAR && n >= 6 && n <= sizeof s->jawab) { memcpy(s->jawab, i, n); s->njawab = n; s->k_daftar = (u16)(i[2] | i[3] << 8); s->berita |= B_DAFTAR; }
    else if ((p[0] == 0xC0 || p[0] == 0xA0) && n >= 2) { s->k_putus = (u16)(i[0] | i[1] << 8); s->jenis_putus = p[0]; s->berita |= B_PUTUS; }
    else if (p[0] == 0xD0 && n >= 9 && i[0] == 3 && !i[1] && s->nba < 4) { s->ba[s->nba].kode = i[2]; memcpy(s->ba[s->nba].sifat, i + 3, 2); memcpy(s->ba[s->nba].waktu, i + 5, 2); s->nba++; }
}
void sta_kerja(struct sta *s) {
    u64 t = h_waktu(); struct wifi_ap *a = &s->w->ap; if (s->keadaan == ST_DIAM) return;
    if (s->berita & B_KENALAN) { s->berita &= ~B_KENALAN; if (s->k_kenalan) { gagal(s, s->k_kenalan); return; } s->keadaan = ST_DAFTAR; s->coba = 0; s->batas = 0; buat_permintaan(s); }
    if (s->berita & B_DAFTAR && s->keadaan == ST_DAFTAR) { s->berita &= ~B_DAFTAR; if (s->k_daftar) { gagal(s, s->k_daftar); return; }
        const u8 *e = s->jawab + 6; u32 n = s->njawab - 6; if (!sta_elemen(e, n, 221, wmm, 4)) a->wmm = 0; if (!a->wmm || !sta_elemen(e, n, 45, NULL, 0)) a->ht = 0;
        a->aid = (u16)((s->jawab[4] | s->jawab[5] << 8) & 0x3FFF); int r = a->aid ? wifi_resmi(s->w) : -70; if (r) { a->aid = 0; gagal(s, r > 0 ? -r : r); return; }
        s->keadaan = ST_TERSAMBUNG; s->dengar = s->kirim_akhir = s->tanya_akhir = h_waktu(); h_log("sta: tersambung, nomor %d, %s%s\n", a->aid, a->wmm ? "QoS " : "", a->ht ? "HT" : ""); if (s->kabar) s->kabar(s->k, SK_BERHASIL, 0); }
    if (s->berita & B_PUTUS) { s->berita = 0; h_log("sta: router memutus, alasan %d\n", s->k_putus); if (s->keadaan != ST_TERSAMBUNG) { gagal(s, s->k_putus); return; }
        s->keadaan = ST_DIAM; wifi_lepas(s->w); if (s->kabar) s->kabar(s->k, SK_PUTUS, s->k_putus); return; }
    if (s->keadaan == ST_TERSAMBUNG) {
        for (; s->nba; s->nba--) { u8 j[9] = {3, 1, s->ba[s->nba - 1].kode, 37, 0}; memcpy(j + 5, s->ba[s->nba - 1].sifat, 2); memcpy(j + 7, s->ba[s->nba - 1].waktu, 2); kirim(s, 0xD0, j, 9); }       /* gabungan bingkai (A-MPDU) belum didukung: ditolak dengan sopan */
        t = h_waktu();                                /* dibaca lagi: menyambung dan mengirim di atas makan waktu, dan jam lama yang lebih kecil dari dengar akan terbaca sebagai router hilang */
        if (t - s->dengar > HILANG) { h_log("sta: router tidak terdengar\n"); s->keadaan = ST_DIAM; wifi_lepas(s->w); if (s->kabar) s->kabar(s->k, SK_PUTUS, 0); return; }
        if (t - s->kirim_akhir > 30000000 || (t - s->dengar > 3000000 && t - s->tanya_akhir > 500000)) { s->tanya_akhir = t; kirim(s, 0x48, NULL, 0); }     /* bingkai kosong: supaya router tidak menganggap kita pergi, atau untuk memancing jawabannya */
        return; }
    if (t < s->batas) return;
    if (s->coba == COBA) { gagal(s, 0); return; }
    s->coba++; s->batas = t + SABAR; if (s->keadaan == ST_KENALAN) { static const u8 buka[6] = {0, 0, 1, 0, 0, 0}; kirim(s, 0xB0, buka, 6); } else kirim(s, 0x00, s->minta, s->nminta);
}
void sta_putus(struct sta *s, u16 alasan) {
    if (s->keadaan == ST_DIAM) return; wifi_tutup(s->w); u8 k[2] = {(u8)alasan, (u8)(alasan >> 8)}; if (s->keadaan != ST_KENALAN) { kirim(s, 0xC0, k, 2); h_tunda(20000); } s->keadaan = ST_DIAM; wifi_lepas(s->w);
}
