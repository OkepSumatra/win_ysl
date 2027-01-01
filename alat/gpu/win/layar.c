/* Layar HP untuk yslgpu.sys: satu panel tetap, satu mode, gambar diganti lewat register MDP5. Lihat yslgpu.h.
   SPDX-License-Identifier: GPL-2.0-only. Urutan VidPN mengikuti contoh Microsoft (graphics-driver-samples, Vc4Display.cpp, MIT). */
#include "yslgpu.h"
#define K(h) ((struct kartu *)(h))
#define MDP 0x01A01000u
enum { M_SELA_NYALA = 0x10, M_SELA = 0x14, M_SELA_HAPUS = 0x18, SELA_VSYNC = 1 << 27 };      /* INTF1 = panel DSI */

/* ---- alamat gambar ---- */
void layar_alamat(struct kartu *k, u64 fisik) {      /* sampai tingkat interupsi */
    InterlockedExchange64(&k->tampil, (LONG64)fisik); if (k->palsu || !k->pipa) return;
    wr(k->pipa + 0x14, (u32)fisik); wr(k->pipa + 0x24, k->pitch); sinkron(); wr(k->ctl + 0x18, k->bit_pipa | 1u << 17);      /* berlaku di vsync berikutnya */
}
static BOOLEAN kabari_vsync(PVOID p) {
    struct kartu *k = p; DXGKARGCB_NOTIFY_INTERRUPT_DATA d; RtlZeroMemory(&d, sizeof d); d.InterruptType = DXGK_INTERRUPT_CRTC_VSYNC; d.CrtcVsync.VidPnTargetId = 0; d.CrtcVsync.PhysicalAddress.QuadPart = k->tampil; d.CrtcVsync.PhysicalAdapterMask = 1; d.Flags.ValidPhysicalAdapterMask = TRUE;
    k->st.vsync++; pita(PT_VSYNC, (u32)d.CrtcVsync.PhysicalAddress.QuadPart, 0); k->dx.DxgkCbNotifyInterrupt(k->dx.DeviceHandle, &d); k->dx.DxgkCbQueueDpc(k->dx.DeviceHandle); return TRUE;
}
/* Jalur interupsi 104 dipakai bersama seluruh blok layar. Yang bukan vsync (misalnya sisa DSI dari bootloader) dibungkam, supaya jalurnya tidak menyala terus dan membuat Windows membeku. */
static int bungkam(struct kartu *k) { if (!k->mdss || !k->dsi) return 0; u32 h = rd(k->mdss + 0x10); if (!(h & ~1u)) return 0; static int n; if (n++ < 10) h_log("interupsi layar lain: %x, DSI %x\n", h, rd(k->dsi + 0x110)); wr(k->dsi + 0x110, 0x11110101); sinkron(); return 1; }
int layar_sela(struct kartu *k) { if (!k->mdp) return 0; u32 s = rd(k->mdp + M_SELA) & rd(k->mdp + M_SELA_NYALA); if (!s) return bungkam(k); wr(k->mdp + M_SELA_HAPUS, s); if (s & SELA_VSYNC && k->vsync_nyala) kabari_vsync(k); return 1; }
void layar_peta(struct kartu *k) { k->mdp = h_peta(MDP, 0x100); k->mdss = h_peta(0x01A00000, 0x20); k->dsi = h_peta(0x01A94000, 0x200); if (!k->mdp) return; h_log("interupsi layar tertinggal: blok %x, MDP nyala %x status %x, DSI %x\n", k->mdss ? rd(k->mdss + 0x10) : 0, rd(k->mdp + M_SELA_NYALA), rd(k->mdp + M_SELA), k->dsi ? rd(k->dsi + 0x110) : 0); layar_bungkam(k); }
void layar_bungkam(struct kartu *k) { wr(k->mdp + M_SELA_NYALA, 0); wr(k->mdp + M_SELA_HAPUS, ~0u); if (k->dsi) wr(k->dsi + 0x110, 0x11110101); sinkron(); }
static KDEFERRED_ROUTINE detak;
static void detak(PKDPC d, PVOID p, PVOID a, PVOID b) {      /* tanpa interupsi layar: vsync dari pewaktu. Di mode palsu gambarnya juga disalin ke layar asli */
    struct kartu *k = p; (void)d; (void)a; (void)b; static int n; if (k->palsu && k->visibel && n++ % 12 == 0) { InterlockedExchange(&k->tampilkan, 1); KeSetEvent(&k->ada, IO_NO_INCREMENT, FALSE); }
    if (k->vsync_nyala) { BOOLEAN r; if (!NT_SUCCESS(k->dx.DxgkCbSynchronizeExecution(k->dx.DeviceHandle, kabari_vsync, k, 0, &r))) { KIRQL q; KeRaiseIrql(HIGH_LEVEL - 2, &q); kabari_vsync(k); KeLowerIrql(q); } }
}
void layar_palsu(struct kartu *k) {      /* utas antrean: gambar yang sedang ditampilkan disalin ke layar asli emulator */
    PMDL m = NULL; ExAcquireFastMutex(&k->kunci_tampil); struct alok *a = k->tampil_alok; u64 f = (u64)k->tampil; u8 *s = !a || !k->pos_va ? NULL : f >= k->vr_fisik && f + a->n <= k->vr_fisik + k->vr_n ? k->vr + (f - k->vr_fisik) : mem_cpu(k, a, &m); if (s) { for (u32 y = 0; y < k->tinggi && y < a->a.tinggi; y++) RtlCopyMemory(k->pos_va + (SIZE_T)y * k->pos.Pitch, s + (SIZE_T)y * a->a.pitch, (a->a.lebar < k->lebar ? a->a.lebar : k->lebar) * 4); mem_cpu_lepas(s, m); } ExReleaseFastMutex(&k->kunci_tampil);
}
NTSTATUS layar_mulai(struct kartu *k) {
    NTSTATUS s = k->dx.DxgkCbAcquirePostDisplayOwnership(k->dx.DeviceHandle, &k->pos); h_log("layar warisan: %x, %dx%d baris %d format %d di %x, sasaran %d\n", s, k->pos.Width, k->pos.Height, k->pos.Pitch, k->pos.ColorFormat, (u32)k->pos.PhysicAddress.QuadPart, k->pos.TargetId);
    if (!NT_SUCCESS(s) || !k->pos.Width) { if (k->palsu) return STATUS_UNSUCCESSFUL; k->pos.Width = 720; k->pos.Height = 1440; k->pos.Pitch = 2880; k->pos.ColorFormat = D3DDDIFMT_X8R8G8B8; k->pos.PhysicAddress.QuadPart = 0x90000000; k->pos.TargetId = 0; }
    k->lebar = k->pos.Width; k->tinggi = k->pos.Height; k->pitch = ((k->lebar + 63) & ~63u) * 4; k->tampil = k->pos.PhysicAddress.QuadPart; k->visibel = 1;
    k->pos_va = MmMapIoSpaceEx(k->pos.PhysicAddress, (SIZE_T)k->pos.Pitch * k->tinggi, PAGE_READWRITE | PAGE_WRITECOMBINE);
    if (!k->palsu) {      /* pipa mana yang dipakai UEFI? yang alamatnya sama dengan layar warisan */
        /* hanya pipa yang ada di MSM8953 (RGB0, VIG0, RGB1, DMA0): membaca blok yang tidak ada menggantung bus dan membekukan HP */
        static const struct { u32 a, bit; } P[] = {{0x01A15000, 3}, {0x01A05000, 0}, {0x01A17000, 4}, {0x01A25000, 11}}; for (u32 i = 0; i < 4; i++) { u8 *p = h_peta(P[i].a, 0x200); if (p && rd(p + 0x14) == (u32)k->pos.PhysicAddress.QuadPart) { k->pipa = p; k->bit_pipa = 1u << P[i].bit; h_log("pipa layar %x, baris %d, format %x\n", P[i].a, rd(p + 0x24), rd(p + 0x30)); break; } }
        k->ctl = h_peta(0x01A02000, 0x100); if (!k->mdp) layar_peta(k); if (!k->pipa || !k->ctl || !k->mdp) { h_log("pipa layar tidak ketemu\n"); return STATUS_DEVICE_CONFIGURATION_ERROR; }
        for (int i = 0; i < 3; i++) { u32 l = 0; u8 *c = h_peta(0x01A02000 + 0x200 * i, 0x40); for (int j = 0; j < 6; j++) l |= rd(c + 4 * j); if (l & 0x3FFFFFFF) { k->ctl = c; h_log("pengatur layar %d, lapisan %x\n", i, l); break; } }
        layar_bungkam(k);
    }
    KeInitializeTimer(&k->detak); KeInitializeDpc(&k->detak_dpc, detak, k); return STATUS_SUCCESS;
}
void layar_detak(struct kartu *k, int nyala) { if (nyala && !k->detak_jalan) { LARGE_INTEGER t; t.QuadPart = -160000; k->detak_jalan = 1; KeSetTimerEx(&k->detak, t, 16, &k->detak_dpc); } else if (!nyala && k->detak_jalan) { KeCancelTimer(&k->detak); KeFlushQueuedDpcs(); k->detak_jalan = 0; } }
void layar_selesai(struct kartu *k) { layar_detak(k, 0); k->vsync_nyala = 0; if (k->mdp) wr(k->mdp + M_SELA_NYALA, 0); if (k->pos.Width) { u32 p = k->pitch; k->pitch = k->pos.Pitch; layar_alamat(k, (u64)k->pos.PhysicAddress.QuadPart); k->pitch = p; h_tunda(20000); } if (k->pos_va) { MmUnmapIoSpace(k->pos_va, (SIZE_T)k->pos.Pitch * k->tinggi); k->pos_va = NULL; } }

