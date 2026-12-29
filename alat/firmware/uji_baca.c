/* Jembatan untuk uji_baca.py: membaca blok dari berkas, dengan catatan jumlah bacaan dan kegagalan buatan. Dibangun sebagai DLL PC. */
#include "baca_fw.h"
#include <stdio.h>
#include <string.h>
static FILE *berkas; static u64 mulai, blok_n; static long kali, gagal_di = -1; static _Alignas(4096) u8 bantu[FW_BANTU + 64];
static int baca(void *k, u64 b, u32 n, void *t) {
    (void)k; if ((u8 *)t != bantu && ((u8 *)t < bantu || (u8 *)t + 512ull * n > bantu + FW_BANTU)) return -100; if ((u8 *)t + 512ull * n > bantu + FW_BANTU || b + n > blok_n || !n) return -101;
    if (kali++ == gagal_di) return -1; _fseeki64(berkas, (long long)((mulai + b) * 512), SEEK_SET); return fread(t, 512, n, berkas) == n ? 0 : -2;
}
static struct fw_disk d = {baca, 0, 0, bantu};
__declspec(dllexport) int buka(const char *f, u64 awal, u64 n, long gagal) { if (berkas) fclose(berkas); berkas = fopen(f, "rb"); mulai = awal; d.jumlah = blok_n = n; kali = 0; gagal_di = gagal; memset(bantu + FW_BANTU, 0xA5, 64); return berkas ? 0 : -1; }
__declspec(dllexport) long bacaan(void) { return kali; }
__declspec(dllexport) int utuh(void) { for (int i = 0; i < 64; i++) if (bantu[FW_BANTU + i] != 0xA5) return 0; return 1; }
__declspec(dllexport) int ext4(const char *j, u8 *t, u32 m) { struct fw_bagian b = {&d, 0, d.jumlah}; return fw_ext4(&b, j, t, m); }
__declspec(dllexport) int fat(const char *j, u8 *t, u32 m) { struct fw_bagian b = {&d, 0, d.jumlah}; return fw_fat(&b, j, t, m); }
__declspec(dllexport) int titip(u8 *t, u32 m) { return fw_titipkan(&d, t, m); }
