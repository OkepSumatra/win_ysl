/* ujigpu.sys: driver percobaan untuk GPU Adreno 506 di Windows ARM64. Bukan driver layar: dinyalakan dengan "sc start ujigpu", menyalakan GPU, menguji diri, dan melayani program uji lewat \\.\YslGpu.
   SPDX-License-Identifier: GPL-2.0-only */
#define YSL_WINDOWS
#include "../a506.h"
#include "../../inti/hal_win.h"
#include <wdmsec.h>
#include "pintu.h"
#pragma comment(lib, "wdmsec.lib")
UNICODE_STRING hal_berkas_catatan = RTL_CONSTANT_STRING(L"\\SystemRoot\\Temp\\ujigpu.log");
#define TAG 'uGsY'
#define LAYAR_FISIK 0x90000000u
#define LAYAR_L 720u
#define LAYAR_T 1440u
#define LAYAR_N ((LAYAR_L * LAYAR_T * 4 + 4095) & ~4095u)

/* firmware disertakan di dalam driver */
#define SERTA(nama, berkas) __asm__(".section .rdata,\"dr\"\n .balign 16\n .globl " #nama "\n" #nama ":\n .incbin \"" BAHAN "/" berkas "\"\n .globl " #nama "_z\n" #nama "_z:\n .text\n"); extern const u8 nama[], nama##_z[];
SERTA(fw_pm4, "a530_pm4.fw") SERTA(fw_pfp, "a530_pfp.fw") SERTA(fw_zap, "zap.bin")

static struct gpu G; static struct gpu_fw F; static FAST_MUTEX kunci; static PDEVICE_OBJECT alat; static int siap;
static struct { u8 *va; u64 fisik; u32 n, pakai; } gudang[40]; static int n_gudang;      /* halaman untuk tabel: 64 sekali ambil */
static ULONG peta_bit[1 << 15]; static RTL_BITMAP peta;                                    /* satu bit tiap halaman 4 KiB di ruang alamat GPU */
static struct benda { PFILE_OBJECT milik; PMDL mdl; void *va; u32 gva, n; } B[4096];

static void *halaman(void *k, u64 *f) {
    (void)k; if (!n_gudang || gudang[n_gudang - 1].pakai == 64) { if (n_gudang == 40) return NULL; void *p = hal_ram_bersama(64 * 4096, &gudang[n_gudang].fisik); if (!p) return NULL; gudang[n_gudang].va = p; gudang[n_gudang].pakai = 0; n_gudang++; }
    int i = n_gudang - 1; u32 o = gudang[i].pakai++ * 4096; *f = gudang[i].fisik + o; return gudang[i].va + o;
}
static u32 gva_ambil(u32 n) { ULONG i = RtlFindClearBitsAndSet(&peta, n >> 12, 0); return i == 0xFFFFFFFF ? 0 : i << 12; }
static void gva_kembali(u32 gva, u32 n) { RtlClearBits(&peta, gva >> 12, n >> 12); }
static int berurutan(struct gpu_ram *m, u32 n, int sifat) {
    n = (n + 4095) & ~4095u; m->va = hal_ram_bersama(n, &m->fisik); m->n = n; if (!m->va) return -1;
    return (m->gva = gva_ambil(n)) && !pt_petakan(&G.pt, m->gva, m->fisik, n, sifat) ? 0 : -1;
}
static int milik_windows(u64 awal, u64 akhir) {
    PHYSICAL_MEMORY_RANGE *r = MmGetPhysicalMemoryRanges(); int ya = 0; if (!r) return 1;
    for (int i = 0; r[i].NumberOfBytes.QuadPart; i++) { u64 a = (u64)r[i].BaseAddress.QuadPart, z = a + (u64)r[i].NumberOfBytes.QuadPart; if (a < akhir && z > awal) ya = 1; }
    ExFreePool(r); return ya;
}
static void tegangan(void) {
    static const struct { char n[4]; u16 b; } S[] = {{"CX", 0x17}, {"MX", 0x26}};
    for (int i = 0; i < 2; i++) { int s = spmi_siap(1, S[i].b); h_log("daya %s: nyala %02x kisaran %02x nilai %02x mode %02x\n", S[i].n, spmi_baca(s, 0x46), spmi_baca(s, 0x40), spmi_baca(s, 0x41), spmi_baca(s, 0x45)); }
}