/* ---- panel ---- */
NTSTATUS DdiQueryChildRelations(IN_CONST_PVOID h, INOUT_PDXGK_CHILD_DESCRIPTOR c, IN_ULONG n) { (void)h; if (n < 2 * sizeof *c) return STATUS_BUFFER_TOO_SMALL; c->ChildDeviceType = TypeVideoOutput; c->ChildCapabilities.HpdAwareness = HpdAwarenessAlwaysConnected; c->ChildCapabilities.Type.VideoOutput.InterfaceTechnology = D3DKMDT_VOT_INTERNAL; c->ChildCapabilities.Type.VideoOutput.MonitorOrientationAwareness = D3DKMDT_MOA_NONE; c->ChildCapabilities.Type.VideoOutput.SupportsSdtvModes = FALSE; c->AcpiUid = 0; c->ChildUid = 0; return STATUS_SUCCESS; }
NTSTATUS DdiQueryChildStatus(IN_CONST_PVOID h, IN_PDXGK_CHILD_STATUS c, IN_BOOLEAN n) { (void)h; (void)n; if (c->Type == StatusConnection) { c->HotPlug.Connected = TRUE; return STATUS_SUCCESS; } return STATUS_NOT_SUPPORTED; }
NTSTATUS DdiQueryDeviceDescriptor(IN_CONST_PVOID h, IN_ULONG u, INOUT_PDXGK_DEVICE_DESCRIPTOR d) { (void)h; (void)u; (void)d; return STATUS_GRAPHICS_CHILD_DESCRIPTOR_NOT_SUPPORTED; }

