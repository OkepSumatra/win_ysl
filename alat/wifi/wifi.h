/* Inti Wi-Fi: prosesor WCNSS (Pronto v3) dan chip radionya, tanpa bergantung sistem. Dipakai program uji tanpa OS dan driver Windows.
   Pesan firmware mengikuti driver Linux wcn36xx (hal_wcn36xx.h, lisensi ISC), urutan menyalakan mengikuti kernel pabrik (wcnss_vreg.c). */
#ifndef YSL_WIFI_H
#define YSL_WIFI_H
#include "../inti/inti.h"

struct bingkai { u8 *isi; u32 panjang; s32 dbm; u32 kanal; u32 laju; u8 hasil_cari, sta, a_msdu, akhir; };   /* satu bingkai 802.11 yang diterima; laju = nomor di tabel wcn36xx */
#define N_TERIMA_DATA 256
#define N_TERIMA_ATUR 32
#define N_KIRIM_DATA  64                      /* bingkai */
#define N_KIRIM_ATUR  8
struct cincin { volatile u32 *d; u32 fisik, n, i, belakang; u8 *buf[N_TERIMA_DATA]; u32 fbuf[N_TERIMA_DATA]; };
struct wifi_ap {                              /* router yang dituju; diisi dari suarnya, sisanya oleh wifi_* */
    u8 id[6], kanal, dtim, nama[32], nnama, laju[24], nlaju, ht, ht_ampdu, ht_mcs[10], ht_op, wmm, sandi, sandi_grup;   /* sandi: 0 tidak ada, 1/2 WEP, 3 TKIP, 4 CCMP; ht_op = byte ketiga HT operation */
    u16 jeda_suar, sifat, ht_sifat, aid;
    u8 bss, sta, dpu, ttd, terkunci;          /* nomor dari firmware; terkunci = kunci data sudah dipasang */
};
struct wifi {
    struct wifi_ap ap; struct smd atur, hal; u32 chip; u8 mac[6], cari, sta_diri, dpu_diri, ttd_diri, siap; u32 kemampuan[4]; u32 versi;
    u8 *dxe, *ccu; struct cincin td, ta, kd, ka;      /* terima data/atur, kirim data/atur */
    u32 pesan[1200];                                  /* satu pesan firmware */
    void (*terima)(void *k, const struct bingkai *b); void (*kabar)(void *k, u32 jenis, const u8 *isi, u32 n); void *k;
    u32 n_terima, n_rusak, n_kirim, n_penuh, n_kabar, bisu;      /* bisu = berapa pesan berturut-turut tidak dijawab firmware */
};
void *h_ram_dma(u32 ukuran, u64 *fisik);              /* disediakan tiap sistem: RAM berurutan di bawah 4 GB yang tidak disimpan di cache */
#ifdef YSL_WINDOWS
u64  h_gembok(void); void h_buka_gembok(u64 tadi);    /* mengirim bisa dipanggil dari beberapa prosesor sekaligus */
#else
static inline u64 h_gembok(void) { return 0; } static inline void h_buka_gembok(u64 tadi) { (void)tadi; }
#endif

/* Berlaku untuk setiap bingkai data, diperiksa di dalam gembok: hanya ke router yang sedang tersambung, dan yang harus disandikan hanya kalau kuncinya terpasang.
   Pengirimnya utas lain, jadi tanpa ini data bisa lolos polos atau lewat stasiun yang sudah dihapus dari firmware, tepat saat sambungan diputus. */
static inline int wifi_boleh(const struct wifi *w, const u8 *kepala, int bersandi) { return w->siap && ((kepala[0] & 0x0C) != 8 || (w->ap.aid && !memcmp(kepala + 4, w->ap.id, 6) && (!(bersandi & 1) || w->ap.terkunci))); }
static inline void wifi_tutup(struct wifi *w) { u64 g = h_gembok(); w->ap.aid = 0; w->ap.terkunci = 0; h_buka_gembok(g); }      /* mulai sekarang tidak ada data yang berangkat */

int  wifi_nyalakan(struct wifi *w, const struct fw_kepala *fw, u64 fisik_meta, const u8 *nv, u32 nnv);     /* sampai radio siap mencari; 0 = berhasil */
void wifi_matikan(struct wifi *w);
void wifi_alasan(void);                               /* catat pesan terakhir firmware bila ia jatuh */
int  wifi_kerja(struct wifi *w);                      /* ambil semua bingkai dan kabar yang menunggu; jumlahnya */
int  wifi_cari(struct wifi *w, const u8 *kanal, u32 n, const u8 *nama, u32 nnama);
int  wifi_tanya(struct wifi *w, u32 n, u32 ms);       /* kirim w->pesan, jawabannya di w->pesan; panjangnya, atau negatif */
int  wifi_gabung(struct wifi *w);                     /* pindah ke kanal w->ap dan siap bertukar bingkai dengannya (sebelum autentikasi) */
int  wifi_resmi(struct wifi *w);                      /* sesudah asosiasi diterima router (w->ap.aid terisi) */
void wifi_lepas(struct wifi *w);
int  wifi_kunci(struct wifi *w, int pasangan, u8 sandi, u8 nomor, const u8 *kunci, u32 n);      /* n = 0: hapus */
int  wifi_kirim(struct wifi *w, const void *kepala, u32 nk, const void *isi, u32 n, int bersandi, u32 tid);     /* satu bingkai 802.11; -1 = penuh. bersandi: bit 0 = disandikan, bit 1 = minta kabar sampai atau tidak (kabar 130, satu demi satu) */
u32  wifi_ruang(struct wifi *w);                      /* berapa bingkai data lagi yang muat */
void wifi_interupsi(struct wifi *w, int nyala);       /* bungkam atau buka interupsi bingkai masuk; bingkainya sendiri tetap ditampung perangkat keras */
#endif
