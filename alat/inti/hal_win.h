#ifndef YSL_HAL_WIN_H
#define YSL_HAL_WIN_H
void catatan_simpan(void);                    /* tulis catatan yang belum tertulis ke C:\Windows\Temp\<nama driver>.log */
int catatan_ruang(void);                      /* sisa tempat di memori, dalam byte */
int catatan_baru(void);                       /* ada catatan yang belum tertulis? */
void hal_bubar(void);                         /* lepas semua pemetaan register, saat driver dilepas */
void *hal_ram_bersama(ULONG ukuran, u64 *fisik);  /* RAM berurutan tanpa cache, untuk dibaca prosesor bantu */
void hal_nol(void *p, ULONG n);               /* p rata 8 byte; dibulatkan ke atas ke kelipatan 8 */
void hal_salin(void *t, const void *s, ULONG n);
void *hal_titipan(int mana, ULONG maks, ULONG *n, ULONG tag);      /* firmware yang dititipkan UEFI (firmware/baca_fw.h: FW_ADSP, FW_WCNSS, FW_WLAN, FW_GPU_*); NULL = tidak ada. Dilepas dengan ExFreePoolWithTag */
u32 hal_titipan_total(void);                  /* panjang seluruh titipan UEFI, 0 = tidak ada */
extern UNICODE_STRING hal_berkas_catatan;
#endif
