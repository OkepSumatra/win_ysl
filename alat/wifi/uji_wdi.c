/* Uji wdi.c dan jalur.c di PC: Windows palsu memberi perintah, router dan firmware palsu menjawab. Semua kabar untuk Windows disimpan ke bangun/kabar.bin dan diperiksa lagi oleh periksa_wdi.py memakai model resmi WDK.
   Pakai: bash uji_wdi.sh */
#include "wdi.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
static int salah, bicara; static u64 jam = 1000000; static struct wifi w; static struct wdi d; static FILE *berkas;
#define HARUS(x) do { if (!(x)) { printf("SALAH baris %d: %s\n", __LINE__, #x); salah++; } } while (0)
void h_log(const char *f, ...) { if (!bicara) return; va_list v; va_start(v, f); vprintf(f, v); va_end(v); }
u64 h_waktu(void) { return jam++; }      /* jam selalu maju, seperti yang sungguhan */
 void h_tunda(u32 us) { jam += us; }
/* firmware palsu */
static int n_cari, n_gabung, n_resmi, n_lepas, n_kunci, tolak_gabung, penuh; static u8 cari_nama[33], kunci_akhir[40]; static u32 cari_n; static struct { u8 h[26], isi[2048]; u32 nk, n; int sandi; } K[64]; static u32 nK;
int wifi_cari(struct wifi *x, const u8 *c, u32 n, const u8 *nama, u32 nn) { (void)c; (void)n; HARUS(!x->cari); x->cari = 1; cari_n = nn; if (nn) memcpy(cari_nama, nama, nn); n_cari++; return 0; }
int wifi_gabung(struct wifi *x) { x->ap.terkunci = 0; n_gabung++; return tolak_gabung; } int wifi_resmi(struct wifi *x) { HARUS(x->ap.aid); n_resmi++; return 0; } void wifi_lepas(struct wifi *x) { n_lepas++; x->ap.aid = 0; x->ap.terkunci = 0; }
int wifi_kunci(struct wifi *x, int pas, u8 sandi, u8 no, const u8 *k, u32 n) { n_kunci++; if (n) { HARUS(n <= 32); memcpy(kunci_akhir + 4, k, n); } kunci_akhir[0] = (u8)pas; kunci_akhir[1] = sandi; kunci_akhir[2] = no; kunci_akhir[3] = (u8)n; if (pas) x->ap.terkunci = n != 0; return 0; }
int wifi_kirim(struct wifi *x, const void *h, u32 nk, const void *isi, u32 n, int sandi, u32 tid) { (void)x; (void)tid; if (penuh) return -1; HARUS(nk <= 26 && nk + n <= 1984); if (nK < 64) { memcpy(K[nK].h, h, nk); if (n) memcpy(K[nK].isi, isi, n); K[nK].nk = nk; K[nK].n = n; K[nK++].sandi = sandi; } return 0; }
u32 wifi_ruang(struct wifi *x) { (void)x; return N_KIRIM_DATA; }
/* Windows palsu */
static struct { u16 pesan; struct wdi_kepala h; u8 isi[8192]; u32 n; } L[128]; static u32 nL; static struct { u8 h[24], isi[4096]; u32 n; } N[64]; static u32 nN;
static void lapor(void *k, u16 pesan, const struct wdi_kepala *h, const u8 *isi, u32 n) { (void)k; HARUS(n <= 8192); if (nL < 128) { L[nL].pesan = pesan; L[nL].h = *h; memcpy(L[nL].isi, isi, n); L[nL++].n = n; } if (berkas) { u16 a[2] = {pesan, (u16)n}; fwrite(a, 1, 4, berkas); fwrite(isi, 1, n, berkas); } }
static void naik(void *k, const u8 *h, const u8 *isi, u32 n) { (void)k; HARUS(h[0] == 0x08 && h[1] == 2 && n >= 8); u32 t = 0; for (u32 i = 0; i < n; i++) t += isi[i]; if (t == 0xFFFFFFFF) printf("-"); if (nN < 64 && n <= 4096) { memcpy(N[nN].h, h, 24); memcpy(N[nN].isi, isi, n); N[nN++].n = n; } }
static u8 B[8192]; static u32 nB; static void T(u32 j, const void *p, u32 n) { B[nB++] = (u8)j; B[nB++] = (u8)(j >> 8); B[nB++] = (u8)n; B[nB++] = (u8)(n >> 8); if (n) memcpy(B + nB, p, n); nB += n; } static u32 TB(u32 j) { T(j, NULL, 0); return nB; } static void TT(u32 o) { u32 l = nB - o; B[o - 2] = (u8)l; B[o - 1] = (u8)(l >> 8); }
static u32 trans = 100; static int perintah(u16 pesan, u32 *jw) { u32 j; struct wdi_kepala h = {0, 0, 0, ++trans, 0}; u8 *p = malloc(512 + nB); memcpy(p, B, nB); int r = wdi_perintah(&d, pesan, &h, p, nB, 512, &j); HARUS(j <= 512); if (jw) { *jw = j; memcpy(B, p, j); } free(p); nB = 0; return r; }
static const u8 *ambil(const u8 *p, u32 n, u32 jenis, u32 mau) { for (u32 o = 0; o + 4 <= n;) { u32 j = p[o] | p[o + 1] << 8, l = p[o + 2] | p[o + 3] << 8; if (j == jenis) { if (mau != ~0u && l != mau) { printf("SALAH: isian %x panjang %u, seharusnya %u\n", jenis, l, mau); salah++; } return p + o + 4; } o += 4 + l; } return NULL; }
static u32 L32(const u8 *p) { u32 v; memcpy(&v, p, 4); return v; }
static const u8 router[6] = {0x10, 0x20, 0x30, 0x40, 0x50, 0x60}, tamu[6] = {0x10, 0x20, 0x30, 0x40, 0x50, 0x61}, kita[6] = {2, 1, 1, 1, 1, 1}, jauh[6] = {0x44, 1, 2, 3, 4, 5};
static u8 suar[] = {0,0,0,0,0,0,0,0, 100,0, 0x31,0x04, 0,5,'R','u','m','a','h', 1,8,0x82,0x84,0x8B,0x96,0x0C,0x12,0x18,0x24, 3,1,10, 5,4,0,3,0,0, 50,4,0x30,0x48,0x60,0x6C, 48,20, 1,0, 0,15,0xAC,4, 1,0, 0,15,0xAC,4, 1,0, 0,15,0xAC,2, 0,0,
    45,26,0xEF,0x11,0x17,0xFF,0xFF,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 221,24,0,0x50,0xF2,2,1,1,0,0,3,0xA4,0,0,0x27,0xA4,0,0,0x42,0x43,0x5E,0,0x62,0x32,0x2F,0};
