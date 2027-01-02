/* Memori untuk yslgpu.sys. Lihat yslgpu.h. SPDX-License-Identifier: GPL-2.0-only */
#include "yslgpu.h"
#define K(h) ((struct kartu *)(h))
#define RATA(v, n) (((v) + (n) - 1) & ~((n) - 1))

/* ---- halaman untuk tabel halaman GPU: 64 sekali ambil, tanpa cache ---- */
void *mem_halaman(void *kk, u64 *f) {
    struct kartu *k = kk; if (!k->n_gudang || k->gudang[k->n_gudang - 1].pakai == 64) { if (k->n_gudang == 40) return NULL; void *p = hal_ram_bersama(64 * 4096, &k->gudang[k->n_gudang].fisik); if (!p) return NULL; k->gudang[k->n_gudang].va = p; k->gudang[k->n_gudang].pakai = 0; k->n_gudang++; }
    int i = k->n_gudang - 1; u32 o = k->gudang[i].pakai++ * 4096; *f = k->gudang[i].fisik + o; return k->gudang[i].va + o;
}
static u32 gva_ambil(struct kartu *k, u32 n) {      /* satu halaman kosong di belakang tiap memori, supaya salah hitung ketahuan */
    static ULONG lanjut; ExAcquireFastMutex(&k->kunci_gva); ULONG b = (n >> 12) + 1, i = RtlFindClearBitsAndSet(&k->peta, b, lanjut); if (i != 0xFFFFFFFF) lanjut = i + b; ExReleaseFastMutex(&k->kunci_gva); return i == 0xFFFFFFFF ? 0 : i << 12;
}
static void gva_kembali(struct kartu *k, u32 gva, u32 n) { ExAcquireFastMutex(&k->kunci_gva); RtlClearBits(&k->peta, gva >> 12, (n >> 12) + 1); ExReleaseFastMutex(&k->kunci_gva); }
int mem_berurutan(struct kartu *k, struct gpu_ram *m, u32 n, int sifat) {
    n = RATA(n, 4096u); m->va = hal_ram_bersama(n, &m->fisik); m->n = n; if (!m->va) return -1;
    return (m->gva = gva_ambil(k, n)) && !pt_petakan(&k->g.pt, m->gva, m->fisik, n, sifat) ? 0 : -1;
}
NTSTATUS mem_mulai(struct kartu *k) {
    ExInitializeFastMutex(&k->kunci_gva); ExInitializeFastMutex(&k->kunci_tampil); k->peta_bit = ExAllocatePool2(POOL_FLAG_NON_PAGED, 1 << 17, TAG); if (!k->peta_bit) return STATUS_NO_MEMORY;
    RtlInitializeBitMap(&k->peta, k->peta_bit, 1 << 20); RtlSetBits(&k->peta, 0, GVA_KERNEL >> 12); RtlSetBits(&k->peta, GVA_AKHIR >> 12, (0u - GVA_AKHIR) >> 12);
    k->g.pt.halaman = mem_halaman; k->g.pt.k = k; if (pt_siap(&k->g.pt)) return STATUS_NO_MEMORY;
    if (mem_berurutan(k, &k->g.cincin, CINCIN_N, PT_BACA) || mem_berurutan(k, &k->g.catatan, CATATAN_N, PT_TULIS) || mem_berurutan(k, &k->g.pm4, k->fw.npm4 ? k->fw.npm4 : 4096, PT_BACA) || mem_berurutan(k, &k->g.pfp, k->fw.npfp ? k->fw.npfp : 4096, PT_BACA) || mem_berurutan(k, &k->g.meta, 8192, PT_BACA) || mem_berurutan(k, &k->ib2d, 64 * 4096, PT_BACA)) return STATUS_NO_MEMORY;
    u32 satu = RATA(k->pitch * k->tinggi, 65536u); struct gpu_ram v = {0};
    /* RAM modem (0x86C00000, 106 MiB) selalu disisihkan UEFI dan tidak dipakai di Windows: tempat gambar layar yang pasti berurutan, tanpa mengurangi RAM Windows */
    if (!k->palsu && satu * 5 < 48u << 20 && !milik_windows(RAM_MODEM, RAM_MODEM + satu * 5)) {
        PHYSICAL_ADDRESS a; a.QuadPart = RAM_MODEM; u8 *p = MmMapIoSpaceEx(a, satu * 5, PAGE_READWRITE | PAGE_WRITECOMBINE); int baik = p != NULL;
        for (u32 i = 0; p && i < 5; i++) { volatile u32 *t = (volatile u32 *)(p + satu * i); t[0] = 0x59534C00 + i; t[satu / 8] = ~i; } sinkron(); for (u32 i = 0; p && i < 5; i++) { volatile u32 *t = (volatile u32 *)(p + satu * i); if (t[0] != 0x59534C00 + i || t[satu / 8] != ~i) baik = 0; }
        if (baik) { v.va = (volatile u32 *)p; v.fisik = RAM_MODEM; v.n = satu * 5; v.gva = gva_ambil(k, v.n); k->vr_io = 1; if (!v.gva || pt_petakan(&k->g.pt, v.gva, v.fisik, v.n, PT_TULIS)) return STATUS_NO_MEMORY; } else { if (p) MmUnmapIoSpace(p, satu * 5); h_log("RAM modem tidak bisa dipakai\n"); }
    }
    for (int i = 6; i >= 2 && !v.va; i--) if (mem_berurutan(k, &v, satu * i, PT_TULIS)) { if (v.va) MmFreeContiguousMemory((void *)v.va); v.va = NULL; }
    if (!v.va) { h_log("tidak ada RAM berurutan untuk gambar layar\n"); return STATUS_NO_MEMORY; }
    k->vr = (u8 *)v.va; k->vr_fisik = v.fisik; k->vr_n = v.n; k->vr_gva = v.gva; h_log("RAM gambar layar %d KiB di %x\n", k->vr_n >> 10, (u32)k->vr_fisik); return STATUS_SUCCESS;
}
void mem_selesai(struct kartu *k) {
    struct gpu_ram *m[] = {&k->g.cincin, &k->g.catatan, &k->g.pm4, &k->g.pfp, &k->g.meta, &k->ib2d}; for (int i = 0; i < 6; i++) if (m[i]->va) { MmFreeContiguousMemory((void *)m[i]->va); m[i]->va = NULL; }
    if (k->vr) { if (k->vr_io) MmUnmapIoSpace(k->vr, k->vr_n); else MmFreeContiguousMemory(k->vr); k->vr = NULL; k->vr_io = 0; } while (k->n_gudang) MmFreeContiguousMemory(k->gudang[--k->n_gudang].va); if (k->peta_bit) ExFreePoolWithTag(k->peta_bit, TAG); k->peta_bit = NULL; RtlZeroMemory(&k->g.pt, sizeof k->g.pt);
}

