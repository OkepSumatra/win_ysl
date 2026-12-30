/* Kartu SD (atau berkas tiruannya untuk uji). Setiap blok 4 KiB yang ditulis dicatat sidiknya, supaya di akhir kartunya bisa dibaca ulang dan dibandingkan. */
#ifndef PERANGKAT_H
#define PERANGKAT_H
#include "umum.h"
struct kartu { int fd; bool maya; u64 ukuran; char jalur[256]; u64 ditulis; };      /* maya = berkas biasa */
extern struct kartu K;
extern volatile bool batal;
int kartu_buka(const char *jalur, bool tulis);                                      /* 0, atau errno negatif. Blok yang sedang dipakai (terpasang) ditolak dengan -EBUSY */
int kartu_baca(u64 o, void *p, size_t n);
int kartu_tulis(u64 o, const void *p, size_t n);
int kartu_siram(void);                                                              /* menulis yang masih ditahan, lalu menunggu semuanya sampai di kartu */
void kartu_tahan(bool semua);                                                       /* true: semua tulisan ditahan dulu (tahap membuat berkas dan folder) */
void kartu_wilayah(u64 awal, u64 n);                                                /* bagian yang dilihat libntfs-3g sebagai satu volume */
s64 kartu_periksa(void (*maju)(u64 sudah, u64 total), u64 *beda);                   /* baca ulang langsung dari kartu: 0 sama, >0 banyaknya blok yang salah, <0 gagal membaca */
void kartu_tutup(void);
#endif
