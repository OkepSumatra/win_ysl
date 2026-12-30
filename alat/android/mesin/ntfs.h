/* Berkas di dalam volume Windows, lewat libntfs-3g. Jalur memakai '/', huruf besar-kecil dianggap sama seperti di Windows. */
#ifndef NTFS_H
#define NTFS_H
#include "umum.h"
struct volume;
struct volume *nt_buka(bool tulis);                                          /* volume di kartu_wilayah(); NULL kalau tidak bisa, errno EOPNOTSUPP = belum ditutup bersih */
int nt_tutup(struct volume *v);
bool nt_ada(struct volume *v, const char *jalur);
u8 *nt_baca(struct volume *v, const char *jalur, u32 *n);                    /* dibebaskan pemanggil; satu byte nol di belakangnya */
int nt_tulis(struct volume *v, const char *jalur, const void *isi, u32 n);   /* mengganti isi, atau membuat berkas (dan foldernya) */
int nt_hapus(struct volume *v, const char *jalur);
int nt_sembunyi(struct volume *v, const char *jalur);                        /* sifat Hidden */
int nt_akar(struct volume *v);                                               /* folder akar: Hidden + System, seperti buatan Windows. wimlib menimpanya dengan sifat dari image, lalu chkdsk mengeluh */
s64 nt_rapikan(struct volume *v);                                            /* volume yang baru dibuka: klaster yang tercatat terpakai tetapi tidak dimiliki berkas mana pun dilepas. Hasil = banyaknya, -1 = ada yang tidak beres */
int nt_salin(struct volume *v, const char *asal, const char *tujuan);        /* satu folder Android ke volume; hasil = banyaknya berkas */
int nt_daftar(struct volume *v, const char *jalur, int (*tiap)(void *d, const char *nama, bool folder), void *d);
#endif
