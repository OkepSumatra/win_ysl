/* Firmware GPU dari HP ini sendiri: a530_pm4.fw dan a530_pfp.fw (mikrokode pemroses perintah), a506_zap.mdt + a506_zap.b02 (program pembuka bertanda tangan pabrik). Semuanya milik pabrik HP, jadi tidak ikut di dalam driver.
   UEFI v17 ke atas membacanya dari partisi vendor setiap kali HP menyala dan menitipkannya di RAM (firmware/baca_fw.h). Cadangannya folder C:\Windows\System32\yslgpu, untuk ROM yang partisi vendornya tidak bisa dibaca UEFI.
   Di sini hanya bentuknya yang diperiksa; tanda tangan program pembuka diperiksa dunia aman HP. SPDX-License-Identifier: GPL-2.0-only */
#include "yslgpu.h"
#include "../../inti/hal_win.h"
#include "../../firmware/baca_fw.h"
#define RATA(v, n) (((v) + (n) - 1) & ~((n) - 1))
#define FOLDER L"\\SystemRoot\\System32\\yslgpu\\"
#define MAKS 65536u
static const struct { int titip; WCHAR nama[16]; } F[4] = {{FW_GPU_PM4, L"a530_pm4.fw"}, {FW_GPU_PFP, L"a530_pfp.fw"}, {FW_GPU_MDT, L"a506_zap.mdt"}, {FW_GPU_B02, L"a506_zap.b02"}};
enum { PM4, PFP, MDT, B02 };