/* Keadaan pengisi daya PMI8940 (hanya membaca). Letaknya dari qpnp-smbcharger.c milik Linux. */
static void daya_lapor(void) {
    static const struct { u16 a; char n[14]; } R[] = {{0x100E, "CHGR_STS"}, {0x1010, "CHGR_RT"}, {0x10F2, "FCC_CFG"}, {0x10F4, "VFLOAT_CFG"}, {0x10FB, "CHGR_CFG1"}, {0x10FC, "CHGR_CFG2"}, {0x10FD, "SFT_CFG"}, {0x1210, "BATIF_RT"}, {0x1242, "CMD_CHG"}, {0x1307, "ICL_STS1"}, {0x1309, "ICL_STS2"}, {0x130D, "INPUT_STS"}, {0x1310, "USB_RT"}, {0x1340, "CMD_IL"}, {0x13F2, "USB_IL_CFG"}, {0x13F4, "USB_AICL_CFG"}, {0x13F5, "CHGPTH_CFG"}, {0x1608, "IDEV_STS"}, {0x160B, "RID_STS"}, {0x1640, "MISC_CMD?"}, {0x4009, "SOC"}, {0x400A, "SOC2"}};
    for (u32 i = 0; i < sizeof R / sizeof *R; i++) h_log("daya %s %x = %02x\n", R[i].n, R[i].a, spmi_baca(spmi_siap(2, R[i].a >> 8), R[i].a & 255) & 255);
}
static s32 nyalakan(u32 mhz) {
    if (siap) return 0;
    if (milik_windows(TZPT_FISIK, ZAP_FISIK + ZAP_LEBAR)) { h_log("UEFI ini belum menyisihkan RAM untuk GPU (perlu v15 ke atas)\n"); return -20; }
    tegangan(); catatan_simpan();
    if (!G.pt.l1) {
        G.pt.halaman = halaman; if (pt_siap(&G.pt)) return -21;
        if (berurutan(&G.cincin, CINCIN_N, PT_BACA) || berurutan(&G.catatan, CATATAN_N, PT_TULIS) || berurutan(&G.pm4, (u32)(fw_pm4_z - fw_pm4), PT_BACA) || berurutan(&G.pfp, (u32)(fw_pfp_z - fw_pfp), PT_BACA) || berurutan(&G.meta, 8192, PT_BACA)) return -22;
        F.pm4 = fw_pm4; F.pfp = fw_pfp; F.npm4 = (u32)(fw_pm4_z - fw_pm4); F.npfp = (u32)(fw_pfp_z - fw_pfp); F.zap = (const void *)fw_zap;
    }
    h_log("menyalakan rel dan clock %d MHz\n", mhz); catatan_simpan();
    int r = (G.konteks = 3, gpu_daya(&G, mhz)); h_log("gpu_daya: %d\n", r); catatan_simpan(); if (r) return -100 + r;
    r = gpu_mulai(&G, &F); h_log("gpu_mulai: %d\n", r); catatan_simpan(); if (r) return -200 + r;
    siap = 1; return 0;
}
static s32 kirim(const struct y_kirim *k, u32 *pagar) {
    for (int i = 0; gpu_ada_tempat(&G) < KIRIMAN_KATA + 4 * k->n; i++) { if (i > 2000) return -1; h_tunda(1000); }
    gpu_buka(&G); for (u32 i = 0; i < k->n; i++) gpu_perintah(&G, k->ib[i].gva, k->ib[i].kata);
    *pagar = gpu_tutup(&G); return 0;
}
static s32 jalankan(u32 gva, u32 kata, u32 us) { struct y_kirim k; k.n = 1; k.ib[0].gva = gva; k.ib[0].kata = kata; u32 p; s32 r = kirim(&k, &p); if (r) return r; r = gpu_tunggu(&G, p, us); (void)gpu_sela(&G); return r; }