/* ---- memori yang diminta aplikasi dan Windows ---- */
static u32 byte_format(u32 f) { switch (f) { case D3DDDIFMT_R5G6B5: case D3DDDIFMT_X1R5G5B5: case D3DDDIFMT_A1R5G5B5: case D3DDDIFMT_A4R4G4B4: return 2; case D3DDDIFMT_A8: case D3DDDIFMT_L8: case D3DDDIFMT_P8: case D3DDDIFMT_UNKNOWN: return 1; case D3DDDIFMT_R8G8B8: return 3; case D3DDDIFMT_A16B16G16R16F: return 8; default: return 4; } }
/* baris rata 64 titik: syarat GPU ini untuk gambar tanpa ubin */
static void baku(struct ysl_alokasi *a, u32 l, u32 t, u32 f, u32 sifat) { RtlZeroMemory(a, sizeof *a); a->tanda = YSL_TANDA; a->sifat = sifat; a->lebar = l; a->tinggi = t; a->format = f; a->pitch = RATA(l, 64u) * byte_format(f); a->ukuran = (u64)a->pitch * t; a->segar = 60; }
NTSTATUS DdiGetStandardAllocationDriverData(IN_CONST_HANDLE h, INOUT_PDXGKARG_GETSTANDARDALLOCATIONDRIVERDATA g) {
    struct ysl_alokasi a; (void)h; if (g->pAllocationPrivateDriverData && g->AllocationPrivateDriverDataSize < sizeof a) return STATUS_BUFFER_TOO_SMALL;
    switch (g->StandardAllocationType) {
    case D3DKMDT_STANDARDALLOCATION_SHAREDPRIMARYSURFACE: baku(&a, g->pCreateSharedPrimarySurfaceData->Width, g->pCreateSharedPrimarySurfaceData->Height, g->pCreateSharedPrimarySurfaceData->Format, YA_LAYAR | YA_BERSAMA); break;
    case D3DKMDT_STANDARDALLOCATION_SHADOWSURFACE: baku(&a, g->pCreateShadowSurfaceData->Width, g->pCreateShadowSurfaceData->Height, g->pCreateShadowSurfaceData->Format, YA_CPU); g->pCreateShadowSurfaceData->Pitch = a.pitch; break;
    case D3DKMDT_STANDARDALLOCATION_STAGINGSURFACE: baku(&a, g->pCreateStagingSurfaceData->Width, g->pCreateStagingSurfaceData->Height, D3DDDIFMT_A8R8G8B8, YA_CPU); g->pCreateStagingSurfaceData->Pitch = a.pitch; break;
    case D3DKMDT_STANDARDALLOCATION_GDISURFACE: baku(&a, g->pCreateGdiSurfaceData->Width, g->pCreateGdiSurfaceData->Height, g->pCreateGdiSurfaceData->Format, YA_CPU | YA_BERSAMA); g->pCreateGdiSurfaceData->Pitch = a.pitch; break;
    default: h_log("memori baku jenis %d tidak dikenal\n", g->StandardAllocationType); return STATUS_NOT_SUPPORTED;
    }
    if (g->pAllocationPrivateDriverData) { *(struct ysl_alokasi *)g->pAllocationPrivateDriverData = a; JEJAK("memori baku jenis %d/%d: %dx%d format %d\n", g->StandardAllocationType, g->StandardAllocationType == D3DKMDT_STANDARDALLOCATION_GDISURFACE ? (int)g->pCreateGdiSurfaceData->Type : 0, a.lebar, a.tinggi, a.format); }
    g->AllocationPrivateDriverDataSize = sizeof a; g->ResourcePrivateDriverDataSize = 0; return STATUS_SUCCESS;
}
/* Memori yang baru dibuang, supaya alamat salah dari GPU bisa dikenali bekas apa */
#define BEKAS 8192u
static struct { u32 gva, n, sifat; u64 waktu; } Bk[BEKAS]; static volatile LONG bk_n;
void mem_bekas(u64 alamat) { u32 n = (u32)bk_n, ada = 0; u64 t = h_waktu(); for (u32 i = 0; i < BEKAS && i < n && ada < 3; i++) { u32 j = (n - 1 - i) % BEKAS; if (alamat >= Bk[j].gva && alamat < (u64)Bk[j].gva + Bk[j].n) { ada++; h_log("  alamat %x%08x: bekas memori %x (%d KiB, sifat %x), letak +%x, dibuang %d ms lalu\n", (u32)(alamat >> 32), (u32)alamat, Bk[j].gva, Bk[j].n >> 10, Bk[j].sifat, (u32)(alamat - Bk[j].gva), (u32)((t - Bk[j].waktu) / 1000)); } } if (!ada) h_log("  alamat %x%08x tidak pernah jadi memori (di antara %d yang terakhir dibuang)\n", (u32)(alamat >> 32), (u32)alamat, n < BEKAS ? n : BEKAS); }
static void buang(struct kartu *k, struct alok *a) { if (a->a.gva) { u32 j = (u32)InterlockedIncrement(&bk_n) - 1; j %= BEKAS; Bk[j].gva = a->a.gva; Bk[j].n = a->n; Bk[j].sifat = a->a.sifat; Bk[j].waktu = h_waktu(); pt_lepas(&k->g.pt, a->a.gva, a->n); smmu_segarkan(&k->g); gva_kembali(k, a->a.gva, a->n); } k->st.buang++; ExFreePoolWithTag(a, TAG); }
NTSTATUS DdiCreateAllocation(IN_CONST_HANDLE h, INOUT_PDXGKARG_CREATEALLOCATION c) {
    pita(PT_BUAT, c->NumAllocations, c->pAllocationInfo[0].PrivateDriverDataSize);
    struct kartu *k = K(h); UINT i = 0; NTSTATUS s = STATUS_INVALID_PARAMETER;
    for (; i < c->NumAllocations; i++) {
        DXGK_ALLOCATIONINFO *d = &c->pAllocationInfo[i]; struct ysl_alokasi *p = d->pPrivateDriverData; if (!p || d->PrivateDriverDataSize < sizeof *p || p->tanda != YSL_TANDA || !p->ukuran || p->ukuran > 512u << 20) { h_log("permintaan memori tidak dikenal (%d byte)\n", d->PrivateDriverDataSize); goto gagal; }
        struct alok *a = ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof *a, TAG); if (!a) { s = STATUS_NO_MEMORY; goto gagal; }
        a->a = *p; a->n = (u32)RATA(p->ukuran, 4096ull); a->a.gva = gva_ambil(k, a->n); if (!a->a.gva) { ExFreePoolWithTag(a, TAG); s = STATUS_NO_MEMORY; goto gagal; } p->gva = a->a.gva; int seg = p->sifat & YA_LAYAR ? SEG_VR : SEG_AP;
        d->hAllocation = a; d->Size = a->n; d->Alignment = 0; d->PitchAlignedSize = 0; d->HintedBank.Value = 0; d->PreferredSegment.Value = 0; d->PreferredSegment.SegmentId0 = seg; d->SupportedReadSegmentSet = d->SupportedWriteSegmentSet = 1u << (seg - 1); d->EvictionSegmentSet = 0;
        d->MaximumRenamingListLength = 0; d->pAllocationUsageHint = NULL; d->Flags.Value = 0; d->Flags.CpuVisible = p->sifat & YA_CPU && (seg == SEG_AP || !(p->sifat & YA_BERSAMA));      /* aturan dxgmms1: yang dibagi hanya boleh terlihat CPU kalau melulu di aperture */ if (p->sifat & YA_PROGRAM) { d->Flags.CpuVisible = 0; d->Flags.ExistingSysMem = 1; }      /* harus dinyatakan driver; tanpa ini Windows memakai halaman kosongnya sendiri dan GPU membaca nol */ JEJAK("  buat memori %x: %d KiB sifat %x segmen %d%s\n", a->a.gva, a->n >> 10, p->sifat, seg, p->sifat & YA_PROGRAM ? ", milik program" : ""); d->AllocationPriority = seg == SEG_VR ? D3DDDI_ALLOCATIONPRIORITY_MAXIMUM : D3DDDI_ALLOCATIONPRIORITY_NORMAL; k->st.peta++;
    }
    return STATUS_SUCCESS;