static u8 *dari_uefi(int i, u32 *n) { ULONG p = 0; void *s = hal_titipan(F[i].titip, MAKS, &p, TAG); if (!s) return NULL; u8 *b = ExAllocatePool2(POOL_FLAG_NON_PAGED, RATA((SIZE_T)p, 16), TAG); if (b) { RtlCopyMemory(b, s, p); *n = p; } ExFreePoolWithTag(s, TAG); return b; }
static u8 *dari_berkas(int i, u32 *n) {      /* PASSIVE_LEVEL */
    WCHAR j[96]; UNICODE_STRING u; RtlInitEmptyUnicodeString(&u, j, sizeof j); (void)RtlAppendUnicodeToString(&u, FOLDER); if (!NT_SUCCESS(RtlAppendUnicodeToString(&u, F[i].nama))) return NULL;
    OBJECT_ATTRIBUTES o; IO_STATUS_BLOCK s; HANDLE h; FILE_STANDARD_INFORMATION f; u8 *b = NULL; LARGE_INTEGER nol = {0}; InitializeObjectAttributes(&o, &u, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    NTSTATUS r = ZwCreateFile(&h, GENERIC_READ | SYNCHRONIZE, &o, &s, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN, FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE, NULL, 0); if (!NT_SUCCESS(r)) { h_log("firmware GPU: berkas ke-%d di folder yslgpu tidak bisa dibuka (%x)\n", i + 1, r); return NULL; }
    if (NT_SUCCESS(ZwQueryInformationFile(h, &s, &f, sizeof f, FileStandardInformation)) && f.EndOfFile.QuadPart >= 16 && f.EndOfFile.QuadPart <= MAKS && (b = ExAllocatePool2(POOL_FLAG_NON_PAGED, RATA((SIZE_T)f.EndOfFile.QuadPart, 16), TAG)) != NULL) {
        r = ZwReadFile(h, NULL, NULL, NULL, &s, b, (ULONG)f.EndOfFile.QuadPart, &nol, NULL); if (!NT_SUCCESS(r) || s.Information != (ULONG_PTR)f.EndOfFile.QuadPart) { ExFreePoolWithTag(b, TAG); b = NULL; } else *n = (u32)f.EndOfFile.QuadPart; }
    ZwClose(h); if (!b) h_log("firmware GPU: berkas ke-%d di folder yslgpu gagal dibaca atau ukurannya aneh\n", i + 1); return b;
}
static u32 l32(const u8 *p) { return p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }

/* .mdt = kepala ELF32 + tanda tangan, .b02 = bagian yang dimuat. Hasilnya bentuk yang dikenal inti.c (sama dengan alat/gpu/kemas_zap.py). */
static struct fw_kepala *zap_susun(const u8 *m, u32 n, const u8 *d, u32 nd) {
    u32 ada = 0; if (n < 52 + 3 * 32 || l32(m) != 0x464C457F) { h_log("firmware GPU: bentuk a506_zap.mdt tidak dikenal\n"); return NULL; } u32 po = l32(m + 28), pn = m[44] | (u32)m[45] << 8; if (pn < 3 || pn > 16 || po > n || pn * 32 > n - po) { h_log("firmware GPU: daftar bagian a506_zap.mdt tidak dikenal\n"); return NULL; }
    for (u32 i = 0; i < pn; i++) { const u8 *p = m + po + 32 * i; if (l32(p) == 1 && (l32(p + 24) >> 24 & 7) != 2 && l32(p + 20)) ada |= 1u << i; }
    const u8 *p = m + po + 64; u32 isi = l32(p + 16), memori = l32(p + 20); if (ada != 4 || !(l32(p + 24) & 1u << 27) || l32(m + po + 16) + l32(m + po + 48) != n || isi != nd || !isi || isi > memori || memori > ZAP_LEBAR) { h_log("firmware GPU: susunan a506_zap tidak dikenal (bagian %x, %d dari %d byte, memori %d)\n", ada, nd, isi, memori); return NULL; }
    u32 letak = RATA(4096 + n, 16u); struct fw_kepala *f = ExAllocatePool2(POOL_FLAG_NON_PAGED, letak + RATA(nd, 16u), TAG); if (!f) return NULL;
    f->tanda = FW_TANDA; f->pas = 13; f->dasar = ZAP_FISIK; f->ukuran = RATA(memori, 4096u); f->n = 1; f->meta = 4096; f->nmeta = n; f->b[0].tujuan = 0; f->b[0].letak = letak; f->b[0].isi = isi; f->b[0].memori = memori; RtlCopyMemory((u8 *)f + 4096, m, n); RtlCopyMemory((u8 *)f + letak, d, nd); return f;
}
void fw_lepas(struct kartu *k) { if (k->fw.pm4) ExFreePoolWithTag((void *)k->fw.pm4, TAG); if (k->fw.pfp) ExFreePoolWithTag((void *)k->fw.pfp, TAG); if (k->fw.zap) ExFreePoolWithTag((void *)k->fw.zap, TAG); RtlZeroMemory(&k->fw, sizeof k->fw); }
static int ambil(struct kartu *k, int uefi) {
    u8 *b[4] = {0}; u32 n[4] = {0}; int i = 0; while (i < 4 && (b[i] = uefi ? dari_uefi(i, &n[i]) : dari_berkas(i, &n[i])) != NULL) i++; struct fw_kepala *z = i == 4 ? zap_susun(b[MDT], n[MDT], b[B02], n[B02]) : NULL;
    if (z) { h_log("firmware GPU dari %s: pm4 %x, pfp %x, pembuka %d byte\n", uefi ? "titipan UEFI" : "folder yslgpu", ((u32 *)b[PM4])[1], ((u32 *)b[PFP])[1], n[B02]); k->fw.pm4 = b[PM4]; k->fw.npm4 = n[PM4] & ~3u; k->fw.pfp = b[PFP]; k->fw.npfp = n[PFP] & ~3u; k->fw.zap = z; b[PM4] = b[PFP] = NULL; }
    for (i = 0; i < 4; i++) if (b[i]) ExFreePoolWithTag(b[i], TAG); return z ? 0 : -1;
}
/* 0 = lengkap. Isinya dipakai lagi setiap GPU diatur ulang, jadi dilepas hanya waktu perangkatnya dibuang. */
int fw_siap(struct kartu *k) {
    u32 t = hal_titipan_total(); if (t > TZPT_FISIK - FW_RAM) { h_log("firmware suara dan Wi-Fi HP ini (%d byte) memakai RAM yang dibutuhkan GPU\n", t); return -2; }
    if (k->fw.zap) return 0; fw_lepas(k); return ambil(k, 1) && ambil(k, 0) ? -1 : 0;
}