static void bingkai(const u8 *p, u32 n, u8 am, u8 ak) { u8 *q = malloc(n + !n); memcpy(q, p, n); struct bingkai b = {q, n, -50, 10, 0, 0, 0, am, ak}; wdi_bingkai(&d, &b); free(q); }
static void atur(u8 jenis, const u8 *dari, const void *isi, u32 n) { u8 p[2300] = {jenis}; memcpy(p + 4, jenis == 0x80 ? (u8 *)"\xff\xff\xff\xff\xff\xff" : kita, 6); memcpy(p + 10, dari, 6); memcpy(p + 16, dari, 6); if (n) memcpy(p + 24, isi, n); bingkai(p, 24 + n, 0, 0); }
static void data(u8 f1, const u8 *ke, const u8 *asal, u16 urut, u8 qos0, const void *isi, u32 n, u8 am, u8 ak) { u8 p[4096] = {0x88, f1}; memcpy(p + 4, ke, 6); memcpy(p + 10, router, 6); memcpy(p + 16, asal, 6); p[22] = (u8)(urut << 4); p[23] = (u8)(urut >> 4); p[24] = qos0; memcpy(p + 26, isi, n); bingkai(p, 26 + n, am, ak); }
static void awal(void) { memset(&w, 0, sizeof w); memset(&d, 0, sizeof d); memcpy(w.mac, kita, 6); d.lapor = lapor; d.j.naik = naik; wdi_mulai(&d, &w); nK = nL = nN = nB = 0; n_cari = n_gabung = n_resmi = n_lepas = n_kunci = tolak_gabung = penuh = 0; }
static void putar(int n) { while (n--) { jam += 1000; wdi_kerja(&d); } }
static void mau_sambung(int wpa2, int calon) {
    static const u8 set[14] = {0}; u32 a = wpa2 ? 7 : 1, c = wpa2 ? 4 : 0, o, k[2] = {10, 1}, s[2] = {(u32)-50, 100}; nB = 0; o = TB(0x33); T(0x3F, set, 14); T(0x3B, "Rumah", 5); T(0x3C, &a, 4); T(0x3D, &c, 4); T(0x3E, &c, 4); TT(o);
    for (int i = 0; i < calon; i++) { o = TB(0x34); T(2, i ? tamu : router, 6); T(0xA, suar, sizeof suar); T(0xB, s, 8); T(0x3A, k, 8); TT(o); } }
