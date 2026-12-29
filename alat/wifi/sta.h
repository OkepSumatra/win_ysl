/* Menyambung sebagai stasiun ke satu router: autentikasi terbuka, asosiasi, menjaga sambungan, memutus. Dipakai uji tanpa OS dan driver Windows.
   Jabat tangan kunci WPA2 dikerjakan yang di atasnya (Windows) lewat bingkai data EAPOL; kuncinya dipasang dengan wifi_kunci(). */
#ifndef YSL_STA_H
#define YSL_STA_H
#include "wifi.h"
enum { ST_DIAM, ST_KENALAN, ST_DAFTAR, ST_TERSAMBUNG };
enum { SK_BERHASIL = 1, SK_GAGAL, SK_PUTUS };               /* kabar: SK_GAGAL kode = status router, 0 = tidak menjawab, negatif = firmware menolak; SK_PUTUS kode = alasan router, 0 = hilang */
struct sta {
    struct wifi *w; void (*kabar)(void *k, int jenis, int kode); void *k;
    u8 keadaan, coba, berita, gagal_di; u16 k_kenalan, k_daftar, k_putus, jenis_putus; u64 batas, dengar, kirim_akhir, tanya_akhir; s32 dbm;
    u8 ie[256]; u32 nie;                                    /* elemen tambahan untuk permintaan asosiasi (RSN, dari Windows) */
    u8 minta[600], jawab[1600], suar[1900]; u32 nminta, njawab, nsuar;      /* badan bingkai terakhir, tanpa kepala 24 byte */
    struct { u8 kode, sifat[2], waktu[2]; } ba[4]; u32 nba;
};
const u8 *sta_elemen(const u8 *e, u32 n, u8 id, const void *awal, u32 nawal);       /* elemen 802.11 pertama yang cocok, atau NULL */
int  sta_baca_suar(struct wifi_ap *a, const u8 *id, const u8 *badan, u32 n, u32 kanal);     /* badan suar atau jawaban cari -> keterangan router */
u32  sta_buat_rsn(u8 *t, const u8 *rsn, const u8 *akm, const u8 *pasangan);         /* 22 byte untuk permintaan asosiasi; 0 = router tidak mendukung pilihan itu */
void sta_mulai(struct sta *s, const struct wifi_ap *a, const u8 *ie, u32 nie);
void sta_bingkai(struct sta *s, const struct bingkai *b);                          /* panggil untuk tiap bingkai yang diterima */
void sta_kerja(struct sta *s);                                                     /* panggil tiap beberapa milidetik */
void sta_putus(struct sta *s, u16 alasan);                                         /* pamit dari router lalu diam; tanpa kabar */
#endif