/* ---- uji diri ---- */
static u32 warna(u32 x, u32 y) { u32 k = x * 6 / LAYAR_L; static const u32 W[6] = {0xFF2D2D, 0xFFA500, 0xFFE600, 0x2ECC40, 0x1E90FF, 0xB266FF}; u32 t = 255 - y * 2, c = W[k]; return 0xFF000000 | ((c >> 16 & 255) * t / 255) << 16 | ((c >> 8 & 255) * t / 255) << 8 | (c & 255) * t / 255; }
static void smmu_lapor(const char *kapan) { u32 f = rd(G.cb + 0x58); if (f & 0xC00001FE) { h_log("  smmu %s: FSR %08x alamat %08x%08x FSYNR %08x %08x\n", kapan, f, rd(G.cb + 0x64), rd(G.cb + 0x60), rd(G.cb + 0x68), rd(G.cb + 0x6C)); wr(G.cb + 0x58, f); } }
static u32 bedakan(const struct gpu_ram *a, const struct gpu_ram *b, u32 l, u32 t, int cetak) {      /* titik yang salah: banyaknya, dan letak deretan pertamanya */
    u32 beda = 0, deret = 0; for (u32 y = 0; y < t; y++) { u32 mulai = l, akhir = 0, n = 0; for (u32 x = 0; x < l; x++) if (a->va[y * l + x] != b->va[y * l + x]) { if (mulai == l) mulai = x; akhir = x; n++; } beda += n; if (n && cetak && deret++ < 10) h_log("    baris %d: %d salah, kolom %d..%d, isi %08x mestinya %08x\n", y, n, mulai, akhir, b->va[y * l + mulai], a->va[y * l + mulai]); } return beda;
}
static s32 uji(u32 pilihan) {
    struct gpu_ram a = {0}, b = {0}, c = {0}; u32 T = 64; s32 r = -30; u32 baris = LAYAR_L * 4, layar = 0; struct gambar2d s, d, l; u32 *p, n;
    if (berurutan(&a, baris * T, PT_TULIS) || berurutan(&b, baris * T, PT_TULIS) || berurutan(&c, 4096, PT_BACA)) goto akhir;
    smmu_lapor("sesudah mulai"); smmu_segarkan(&G); h_log("uji 1: pagar\n"); { gpu_buka(&G); u32 q = gpu_tutup(&G); r = gpu_tunggu(&G, q, 100000); h_log("  pagar %d sampai %d, sela %08x: %d\n", q, gpu_sampai(&G), gpu_sela(&G), r); smmu_lapor("sesudah pagar"); if (r) { r = -31; goto gagal; } } catatan_simpan();
    for (u32 y = 0; y < T; y++) for (u32 x = 0; x < LAYAR_L; x++) { a.va[y * LAYAR_L + x] = warna(x, y); b.va[y * LAYAR_L + x] = 0xDEADBEEF; }
    s.gva = a.gva; s.lebar_baris = baris; s.format = F2D_8888; s.urutan = 0; s.tinggi = T; d = s; d.gva = b.gva; p = (u32 *)c.va;
    n = gpu_2d_salin(p, &s, 0, 0, &d, 0, 0, LAYAR_L, T); n += gpu_2d_siram(p + n, G.catatan.gva + 4 * CT_UJI, 0x2D); sinkron();
    h_log("uji 2: GPU menyalin gambar %dx%d\n", LAYAR_L, T); u64 m = h_waktu(); r = jalankan(c.gva, n, 500000); m = h_waktu() - m;
    u32 beda = bedakan(&a, &b, LAYAR_L, T, 1); smmu_lapor("sesudah salin"); if (beda) { h_tunda(20000); h_log("  20 ms kemudian: %d salah\n", bedakan(&a, &b, LAYAR_L, T, 0)); r = jalankan(c.gva, n, 500000); h_tunda(2000); h_log("  salinan kedua: %d, %d salah\n", r, bedakan(&a, &b, LAYAR_L, T, 1)); smmu_lapor("sesudah salin kedua"); }
    h_log("  hasil %d dalam %d us, titik salah %d, penanda %x\n", r, (u32)m, beda, G.catatan.va[CT_UJI]); if (r || beda) { h_log("  isi %08x %08x, mestinya %08x %08x\n", b.va[0], b.va[100], a.va[0], a.va[100]); r = r ? -32 : -33; goto gagal; } catatan_simpan();
    if (pilihan & 1) {      /* gambar langsung ke layar HP, lalu kembalikan */
        h_log("uji 3: menggambar ke layar\n"); if (!(layar = gva_ambil(LAYAR_N)) || pt_petakan(&G.pt, layar, LAYAR_FISIK, LAYAR_N, PT_TULIS)) { r = -34; goto gagal; } smmu_segarkan(&G);
        l = s; l.gva = layar; l.tinggi = LAYAR_N / baris; n = gpu_2d_salin(p, &l, 0, 600, &d, 0, 0, LAYAR_L, T); n += gpu_2d_siram(p + n, G.catatan.gva + 4 * CT_UJI, 1); sinkron(); r = jalankan(c.gva, n, 500000);      /* simpan isi layar */
        for (int k = 0; k < 90 && !r; k++) { n = gpu_2d_salin(p, &s, 0, 0, &l, 0, 600, LAYAR_L, T); n += gpu_2d_siram(p + n, G.catatan.gva + 4 * CT_UJI, 2); sinkron(); r = jalankan(c.gva, n, 500000); h_tunda(33000); }
        n = gpu_2d_salin(p, &d, 0, 0, &l, 0, 600, LAYAR_L, T); n += gpu_2d_siram(p + n, G.catatan.gva + 4 * CT_UJI, 3); sinkron(); if (!r) r = jalankan(c.gva, n, 500000); h_log("  layar: %d\n", r); if (r) { r = -35; goto gagal; } catatan_simpan();
    }
    if (pilihan & 2) {      /* kecepatan di tiap clock */
        static const u32 M[] = {200, 320, 400, 510, 560, 650}; n = 0; for (int k = 0; k < 6; k++) n += gpu_2d_salin(p + n, &s, 0, 0, &d, 0, 0, LAYAR_L, T); n += gpu_2d_siram(p + n, G.catatan.gva + 4 * CT_UJI, 4); sinkron();
        for (u32 i = 0; i < 6; i++) { r = gpu_clock(&G, M[i]); if (r) { h_log("clock %d: %d\n", M[i], r); r = -36; goto gagal; } catatan_simpan(); u32 ukur = gpu_ukur(&G); m = h_waktu(); for (int k = 0; k < 40 && !r; k++) r = jalankan(c.gva, n, 500000); m = h_waktu() - m;
            u32 mb = (u32)((u64)baris * T * 240 / (m ? m : 1)); h_log("uji 4: %d MHz (terukur %d): salin 2D %d MB/detik, %d\n", M[i], ukur, mb, r); catatan_simpan(); if (r) { r = -37; goto gagal; } }
        r = gpu_clock(&G, 400);
    }
    r = 0; goto akhir;
gagal:
    gpu_lapor(&G, "uji gagal"); catatan_simpan();
akhir:
    if (layar) { pt_lepas(&G.pt, layar, LAYAR_N); gva_kembali(layar, LAYAR_N); }
    struct gpu_ram *M3[] = {&a, &b, &c}; for (int i = 0; i < 3; i++) if (M3[i]->va) { if (M3[i]->gva) { pt_lepas(&G.pt, M3[i]->gva, M3[i]->n); gva_kembali(M3[i]->gva, M3[i]->n); } } smmu_segarkan(&G);
    for (int i = 0; i < 3; i++) if (M3[i]->va) MmFreeContiguousMemory((void *)M3[i]->va);
    h_log("uji selesai: %d\n", r); catatan_simpan(); return r;
}