static void jawab_kenalan(const u8 *id) { static const u8 ya[6] = {0, 0, 2, 0, 0, 0}; atur(0xB0, id, ya, 6); }
static void jawab_daftar(const u8 *id, u8 status) { u8 j[6 + 28 + 26] = {0x31, 4, status, 0, 1, 0xC0}; memcpy(j + 6, sta_elemen(suar + 12, sizeof suar - 12, 45, NULL, 0), 28); memcpy(j + 34, sta_elemen(suar + 12, sizeof suar - 12, 221, NULL, 0), 26); atur(0x10, id, j, status ? 6 : sizeof j); }
static u8 eapol[107] = {0xAA, 0xAA, 3, 0, 0, 0, 0x88, 0x8E, 2, 3, 0, 95, 2, 0, 0x8A}, ip[100] = {0xAA, 0xAA, 3, 0, 0, 0, 8, 0, 0x45};
static void tersambung(int wpa2) { awal(); mau_sambung(wpa2, 1); HARUS(perintah(6, NULL) == 0 && !nL); putar(2); jawab_kenalan(router); putar(1); jawab_daftar(router, 0); if (wpa2) data(2, kita, router, 1, 0, eapol, sizeof eapol, 0, 0); HARUS(!nN); putar(1); }
static int pasang(u32 tipe, u32 sandi, u32 no, const u8 *k, u32 n) { u8 t[13] = {(u8)sandi, 0, 0, 0, 3, 0, 0, 0, 0, (u8)tipe, 0, 0, 0}, r[6] = {0}; nB = 0; u32 o = TB(0x52); if (tipe == 1) T(0x4C, router, 6); T(0x4D, &no, 4); T(0x4E, t, 13); T(0x4F, r, 6); if (sandi == 4) T(0x50, k, n); else { u32 q = TB(0x4B); T(0x49, k, 16); T(0x4A, k + 16, 16); TT(q); } TT(o); return perintah(29, NULL); }

