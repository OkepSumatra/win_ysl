/* Mesin Windows Redmi S2 untuk Android: dipakai bersama semua berkas di folder ini. Mesin berjalan sebagai root, dipanggil aplikasinya lewat su. */
#ifndef UMUM_H
#define UMUM_H
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int64_t s64;
#define NOL 0xFFFFFFFFu
static inline u16 b16(const void *p) { u16 v; memcpy(&v, p, 2); return v; }
static inline u32 b32(const void *p) { u32 v; memcpy(&v, p, 4); return v; }
static inline u64 b64(const void *p) { u64 v; memcpy(&v, p, 8); return v; }
static inline void t16(void *p, u16 v) { memcpy(p, &v, 2); }
static inline void t32(void *p, u32 v) { memcpy(p, &v, 4); }
static inline void t64(void *p, u64 v) { memcpy(p, &v, 8); }

/* sarang.c: berkas registry (regf). Semua letak dihitung dari awal data sesudah kepala 4096 byte. */
struct sarang { u8 *b; size_t kap; u32 bebas, ujung; u16 minor; u64 waktu; };
int sarang_buka(struct sarang *s, const void *isi, size_t n, u64 waktu);                                         /* 0 baik, -1 rusak, -2 belum ditutup bersih, -3 memori habis */
int sarang_baru(struct sarang *s, const char *nama, const void *sd, u32 nsd, u64 waktu);                          /* sarang kosong versi 1.3, gaya BCD */
u32 sarang_kunci(struct sarang *s, u32 mulai, const char *jalur, bool buat);                                      /* jalur dipisah '\\'; mulai = NOL berarti akar. NOL = tidak ada atau gagal */
int sarang_nilai(struct sarang *s, u32 kunci, const char *nama, u32 tipe, const void *isi, u32 n);
int sarang_baca(struct sarang *s, u32 kunci, const char *nama, u32 *tipe, void *isi, u32 maks);                   /* panjangnya, atau -1 */
size_t sarang_tutup(struct sarang *s);                                                                            /* panjang berkas; s->b siap ditulis */
int sarang_setel(struct sarang *s, const char *setelan, const char *nama);                                        /* baris "NAMA|kunci|nilai|dword atau sz|isi"; hasil = banyaknya, atau negatif */

/* bcd.c: menu boot Windows. Hasilnya harus dibebaskan pemanggil. */
size_t bcd_buat(u8 **keluar, const u8 disk[16], const u8 efi[16], const u8 windows[16], const u8 acak[32], u64 waktu);

/* gpt.c */
struct partisi { u8 jenis[16], id[16]; u64 awal, akhir; const char *nama; };                                      /* sektor, akhir ikut terpakai */
u32 crc32_(u32 lalu, const void *p, size_t n);
void gpt_buat(u8 kepala[17408], u8 ekor[16896], u64 sektor, const u8 disk[16], const struct partisi *p, int n);

/* fat.c: seluruh isi partisi EFI sekaligus. Hasilnya bagian awal partisi yang terpakai. */
struct berkas { const char *jalur; const u8 *isi; u32 n; };
size_t fat_buat(u8 **keluar, u32 sektor, u32 di_depan, const struct berkas *b, int n, const char *label, u32 seri, u16 tanggal, u16 jam);
#endif