/* ---- VidPN: satu sumber, satu sasaran, satu mode ---- */
static void sinyal(struct kartu *k, D3DKMDT_VIDEO_SIGNAL_INFO *v) { RtlZeroMemory(v, sizeof *v); v->VideoStandard = D3DKMDT_VSS_OTHER; v->TotalSize.cx = v->ActiveSize.cx = k->lebar; v->TotalSize.cy = v->ActiveSize.cy = k->tinggi; v->VSyncFreq.Numerator = 60000; v->VSyncFreq.Denominator = 1000; v->HSyncFreq.Numerator = 60 * k->tinggi; v->HSyncFreq.Denominator = 1; v->PixelRate = (SIZE_T)60 * k->lebar * k->tinggi; v->ScanLineOrdering = D3DDDI_VSSLO_PROGRESSIVE; }
static NTSTATUS susunan(struct kartu *k, D3DKMDT_HVIDPN v, const DXGK_VIDPN_INTERFACE **i, D3DKMDT_HVIDPNTOPOLOGY *t, const DXGK_VIDPNTOPOLOGY_INTERFACE **ti) { NTSTATUS s = k->dx.DxgkCbQueryVidPnInterface(v, DXGK_VIDPN_INTERFACE_VERSION_V1, i); return NT_SUCCESS(s) ? (*i)->pfnGetTopology(v, t, ti) : s; }
NTSTATUS DdiIsSupportedVidPn(IN_CONST_HANDLE h, INOUT_PDXGKARG_ISSUPPORTEDVIDPN p) {
    struct kartu *k = K(h); p->IsVidPnSupported = FALSE; if (!p->hDesiredVidPn) { p->IsVidPnSupported = TRUE; return STATUS_SUCCESS; }
    const DXGK_VIDPN_INTERFACE *i; D3DKMDT_HVIDPNTOPOLOGY t; const DXGK_VIDPNTOPOLOGY_INTERFACE *ti; NTSTATUS s = susunan(k, p->hDesiredVidPn, &i, &t, &ti); if (!NT_SUCCESS(s)) return s; SIZE_T n; s = ti->pfnGetNumPaths(t, &n); if (!NT_SUCCESS(s)) return s;
    if (!n) { p->IsVidPnSupported = TRUE; return STATUS_SUCCESS; } if (n != 1) return STATUS_SUCCESS; const D3DKMDT_VIDPN_PRESENT_PATH *j; s = ti->pfnAcquireFirstPathInfo(t, &j); if (s != STATUS_SUCCESS) return s;
    p->IsVidPnSupported = j->VidPnSourceId == 0 && j->VidPnTargetId == 0; JEJAK("  jalur didukung? %d (sumber %d sasaran %d putar %d skala %d)\n", p->IsVidPnSupported, j->VidPnSourceId, j->VidPnTargetId, j->ContentTransformation.Rotation, j->ContentTransformation.Scaling); ti->pfnReleasePathInfo(t, j); return STATUS_SUCCESS;
}
NTSTATUS DdiRecommendFunctionalVidPn(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_RECOMMENDFUNCTIONALVIDPN_CONST p) { (void)h; (void)p; return STATUS_GRAPHICS_NO_RECOMMENDED_FUNCTIONAL_VIDPN; }
static NTSTATUS sumber(struct kartu *k, D3DKMDT_HVIDPN v, const DXGK_VIDPN_INTERFACE *i, UINT id) {      /* pasang daftar mode sumber kalau belum ada yang disematkan */
    D3DKMDT_HVIDPNSOURCEMODESET m; const DXGK_VIDPNSOURCEMODESET_INTERFACE *mi; const D3DKMDT_VIDPN_SOURCE_MODE *q = NULL; NTSTATUS s = i->pfnAcquireSourceModeSet(v, id, &m, &mi); if (NT_SUCCESS(s) && m) { NTSTATUS r = mi->pfnAcquirePinnedModeInfo(m, &q); if (r == STATUS_SUCCESS && q) { mi->pfnReleaseModeInfo(m, q); i->pfnReleaseSourceModeSet(v, m); return STATUS_SUCCESS; } i->pfnReleaseSourceModeSet(v, m); }
    s = i->pfnCreateNewSourceModeSet(v, id, &m, &mi); if (!NT_SUCCESS(s)) return s; static const D3DDDIFORMAT F[] = {D3DDDIFMT_A8R8G8B8, D3DDDIFMT_X8R8G8B8};
    for (int f = 0; f < 2; f++) { D3DKMDT_VIDPN_SOURCE_MODE *n; s = mi->pfnCreateNewModeInfo(m, &n); if (!NT_SUCCESS(s)) break; UINT nomor = n->Id; RtlZeroMemory(n, sizeof *n); n->Id = nomor; n->Type = D3DKMDT_RMT_GRAPHICS; n->Format.Graphics.PrimSurfSize.cx = n->Format.Graphics.VisibleRegionSize.cx = k->lebar; n->Format.Graphics.PrimSurfSize.cy = n->Format.Graphics.VisibleRegionSize.cy = k->tinggi; n->Format.Graphics.Stride = k->pitch; n->Format.Graphics.PixelFormat = F[f]; n->Format.Graphics.ColorBasis = D3DKMDT_CB_SCRGB; n->Format.Graphics.PixelValueAccessMode = D3DKMDT_PVAM_DIRECT;
        s = mi->pfnAddMode(m, n); if (!NT_SUCCESS(s)) { mi->pfnReleaseModeInfo(m, n); if (s != STATUS_GRAPHICS_MODE_ALREADY_IN_MODESET) break; s = STATUS_SUCCESS; } }
    if (NT_SUCCESS(s)) s = i->pfnAssignSourceModeSet(v, id, m); if (!NT_SUCCESS(s)) i->pfnReleaseSourceModeSet(v, m); return s;
}
static NTSTATUS sasaran(struct kartu *k, D3DKMDT_HVIDPN v, const DXGK_VIDPN_INTERFACE *i, UINT id) {
    D3DKMDT_HVIDPNTARGETMODESET m; const DXGK_VIDPNTARGETMODESET_INTERFACE *mi; const D3DKMDT_VIDPN_TARGET_MODE *q = NULL; NTSTATUS s = i->pfnAcquireTargetModeSet(v, id, &m, &mi); if (NT_SUCCESS(s) && m) { NTSTATUS r = mi->pfnAcquirePinnedModeInfo(m, &q); if (r == STATUS_SUCCESS && q) { mi->pfnReleaseModeInfo(m, q); i->pfnReleaseTargetModeSet(v, m); return STATUS_SUCCESS; } i->pfnReleaseTargetModeSet(v, m); }
    s = i->pfnCreateNewTargetModeSet(v, id, &m, &mi); if (!NT_SUCCESS(s)) return s; D3DKMDT_VIDPN_TARGET_MODE *n; s = mi->pfnCreateNewModeInfo(m, &n);
    if (NT_SUCCESS(s)) { sinyal(k, &n->VideoSignalInfo); n->Preference = D3DKMDT_MP_PREFERRED; s = mi->pfnAddMode(m, n); if (!NT_SUCCESS(s)) { mi->pfnReleaseModeInfo(m, n); if (s == STATUS_GRAPHICS_MODE_ALREADY_IN_MODESET) s = STATUS_SUCCESS; } }
    if (NT_SUCCESS(s)) s = i->pfnAssignTargetModeSet(v, id, m); if (!NT_SUCCESS(s)) i->pfnReleaseTargetModeSet(v, m); return s;
}
NTSTATUS DdiEnumVidPnCofuncModality(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_ENUMVIDPNCOFUNCMODALITY_CONST p) {
    struct kartu *k = K(h); const DXGK_VIDPN_INTERFACE *i; D3DKMDT_HVIDPNTOPOLOGY t; const DXGK_VIDPNTOPOLOGY_INTERFACE *ti; NTSTATUS s = susunan(k, p->hConstrainingVidPn, &i, &t, &ti); if (!NT_SUCCESS(s)) return s; const D3DKMDT_VIDPN_PRESENT_PATH *j, *l; s = ti->pfnAcquireFirstPathInfo(t, &j); JEJAK("  daftar mode, poros %d, jalur pertama %x\n", p->EnumPivotType, s);
    while (s == STATUS_SUCCESS) {
        if (!(p->EnumPivotType == D3DKMDT_EPT_VIDPNSOURCE && p->EnumPivot.VidPnSourceId == j->VidPnSourceId)) s = sumber(k, p->hConstrainingVidPn, i, j->VidPnSourceId);
        if (NT_SUCCESS(s) && !(p->EnumPivotType == D3DKMDT_EPT_VIDPNTARGET && p->EnumPivot.VidPnTargetId == j->VidPnTargetId)) s = sasaran(k, p->hConstrainingVidPn, i, j->VidPnTargetId);
        if (NT_SUCCESS(s)) { D3DKMDT_VIDPN_PRESENT_PATH b = *j; int ganti = 0; if (p->EnumPivotType != D3DKMDT_EPT_SCALING && j->ContentTransformation.Scaling == D3DKMDT_VPPS_UNPINNED) { RtlZeroMemory(&b.ContentTransformation.ScalingSupport, sizeof b.ContentTransformation.ScalingSupport); b.ContentTransformation.ScalingSupport.Identity = 1; ganti = 1; }
            if (p->EnumPivotType != D3DKMDT_EPT_ROTATION && j->ContentTransformation.Rotation == D3DKMDT_VPPR_UNPINNED) { RtlZeroMemory(&b.ContentTransformation.RotationSupport, sizeof b.ContentTransformation.RotationSupport); b.ContentTransformation.RotationSupport.Identity = 1;
#if DXGKDDI_INTERFACE_VERSION >= 0x5023
                b.ContentTransformation.RotationSupport.Offset0 = 1;      /* wajib sejak WDDM 2.0: tanpa ini Windows berhenti dengan 0x113/0x1C */
#endif
                ganti = 1; } if (ganti) s = ti->pfnUpdatePathSupportInfo(t, &b); }
        if (!NT_SUCCESS(s)) { h_log("daftar mode: %x\n", s); ti->pfnReleasePathInfo(t, j); return s; } s = ti->pfnAcquireNextPathInfo(t, j, &l); ti->pfnReleasePathInfo(t, j); j = l;
    }
    return NT_SUCCESS(s) ? STATUS_SUCCESS : s;
}
NTSTATUS DdiCommitVidPn(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_COMMITVIDPN_CONST p) {
    struct kartu *k = K(h); const DXGK_VIDPN_INTERFACE *i; D3DKMDT_HVIDPNTOPOLOGY t; const DXGK_VIDPNTOPOLOGY_INTERFACE *ti; NTSTATUS s = susunan(k, p->hFunctionalVidPn, &i, &t, &ti); if (!NT_SUCCESS(s)) return s; SIZE_T n = 0; s = ti->pfnGetNumPaths(t, &n); if (!NT_SUCCESS(s)) return s; JEJAK("  pasang jalur: %d, sumber %d, sifat %x, memori %p\n", (int)n, p->AffectedVidPnSourceId, *(const UINT *)&p->Flags, p->hPrimaryAllocation);
    if (!n) { h_log("layar: tanpa jalur\n"); layar_detak(k, 0); return STATUS_SUCCESS; } D3DKMDT_HVIDPNSOURCEMODESET m; const DXGK_VIDPNSOURCEMODESET_INTERFACE *mi; s = i->pfnAcquireSourceModeSet(p->hFunctionalVidPn, p->AffectedVidPnSourceId, &m, &mi); if (!NT_SUCCESS(s)) return s; const D3DKMDT_VIDPN_SOURCE_MODE *q = NULL; s = mi->pfnAcquirePinnedModeInfo(m, &q);
    if (s == STATUS_SUCCESS && q) { h_log("layar: mode %dx%d format %d\n", q->Format.Graphics.PrimSurfSize.cx, q->Format.Graphics.PrimSurfSize.cy, q->Format.Graphics.PixelFormat); if (q->Format.Graphics.PrimSurfSize.cx != k->lebar || q->Format.Graphics.PrimSurfSize.cy != k->tinggi) s = STATUS_GRAPHICS_INVALID_VIDEO_PRESENT_SOURCE_MODE; mi->pfnReleaseModeInfo(m, q); }
    i->pfnReleaseSourceModeSet(p->hFunctionalVidPn, m); if (NT_SUCCESS(s)) { s = STATUS_SUCCESS; if (!k->ada_sela) layar_detak(k, 1); } return s;
}
NTSTATUS DdiUpdateActiveVidPnPresentPath(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_UPDATEACTIVEVIDPNPRESENTPATH_CONST p) { (void)h; (void)p; return STATUS_SUCCESS; }
NTSTATUS DdiRecommendMonitorModes(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_RECOMMENDMONITORMODES_CONST p) {
    struct kartu *k = K(h); JEJAK("  mode monitor\n"); D3DKMDT_MONITOR_SOURCE_MODE *m; NTSTATUS s = p->pMonitorSourceModeSetInterface->pfnCreateNewModeInfo(p->hMonitorSourceModeSet, &m); if (!NT_SUCCESS(s)) return s; sinyal(k, &m->VideoSignalInfo); m->Origin = D3DKMDT_MCO_DRIVER; m->Preference = D3DKMDT_MP_PREFERRED; m->ColorBasis = D3DKMDT_CB_SRGB; m->ColorCoeffDynamicRanges.FirstChannel = m->ColorCoeffDynamicRanges.SecondChannel = m->ColorCoeffDynamicRanges.ThirdChannel = m->ColorCoeffDynamicRanges.FourthChannel = 8;
    s = p->pMonitorSourceModeSetInterface->pfnAddMode(p->hMonitorSourceModeSet, m); if (!NT_SUCCESS(s)) { p->pMonitorSourceModeSetInterface->pfnReleaseModeInfo(p->hMonitorSourceModeSet, m); if (s != STATUS_GRAPHICS_MODE_ALREADY_IN_MODESET) return s; } return STATUS_SUCCESS;
}
NTSTATUS DdiQueryVidPnHWCapability(IN_CONST_HANDLE h, INOUT_PDXGKARG_QUERYVIDPNHWCAPABILITY p) { (void)h; RtlZeroMemory(&p->VidPnHWCaps, sizeof p->VidPnHWCaps); return STATUS_SUCCESS; }
NTSTATUS DdiSetVidPnSourceVisibility(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_SETVIDPNSOURCEVISIBILITY p) { JEJAK("  tampak %d\n", p->Visible); K(h)->visibel = p->Visible; return STATUS_SUCCESS; }
NTSTATUS DdiSetVidPnSourceAddress(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_SETVIDPNSOURCEADDRESS p) { struct kartu *k = K(h); pita(PT_LAYAR, (u32)p->PrimaryAddress.QuadPart, p->Flags.Value); JEJAK("  alamat layar: segmen %d, %x, sifat %x, memori %p\n", p->PrimarySegment, (u32)p->PrimaryAddress.QuadPart, p->Flags.Value, p->hAllocation); if (p->PrimarySegment != SEG_VR && !k->palsu) return STATUS_INVALID_PARAMETER; k->st.balik++; k->tampil_alok = p->hAllocation; if (p->hAllocation) k->pitch = ((struct alok *)p->hAllocation)->a.pitch; layar_alamat(k, (u64)p->PrimaryAddress.QuadPart); return STATUS_SUCCESS; }
NTSTATUS DdiGetScanLine(IN_CONST_HANDLE h, INOUT_PDXGKARG_GETSCANLINE p) { struct kartu *k = K(h); u64 t = h_waktu() % 16667; p->InVerticalBlank = t > 16000; p->ScanLine = (UINT)(t * k->tinggi / 16667); return STATUS_SUCCESS; }
NTSTATUS DdiControlInterrupt(IN_CONST_HANDLE h, IN_CONST_DXGK_INTERRUPT_TYPE j, IN_BOOLEAN nyala) {
    struct kartu *k = K(h); JEJAK("  interupsi %d -> %d\n", j, nyala); if (j != DXGK_INTERRUPT_CRTC_VSYNC) return STATUS_NOT_IMPLEMENTED; InterlockedExchange(&k->vsync_nyala, nyala); if (k->ada_sela && k->mdp) { wr(k->mdp + M_SELA_HAPUS, SELA_VSYNC); wr(k->mdp + M_SELA_NYALA, nyala ? SELA_VSYNC : 0); } else if (nyala) layar_detak(k, 1); return STATUS_SUCCESS;
}

