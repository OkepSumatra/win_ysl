/* Lihat jalur.h. */
#include "jalur.h"
int jalur_eapol(const u8 *isi, u32 n) { static const u8 e[8] = {0xAA, 0xAA, 3, 0, 0, 0, 0x88, 0x8E}; return n >= 8 && !memcmp(isi, e, 8); }
void jalur_ulang(struct jalur *j, int aman) { u64 g = h_gembok(); j->buka = 0; j->aman = (u8)aman; h_buka_gembok(g); j->grup = j->rakit_ada = 0; j->nrakit = j->n_siaran = j->n_siaran_naik = 0; memset(j->urut, 0xFF, sizeof j->urut); }
void jalur_buka(struct jalur *j) { u64 g = h_gembok(); j->buka = 1; h_buka_gembok(g); }
static void naikkan(struct jalur *j, const u8 *kepala, const u8 *isi, u32 n) { j->n_naik++; j->n_siaran_naik += kepala[4] & 1; if (j->naik) j->naik(j->k, kepala, isi, n); }
static void pecah(struct jalur *j, const u8 *p, u32 n) {                         /* satu A-MSDU: beberapa paket dengan kepala kecil masing-masing 14 byte */
    static const u8 llc[6] = {0xAA, 0xAA, 3, 0, 0, 0};
    for (u32 o = 0; o + 14 <= n;) {
        u32 l = (u32)p[o + 12] << 8 | p[o + 13]; if (l < 8 || l > n - o - 14 || !memcmp(p + o, llc, 6)) { j->n_rusak++; return; }      /* tujuan berupa LLC = tanda A-MSDU palsu (CVE-2020-24588) */
        u8 h[24]; memcpy(h, j->kepala, 24); memcpy(h + 4, p + o, 6); memcpy(h + 16, p + o + 6, 6); naikkan(j, h, p + o + 14, l);
        o += (14 + l + 3) & ~3u; }
}
void jalur_terima(struct jalur *j, struct wifi *w, const struct bingkai *b) {
    const u8 *p = b->isi; u32 n = b->panjang;
    if (b->a_msdu && !(b->akhir & 2)) {                                          /* lanjutan A-MSDU, tanpa kepala 802.11 */
        if (!j->rakit_ada) return;
        if (n > sizeof j->rakit - j->nrakit) { j->rakit_ada = 0; j->n_rusak++; return; }
        memcpy(j->rakit + j->nrakit, p, n); j->nrakit += n; if (b->akhir & 1) { j->rakit_ada = 0; pecah(j, j->rakit, j->nrakit); } return; }
    j->rakit_ada = 0;
    if (n < 24 || (p[0] & 0x4F) != 0x08 || (p[1] & 3) != 2 || memcmp(p + 10, w->ap.id, 6)) return;      /* hanya data berisi, dari router kita */
    int siar = p[4] & 1, qos = p[0] >> 7, sandi = p[1] >> 6 & 1; if (siar ? !memcmp(p + 16, w->mac, 6) : memcmp(p + 4, w->mac, 6)) return;      /* siaran kita sendiri yang dipantulkan router dibuang */
    j->n_siaran += (u32)siar; u32 nk = 24u + (qos ? 2 : 0) + (qos && p[1] & 0x80 ? 4 : 0), urut = p[22] | (u32)p[23] << 8; if (n < nk + 8) return; u32 tid = qos ? p[24] & 15 : 16;
    if (p[1] & 4 || urut & 15) { j->n_pecahan++; return; }
    if (!siar) { if (p[1] & 8 && j->urut[tid] == urut) { j->n_dobel++; return; } j->urut[tid] = (u16)urut; }
    int amsdu = qos && p[24] & 0x80; const u8 *isi = p + nk; n -= nk;
    if (j->aman ? sandi ? !(siar ? j->grup : w->ap.terkunci) : amsdu || !jalur_eapol(isi, n) : sandi) { j->n_polos++; return; }      /* jaringan bersandi: yang polos hanya boleh jabat tangan kunci */
    memcpy(j->kepala, p, 24); j->kepala[0] = 0x08; j->kepala[1] = 2; j->kepala[2] = j->kepala[3] = 0;
    if (!amsdu) { naikkan(j, j->kepala, isi, n); return; }
    if (!b->a_msdu || b->akhir & 1) { pecah(j, isi, n); return; }
    if (n <= sizeof j->rakit) { memcpy(j->rakit, isi, n); j->nrakit = n; j->rakit_ada = 1; }
}
int jalur_kirim(struct wifi *w, const struct jalur *j, const u8 *p, u32 n, int bebas) {
    if (n < 32 || (p[0] & 0x0C) != 8) return -2;
    u64 g = h_gembok(); int boleh = j->buka && w->ap.aid, aman = j->aman, terkunci = w->ap.terkunci, wmm = w->ap.wmm; u8 id[6]; memcpy(id, w->ap.id, 6); h_buka_gembok(g); if (!boleh) return -2;      /* dipanggil dari utas lain: keadaannya diambil sekali, utuh */
    u32 nk = p[0] & 0x80 ? 26 : 24; if (n < nk + 8) return -2;                   /* Windows tidak mengirim QoS, tapi kalau ada tetap diterima */
    int eapol = jalur_eapol(p + nk, n - nk), sandi = terkunci && bebas != 1;
    if (aman && !sandi && bebas != 1 && !eapol) return -2;                    /* belum ada kunci: jangan pernah mengirim data polos */
    u8 h[26]; memcpy(h, p, 24); h[0] = 0x08; h[1] = (u8)(1 | (sandi ? 0x40 : 0)); h[2] = h[3] = 0; memcpy(h + 4, id, 6); memcpy(h + 10, w->mac, 6); h[22] = h[23] = 0;
    if (!wmm) return wifi_kirim(w, h, 24, p + nk, n - nk, sandi, 0);
    h[0] = 0x88; h[24] = h[25] = 0; return wifi_kirim(w, h, 26, p + nk, n - nk, sandi, 0);
}
