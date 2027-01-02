/* ujifw.sys: pembaca firmware UEFI (emmc.c, baca_fw.c) dicoba di HP sungguhan dari dalam Windows, tanpa memasang boot.img. Pembacanya tidak punya perintah tulis, dan Windows sendiri tidak memakai memori HP.
   Dijalankan sekali dengan "sc start ujifw": menulis C:\Windows\Temp\ujifw.log lalu melepas diri sendiri (sc melapor gagal, itu memang begitu). Dibangun oleh bangun_uji_hp.sh.
   SPDX-License-Identifier: GPL-2.0-only */
#define YSL_WINDOWS
#include "../inti/inti.h"
#include "../inti/hal_win.h"
UNICODE_STRING hal_berkas_catatan = RTL_CONSTANT_STRING(L"\\SystemRoot\\Temp\\ujifw.log");
static u8 *inti, *gcc, *suara; static u64 alamat(u32 a) { return (u64)((a >> 12 == 0x07824 ? inti : a >> 12 == 0x01842 ? gcc : suara) + (a & 0xFFF)); }
#define ALAMAT(a) alamat(a)
#include "emmc.c"
DRIVER_INITIALIZE DriverEntry;

static void daftar(struct fw_disk *d) {      /* nama partisi yang dipakai pembaca ini, dan sistem berkas vendor */
    static const char *const n[] = {"modem", "persist", "vendor", "system", "cust"}; struct fw_bagian b;
    for (int i = 0; i < 5; i++) { int g = fw_partisi(d, n[i], &b); if (g) { h_log("partisi %s: %d\n", n[i], g); continue; }
        h_log("partisi %s: blok %x, %d MiB, tanda", n[i], (u32)b.awal, (u32)(b.jumlah >> 11)); if (d->baca(d->k, b.awal + 2, 2, d->bantu)) { h_log(" tidak terbaca\n"); continue; } const u8 *s = d->bantu;
        h_log(" ext4 %02x%02x, fitur %08x %08x %08x, blok %d, inode %d; erofs/f2fs %08x\n", s[57], s[56], *(const u32 *)(s + 92), *(const u32 *)(s + 96), *(const u32 *)(s + 100), 1024 << (s[24] & 7), s[88] | s[89] << 8, *(const u32 *)s); }
}
static void simpan(const WCHAR *nama, const void *isi, u32 n) {      /* hanya untuk uji driver GPU sebelum boot.img baru dipasang: ke C:\Windows\System32\yslgpu */
    UNICODE_STRING u; OBJECT_ATTRIBUTES o; IO_STATUS_BLOCK s; HANDLE h; RtlInitUnicodeString(&u, nama); InitializeObjectAttributes(&o, &u, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    NTSTATUS r = ZwCreateFile(&h, GENERIC_WRITE | SYNCHRONIZE, &o, &s, NULL, FILE_ATTRIBUTE_NORMAL, 0, n ? FILE_OVERWRITE_IF : FILE_OPEN_IF, FILE_SYNCHRONOUS_IO_NONALERT | (n ? FILE_NON_DIRECTORY_FILE : FILE_DIRECTORY_FILE), NULL, 0); if (NT_SUCCESS(r)) { if (n) r = ZwWriteFile(h, NULL, NULL, NULL, &s, (void *)isi, n, NULL, NULL); ZwClose(h); } h_log("simpan: %x\n", r);
}
NTSTATUS DriverEntry(PDRIVER_OBJECT o, PUNICODE_STRING r) {
    (void)o; (void)r; inti = h_peta(0x07824000, 0x1000); gcc = h_peta(0x01842000, 0x1000); suara = h_peta(0x01845000, 0x1000); if (!inti || !gcc || !suara) return STATUS_NO_MEMORY;
    u8 *b = ExAllocatePool2(POOL_FLAG_NON_PAGED, FW_BANTU, 'wfjU'), *t = ExAllocatePool2(POOL_FLAG_PAGED, FW_RAM_N, 'wfjU'); struct fw_disk d = {emmc_baca, 0, 0, b}; u64 w = h_waktu();
    if (b && t && !((u64)b & 4095)) {
        int g = emmc_siap(&d.jumlah); h_log("memori HP: %d, %d MiB, siap dalam %d ms\n", g, (u32)(d.jumlah >> 11), (u32)((h_waktu() - w) / 1000));
        if (!g) {
            daftar(&d); w = h_waktu(); g = fw_titipkan(&d, t, FW_RAM_N); const struct fw_titipan *h = (const void *)t; h_log("titipan: %d, %d byte, %d ms\n", g, h->total, (u32)((h_waktu() - w) / 1000));
            for (int i = 0; i < FW_BANYAK; i++) h_log("  %s: hasil %d, letak %x, %d byte, jumlah %08x%08x\n", h->b[i].nama, h->b[i].hasil, h->b[i].letak, h->b[i].panjang, (u32)(h->b[i].jumlah >> 32), (u32)h->b[i].jumlah);
            emmc_tidur(); static const WCHAR *const ke[] = {L"\\SystemRoot\\System32\\yslgpu\\a530_pm4.fw", L"\\SystemRoot\\System32\\yslgpu\\a530_pfp.fw", L"\\SystemRoot\\System32\\yslgpu\\a506_zap.mdt", L"\\SystemRoot\\System32\\yslgpu\\a506_zap.b02"};
            simpan(L"\\SystemRoot\\System32\\yslgpu", NULL, 0); for (int i = 0; i < 4; i++) { const void *isi = t + h->b[FW_GPU + i].letak; const u32 *q = isi; if (!h->b[FW_GPU + i].hasil) { h_log("  kata pertama: %08x %08x %08x %08x\n", q[0], q[1], q[2], q[3]); simpan(ke[i], isi, h->b[FW_GPU + i].panjang); } }
        }
    } else h_log("memori Windows tidak cukup\n");
    PHYSICAL_ADDRESS a; a.QuadPart = FW_RAM; const volatile u64 *v = MmMapIoSpaceEx(a, 4096, PAGE_READONLY | PAGE_WRITECOMBINE);      /* pembanding: titipan UEFI yang sedang dipakai suara dan Wi-Fi */
    if (v) { static u64 k[32]; for (int i = 0; i < 32; i++) k[i] = v[i]; MmUnmapIoSpace((void *)v, 4096); const struct fw_titipan *h = (const void *)k; h_log("titipan UEFI sekarang: tanda %08x, %d byte\n", h->tanda, h->total); for (int i = 0; i < 3; i++) h_log("  %s: hasil %d, %d byte, jumlah %08x%08x\n", i == 0 ? "adsp" : i == 1 ? "wcnss" : "wlan", h->b[i].hasil, h->b[i].panjang, (u32)(h->b[i].jumlah >> 32), (u32)h->b[i].jumlah); }
    if (b) ExFreePoolWithTag(b, 'wfjU'); if (t) ExFreePoolWithTag(t, 'wfjU'); catatan_simpan(); return STATUS_UNSUCCESSFUL;
}
