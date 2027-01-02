/* ponintip.sys: membaca catatan chip daya (PM8953 dan PMI8940) tentang sebab HP menyala dan mati. Hanya membaca. Dijalankan sekali dengan "sc start ponintip": menulis C:\Windows\Temp\ponintip.log lalu melepas diri sendiri (sc melapor gagal, itu memang begitu).
   SPDX-License-Identifier: GPL-2.0-only */
#define YSL_WINDOWS
#include "../a506.h"
#include "../../inti/hal_win.h"
UNICODE_STRING hal_berkas_catatan = RTL_CONSTANT_STRING(L"\\SystemRoot\\Temp\\ponintip.log");
DRIVER_INITIALIZE DriverEntry;
static void sebab(const char *n, u32 v, const char *const *nama) { h_log("  %s %02x:", n, v); for (u32 i = 0; i < 8; i++) if (v >> i & 1) h_log(" %s", nama[i]); h_log("\n"); }
NTSTATUS DriverEntry(PDRIVER_OBJECT d, PUNICODE_STRING r) {
    (void)d; (void)r; static const char *const nyala[8] = {"reset-keras", "daya-hilang-sesaat", "jam", "pengecas-DC", "pengecas-USB", "PON1", "CBLPWR", "tombol-power"}, *const mati[8] = {"SOFT", "PS_HOLD", "PMIC_WD", "GP1", "GP2", "KPDPWR+RESIN", "RESIN", "KPDPWR"}, *const mati2[8] = {"-", "-", "-", "pengecas", "TFT", "UVLO", "OTST3", "STAGE3"};
    for (u32 sid = 0; sid < 3; sid += 2) {
        int s = spmi_siap(sid, 8); h_log("PMIC %d blok PON (saluran %d):", sid, s); if (s < 0) { h_log(" tidak ada\n"); continue; }
        u32 b[256]; for (u32 i = 0; i < 0xC8; i++) b[i] = (i >= 0x04 && i < 0x20) || (i >= 0x40 && i < 0x60) || i >= 0x88 ? (u32)spmi_baca(s, i) & 0xFF : 0; for (u32 i = 4; i < 0xC8; i++) if (b[i]) h_log(" %02x=%02x", i, b[i]); h_log("\n");
        sebab("menyala", b[8], nyala); sebab("reset hangat", b[10], mati); sebab("mati", b[12], mati); sebab("mati (2)", b[13], mati2); sebab("reset lunak", b[14], mati);
    }
    catatan_simpan(); return STATUS_UNSUCCESSFUL;
}