/* ---- memori untuk program ---- */
static void buang(struct benda *b) {      /* di proses pemiliknya */
    if (b->va) MmUnmapLockedPages(b->va, b->mdl);
    if (b->gva) { pt_lepas(&G.pt, b->gva, b->n); smmu_segarkan(&G); gva_kembali(b->gva, b->n); }
    MmFreePagesFromMdl(b->mdl); ExFreePool(b->mdl); RtlZeroMemory(b, sizeof *b);
}
static NTSTATUS minta(PFILE_OBJECT f, struct y_minta *m) {
    if (!m->ukuran || m->ukuran > 256u << 20) return STATUS_INVALID_PARAMETER;
    u32 i = 1; while (i < 4096 && B[i].mdl) i++; if (i == 4096) return STATUS_INSUFFICIENT_RESOURCES;
    PHYSICAL_ADDRESS a, z, l; a.QuadPart = l.QuadPart = 0; z.QuadPart = 0xFFFFFFFF; struct benda *b = &B[i]; b->n = (u32)((m->ukuran + 4095) & ~4095ull); MEMORY_CACHING_TYPE c = m->sifat & Y_CACHE ? MmCached : MmWriteCombined;
    b->mdl = MmAllocatePagesForMdlEx(a, z, l, b->n, c, MM_ALLOCATE_FULLY_REQUIRED); if (!b->mdl) return STATUS_INSUFFICIENT_RESOURCES;
    b->milik = f; PPFN_NUMBER pf = MmGetMdlPfnArray(b->mdl); int salah = !(b->gva = gva_ambil(b->n));
    for (u32 k = 0; k < b->n >> 12 && !salah; k++) salah = pt_petakan(&G.pt, b->gva + (k << 12), (u64)pf[k] << 12, 4096, m->sifat & Y_BACA_GPU ? PT_BACA : PT_TULIS);
    if (!salah) { smmu_segarkan(&G); __try { b->va = MmMapLockedPagesSpecifyCache(b->mdl, UserMode, c, NULL, FALSE, NormalPagePriority | MdlMappingNoExecute); } __except (EXCEPTION_EXECUTE_HANDLER) { b->va = NULL; } }
    if (salah || !b->va) { buang(b); return STATUS_INSUFFICIENT_RESOURCES; }
    m->gva = b->gva; m->va = (u64)b->va; m->no = i; return STATUS_SUCCESS;
}

