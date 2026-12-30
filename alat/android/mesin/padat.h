/* Berkas padat ("compact", WOF XPRESS 8K), format yang sama dengan DISM /Compact: Windows membacanya langsung, dan yang dibaca dari kartu SD jadi hampir separuhnya.
   Potongan 8 KiB dimampatkan di semua inti, dan beberapa berkas boleh masih diproses sementara utas utama sudah mengurai berkas berikutnya. Hasilnya selalu diserahkan berurutan, dari utas utama. */
#ifndef PADAT_H
#define PADAT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define PADAT_POTONG 8192u
#define PADAT_ALGORITMA 2u                 /* FILE_PROVIDER_COMPRESSION_XPRESS8K */
#define PADAT_TUJUAN 512                   /* berkas berisi sama yang ditulis sekaligus */
struct padat_hasil
{
    void *d;
    int (*jadi)(void *d, const uint64_t *id, unsigned n, uint64_t ukuran, bool padat, const void *isi, size_t panjang);      /* satu berkas utuh; padat = false: tidak menghemat, isi = aslinya */
    int (*alir)(void *d, const uint64_t *id, unsigned n, uint64_t ukuran, bool padat, uint64_t letak, const void *isi, size_t panjang);      /* berkas besar, sepotong demi sepotong; panjang 0 = selesai */
};
int padat_siap(const struct padat_hasil *h);                          /* 0 = bisa dipakai */
void padat_selesai(void);
int padat_mulai(uint64_t ukuran, const uint64_t *id, unsigned n);     /* id = nomor berkas di volume, diteruskan apa adanya */
int padat_isi(const void *isi, size_t n);
int padat_tutup(void);
int padat_habis(void);                                                /* menunggu dan menyerahkan semua yang masih diproses */
#endif
