/* Uji sta.c di PC dengan router dan firmware palsu. Pakai: bash uji_sta.sh */
#include "sta.h"
#include <stdio.h>
#include <stdlib.h>
static int salah; static u64 jam = 1000000; static struct wifi w; static struct sta s;
#define HARUS(x) do { if (!(x)) { printf("SALAH baris %d: %s\n", __LINE__, #x); salah++; } } while (0)
void h_log(const char *f, ...) { (void)f; } u64 h_waktu(void) { return jam++; }      /* jam selalu maju, seperti yang sungguhan */
 void h_tunda(u32 us) { jam += us; }
static int r_gabung, r_resmi, n_gabung, n_resmi, n_lepas; static struct { u8 h[24], isi[700]; u32 n; } K[64]; static int nK;
int wifi_gabung(struct wifi *x) { (void)x; n_gabung++; return r_gabung; } int wifi_resmi(struct wifi *x) { HARUS(x->ap.aid); n_resmi++; return r_resmi; } void wifi_lepas(struct wifi *x) { n_lepas++; x->ap.aid = 0; }
int wifi_kirim(struct wifi *x, const void *h, u32 nk, const void *isi, u32 n, int sandi, u32 tid) { (void)x; (void)tid; HARUS(nk == 24 && !sandi && n <= 700); if (nK < 64) { memcpy(K[nK].h, h, 24); if (n) memcpy(K[nK].isi, isi, n); K[nK++].n = n; } return 0; }
static int kj, kk, nk; static void kabar(void *k, int j, int c) { (void)k; kj = j; kk = c; nk++; }
static const u8 router[6] = {0x10, 0x20, 0x30, 0x40, 0x50, 0x60}, kita[6] = {2, 1, 1, 1, 1, 1}, ccmp[4] = {0, 15, 0xAC, 4}, tkip[4] = {0, 15, 0xAC, 2}, psk[4] = {0, 15, 0xAC, 2}, sae[4] = {0, 15, 0xAC, 8};
static const u8 suar[] = {0,0,0,0,0,0,0,0, 100,0, 0x31,0x04, 0,5,'R','u','m','a','h', 1,8,0x82,0x84,0x8B,0x96,0x0C,0x12,0x18,0x24, 3,1,10, 5,4,0,3,0,0, 50,4,0x30,0x48,0x60,0x6C,
    48,24, 1,0, 0,15,0xAC,2, 2,0, 0,15,0xAC,4, 0,15,0xAC,2, 1,0, 0,15,0xAC,2, 0x0C,0, 45,26,0xEF,0x11,0x17,0xFF,0xFF,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 61,22,10,0,6,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    221,24,0,0x50,0xF2,2,1,1,0,0,3,0xA4,0,0,0x27,0xA4,0,0,0x42,0x43,0x5E,0,0x62,0x32,0x2F,0};