gagal:
    while (i--) buang(k, c->pAllocationInfo[i].hAllocation);
    return s;
}
NTSTATUS DdiDestroyAllocation(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_DESTROYALLOCATION d) { struct kartu *k = K(h); for (UINT i = 0; i < d->NumAllocations; i++) { struct alok *a = d->pAllocationList[i]; JEJAK("  buang memori %x\n", a->a.gva); static int kali; if (kali++ < 3) pemanggil("buang"); ExAcquireFastMutex(&k->kunci_tampil); if (k->tampil_alok == a) k->tampil_alok = NULL; ExReleaseFastMutex(&k->kunci_tampil); buang(k, a); } return STATUS_SUCCESS; }
NTSTATUS DdiDescribeAllocation(IN_CONST_HANDLE h, INOUT_PDXGKARG_DESCRIBEALLOCATION d) { (void)h; JEJAK("  jelaskan memori\n"); static int kali; if (kali++ < 3) pemanggil("jelaskan"); struct alok *a = d->hAllocation; d->Width = a->a.lebar; d->Height = a->a.tinggi; d->Format = a->a.format; d->MultisampleMethod.NumSamples = d->MultisampleMethod.NumQualityLevels = 0; d->RefreshRate.Numerator = a->a.segar ? a->a.segar : 60; d->RefreshRate.Denominator = 1; d->PrivateDriverFormatAttribute = 0; return STATUS_SUCCESS; }
static struct alok *alok_dari(struct kartu *k, const DXGKARGCB_GETHANDLEDATA *g) {
#if DXGKDDI_INTERFACE_VERSION >= 0x5023      /* driver 2.0: GetHandleData selalu kosong, harus diambil lalu dilepas. Isinya tetap sah sampai DdiDestroyAllocation */
    DXGKARGCB_RELEASEHANDLEDATA l = {NULL, DXGK_HANDLE_ALLOCATION}; struct alok *a = k->dx.DxgkCbAcquireHandleData(g, &l.ReleaseHandle); if (a) k->dx.DxgkCbReleaseHandleData(l); return a;
#else
    return k->dx.DxgkCbGetHandleData(g);
#endif
}
NTSTATUS DdiOpenAllocation(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_OPENALLOCATION o) {
    static int kali; if (kali++ < 3) pemanggil("buka");
    struct konteks *d = h; for (UINT i = 0; i < o->NumAllocations; i++) {
        struct buka *b = ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof *b, TAG); if (!b) { while (i--) ExFreePoolWithTag(o->pOpenAllocation[i].hDeviceSpecificAllocation, TAG); return STATUS_NO_MEMORY; }
        DXGKARGCB_GETHANDLEDATA g; RtlZeroMemory(&g, sizeof g); g.hObject = o->pOpenAllocation[i].hAllocation; g.Type = DXGK_HANDLE_ALLOCATION; b->a = alok_dari(d->k, &g); b->h = o->pOpenAllocation[i].hAllocation; JEJAK("  buka memori %x, data %d byte\n", b->a ? b->a->a.gva : 0, o->pOpenAllocation[i].PrivateDriverDataSize);
        if (b->a && o->pOpenAllocation[i].pPrivateDriverData && o->pOpenAllocation[i].PrivateDriverDataSize >= sizeof(struct ysl_alokasi)) *(struct ysl_alokasi *)o->pOpenAllocation[i].pPrivateDriverData = b->a->a;      /* pembuka lain juga mendapat alamat GPU-nya */
        o->pOpenAllocation[i].hDeviceSpecificAllocation = b;
    }
    return STATUS_SUCCESS;
}
NTSTATUS DdiCloseAllocation(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_CLOSEALLOCATION c) { (void)h; for (UINT i = 0; i < c->NumAllocations; i++) ExFreePoolWithTag(c->pOpenHandleList[i], TAG); return STATUS_SUCCESS; }

