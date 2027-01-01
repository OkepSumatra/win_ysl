/* Kesepakatan antara driver kernel yslgpu.sys dan driver aplikasi (Direct3D dan OpenGL, dari Mesa). SPDX-License-Identifier: MIT */
#ifndef YSL_BERSAMA_H
#define YSL_BERSAMA_H
#include <stdint.h>
#define YSL_TANDA 0x47445359u                  /* "YSDG" */
#define YSL_VERSI 2u
struct ysl_adapter { uint32_t tanda, versi, palsu /* 1 = Direct3D digambar CPU, 2 = perintah GPU dilewati */, gmem, mhz, gpu /* GPU-nya menyala */; uint64_t chip; uint32_t pasang /* driver WDDM 2.0: memori harus dipasang (MakeResident) sebelum dipakai GPU */, sisa; };      /* DXGKQAITYPE_UMDRIVERPRIVATE */
enum { YA_BACA_GPU = 1, YA_LAYAR = 2, YA_CPU = 4, YA_BERSAMA = 8, YA_PROGRAM = 16 };      /* GPU hanya membaca; bisa ditampilkan (RAM berurutan); CPU boleh memetakan; dibagi antar proses; halamannya milik program (pSystemMem) */
struct ysl_alokasi {                           /* data pribadi tiap memori. gva diisi kernel dan tetap sampai memorinya dibuang */
   uint32_t tanda, sifat; uint64_t ukuran; uint32_t gva, lebar, tinggi, pitch, format /* D3DDDIFORMAT */, segar;
};
struct ysl_render { uint32_t tanda, n; struct { uint32_t gva, kata; } ib[1]; };      /* isi command buffer untuk pfnRenderCb */
#define YSL_IB_MAKS 200u
#define YSL_TANDA_SALIN 0x4E4C4153u            /* hanya mode palsu: ysl_render tanpa ib, isi memori 0 di daftar disalin kernel ke memori 1 (memori milik program lain tidak boleh dikunci CPU) */
enum { YE_CATATAN = 1, YE_KEADAAN = 2, YE_UJI = 3 };
struct ysl_escape { uint32_t tanda, perintah, panjang, hasil; };      /* sesudahnya: isi balasan */
struct ysl_keadaan { uint32_t versi, palsu, mhz, kirim, selesai, sela, vsync, galat, reset, balik, pagar_kirim, pagar_sampai, antre, peta, buang, salin; };
#endif