int main(void) {
    berkas = fopen("bangun/kabar.bin", "wb"); u32 i, j;
    /* mencari */
    awal(); T(2, "\xff\xff\xff\xff\xff\xff", 6); T(0x3B, "", 0); T(0x3B, "Tamu", 4); HARUS(perintah(4, NULL) == 0 && !n_cari && !nL); mau_sambung(1, 1); nB = 0; putar(1); HARUS(n_cari == 1 && !cari_n);
    HARUS(perintah(4, NULL) == W_SIBUK); atur(0x80, router, suar, sizeof suar); atur(0x50, router, suar, sizeof suar); atur(0x80, router, suar, sizeof suar); atur(0x80, tamu, suar, sizeof suar); atur(0x80, jauh, suar, 11); putar(5); HARUS(n_cari == 1 && !nL);
    w.cari = 0; putar(1); HARUS(n_cari == 2 && cari_n == 4 && !memcmp(cari_nama, "Tamu", 4)); w.cari = 0; putar(1); HARUS(nL == 3 && L[0].pesan == 62 && L[1].pesan == 62 && L[2].pesan == 60 && !L[2].h.status && L[2].h.transaksi == trans - 1 && !L[0].h.transaksi);
    { const u8 *b = ambil(L[0].isi, L[0].n, 8, ~0u); u32 n = L[0].n - 4; HARUS(b && !memcmp(ambil(b, n, 2, 6), router, 6)); const u8 *x = ambil(b, n, 9, sizeof suar); HARUS(x && !memcmp(x, suar, sizeof suar) && !ambil(b, n, 0xA, ~0u)); x = ambil(b, n, 0xB, 8); HARUS(x && L32(x) == (u32)-50 && L32(x + 4) == 100); x = ambil(b, n, 0x3A, 8); HARUS(x && L32(x) == 10 && L32(x + 4) == 1); b = ambil(L[1].isi, L[1].n, 8, ~0u); HARUS(ambil(b, L[1].n - 4, 0xA, sizeof suar) && !memcmp(ambil(b, L[1].n - 4, 2, 6), tamu, 6)); }
    nL = 0; HARUS(perintah(4, NULL) == 0); putar(1); { u32 p[2] = {0, trans}; u8 c[10] = {0}; memcpy(c, p, 8); T(0x2B, c, 10); HARUS(perintah(75, NULL) == 0); } putar(3); HARUS(!nL); w.cari = 0; putar(1); HARUS(nL == 1 && L[0].pesan == 60 && L[0].h.status == (u32)W_BATAL);      /* dibatalkan */
    nL = 0; HARUS(perintah(4, NULL) == 0); putar(9000); HARUS(nL == 1 && L[0].h.status == (u32)W_BATAL && !w.cari);      /* firmware diam */
    printf("mencari: benar\n");
    /* menyambung WPA2 */
    tersambung(1); HARUS(n_gabung == 1 && n_resmi == 1 && nK == 2 && nL == 3 && L[0].pesan == 76 && L[1].pesan == 53 && L[2].pesan == 64 && !L[2].h.status && L[2].h.transaksi == trans && !L[0].h.transaksi);
    { const u8 *a = ambil(L[0].isi, L[0].n, 0x35, ~0u); u32 n = L[0].n - 4; const u8 *p = ambil(a, n, 0x2D, 48); HARUS(p && !L32(p) && !L32(p + 4) && !p[8] && L32(p + 9) == 7 && L32(p + 13) == 4 && L32(p + 17) == 4 && !p[25] && !p[26] && p[27] == 1 && L32(p + 28) == 3 && L32(p + 36) == 1);
      HARUS(ambil(a, n, 0x2E, d.s.nminta) && ambil(a, n, 0x2F, 60) && ambil(a, n, 0x30, sizeof suar) && L32(ambil(a, n, 0x19, 4)) == 7); const u8 *t = ambil(L[1].isi, L[1].n, 0x56, 15); HARUS(t && !memcmp(t, router, 6) && L32(t + 6) == 72200 && t[14] == 100); HARUS(L32(ambil(L[1].isi, L[1].n, 0x3A, 8)) == 10);
      const u8 *m = d.s.minta; HARUS(sta_elemen(m + 4, d.s.nminta - 4, 48, NULL, 0)); }
    HARUS(nN == 1 && !memcmp(N[0].isi, eapol, sizeof eapol) && N[0].n == sizeof eapol && !memcmp(N[0].h + 4, kita, 6) && !memcmp(N[0].h + 10, router, 6));      /* EAPOL yang datang terlalu cepat tetap sampai, sesudah kabar tersambung */
    printf("menyambung WPA2: benar\n");
    /* sebelum ada kunci */
    u8 p[1600] = {0x08, 1}; memcpy(p + 4, router, 6); memcpy(p + 10, kita, 6); memcpy(p + 16, jauh, 6); memcpy(p + 24, eapol, sizeof eapol); nK = nN = 0; HARUS(jalur_kirim(&w, &d.j, p, 24 + sizeof eapol, 2) == 0 && nK == 1 && K[0].nk == 26 && K[0].h[0] == 0x88 && K[0].h[1] == 1 && !K[0].sandi && !memcmp(K[0].h + 16, jauh, 6) && !memcmp(K[0].isi, eapol, sizeof eapol));
    memcpy(p + 24, ip, sizeof ip); HARUS(jalur_kirim(&w, &d.j, p, 24 + sizeof ip, 0) == -2 && nK == 1); data(2, kita, jauh, 2, 0, ip, 100, 0, 0); data(0x42, kita, jauh, 3, 0, ip, 100, 0, 0); HARUS(!nN && d.j.n_polos == 2);
    /* kunci */
    static const u8 kc[32] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32}; HARUS(!pasang(1, 4, 0, kc, 16) && kunci_akhir[0] == 1 && kunci_akhir[1] == 4 && kunci_akhir[3] == 16 && !memcmp(kunci_akhir + 4, kc, 16) && w.ap.terkunci);
    HARUS(!pasang(2, 4, 1, kc, 16) && kunci_akhir[0] == 0 && kunci_akhir[2] == 1 && d.j.grup); HARUS(!pasang(2, 2, 2, kc, 32) && kunci_akhir[1] == 3 && kunci_akhir[3] == 32 && !memcmp(kunci_akhir + 4, kc, 32)); HARUS(pasang(1, 4, 0, kc, 15) == W_SALAH && pasang(1, 9, 0, kc, 16) != 0 && !pasang(3, 4, 4, kc, 16) && n_kunci == 3);
    nK = nN = 0; HARUS(jalur_kirim(&w, &d.j, p, 24 + sizeof ip, 0) == 0 && nK == 1 && K[0].h[1] == 0x41 && K[0].sandi == 1 && K[0].n == 100); memcpy(p + 24, eapol, sizeof eapol); HARUS(jalur_kirim(&w, &d.j, p, 24 + sizeof eapol, 2) == 0 && K[1].sandi == 1); HARUS(jalur_kirim(&w, &d.j, p, 24 + sizeof eapol, 1) == 0 && !K[2].sandi && K[2].h[1] == 1);
    penuh = 1; HARUS(jalur_kirim(&w, &d.j, p, 24 + sizeof eapol, 2) == -1); penuh = 0; HARUS(jalur_kirim(&w, &d.j, p, 31, 0) == -2);
    /* data masuk */
    static const u8 siar[6] = {255, 255, 255, 255, 255, 255}; data(0x42, kita, jauh, 4, 0, ip, 100, 0, 0); HARUS(nN == 1 && N[0].n == 100 && !memcmp(N[0].isi, ip, 100) && !memcmp(N[0].h + 16, jauh, 6)); data(0x4A, kita, jauh, 4, 0, ip, 100, 0, 0); HARUS(nN == 1 && d.j.n_dobel == 1); data(0x4A, kita, jauh, 4, 5, ip, 100, 0, 0); HARUS(nN == 2);
    data(0x42, siar, jauh, 5, 0, ip, 100, 0, 0); HARUS(nN == 3); data(0x42, siar, kita, 6, 0, ip, 100, 0, 0); data(2, siar, jauh, 7, 0, ip, 100, 0, 0); data(0x46, kita, jauh, 8, 0, ip, 100, 0, 0); data(0x42, jauh, jauh, 9, 0, ip, 100, 0, 0); HARUS(nN == 3 && d.j.n_pecahan == 1); HARUS(d.j.n_siaran == 2 && d.j.n_siaran_naik == 1);
    { u8 a[700] = {0}; u32 o = 0, l1 = 100, l2 = 61, l3 = 200; const u32 l[3] = {l1, l2, l3}; for (i = 0; i < 3; i++) { memcpy(a + o, kita, 6); memcpy(a + o + 6, jauh, 6); a[o + 12] = (u8)(l[i] >> 8); a[o + 13] = (u8)l[i]; memcpy(a + o + 14, ip, 9); a[o + 14 + 20] = (u8)(i + 1); o += (14 + l[i] + 3) & ~3u; }
      nN = 0; data(0x42, kita, jauh, 10, 0x80, a, o, 0, 0); HARUS(nN == 3 && N[0].n == 100 && N[1].n == 61 && N[2].n == 200 && N[1].isi[20] == 2 && N[2].isi[20] == 3 && !memcmp(N[2].h + 16, jauh, 6));      /* satu penampung */
      nN = 0; data(0x42, kita, jauh, 11, 0x80, a, 116, 1, 2); HARUS(!nN); bingkai(a + 116, 76, 1, 0); bingkai(a + 192, o - 192, 1, 1); HARUS(nN == 3 && N[2].isi[20] == 3 && N[2].n == 200);      /* tiga penampung */
      nN = 0; bingkai(a, 116, 1, 1); HARUS(!nN); memcpy(a, ip, 6); data(0x42, kita, jauh, 12, 0x80, a, o, 0, 0); HARUS(!nN && d.j.n_rusak == 1); }
    printf("kunci, data masuk dan keluar: benar\n");
    /* statistik, daftar, setelan, yang tidak didukung */
    HARUS(perintah(34, &j) == 0 && j == 4 + 110 + 4 + 148 && ambil(B, j, 0xA6, 110) && ambil(B, j, 0xA7, 148)); if (berkas) { u16 a[2] = {34, (u16)j}; fwrite(a, 1, 4, berkas); fwrite(B, 1, j, berkas); } nB = nL = 0; atur(0x80, router, suar, sizeof suar); HARUS(perintah(47, NULL) == 0 && nL == 1 && L[0].pesan == 62); HARUS(perintah(36, NULL) == 0 && perintah(85, NULL) == 0 && perintah(9, NULL) == W_TIDAK_DIDUKUNG && perintah(130, NULL) == W_TIDAK_DIDUKUNG);
    /* mutu berubah, router memutus */
    nL = 0; { u8 q[24 + sizeof suar] = {0x80}; memcpy(q + 10, router, 6); memcpy(q + 16, router, 6); memcpy(q + 24, suar, sizeof suar); struct bingkai b = {q, sizeof q, -80, 10, 0, 0, 0, 0, 0}; for (i = 0; i < 30; i++) { wdi_bingkai(&d, &b); putar(100); } } HARUS(nL == 1 && L[0].pesan == 53 && ambil(L[0].isi, L[0].n, 0x56, 15)[14] == 40);
    nL = 0; atur(0xC0, router, "\x0F\0", 2); putar(1); HARUS(nL == 1 && L[0].pesan == 51 && L32(ambil(L[0].isi, L[0].n, 0xBC, 10) + 6) == 13 && ambil(L[0].isi, L[0].n, 0x37, 2)[0] == 15 && d.s.keadaan == ST_DIAM && !d.j.aman && !d.j.buka); { u8 q[132] = {8, 1}; memcpy(q + 24, ip, sizeof ip); w.ap.aid = 1; HARUS(jalur_kirim(&w, &d.j, q, 124, 0) == -2); w.ap.aid = 0; }
    tersambung(1); nL = 0; putar(9000); HARUS(nL == 1 && L[0].pesan == 51 && L32(ambil(L[0].isi, L[0].n, 0xBC, 10) + 6) == 62);      /* router hilang */
    /* diputus Windows, radio mati, reset */
    tersambung(1); nL = nK = 0; { u8 q[8] = {0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 3, 0}; T(0x36, q, 8); HARUS(perintah(8, NULL) == 0 && !nL); } putar(1); HARUS(nL == 2 && L[0].pesan == 51 && L32(ambil(L[0].isi, L[0].n, 0xBC, 10) + 6) == 7 && L[1].pesan == 21 && L[1].h.transaksi == trans && nK == 1 && K[0].h[0] == 0xC0 && d.s.keadaan == ST_DIAM);
    tersambung(1); nL = 0; T(0xA0, "\0", 1); HARUS(perintah(11, NULL) == 0); putar(1); HARUS(nL == 3 && L[0].pesan == 51 && L[1].pesan == 67 && ambil(L[1].isi, L[1].n, 0xA1, 2)[0] == 1 && !ambil(L[1].isi, L[1].n, 0xA1, 2)[1] && L[2].pesan == 22 && !d.radio);
    nL = 0; mau_sambung(1, 1); HARUS(perintah(6, NULL) == 0); putar(1); HARUS(nL == 1 && L[0].pesan == 64 && L[0].h.status == (u32)W_GAGAL); nL = 0; HARUS(perintah(4, NULL) == 0); putar(1); HARUS(nL == 1 && L[0].pesan == 60 && !L[0].h.status); T(0xA0, "\1", 1); HARUS(perintah(11, NULL) == 0); nL = 0; putar(1); HARUS(nL == 2 && L[0].pesan == 67 && d.radio);
    tersambung(1); nL = 0; T(0xA2, "\1", 1); HARUS(perintah(7, NULL) == 0); putar(1); HARUS(nL == 2 && L[0].pesan == 51 && L[1].pesan == 63); nL = 0; u32 mode = 1; T(0x95, &mode, 4); HARUS(perintah(90, NULL) == 0); putar(1); HARUS(nL == 1 && L[0].pesan == 91);
    printf("putus, radio, reset: benar\n");
    /* gagal lalu calon kedua; ditolak; dibatalkan; terbuka; pindah */
    awal(); mau_sambung(1, 2); perintah(6, NULL); putar(1); for (i = 0; i < 1500 && nL < 1; i++) putar(1); HARUS(nL == 1 && L[0].pesan == 76 && L32(ambil(ambil(L[0].isi, L[0].n, 0x35, ~0u), L[0].n - 4, 0x2D, 48)) == 41); putar(1); jawab_kenalan(tamu); putar(1); jawab_daftar(tamu, 0); putar(1); HARUS(nL == 4 && L[1].pesan == 76 && !L32(ambil(ambil(L[1].isi, L[1].n, 0x35, ~0u), L[1].n - 4, 0x2D, 48)) && L[3].pesan == 64 && !L[3].h.status && !memcmp(w.ap.id, tamu, 6));
    awal(); mau_sambung(1, 1); perintah(6, NULL); putar(1); jawab_kenalan(router); putar(1); jawab_daftar(router, 17); putar(1); HARUS(nL == 2 && L[0].pesan == 76 && L32(ambil(ambil(L[0].isi, L[0].n, 0x35, ~0u), L[0].n - 4, 0x2D, 48)) == 54 && L32(ambil(ambil(L[0].isi, L[0].n, 0x35, ~0u), L[0].n - 4, 0x2D, 48) + 4) == 17 && L[1].pesan == 64 && L[1].h.status == (u32)W_GAGAL);
    awal(); tolak_gabung = 5; mau_sambung(1, 1); perintah(6, NULL); putar(2); HARUS(nL == 2 && L[1].pesan == 64 && L[1].h.status == (u32)W_GAGAL);
    awal(); mau_sambung(1, 1); perintah(6, NULL); putar(1); { u32 q[2] = {6, trans}; u8 c[10] = {0}; memcpy(c, q, 8); T(0x2B, c, 10); perintah(75, NULL); } putar(1); HARUS(nL == 1 && L[0].pesan == 64 && L[0].h.status == (u32)W_BATAL && d.s.keadaan == ST_DIAM);
    { u8 *r = suar + 44; r[0] = 200; tersambung(0); HARUS(nL == 3 && L32(ambil(ambil(L[0].isi, L[0].n, 0x35, ~0u), L[0].n - 4, 0x2D, 48) + 9) == 1 && !d.j.aman && nN == 0); r[0] = 48; memcpy(p + 24, ip, sizeof ip); nK = 0; HARUS(jalur_kirim(&w, &d.j, p, 24 + sizeof ip, 0) == 0 && !K[0].sandi && K[0].h[1] == 1); data(2, kita, jauh, 2, 0, ip, 100, 0, 0); HARUS(nN == 1); data(0x42, kita, jauh, 3, 0, ip, 100, 0, 0); HARUS(nN == 1); }
    nL = 0; mau_sambung(1, 2); HARUS(perintah(100, NULL) == 0); putar(1); jawab_kenalan(router); putar(1); jawab_daftar(router, 0); putar(1); HARUS(nL == 3 && L[0].pesan == 76 && L[2].pesan == 101);
    { static const u8 set[14] = {0}; u32 a = 9, c = 4; u32 o = TB(0x33); T(0x3F, set, 14); T(0x3C, &a, 4); T(0x3E, &c, 4); TT(o); awal(); u8 sm[64]; memcpy(sm, B, 0); (void)sm; } { u32 a = 9, c = 4, o = TB(0x33); T(0x3C, &a, 4); T(0x3E, &c, 4); TT(o); HARUS(perintah(6, NULL) == W_TIDAK_DIDUKUNG && perintah(6, NULL) == W_SALAH); }
    printf("gagal, pindah, terbuka, batal: benar\n"); fclose(berkas); berkas = NULL;
    /* acak: perintah dan bingkai apa pun tidak boleh membaca atau menulis di luar batas (ASan) */
    srand(11); static const u16 jenis[] = {4, 6, 7, 8, 11, 29, 30, 34, 47, 75, 90, 100, 36, 200}; static const u16 tlv[] = {2, 5, 6, 7, 9, 0xA, 0xB, 0x33, 0x34, 0x36, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x4B, 0x4C, 0x4D, 0x4E, 0x50, 0x52, 0x53, 0xA0, 0x2B}; static const u8 fc[] = {0x80, 0x50, 0xB0, 0x10, 0xC0, 0xA0, 0xD0, 0x08, 0x88, 0x88, 0x88, 0x48}; awal();
    for (i = 0; i < 300000; i++) {
        if (!(rand() % 400)) { int m = rand() % 3; if (!m) awal(); else tersambung(m - 1); if (m == 2 && rand() & 1) { pasang(1, 4, 0, kc, 16); pasang(2, 4, 1, kc, 16); } }
        if (!(rand() % 3)) { nB = 0; int m = rand() % 4; if (!m) mau_sambung(rand() & 1, rand() % 5); else for (int q = rand() % 6; q && nB < 900; q--) { u8 x[64]; for (u32 z = 0; z < 64; z++) x[z] = (u8)rand(); u32 o = 0; if (rand() & 1) o = TB(tlv[rand() % 26]); T(tlv[rand() % 26], x, (u32)rand() % 64); if (o) TT(o); } for (int q = rand() % 4; q && nB; q--) B[(u32)rand() % nB] = (u8)rand(); if (nB && !(rand() % 3)) nB = (u32)rand() % nB; perintah(jenis[rand() % 14], NULL); }
        else { u8 b[2300]; u32 n = (u32)rand() % (rand() % 5 ? 120 : 2300); for (u32 z = 0; z < n; z++) b[z] = (u8)rand(); b[0] = fc[rand() % 12]; if (b[0] >= 0x88 && rand() & 1) b[1] = 0x42; if (n >= 24) { memcpy(b + 10, w.ap.id, 6); memcpy(b + 4, kita, 6); memcpy(b + 16, w.ap.id, 6); if (rand() & 1 && n >= 24 + sizeof suar && !(b[0] & 0x0C)) { memcpy(b + 24, suar, sizeof suar); b[24 + (u32)rand() % sizeof suar] = (u8)rand(); } } bingkai(b, n, rand() & 1, rand() & 3); }
        if (nK > 50) nK = 0; if (nL > 100) nL = 0; if (nN > 50) nN = 0; if (rand() & 1) w.cari = 0; jam += (u32)rand() % 50000; wdi_kerja(&d); u8 *t = malloc(200); for (u32 z = 0; z < 200; z++) t[z] = (u8)rand(); t[0] = rand() & 1 ? 8 : (u8)rand(); jalur_kirim(&w, &d.j, t, (u32)rand() % 200, rand() % 3); free(t); }
    printf("300.000 perintah dan bingkai acak: aman\n"); printf(salah ? "%d SALAH\n" : "SEMUA LULUS\n", salah); return salah != 0;
}
