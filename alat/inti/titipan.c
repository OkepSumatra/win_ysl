/* Firmware titipan UEFI untuk driver Windows. UEFI (alat/firmware) membacanya dari partisi HP ini sendiri setiap kali menyala dan menaruhnya di RAM yang disisihkan dari Windows,
   jadi paket driver tidak perlu memuat berkas pabrikan. Diuji di PC oleh uji_titipan.sh. */
#define YSL_WINDOWS
#include "inti.h"
#include "hal_win.h"
#include "../firmware/baca_fw.h"

static int milik_windows(void) {      /* UEFI lama tidak menyisihkan wilayah ini, jadi isinya RAM Windows biasa dan tidak boleh dipetakan */
    PHYSICAL_MEMORY_RANGE *r = MmGetPhysicalMemoryRanges(); int ya = 0; if (!r) return 1;
    for (int i = 0; r[i].NumberOfBytes.QuadPart; i++) { u64 a = (u64)r[i].BaseAddress.QuadPart, z = a + (u64)r[i].NumberOfBytes.QuadPart; if (a < (u64)FW_RAM + FW_RAM_N && z > FW_RAM) ya = 1; }
    ExFreePool(r); return ya;
}
static int salin(void *t, u32 letak, u32 n) {
    PHYSICAL_ADDRESS a; a.QuadPart = (LONGLONG)FW_RAM + letak; u32 p = (n + 4095) & ~4095u; const volatile u64 *v = MmMapIoSpaceEx(a, p, PAGE_READONLY | PAGE_WRITECOMBINE); if (!v) return 0;
    u64 *u = t; u32 i = 0; for (; i < n / 8; i++) u[i] = v[i];
    if (n & 7) { u64 s = v[i]; RtlCopyMemory(u + i, &s, n & 7); }
    MmUnmapIoSpace((void *)v, p); return 1;
}
void *hal_titipan(int mana, ULONG maks, ULONG *n, ULONG tag) {
    static const char *const nama[FW_BANYAK] = {"audio", "Wi-Fi", "kalibrasi Wi-Fi", "GPU pm4", "GPU pfp", "GPU zap.mdt", "GPU zap.b02"}; struct fw_titipan h; int perlu = mana < FW_GPU ? 15 : 17;
    if (milik_windows()) { h_log("firmware %s: UEFI ini belum menitipkannya (perlu v%d ke atas)\n", nama[mana], perlu); return NULL; }
    if (!salin(&h, 0, sizeof h) || h.tanda != FW_TITIP || h.versi != 1) { h_log("firmware %s: titipan UEFI kosong\n", nama[mana]); return NULL; }
    u32 letak = h.b[mana].letak, p = h.b[mana].panjang; if (h.b[mana].hasil) { h_log("firmware %s: UEFI tidak bisa membacanya dari HP (%d)\n", nama[mana], h.b[mana].hasil); return NULL; }
    if (!p && !letak) { h_log("firmware %s: UEFI ini belum menitipkannya (perlu v%d ke atas)\n", nama[mana], perlu); return NULL; }
    if (!p || p > maks || letak & 4095 || letak < 4096 || letak > FW_RAM_N || p > FW_RAM_N - letak) { h_log("firmware %s: titipan UEFI tidak masuk akal\n", nama[mana]); return NULL; }
    u8 *t = ExAllocatePool2(POOL_FLAG_PAGED, p, tag); if (!t) return NULL;
    if (!salin(t, letak, p) || fw_jumlah(t, p) != h.b[mana].jumlah) { h_log("firmware %s: titipan UEFI berubah di RAM\n", nama[mana]); ExFreePoolWithTag(t, tag); return NULL; }
    h_log("firmware %s: %d byte dari titipan UEFI\n", nama[mana], p); *n = p; return t;
}
u32 hal_titipan_total(void) { struct fw_titipan h; return milik_windows() || !salin(&h, 0, sizeof h) || h.tanda != FW_TITIP || h.versi != 1 ? 0 : h.total; }      /* ujung titipan, dihitung dari FW_RAM; 0 = tidak ada */
