/* Penerjemah antara perintah Wi-Fi Windows (WDI 2.0.2, lewat WiFiCx) dan inti Wi-Fi. Tidak bergantung pada Windows: semua fungsi dipanggil dari satu utas, dan diuji di PC (uji_wdi.c). */
#ifndef YSL_WDI_H
#define YSL_WDI_H
#include "sta.h"
#include "jalur.h"
#define WDI_VERSI 0x00020002u                 /* yang dipakai WifiCx.sys Windows 11 build 22000 */
#define WDI_KEPALA 16
enum { W_TIDAK_DIDUKUNG = (int)0xC00000BB, W_SALAH = (int)0xC000000D, W_KURANG_BESAR = (int)0xC0000023, W_SIBUK = (int)0x80000011, W_GAGAL = (int)0xC0000001, W_BATAL = (int)0xC001000C };
struct wdi_kepala { u16 port, cadangan; u32 status, transaksi, ihv; };
struct wdi_bss { u8 id[6], jawaban, kanal; s32 dbm; u32 n; u8 badan[1400]; };
struct wdi_calon { struct wifi_ap ap; u32 nie, nsuar; u8 ie[256], suar[1400]; };
struct wdi {
    struct wifi *w; struct sta s; struct jalur j; void *k;
    void (*lapor)(void *k, u16 pesan, const struct wdi_kepala *h, const u8 *isi, u32 n);      /* kabar untuk Windows, tanpa kepala */
    u8 radio, putus; u16 port; int k_putus; u32 mutu; u64 t_mutu;
    struct { struct wdi_kepala h; u8 ada, batal, ke, n; u8 nama[4][33]; u64 batas; } cari;
    struct { struct wdi_kepala h; u16 selesai; u8 ada, batal, n, ke, hasil; int kode; u32 auth, pasangan, siaran; struct wdi_calon c[4]; } sambung;
    struct { struct wdi_kepala h; u16 pesan; u32 nilai; } tugas[6]; u32 n_tugas;
    struct wdi_bss bss[40]; u32 n_bss;
    struct { u32 n; u8 isi[600]; } tahan;                                        /* EAPOL yang datang sebelum Windows tahu kita tersambung */
    u32 n_isi; u8 isi[8192];
};
void wdi_mulai(struct wdi *d, struct wifi *w);                                   /* sesudah lapor, k, j.naik dan j.k diisi */
int  wdi_perintah(struct wdi *d, u16 pesan, const struct wdi_kepala *h, u8 *isi, u32 n, u32 maks, u32 *jawab);      /* isi = sesudah kepala, jawabannya ditulis di sana juga; hasil = NTSTATUS. Kabar selesainya tugas menyusul dari wdi_kerja */
void wdi_bingkai(struct wdi *d, const struct bingkai *b);
void wdi_kerja(struct wdi *d);                                                   /* tiap beberapa milidetik */
#endif