static NTSTATUS selesai(PIRP i, NTSTATUS s, ULONG_PTR n) { i->IoStatus.Status = s; i->IoStatus.Information = n; IoCompleteRequest(i, IO_NO_INCREMENT); return s; }
static NTSTATUS buka_tutup(PDEVICE_OBJECT d, PIRP i) {
    (void)d; PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(i);
    if (s->MajorFunction == IRP_MJ_CLEANUP) { ExAcquireFastMutex(&kunci); if (siap) (void)gpu_tunggu(&G, G.pagar, 2000000); for (u32 k = 1; k < 4096; k++) if (B[k].mdl && B[k].milik == s->FileObject) buang(&B[k]); ExReleaseFastMutex(&kunci); }
    return selesai(i, STATUS_SUCCESS, 0);
}
static NTSTATUS kendali(PDEVICE_OBJECT d, PIRP i) {
    (void)d; PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(i); void *b = i->AssociatedIrp.SystemBuffer; ULONG m = s->Parameters.DeviceIoControl.InputBufferLength, k = s->Parameters.DeviceIoControl.OutputBufferLength; NTSTATUS r = STATUS_SUCCESS; ULONG_PTR n = 0;
    u32 kode = s->Parameters.DeviceIoControl.IoControlCode;
    if (kode == Y_TUNGGU) {      /* tanpa kunci: utas lain boleh mengirim sementara itu */
        struct y_tunggu *t = b; if (m < sizeof *t || k < sizeof *t) return selesai(i, STATUS_BUFFER_TOO_SMALL, 0); if (!siap) return selesai(i, STATUS_DEVICE_NOT_READY, 0);
        t->hasil = 0; for (u64 z = h_waktu() + t->us; (s32)((t->sampai = gpu_sampai(&G)) - t->pagar) < 0;) { u64 w = h_waktu(); if (w > z) { t->hasil = -1; break; } h_tunda(z - w > 2000 ? 200 : 20); }
        return selesai(i, STATUS_SUCCESS, sizeof *t);
    }
    KAFFINITY utas = KeSetSystemAffinityThreadEx(1); KeEnterCriticalRegion(); ExAcquireFastMutexUnsafe(&kunci);      /* dunia aman harus dipanggil dari satu prosesor; interupsi berkas tetap jalan supaya catatan bisa ditulis */
    switch (kode) {
    case Y_UJI: if (m < 4 || k < 4) { r = STATUS_BUFFER_TOO_SMALL; break; } { u32 pilih = *(u32 *)b; s32 h = 0; if (pilih & 0x10) daya_lapor(); else { h = nyalakan(200); if (!h) h = uji(pilih); } *(s32 *)b = h; n = 4; catatan_simpan(); } break;
    case Y_INFO: if (k < sizeof(struct y_info)) { r = STATUS_BUFFER_TOO_SMALL; break; } { struct y_info *f = b; if (!siap && nyalakan(400)) { r = STATUS_DEVICE_NOT_READY; break; } f->versi = 1; f->chip = 0x05000600; f->mhz = G.mhz; f->gmem = GMEM_LEBAR; f->pagar_kirim = G.pagar; f->pagar_sampai = gpu_sampai(&G); f->galat = G.galat; f->gva_awal = GVA_AWAL; f->waktu = h_waktu(); n = sizeof *f; } break;
    case Y_MINTA: if (m < sizeof(struct y_minta) || k < sizeof(struct y_minta)) { r = STATUS_BUFFER_TOO_SMALL; break; } if (!siap) { r = STATUS_DEVICE_NOT_READY; break; } r = minta(s->FileObject, b); if (NT_SUCCESS(r)) n = sizeof(struct y_minta); break;
    case Y_LEPAS: if (m < sizeof(struct y_lepas)) { r = STATUS_BUFFER_TOO_SMALL; break; } { u32 no = ((struct y_lepas *)b)->no; if (!no || no >= 4096 || !B[no].mdl || B[no].milik != s->FileObject) r = STATUS_INVALID_PARAMETER; else buang(&B[no]); } break;
    case Y_KIRIM: if (m < sizeof(struct y_kirim) || k < sizeof(struct y_kirim)) { r = STATUS_BUFFER_TOO_SMALL; break; } if (!siap) { r = STATUS_DEVICE_NOT_READY; break; } { struct y_kirim *q = b; if (!q->n || q->n > 62) { r = STATUS_INVALID_PARAMETER; break; } (void)gpu_sela(&G); if (kirim(q, &q->pagar)) { gpu_lapor(&G, "antrean penuh"); catatan_simpan(); r = STATUS_IO_TIMEOUT; } n = sizeof *q; } break;
    case Y_CLOCK: if (m < 4) { r = STATUS_BUFFER_TOO_SMALL; break; } if (!siap) { r = STATUS_DEVICE_NOT_READY; break; } if (gpu_clock(&G, *(u32 *)b)) r = STATUS_INVALID_PARAMETER; break;
    default: r = STATUS_INVALID_DEVICE_REQUEST;
    }
    ExReleaseFastMutexUnsafe(&kunci); KeLeaveCriticalRegion(); KeRevertToUserAffinityThreadEx(utas);
    return selesai(i, r, n);
}
static void bongkar(PDRIVER_OBJECT d) {
    (void)d; UNICODE_STRING t = RTL_CONSTANT_STRING(L"\\DosDevices\\YslGpu"); IoDeleteSymbolicLink(&t); if (siap || G.gcc) gpu_padam(&G); h_log("driver dilepas\n"); catatan_simpan();
    struct gpu_ram *m[] = {&G.cincin, &G.catatan, &G.pm4, &G.pfp, &G.meta}; for (int i = 0; i < 5; i++) if (m[i]->va) MmFreeContiguousMemory((void *)m[i]->va); while (n_gudang) MmFreeContiguousMemory(gudang[--n_gudang].va);
    IoDeleteDevice(alat); hal_bubar();
}
NTSTATUS DriverEntry(PDRIVER_OBJECT d, PUNICODE_STRING jalur) {
    (void)jalur; UNICODE_STRING n = RTL_CONSTANT_STRING(L"\\Device\\YslGpu"), t = RTL_CONSTANT_STRING(L"\\DosDevices\\YslGpu"), aman = RTL_CONSTANT_STRING(L"D:P(A;;GA;;;SY)(A;;GA;;;BA)"); ExInitializeFastMutex(&kunci);
    RtlInitializeBitMap(&peta, peta_bit, 1 << 20); RtlSetBits(&peta, 0, GVA_KERNEL >> 12); RtlSetBits(&peta, GVA_AKHIR >> 12, (0u - GVA_AKHIR) >> 12);
    static const GUID kelas = {0x5a1c0b6e, 0x3d52, 0x4c1f, {0x9e, 0x11, 0x79, 0x73, 0x6c, 0x67, 0x70, 0x75}};
    NTSTATUS s = IoCreateDeviceSecure(d, 0, &n, 0x8000, FILE_DEVICE_SECURE_OPEN, FALSE, &aman, &kelas, &alat); if (!NT_SUCCESS(s)) return s;
    s = IoCreateSymbolicLink(&t, &n); if (!NT_SUCCESS(s)) { IoDeleteDevice(alat); return s; }
    d->MajorFunction[IRP_MJ_CREATE] = d->MajorFunction[IRP_MJ_CLOSE] = d->MajorFunction[IRP_MJ_CLEANUP] = buka_tutup; d->MajorFunction[IRP_MJ_DEVICE_CONTROL] = kendali; d->DriverUnload = bongkar;
    h_log("ujigpu dimuat\n"); catatan_simpan(); return STATUS_SUCCESS;
}