/* ---- layar biru dan serah terima ke driver bawaan ---- */
NTSTATUS DdiSystemDisplayEnable(IN_CONST_PVOID h, IN_CONST_D3DDDI_VIDEO_PRESENT_TARGET_ID t, PDXGKARG_SYSTEM_DISPLAY_ENABLE_FLAGS f, OUT_PUINT l, OUT_PUINT g, D3DDDIFORMAT *m) { struct kartu *k = K(h); (void)t; (void)f; *l = k->lebar; *g = k->tinggi; *m = D3DDDIFMT_X8R8G8B8; return k->vr ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL; }
void DdiSystemDisplayWrite(IN_CONST_PVOID h, IN_PVOID s, UINT l, UINT t, UINT b, UINT x, UINT y) {
    struct kartu *k = K(h); u64 f = (u64)k->tampil; u8 *d = f >= k->vr_fisik && f < k->vr_fisik + k->vr_n ? k->vr + (f - k->vr_fisik) : k->pos_va; u32 p = d == k->pos_va ? k->pos.Pitch : k->pitch; if (!d) return; for (UINT i = 0; i < t && y + i < k->tinggi; i++) for (UINT j = 0; j < l && x + j < k->lebar; j++) ((volatile u32 *)(d + (SIZE_T)(y + i) * p))[x + j] = ((const u32 *)((const u8 *)s + (SIZE_T)i * b))[j];
    if (k->palsu && k->pos_va && d != k->pos_va) for (UINT i = 0; i < t && y + i < k->tinggi; i++) for (UINT j = 0; j < l && x + j < k->lebar; j++) ((volatile u32 *)(k->pos_va + (SIZE_T)(y + i) * k->pos.Pitch))[x + j] = ((const u32 *)((const u8 *)s + (SIZE_T)i * b))[j]; sinkron();
}
