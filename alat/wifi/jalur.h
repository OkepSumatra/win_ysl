/* Bingkai data antara Windows dan radio: Windows memakai kepala 802.11 polos 24 byte + LLC/SNAP, tanpa QoS dan tanpa sandi (disandikan perangkat keras). */
#ifndef YSL_JALUR_H
#define YSL_JALUR_H
#include "wifi.h"
struct jalur {
    void (*naik)(void *k, const u8 *kepala, const u8 *isi, u32 n); void *k;      /* satu paket utuh untuk Windows */
    u8 aman, grup, rakit_ada, buka;                                              /* aman = jaringannya bersandi; grup = kunci siaran sudah dipasang; buka = Windows boleh mengirim */
    u16 urut[17]; u32 nrakit; u8 kepala[24], rakit[4400];
    u32 n_naik, n_dobel, n_polos, n_pecahan, n_rusak, n_siaran, n_siaran_naik;      /* siaran = ditujukan ke semua perangkat, dari router kita */
};
void jalur_ulang(struct jalur *j, int aman);                                     /* sebelum menyambung dan sesudah putus: semua kiriman Windows ditolak */
void jalur_buka(struct jalur *j);                                                /* sesudah tersambung */
void jalur_terima(struct jalur *j, struct wifi *w, const struct bingkai *b);
int  jalur_kirim(struct wifi *w, const struct jalur *j, const u8 *p, u32 n, int bebas);      /* p = paket Windows, bebas = WDI_EXEMPTION_ACTION_TYPE; 0 terkirim, -1 penuh (coba lagi), -2 dibuang */
int  jalur_eapol(const u8 *isi, u32 n);                                          /* isi = mulai dari LLC */
#endif
