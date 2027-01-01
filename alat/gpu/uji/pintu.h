/* Perintah untuk driver uji ujigpu.sys, dipakai driver, program uji, dan Mesa (gpu/mesa). SPDX-License-Identifier: MIT */
#ifndef YSL_PINTU_H
#define YSL_PINTU_H
#include <stdint.h>
#define Y_KODE(n)   (0x8000u << 16 | 3u << 14 | (0x800u + (n)) << 2)      /* CTL_CODE(0x8000, 0x800 + n, METHOD_BUFFERED, FILE_READ_ACCESS | FILE_WRITE_ACCESS) */
#define Y_UJI       Y_KODE(0)                  /* masuk: uint32_t pilihan; keluar: int32_t hasil. Catatannya di C:\Windows\Temp\ujigpu.log */
#define Y_INFO      Y_KODE(1)
#define Y_MINTA     Y_KODE(2)
#define Y_LEPAS     Y_KODE(3)
#define Y_KIRIM     Y_KODE(4)
#define Y_TUNGGU    Y_KODE(5)
#define Y_CLOCK     Y_KODE(6)                  /* masuk: uint32_t MHz */
struct y_info   { uint32_t versi, chip, mhz, gmem, pagar_kirim, pagar_sampai, galat, gva_awal; uint64_t waktu; };
enum { Y_BACA_GPU = 1, Y_CACHE = 2 };          /* sifat: GPU hanya membaca; CPU memakai cache (untuk dibaca balik, pemanggil membersihkan sendiri) */
struct y_minta  { uint64_t ukuran; uint32_t sifat, gva; uint64_t va; uint32_t no, sisa; };
struct y_lepas  { uint32_t no; };
struct y_kirim  { uint32_t n, pagar; struct { uint32_t gva, kata; } ib[62]; };
struct y_tunggu { uint32_t pagar, us; int32_t hasil; uint32_t sampai; };
#endif
