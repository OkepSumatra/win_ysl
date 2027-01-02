/* sdintip.sys: melihat keadaan jalur kartu SD di Windows, dan kalau nilai Kali2 (9, 10, 12 = pembagi 4,5 / 5 / 6) ada di kunci layanannya, mengubah clock dasarnya. Dijalankan sekali dengan "sc start sdintip": menulis C:\Windows\Temp\sdintip.log lalu melepas diri sendiri (sc melapor gagal, itu memang begitu).
   SPDX-License-Identifier: GPL-2.0-only */
#define YSL_WINDOWS
#include "../a506.h"
#include "../../inti/hal_win.h"
UNICODE_STRING hal_berkas_catatan = RTL_CONSTANT_STRING(L"\\SystemRoot\\Temp\\sdintip.log");
DRIVER_INITIALIZE DriverEntry;
static void daya(const char *n, u32 blok) {      /* pengatur tegangan PM8953 (slave 1): status, kisaran, nilai, mode, nyala */
    int s = spmi_siap(1, blok); h_log("%s blok %02x:", n, blok); static const u8 R[] = {0x08, 0x09, 0x0A, 0x40, 0x41, 0x44, 0x45, 0x46, 0x48, 0x4C}; for (u32 i = 0; i < sizeof R; i++) h_log(" %02x=%02x", R[i], (u32)spmi_baca(s, R[i]) & 0xFF); h_log("\n");
}
static u32 nilai(PUNICODE_STRING jalur, PCWSTR n) {      /* nilai DWORD di kunci layanan ini; 0 = tidak ada */
    OBJECT_ATTRIBUTES o; HANDLE h; UNICODE_STRING u; struct { KEY_VALUE_PARTIAL_INFORMATION i; u8 s[8]; } b; ULONG z; u32 v = 0; InitializeObjectAttributes(&o, jalur, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL); RtlInitUnicodeString(&u, n);
    if (!NT_SUCCESS(ZwOpenKey(&h, KEY_READ, &o))) return 0; if (NT_SUCCESS(ZwQueryValueKey(h, &u, KeyValuePartialInformation, &b, sizeof b, &z)) && b.i.Type == REG_DWORD) v = *(u32 *)b.i.Data; ZwClose(h); return v;
}
/* Clock dasar pengendali kartu SD = GPLL0 (800 MHz) / pembagi; sdbus.sys membaginya empat lagi untuk mode 50 MHz. Bawaan UEFI 4,5 -> 44,4 MHz. Hanya nilai yang lebih pelan yang diterima. */
static void clock_sd(u8 *gcc, u32 kali2) { if (kali2 != 9 && kali2 != 10 && kali2 != 12) return; wr(gcc + 0x08, 0x100 | (kali2 - 1)); wr(gcc + 0x04, rd(gcc + 0x04) | 1); for (int i = 0; i < 500 && rd(gcc + 0x04) & 1; i++) h_tunda(1); h_log("clock dasar SD diubah ke 800/%d,%d MHz, perintah %08x\n", kali2 / 2, kali2 % 2 * 5, rd(gcc + 0x04)); }
NTSTATUS DriverEntry(PDRIVER_OBJECT d, PUNICODE_STRING r) {
    (void)d; u8 *hc = h_peta(0x07864000, 0x1000), *gcc = h_peta(0x01843000, 0x1000), *gpll = h_peta(0x01821000, 0x1000), *kaki = h_peta(0x01109000, 0x1000); if (!hc || !gcc || !gpll || !kaki) return STATUS_NO_MEMORY;
    clock_sd(gcc, nilai(r, L"Kali2"));
    h_log("waktu %d ms\n", (u32)(h_waktu() / 1000));
    h_log("SDHCI:"); for (u32 o = 0; o < 0x60; o += 4) if (o != 0x20) h_log(" %02x=%08x", o, rd(hc + 0x900 + o)); h_log("\n");
    h_log("vendor:"); for (u32 o = 0x100; o < 0x130; o += 4) h_log(" %03x=%08x", o, rd(hc + 0x900 + o)); h_log(" 1b0=%08x\n", rd(hc + 0x900 + 0x1b0));
    h_log("inti: versi %08x mode %08x pwrctl %08x %08x %08x\n", rd(hc + 0x50), rd(hc + 0x78), rd(hc + 0xDC), rd(hc + 0xE0), rd(hc + 0xE8));
    h_log("GCC SDCC2:"); for (u32 o = 0; o <= 0x1C; o += 4) h_log(" %02x=%08x", o, rd(gcc + o)); h_log("\n"); h_log("GPLL0:"); for (u32 o = 0; o < 0x28; o += 4) h_log(" %02x=%08x", o, rd(gpll + o)); h_log("\n");
    h_log("kaki SDC2 %08x SDC1 %08x\n", rd(kaki), rd(kaki + 0x1000 - 0x1000));
    daya("L11 kartu", 0x4A); daya("L12 jalur", 0x4B); daya("S2 CX", 0x17); daya("S7 MX", 0x26); daya("L8", 0x47); daya("L2", 0x41); daya("L5", 0x44);
    catatan_simpan(); return STATUS_UNSUCCESSFUL;
}