/* ---- pekerjaan halaman: dicatat dulu, dikerjakan utas antrean sesuai urutan ---- */
static void *catat(IN_PDXGKARG_BUILDPAGINGBUFFER p, u32 n, int jenis, struct alok *a) {
    n = RATA(n, 8u); if (p->DmaBufferPrivateDataSize < n || p->DmaSize < 16) return NULL;
    struct kerja *j = p->pDmaBufferPrivateData; RtlZeroMemory(j, n); j->jenis = (u16)jenis; j->panjang = n; j->a = a; p->pDmaBufferPrivateData = (u8 *)j + n; p->DmaBufferPrivateDataSize -= n; RtlZeroMemory(p->pDmaBuffer, 16); p->pDmaBuffer = (u8 *)p->pDmaBuffer + 16; return j;
}
NTSTATUS DdiBuildPagingBuffer(IN_CONST_HANDLE h, IN_PDXGKARG_BUILDPAGINGBUFFER p) {
    (void)h; static int sekali; JEJAK("  halaman: kerja %d\n", p->Operation);
    switch (p->Operation) {
    case DXGK_OPERATION_MAP_APERTURE_SEGMENT: {
        struct alok *a = p->MapApertureSegment.hAllocation; if (!a || p->MapApertureSegment.SegmentId != SEG_AP) return STATUS_SUCCESS;      /* DMA buffer milik Windows: tidak pernah dibaca GPU */
        u32 total = (u32)p->MapApertureSegment.NumberOfPages, dari = p->MultipassOffset; const PFN_NUMBER *f = MmGetMdlPfnArray(p->MapApertureSegment.pMdl) + p->MapApertureSegment.MdlOffset;
        while (dari < total) {
            u32 muat = p->DmaBufferPrivateDataSize > sizeof(struct k_pasang) + 16 ? (p->DmaBufferPrivateDataSize - (u32)sizeof(struct k_pasang) - 8) / 4 : 0, n = total - dari < muat ? total - dari : muat; struct k_pasang *j = n ? catat(p, (u32)sizeof(struct k_pasang) + 4 * n, K_PASANG, a) : NULL;
            if (!j) { p->MultipassOffset = dari; return STATUS_GRAPHICS_INSUFFICIENT_DMA_BUFFER; }
            j->ap = (LONG_PTR)p->MapApertureSegment.OffsetInPages - p->MapApertureSegment.MdlOffset; j->hal = p->MapApertureSegment.MdlOffset + dari; j->k.n = 0; j->sisa = n; for (u32 i = 0; i < n; i++) j->pfn[i] = (u32)f[dari + i]; dari += n;
        }
        p->MultipassOffset = 0; return STATUS_SUCCESS; }
    case DXGK_OPERATION_UNMAP_APERTURE_SEGMENT: {
        struct alok *a = p->UnmapApertureSegment.hAllocation; if (!a || p->UnmapApertureSegment.SegmentId != SEG_AP) return STATUS_SUCCESS;
        struct k_lepas *j = catat(p, sizeof *j, K_LEPAS, a); if (!j) return STATUS_GRAPHICS_INSUFFICIENT_DMA_BUFFER; j->ap = (LONG_PTR)p->UnmapApertureSegment.OffsetInPages; j->banyak = (u32)p->UnmapApertureSegment.NumberOfPages; return STATUS_SUCCESS; }
    case DXGK_OPERATION_FILL: {
        if (p->Fill.Destination.SegmentId != SEG_VR) { if (sekali++ < 5) h_log("isi segmen %d diabaikan\n", p->Fill.Destination.SegmentId); return STATUS_SUCCESS; }
        struct k_isi *j = catat(p, sizeof *j, K_ISI, p->Fill.hAllocation); if (!j) return STATUS_GRAPHICS_INSUFFICIENT_DMA_BUFFER; j->vr = (u64)p->Fill.Destination.SegmentAddress.QuadPart; j->n = (u32)p->Fill.FillSize; j->pola = p->Fill.FillPattern; return STATUS_SUCCESS; }
    case DXGK_OPERATION_TRANSFER: {
        int ke = p->Transfer.Destination.SegmentId == SEG_VR, dari = p->Transfer.Source.SegmentId == SEG_VR; if (ke == dari) { h_log("pindah %d -> %d tidak didukung\n", p->Transfer.Source.SegmentId, p->Transfer.Destination.SegmentId); return STATUS_SUCCESS; }
        struct k_pindah *j = catat(p, sizeof *j, K_PINDAH, p->Transfer.hAllocation); if (!j) return STATUS_GRAPHICS_INSUFFICIENT_DMA_BUFFER;
        j->keluar = dari; j->vr = (u64)(dari ? p->Transfer.Source.SegmentAddress.QuadPart : p->Transfer.Destination.SegmentAddress.QuadPart); j->mdl = dari ? p->Transfer.Destination.pMdl : p->Transfer.Source.pMdl; j->mdl_hal = p->Transfer.MdlOffset; j->geser = p->Transfer.TransferOffset; j->n = (u32)p->Transfer.TransferSize; return STATUS_SUCCESS; }
    case DXGK_OPERATION_DISCARD_CONTENT: return STATUS_SUCCESS;
    default: if (sekali++ < 20) h_log("pekerjaan halaman jenis %d diabaikan\n", p->Operation); return STATUS_SUCCESS;
    }
}
static u8 *vr_cpu(struct kartu *k, u64 fisik, u32 n) { return fisik >= k->vr_fisik && fisik + n <= k->vr_fisik + k->vr_n ? k->vr + (fisik - k->vr_fisik) : NULL; }
void mem_kerjakan(struct kartu *k, const struct kerja *j) {      /* GPU sedang diam; PASSIVE_LEVEL */
    switch (j->jenis) {
    case K_PASANG: { const struct k_pasang *p = (const void *)j; struct alok *a = j->a; int r = 0; if ((u64)(p->hal + p->sisa) << 12 > a->n) { h_log("pasang melewati ujung: %d + %d halaman dari %d\n", p->hal, p->sisa, a->n >> 12); break; }
        for (u32 i = 0; i < p->sisa && !r; i++) r = pt_petakan(&k->g.pt, a->a.gva + ((p->hal + i) << 12), (u64)p->pfn[i] << 12, 4096, a->a.sifat & YA_BACA_GPU ? PT_BACA : PT_TULIS); if (r) { h_log("pasang gagal %d\n", r); k->st.galat++; } a->ap_awal = p->ap; a->ap_ada = 1; smmu_segarkan(&k->g); break; }
    case K_LEPAS: { const struct k_lepas *p = (const void *)j; struct alok *a = j->a; LONG_PTR h0 = p->ap - a->ap_awal; if (!a->ap_ada || h0 < 0 || (u64)(h0 + p->banyak) << 12 > a->n) { h_log("lepas aneh: %d + %d halaman\n", (int)h0, p->banyak); break; } pt_lepas(&k->g.pt, a->a.gva + (u32)(h0 << 12), p->banyak << 12); smmu_segarkan(&k->g); break; }
    case K_ISI: { const struct k_isi *p = (const void *)j; u32 *t = (u32 *)vr_cpu(k, p->vr, p->n); if (!t) { h_log("isi di luar segmen %x\n", (u32)p->vr); break; } for (u32 i = 0; i < p->n / 4; i++) t[i] = p->pola; sinkron(); break; }
    case K_PINDAH: { const struct k_pindah *p = (const void *)j; u8 *t = vr_cpu(k, p->vr, p->n); int sudah = p->mdl->MdlFlags & MDL_MAPPED_TO_SYSTEM_VA; u8 *s = MmGetSystemAddressForMdlSafe(p->mdl, HighPagePriority | MdlMappingNoExecute); if (!t || !s) { h_log("pindah gagal: %x %p\n", (u32)p->vr, s); k->st.galat++; break; }
        u8 *q = s + ((SIZE_T)p->mdl_hal << 12); if (p->keluar) RtlCopyMemory(q, t, p->n); else RtlCopyMemory(t, q, p->n); sinkron(); if (!sudah) MmUnmapLockedPages(s, p->mdl); break; }
    }
}
int mem_vr(struct kartu *k, struct alok *a, u64 fisik) {      /* gambar layar: alamat GPU tetapnya diarahkan ke tempatnya sekarang di segmen berurutan */
    if (a->vr == fisik) return 0; if (!vr_cpu(k, fisik, a->n)) { h_log("letak gambar layar aneh %x\n", (u32)fisik); return -1; }
    if (a->vr) (void)kirim_diam(k, 2000); int r = pt_petakan(&k->g.pt, a->a.gva, fisik, a->n, PT_TULIS); smmu_segarkan(&k->g); a->vr = fisik; return r;
}
void mem_intip(struct kartu *k, u32 gva, u32 kata, const char *n) {      /* untuk mencari kesalahan: isi memori lewat tabel halaman GPU, jadi persis yang dibaca GPU */
    u64 f = pt_cari(&k->g.pt, gva & ~4095u); if (!f) { h_log("    %s %x: tidak terpasang\n", n, gva); return; } PMDL d = IoAllocateMdl(NULL, 4096, FALSE, FALSE, NULL); if (!d) return; *MmGetMdlPfnArray(d) = (PFN_NUMBER)(f >> 12); d->MdlFlags |= MDL_PAGES_LOCKED;
    volatile u32 *v = MmMapLockedPagesSpecifyCache(d, KernelMode, MmWriteCombined, NULL, FALSE, NormalPagePriority | MdlMappingNoExecute); if (v) { u32 i = (gva & 4095) / 4; h_log("    %s %x+%d di %x%08x:", n, gva, kata, (u32)(f >> 32), (u32)f); for (u32 j = 0; j < kata && j < 12 && i + j < 1024; j++) h_log(" %08x", v[i + j]); h_log("\n"); MmUnmapLockedPages((void *)v, d); } IoFreeMdl(d);
}
u32 mem_baca(struct kartu *k, u32 gva, u32 *ke, u32 kata) {      /* menyalin isi memori lewat tabel halaman GPU -> banyak kata yang terbaca */
    PMDL d = IoAllocateMdl(NULL, 4096, FALSE, FALSE, NULL); u32 n = 0; if (!d) return 0;
    while (n < kata) { u32 a = gva + 4 * n, m = (4096 - (a & 4095)) / 4; u64 f = pt_cari(&k->g.pt, a & ~4095u); if (m > kata - n) m = kata - n; if (!f) break; MmInitializeMdl(d, NULL, 4096); *MmGetMdlPfnArray(d) = (PFN_NUMBER)(f >> 12); d->MdlFlags |= MDL_PAGES_LOCKED;
        volatile u32 *v = MmMapLockedPagesSpecifyCache(d, KernelMode, MmWriteCombined, NULL, FALSE, NormalPagePriority | MdlMappingNoExecute); if (!v) break; for (u32 i = 0; i < m; i++) ke[n + i] = v[(a & 4095) / 4 + i]; MmUnmapLockedPages((void *)v, d); n += m; }
    IoFreeMdl(d); return n;
}
void *mem_cpu(struct kartu *k, struct alok *a, PMDL *m) {      /* hanya mode palsu: isi memori dilihat CPU lewat tabel halaman GPU */
    *m = NULL; if (a->vr) return vr_cpu(k, a->vr, a->n); PMDL d = IoAllocateMdl(NULL, a->n, FALSE, FALSE, NULL); if (!d) return NULL; PPFN_NUMBER f = MmGetMdlPfnArray(d); u32 i = 0;
    for (; i < a->n >> 12; i++) { u64 q = pt_cari(&k->g.pt, a->a.gva + (i << 12)); if (!q) { IoFreeMdl(d); return NULL; } f[i] = (PFN_NUMBER)(q >> 12); }
    d->MdlFlags |= MDL_PAGES_LOCKED; void *v = MmMapLockedPagesSpecifyCache(d, KernelMode, MmWriteCombined, NULL, FALSE, NormalPagePriority | MdlMappingNoExecute); if (!v) { IoFreeMdl(d); return NULL; } *m = d; return v;
}
void mem_cpu_lepas(void *va, PMDL m) { if (m) { MmUnmapLockedPages(va, m); IoFreeMdl(m); } }