static void datang(u8 jenis, const void *isi, u32 n) { u8 *p = malloc(24 + n); memset(p, 0, 24); p[0] = jenis; memcpy(p + 4, kita, 6); memcpy(p + 10, router, 6); memcpy(p + 16, router, 6); if (n) memcpy(p + 24, isi, n); struct bingkai b = {p, 24 + n, -50, 10}; sta_bingkai(&s, &b); free(p); }
static struct wifi_ap a; static u8 rsn[22];
static void awal(void) { memset(&w, 0, sizeof w); memset(&s, 0, sizeof s); memcpy(w.mac, kita, 6); s.w = &w; s.kabar = kabar; nK = nk = kj = kk = n_gabung = n_resmi = n_lepas = r_gabung = r_resmi = 0; sta_mulai(&s, &a, rsn, 22); }
static void daftar(void) { sta_kerja(&s); static const u8 ya[6] = {0, 0, 2, 0, 0, 0}; datang(0xB0, ya, 6); sta_kerja(&s); }
static void sambung(void) { awal(); daftar(); static u8 j[6 + 28 + 26] = {0x31, 4, 0, 0, 1, 0xC0}; memcpy(j + 6, sta_elemen(suar + 12, sizeof suar - 12, 45, NULL, 0), 28); memcpy(j + 34, sta_elemen(suar + 12, sizeof suar - 12, 221, NULL, 0), 26); datang(0x10, j, sizeof j); sta_kerja(&s); }
int main(void) {
    HARUS(!sta_baca_suar(&a, router, suar, sizeof suar, 7)); HARUS(a.kanal == 10 && a.nnama == 5 && !memcmp(a.nama, "Rumah", 5) && a.nlaju == 12 && a.dtim == 3 && a.ht && a.wmm && a.ht_op == 6 && a.ht_sifat == 0x11EF && a.ht_ampdu == 0x17 && a.ht_mcs[1] == 0xFF && a.jeda_suar == 100 && a.sifat == 0x431);
    const u8 *e = sta_elemen(suar + 12, sizeof suar - 12, 48, NULL, 0); static const u8 mau[22] = {48,20,1,0, 0,15,0xAC,2, 1,0, 0,15,0xAC,4, 1,0, 0,15,0xAC,2, 0,0};
    HARUS(sta_buat_rsn(rsn, e, psk, ccmp) == 22 && !memcmp(rsn, mau, 22)); u8 x[22]; HARUS(!sta_buat_rsn(x, e, sae, ccmp)); HARUS(sta_buat_rsn(x, e, psk, tkip) == 22); HARUS(!sta_buat_rsn(x, NULL, psk, ccmp));

    sambung(); HARUS(nK == 2 && K[0].h[0] == 0xB0 && !memcmp(K[0].h + 4, router, 6) && !memcmp(K[0].h + 10, kita, 6) && K[0].n == 6 && K[0].isi[2] == 1); HARUS(K[1].h[0] == 0x00 && n_gabung == 1 && n_resmi == 1 && kj == SK_BERHASIL && nk == 1 && s.keadaan == ST_TERSAMBUNG && w.ap.aid == 1 && w.ap.ht && w.ap.wmm);
    { const u8 *m = K[1].isi; u32 n = K[1].n; HARUS(m[0] == 0x31 && m[1] == 0x04 && n == s.nminta); const u8 *g = m + 4; n -= 4; HARUS(g[0] == 0 && g[1] == 5 && !memcmp(g + 2, "Rumah", 5)); const u8 *l = sta_elemen(g, n, 1, NULL, 0), *l2 = sta_elemen(g, n, 50, NULL, 0); HARUS(l && l[1] == 8 && l[2] == 0x82 && l2 && l2[1] == 4 && l2[5] == 0x6C);
      const u8 *r = sta_elemen(g, n, 48, NULL, 0); HARUS(r && !memcmp(r, mau, 22)); const u8 *h = sta_elemen(g, n, 45, NULL, 0); HARUS(h && h[1] == 26 && h[5] == 0xFF && h[6] == 0); const u8 *q = sta_elemen(g, n, 221, "\0\x50\xF2\2", 4); HARUS(q && q[1] == 7 && q + 9 == m + K[1].n); }
    printf("menyambung: benar\n");
    { static const u8 minta[9] = {3, 0, 7, 0x03, 0x10, 0, 0, 0x50, 0x01}; nK = 0; datang(0xD0, minta, 9); datang(0xD0, minta, 9); sta_kerja(&s); HARUS(nK == 2 && K[0].h[0] == 0xD0 && K[0].n == 9 && K[0].isi[1] == 1 && K[0].isi[2] == 7 && K[0].isi[3] == 37 && K[0].isi[5] == 0x03 && K[0].isi[6] == 0x10 && !s.nba); }
    { static const u8 k[2] = {7, 0}; datang(0xC0, k, 2); sta_kerja(&s); HARUS(kj == SK_PUTUS && kk == 7 && s.keadaan == ST_DIAM && n_lepas == 1); nK = 0; sta_kerja(&s); HARUS(!nK); }
    printf("diputus router: benar\n");
    awal(); for (int i = 0; i < 300; i++) { jam += 10000; sta_kerja(&s); } HARUS(nK == 5 && kj == SK_GAGAL && kk == 0 && nk == 1 && s.gagal_di == ST_KENALAN && n_lepas == 1);
    awal(); daftar(); for (int i = 0; i < 300; i++) { jam += 10000; sta_kerja(&s); } HARUS(nK == 6 && kj == SK_GAGAL && kk == 0 && s.gagal_di == ST_DAFTAR);
    awal(); sta_kerja(&s); { static const u8 t[6] = {0, 0, 2, 0, 13, 0}; datang(0xB0, t, 6); sta_kerja(&s); HARUS(kj == SK_GAGAL && kk == 13); }
    awal(); daftar(); { static const u8 t[6] = {0x31, 4, 17, 0, 0, 0}; datang(0x10, t, 6); sta_kerja(&s); HARUS(kj == SK_GAGAL && kk == 17 && !n_resmi); }
    memset(&s, 0, sizeof s); awal(); r_gabung = -50; sta_mulai(&s, &a, rsn, 22); HARUS(kj == SK_GAGAL && kk == -50 && s.keadaan == ST_DIAM);
    printf("penolakan dan diam: benar\n");
    sambung(); nK = 0; for (int i = 0; i < 4000; i++) { jam += 10000; if (!(i % 10)) datang(0x80, suar, sizeof suar); sta_kerja(&s); } HARUS(s.keadaan == ST_TERSAMBUNG && nK == 1 && K[0].h[0] == 0x48 && K[0].h[1] == 1 && s.nsuar == sizeof suar && s.dbm == -50);        /* 40 detik diam: satu bingkai kosong */
    nK = 0; for (int i = 0; i < 1000 && s.keadaan; i++) { jam += 10000; sta_kerja(&s); } HARUS(kj == SK_PUTUS && kk == 0 && nK >= 8 && s.keadaan == ST_DIAM);
    sambung(); nK = 0; sta_putus(&s, 3); HARUS(nK == 1 && K[0].h[0] == 0xC0 && K[0].isi[0] == 3 && s.keadaan == ST_DIAM && n_lepas == 1 && nk == 1);
    printf("router hilang, pamit: benar\n");
    srand(7); static const u8 jenis[] = {0x80, 0x50, 0xB0, 0x10, 0x30, 0xC0, 0xA0, 0xD0, 0x08, 0x88, 0x00};     /* bingkai rusak apa pun tidak boleh membuat baca/tulis di luar batas (ASan mengawasi) */
    for (int i = 0; i < 400000; i++) { if (s.keadaan == ST_DIAM || !(rand() % 50)) { int c = rand() % 3; if (!c) awal(); else if (c == 1) { awal(); daftar(); } else sambung(); } u8 b[2200]; u32 n = rand() % (rand() % 4 ? 80 : 2200); if (n > sizeof b) n = sizeof b; for (u32 j = 0; j < n; j++) b[j] = (u8)rand();
        if (rand() & 1 && n >= sizeof suar) { memcpy(b, suar, sizeof suar); for (int j = rand() % 6; j; j--) b[rand() % sizeof suar] = (u8)rand(); }
        u8 *p = malloc(n + !n); memcpy(p, b, n); struct wifi_ap z; sta_baca_suar(&z, router, p, n, 1); u8 t[22]; const u8 *q = n > 12 ? sta_elemen(p + 12, n - 12, 48, NULL, 0) : NULL; sta_buat_rsn(t, q, psk, ccmp); free(p); datang(jenis[rand() % sizeof jenis], b, n); nK = 0; jam += rand() % 300000; sta_kerja(&s); }
    for (int i = 0; i < 2000; i++) { u32 n = rand() % 24; u8 *p = malloc(n + !n); for (u32 j = 0; j < n; j++) p[j] = (u8)rand(); struct bingkai b = {p, n, -50, 1}; sta_bingkai(&s, &b); free(p); }
    printf("400.000 bingkai acak: aman\n"); printf(salah ? "%d SALAH\n" : "SEMUA LULUS\n", salah); return salah != 0;
}
