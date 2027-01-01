/* yslgpu.sys: mulai, berhenti, kemampuan, interupsi. Lihat yslgpu.h. SPDX-License-Identifier: GPL-2.0-only */
#include "yslgpu.h"
#define K(h) ((struct kartu *)(h))
LONG jejak_sisa; UNICODE_STRING hal_berkas_catatan = RTL_CONSTANT_STRING(L"\\SystemRoot\\Temp\\yslgpu.log");
#define SERTA(nama, berkas) __asm__(".section .rdata,\"dr\"\n .balign 16\n .globl " #nama "\n" #nama ":\n .incbin \"" BAHAN "/" berkas "\"\n .globl " #nama "_z\n" #nama "_z:\n .text\n"); extern const u8 nama[], nama##_z[];
SERTA(fw_pm4, "a530_pm4.fw") SERTA(fw_pfp, "a530_pfp.fw") SERTA(fw_zap, "zap.bin")

NTSYSAPI PVOID NTAPI RtlPcToFileHeader(PVOID pc, PVOID *dasar);
NTSYSAPI USHORT NTAPI RtlCaptureStackBackTrace(ULONG lewati, ULONG banyak, PVOID *f, PULONG h);
void pemanggil(const char *n) {
    PVOID f[20]; if (jejak_sisa <= 0) return; USHORT m = RtlCaptureStackBackTrace(1, 20, f, NULL); h_log("  < %s, dipanggil dari:\n", n);
    for (USHORT i = 0; i < m; i++) { PVOID d = NULL; if (!RtlPcToFileHeader(f[i], &d) || !d) continue; u32 e = *(u32 *)((u8 *)d + 0x3C), u = *(u32 *)((u8 *)d + e + 0x50); h_log("     %x di gambar %x\n", (u32)((u8 *)f[i] - (u8 *)d), u); }      /* gambar = ukuran modul: cukup untuk mengenalinya */
}
/* ---- registry: penjaga jatuh dan pilihan ---- */
static HANDLE kunci(struct kartu *k) { HANDLE h = NULL; return NT_SUCCESS(IoOpenDeviceRegistryKey(k->pdo, PLUGPLAY_REGKEY_DEVICE, KEY_READ | KEY_WRITE, &h)) ? h : NULL; }
static u32 nilai(struct kartu *k, PCWSTR n, u32 baku) { HANDLE h = kunci(k); UNICODE_STRING u; RtlInitUnicodeString(&u, n); struct { KEY_VALUE_PARTIAL_INFORMATION i; u8 s[8]; } b; ULONG p; u32 v = baku; if (!h) return v; if (NT_SUCCESS(ZwQueryValueKey(h, &u, KeyValuePartialInformation, &b, sizeof b, &p)) && b.i.Type == REG_DWORD) v = *(u32 *)b.i.Data; ZwClose(h); return v; }
static void simpan(struct kartu *k, PCWSTR n, u32 v) { HANDLE h = kunci(k); UNICODE_STRING u; RtlInitUnicodeString(&u, n); if (!h) return; ZwSetValueKey(h, &u, 0, REG_DWORD, &v, 4); ZwFlushKey(h); ZwClose(h); }
void penjaga_aman(struct kartu *k) { if (k->aman || h_waktu() - k->sejak < 60000000) return; k->aman = 1; simpan(k, L"Mencoba", 0); h_log("satu menit tanpa masalah\n"); }      /* utas penulis, PASSIVE_LEVEL */
/* Tegangan CX dan MX (mV, dibaca dari PMIC; prosesor daya yang mengaturnya). Waktu boot belum tentu setinggi yang diperlukan 400 MHz ke atas: driver Wi-Fi baru memintanya kemudian. */
#define CX_CUKUP 740u
void tegangan_pantau(struct kartu *k) {
    static u32 lama; static u64 sebelum; u64 kini = h_waktu(); if (k->palsu || (lama >= CX_CUKUP && kini - sebelum < 10000000)) return; sebelum = kini; pita(PT_PMIC, 0, 0); int a = spmi_siap(1, 0x17), b = spmi_siap(1, 0x26); int c0 = spmi_baca(a, 0x40), c1 = spmi_baca(a, 0x41), m0 = spmi_baca(b, 0x40), m1 = spmi_baca(b, 0x41); pita(PT_PMIC_Z, (u32)(c0 | c1 << 8), (u32)(m0 | m1 << 8)); if ((c0 | c1 | m0 | m1) < 0) return;      /* saluran sedang dipakai yang lain: coba lagi nanti */
    u32 cx = (u32)(c0 | c1 << 8), mx = (u32)(m0 | m1 << 8); if (cx < 300 || cx > 1300) return;      /* salah baca: pernah 16 mV */
    if (cx != lama) { lama = cx; h_log("tegangan CX %d mV, MX %d mV\n", cx, mx); } u32 boleh = cx >= CX_CUKUP && cx < 1300 ? k->mhz : k->mhz < 133 ? k->mhz : 133; if (boleh != k->mhz_boleh) { k->mhz_boleh = boleh; h_log("clock GPU paling tinggi sekarang %d MHz\n", boleh); }
}
int milik_windows(u64 awal, u64 akhir) { PHYSICAL_MEMORY_RANGE *r = MmGetPhysicalMemoryRanges(); int ya = 0; if (!r) return 1; for (int i = 0; r[i].NumberOfBytes.QuadPart; i++) { u64 a = (u64)r[i].BaseAddress.QuadPart, z = a + (u64)r[i].NumberOfBytes.QuadPart; if (a < akhir && z > awal) ya = 1; } ExFreePool(r); return ya; }

/* Windows menyambungkan interupsi sebelum StartDevice: sumber yang tertinggal menyala dari bootloader harus sudah bisa dibungkam saat itu, kalau tidak prosesornya berputar di sana selamanya. */
static NTSTATUS DdiAddDevice(IN_CONST_PDEVICE_OBJECT p, OUT_PPVOID o) { struct kartu *k = ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof *k, TAG); if (!k) return STATUS_NO_MEMORY; k->pdo = p; k->palsu = (int)nilai(k, L"Palsu", 0); if (!k->palsu) layar_peta(k); *o = k; return STATUS_SUCCESS; }
static NTSTATUS DdiRemoveDevice(IN_CONST_PVOID h) { ExFreePoolWithTag(h, TAG); return STATUS_SUCCESS; }
/* Mematikan rel GPU selagi penangan interupsi di prosesor lain membaca registernya = akses ke perangkat mati = layar biru. Jadi izinnya dicabut di tingkat interupsi dulu. */
static BOOLEAN cabut_isr(PVOID p) { ((struct kartu *)p)->gpu_isr = 0; return TRUE; }
void gpu_isr_atur(struct kartu *k, int boleh) { BOOLEAN b; if (boleh) { InterlockedExchange(&k->gpu_isr, 1); return; } if (!NT_SUCCESS(k->dx.DxgkCbSynchronizeExecution(k->dx.DeviceHandle, cabut_isr, k, 0, &b))) { InterlockedExchange(&k->gpu_isr, 0); h_tunda(1000); } }
static void bongkar(struct kartu *k) { layar_selesai(k); kirim_selesai(k); gpu_isr_atur(k, 0); if (k->gpu && k->g.gcc) { KAFFINITY u = KeSetSystemAffinityThreadEx(1); gpu_padam(&k->g); KeRevertToUserAffinityThreadEx(u); } k->gpu = 0; mem_selesai(k); if (!k->ada_sela) (void)ExSetTimerResolution(0, FALSE); k->jalan = 0; }
/* Uji di HP: dengan Tunggu=1 driver hanya mau menyala kalau kunci HKLM\SOFTWARE\YslGpuIzin ada. Kunci itu dibuat "volatile" dari PC, jadi hilang setiap kali Windows menyala: kalau uji membekukan HP, satu restart sudah cukup. */
static int izin(void) { UNICODE_STRING u = RTL_CONSTANT_STRING(L"\\Registry\\Machine\\SOFTWARE\\YslGpuIzin"); OBJECT_ATTRIBUTES o; InitializeObjectAttributes(&o, &u, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL); HANDLE h; if (!NT_SUCCESS(ZwOpenKey(&h, KEY_READ, &o))) return 0; ZwClose(h); return 1; }
/* Penjaga selama uji: kalau Windows membeku, atau selesai menulis layar biru, pewaktu chip menyalakan ulang HP. Registry Jaga = detik (1 sampai 30); baku 0 = tidak dipakai. Angka register dari msm_watchdog_v2.c */
#define WDT_FISIK 0x0B017000u
static u8 *wdt; static KBUGCHECK_REASON_CALLBACK_RECORD wdt_bc; static int wdt_bc_ada;
/* Ditepuk pewaktu (DPC), bukan utas: utas penulis bisa tertahan lama di kartu SD saat RAM hampir habis, dan itu bukan pembekuan. Utasnya hanya memberi tanda hidup; kalau 3 menit tidak ada, penjaga dibiarkan menyalakan ulang. */
static KTIMER wdt_t; static KDPC wdt_d; static volatile LONG64 wdt_hidup; static int wdt_jalan;
void jaga_tepuk(void) { InterlockedExchange64(&wdt_hidup, (LONG64)h_waktu()); }
static VOID jaga_detak(PKDPC d, PVOID k, PVOID a, PVOID b) { (void)d; (void)k; (void)a; (void)b; if (wdt && (LONG64)h_waktu() - wdt_hidup < 180000000) wr(wdt + 4, 1); }
static VOID jaga_layar_biru(KBUGCHECK_CALLBACK_REASON s, PKBUGCHECK_REASON_CALLBACK_RECORD r, PVOID d, ULONG n) { (void)s; (void)r; (void)d; (void)n; if (wdt) wr(wdt + 4, 1); }      /* dipanggil tiap potong catatan layar biru ditulis */
static void jaga_henti(void) { if (wdt_jalan) { KeCancelTimer(&wdt_t); KeFlushQueuedDpcs(); wdt_jalan = 0; } if (wdt_bc_ada) { (void)KeDeregisterBugCheckReasonCallback(&wdt_bc); wdt_bc_ada = 0; } if (wdt) { wr(wdt + 8, 0); wdt = NULL; } }
static void jaga_mulai(u32 detik) { jaga_henti(); if (!detik) return; if (detik > 30) detik = 30; u8 *p = h_peta(WDT_FISIK, 0x1000); if (!p) return; h_log("penjaga uji %d detik, keadaan sebelumnya %08x %08x\n", detik, rd(p + 8), rd(p + 0xC));
    wr(p + 8, 0); wr(p + 0x10, (detik + 1) * 32765); wr(p + 0x14, detik * 32765); wr(p + 8, 1); wr(p + 4, 1); jaga_tepuk(); wdt = p; LARGE_INTEGER w; w.QuadPart = -30000000; KeInitializeTimerEx(&wdt_t, SynchronizationTimer); KeInitializeDpc(&wdt_d, jaga_detak, NULL); KeSetTimerEx(&wdt_t, w, 3000, &wdt_d); wdt_jalan = 1; KeInitializeCallbackRecord(&wdt_bc); wdt_bc_ada = KeRegisterBugCheckReasonCallback(&wdt_bc, (PKBUGCHECK_REASON_CALLBACK_ROUTINE)(PVOID)jaga_layar_biru, KbCallbackDumpIo, (PUCHAR)"yslgpu"); }
/* ---- pita rekaman, lihat yslgpu.h. Berkasnya dibaca alat/gpu/emulator/baca_pita.py ---- */
#define PITA_N 65535u
#define PITA_BESAR (16u * (PITA_N + 1))
static volatile u32 *pt; static volatile LONG pt_n;
void pita(u32 kode, u32 a, u32 b) { volatile u32 *p = pt; if (!p) return; u32 i = (u32)InterlockedIncrement(&pt_n); volatile u32 *e = p + 4 * (1 + i % PITA_N); e[0] = 0; e[1] = (u32)h_waktu(); e[2] = a; e[3] = b; e[0] = kode | (u32)KeGetCurrentProcessorNumberEx(NULL) << 8 | i << 12; p[1] = i; __dsb(_ARM64_BARRIER_SY); }
static void pita_tulis(volatile u32 *p) {      /* seluruh pita ke C:\Windows\Temp\yslgpu-pita.bin */
    static const UNICODE_STRING nama = RTL_CONSTANT_STRING(L"\\SystemRoot\\Temp\\yslgpu-pita.bin"); u32 *b = ExAllocatePool2(POOL_FLAG_PAGED, PITA_BESAR, TAG); if (!b) return; for (u32 i = 0; i < PITA_BESAR / 4; i++) b[i] = p[i];
    OBJECT_ATTRIBUTES o; IO_STATUS_BLOCK s; HANDLE h; InitializeObjectAttributes(&o, (PUNICODE_STRING)&nama, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL); if (NT_SUCCESS(ZwCreateFile(&h, GENERIC_WRITE | SYNCHRONIZE, &o, &s, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OVERWRITE_IF, FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE, NULL, 0))) { ZwWriteFile(h, NULL, NULL, NULL, &s, b, PITA_BESAR, NULL, NULL); ZwClose(h); } h_log("pita rekaman disimpan: %d kejadian\n", b[1]); ExFreePoolWithTag(b, TAG);
}
static void pita_siap(struct kartu *k) {      /* isi pita dari nyala yang putus mendadak disimpan dulu, lalu dikosongkan */
    if (pt || k->palsu || !nilai(k, L"Pita", 0) || milik_windows(PITA_FISIK, PITA_FISIK + PITA_BESAR)) return; PHYSICAL_ADDRESS a; a.QuadPart = PITA_FISIK; volatile u32 *p = MmMapIoSpaceEx(a, PITA_BESAR, PAGE_READWRITE | PAGE_NOCACHE); if (!p) return;
    if (p[0] == 0x41544950 && p[1]) pita_tulis(p); p[1] = 0; for (u32 i = 4; i < PITA_BESAR / 4; i++) p[i] = 0; p[0] = 0x41544950; __dsb(_ARM64_BARRIER_SY); pt_n = 0; pt = p;
}
static void pita_henti(void) { volatile u32 *p = pt; if (!p) return; pt = NULL; h_tunda(1000); pita_tulis(p); p[0] = 0; MmUnmapIoSpace((void *)p, PITA_BESAR); }
static NTSTATUS DdiStartDevice(IN_CONST_PVOID h, IN_PDXGK_START_INFO m, IN_PDXGKRNL_INTERFACE d, OUT_PULONG sumber, OUT_PULONG anak) {
    struct kartu *k = K(h); k->dx = *d; (void)m; k->palsu = (int)nilai(k, L"Palsu", 0); u32 coba = nilai(k, L"Mencoba", 0); k->mhz = gpu_clock_dekat(nilai(k, L"MHz", 400)); k->g.pilih = nilai(k, L"Pilih", 0); k->g.konteks = nilai(k, L"Konteks", 3); k->batas_macet = (int)nilai(k, L"Batas", 2); k->tahap = k->palsu ? 0 : nilai(k, L"Tahap", 3); k->umd_cpu = k->palsu == 1 || (!k->palsu && (k->tahap & 3) != 3); k->gpu = 0; k->mhz_boleh = k->mhz < 133 ? k->mhz : 133; k->sela_n = 0; k->sela_mati = 0; k->hemat = nilai(k, L"Hemat", 1); k->lambat = k->palsu == 2 ? nilai(k, L"Lambat", 0) : 0; k->sdb = nilai(k, L"Sdb", 0) != 0; k->sejak = h_waktu(); k->aman = 0; jejak_sisa = (LONG)nilai(k, L"Jejak", k->palsu ? 1500 : 0);
    h_log("yslgpu mulai, percobaan %d, tahap %d%s\n", coba + 1, k->tahap, k->palsu ? ", mode palsu" : ""); pita_siap(k); if (!k->palsu) tegangan_pantau(k); if (nilai(k, L"Tunggu", 0) && !izin()) { h_log("menunggu izin dari PC: tidak dinyalakan\n"); simpan(k, L"Keadaan", (u32)-901); catatan_simpan(); return STATUS_UNSUCCESSFUL; } if (coba >= 2) { h_log("dua percobaan terakhir menjatuhkan Windows: driver tidak dinyalakan\n"); simpan(k, L"Keadaan", (u32)-900); catatan_simpan(); return STATUS_UNSUCCESSFUL; }
    simpan(k, L"Mencoba", coba + 1); catatan_simpan(); if (!k->palsu) jaga_mulai(nilai(k, L"Jaga", 0)); k->fw.pm4 = fw_pm4; k->fw.pfp = fw_pfp; k->fw.npm4 = (u32)(fw_pm4_z - fw_pm4); k->fw.npfp = (u32)(fw_pfp_z - fw_pfp); k->fw.zap = (const void *)fw_zap;
    DXGK_DEVICE_INFO i; k->ada_sela = 0; NTSTATUS s = k->dx.DxgkCbGetDeviceInformation(k->dx.DeviceHandle, &i); if (NT_SUCCESS(s) && i.TranslatedResourceList) for (ULONG j = 0; j < i.TranslatedResourceList->List[0].PartialResourceList.Count; j++) { const CM_PARTIAL_RESOURCE_DESCRIPTOR *r = &i.TranslatedResourceList->List[0].PartialResourceList.PartialDescriptors[j]; if (r->Type == CmResourceTypeInterrupt) k->ada_sela = 1; h_log("sumber daya jenis %d: %x\n", r->Type, r->Type == CmResourceTypeInterrupt ? r->u.Interrupt.Vector : (u32)r->u.Memory.Start.QuadPart); }
    if (!k->ada_sela) { h_log("tanpa interupsi: dipantau pewaktu 1 ms\n"); (void)ExSetTimerResolution(10000, TRUE); }
    s = layar_mulai(k); if (NT_SUCCESS(s)) s = mem_mulai(k); catatan_simpan();
    if (NT_SUCCESS(s) && k->tahap & 1) {
        if (milik_windows(TZPT_FISIK, ZAP_FISIK + ZAP_LEBAR)) { h_log("UEFI ini belum menyisihkan RAM untuk GPU\n"); s = STATUS_DEVICE_CONFIGURATION_ERROR; }
        else { KAFFINITY u = KeSetSystemAffinityThreadEx(1); k->gpu = 1; int r = gpu_daya(&k->g, k->mhz_boleh); h_log("daya GPU: %d\n", r); catatan_simpan(); if (!r) gpu_isr_atur(k, 1); if (!r) r = gpu_mulai(&k->g, &k->fw); KeRevertToUserAffinityThreadEx(u); h_log("GPU: %d\n", r); catatan_simpan(); simpan(k, L"Keadaan", (u32)r); if (r) s = STATUS_DEVICE_HARDWARE_ERROR; }
    }
    if (NT_SUCCESS(s)) s = kirim_mulai(k); if (!NT_SUCCESS(s)) { h_log("gagal mulai: %x\n", s); bongkar(k); jaga_henti(); simpan(k, L"Mencoba", 0); catatan_simpan(); return s; }
    if (!k->gpu) simpan(k, L"Keadaan", 0); k->jalan = 1; *sumber = 1; *anak = 1; h_log("driver layar hidup, %dx%d\n", k->lebar, k->tinggi); catatan_simpan(); return STATUS_SUCCESS;
}
static NTSTATUS DdiStopDevice(IN_CONST_PVOID h) { struct kartu *k = K(h); if (k->jalan) bongkar(k); jaga_henti(); pita_henti(); simpan(k, L"Mencoba", 0); h_log("driver layar berhenti\n"); catatan_simpan(); return STATUS_SUCCESS; }
NTSTATUS DdiStopDeviceAndReleasePostDisplayOwnership(IN_CONST_PVOID h, IN_CONST_D3DDDI_VIDEO_PRESENT_TARGET_ID t, PDXGK_DISPLAY_INFORMATION d) { struct kartu *k = K(h); (void)t; DXGK_DISPLAY_INFORMATION p = k->pos; NTSTATUS s = DdiStopDevice(h); *d = p; return s; }
static void DdiResetDevice(IN_CONST_PVOID h) { struct kartu *k = K(h); if (k->pipa && k->pos.Width) { k->pitch = k->pos.Pitch; layar_alamat(k, (u64)k->pos.PhysicAddress.QuadPart); } }      /* layar biru lama atau restart */
static NTSTATUS DdiDispatchIoRequest(IN_CONST_PVOID h, IN_ULONG a, IN_PVIDEO_REQUEST_PACKET p) { (void)h; (void)a; (void)p; return STATUS_NOT_SUPPORTED; }
static BOOLEAN DdiInterruptRoutine(IN_CONST_PVOID h, IN_ULONG n) {
    struct kartu *k = K(h); (void)n; int kita = 0;
    if (++k->sela_n >= 1000) { u64 t = h_waktu(); if (t - k->sela_sejak < 20000 && !k->sela_mati) { k->sela_mati = 1; if (k->mdp) layar_bungkam(k); if (k->gpu_isr) wr(k->g.r + 4 * A5XX_RBBM_INT_0_MASK, 0); } k->sela_sejak = t; k->sela_n = 0; }      /* lebih dari 50 ribu per detik: ada sumber yang tidak bisa dipadamkan, jangan sampai Windows membeku */
    if (layar_sela(k)) kita = 1; if (!k->gpu_isr) return (BOOLEAN)kita;
    u32 s = rd(k->g.r + 4 * A5XX_RBBM_INT_0_STATUS); if (!s) return (BOOLEAN)kita; s = gpu_sela(&k->g); k->st.sela++; pita(s & ~(A5XX_RBBM_INT_0_MASK_CP_CACHE_FLUSH_TS) ? PT_KELUH : PT_SELA, s, gpu_sampai(&k->g)); if (s & A5XX_RBBM_INT_0_MASK_CP_CACHE_FLUSH_TS && k->jalan) kirim_sela(k);
    if (s & ~(A5XX_RBBM_INT_0_MASK_CP_CACHE_FLUSH_TS | A5XX_RBBM_INT_0_MASK_CP_SW | A5XX_RBBM_INT_0_MASK_CP_RB | A5XX_RBBM_INT_0_MASK_CP_IB1 | A5XX_RBBM_INT_0_MASK_CP_IB2)) { static int x; k->st.galat++; if (x++ < 20) h_log("GPU mengeluh: %08x\n", s); } return TRUE;
}
static void DdiDpcRoutine(IN_CONST_PVOID h) { struct kartu *k = K(h); k->dx.DxgkCbNotifyDpc(k->dx.DeviceHandle); KeSetEvent(&k->sampai, IO_NO_INCREMENT, FALSE); }
static NTSTATUS DdiSetPowerState(IN_CONST_PVOID h, IN_ULONG u, IN_DEVICE_POWER_STATE s, IN_POWER_ACTION a) { struct kartu *k = K(h); (void)k; if (u == DISPLAY_ADAPTER_HW_ID) h_log("daya D%d karena %d\n", s - 1, a); return STATUS_SUCCESS; }
static NTSTATUS DdiNotifyAcpiEvent(IN_CONST_PVOID h, IN_DXGK_EVENT_TYPE j, IN_ULONG e, IN_PVOID a, OUT_PULONG f) { (void)h; (void)j; (void)e; (void)a; *f = 0; return STATUS_SUCCESS; }
static void DdiUnload(void) { catatan_simpan(); hal_bubar(); }
static NTSTATUS DdiQueryInterface(IN_CONST_PVOID h, IN_PQUERY_INTERFACE q) { (void)h; (void)q; return STATUS_NOT_SUPPORTED; }
static void DdiControlEtwLogging(IN_BOOLEAN e, IN_ULONG f, IN_UCHAR l) { (void)e; (void)f; (void)l; }

/* ---- kemampuan ---- */
/* WDDM 2.0 (bangun.sh dengan WDDM=20): cara kerjanya tetap yang lama, alamat fisik dan daftar tambal, tanpa alamat virtual GPU yang diatur Windows; yang bertambah hanya jawaban di bawah ini. Task Manager baru menampilkan GPU mulai versi ini. */
#if DXGKDDI_INTERFACE_VERSION >= 0x5023
#define VERSI_WDDM DXGKDDI_WDDMv2
static NTSTATUS DdiGetNodeMetadata(IN_CONST_HANDLE h, UINT node, OUT_PDXGKARG_GETNODEMETADATA m) { (void)h; static const WCHAR nama[] = L"Reserved"; if (node >= ANTREAN) return STATUS_INVALID_PARAMETER; RtlZeroMemory(m, sizeof *m); if (!node) m->EngineType = DXGK_ENGINE_TYPE_3D; else { m->EngineType = DXGK_ENGINE_TYPE_OTHER; RtlCopyMemory(m->FriendlyName, nama, sizeof nama); } return STATUS_SUCCESS; }
static NTSTATUS DdiCalibrateGpuClock(IN_CONST_HANDLE h, UINT node, UINT mesin, OUT_PDXGKARG_CALIBRATEGPUCLOCK c) { (void)h; (void)node; (void)mesin; LARGE_INTEGER f, t = KeQueryPerformanceCounter(&f); c->GpuFrequency = (UINT64)f.QuadPart; c->GpuClockCounter = c->CpuClockCounter = (UINT64)t.QuadPart; return STATUS_SUCCESS; }      /* penghitung GPU dan CPU di chip ini satu sumber (19,2 MHz) */
static void DdiSetStablePowerState(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_SETSTABLEPOWERSTATE a) { (void)h; (void)a; }      /* kecepatan GPU di sini memang tetap */
static NTSTATUS DdiFormatHistoryBuffer(IN_CONST_HANDLE h, IN DXGKARG_FORMATHISTORYBUFFER *p) { (void)h; (void)p; return STATUS_SUCCESS; }
#else
#define VERSI_WDDM DXGKDDI_WDDMv1_2
#endif
static NTSTATUS DdiQueryAdapterInfo(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_QUERYADAPTERINFO q) {
    struct kartu *k = K(h); static u32 sudah; JEJAK("  tanya kemampuan %d (%d byte)\n", q->Type, q->OutputDataSize);
    switch (q->Type) {
    case DXGKQAITYPE_UMDRIVERPRIVATE: { struct ysl_adapter a = {YSL_TANDA, YSL_VERSI, k->umd_cpu ? 1u : (u32)k->palsu, GMEM_LEBAR, k->mhz, (u32)k->gpu, 0x05000600, VERSI_WDDM >= 0x2000, 0}; if (q->OutputDataSize < sizeof a) return STATUS_BUFFER_TOO_SMALL; RtlCopyMemory(q->pOutputData, &a, sizeof a); return STATUS_SUCCESS; }
    case DXGKQAITYPE_DRIVERCAPS: {
        DXGK_DRIVERCAPS *c = q->pOutputData; if (q->OutputDataSize < sizeof *c) { h_log("tabel kemampuan %d < %d\n", q->OutputDataSize, (int)sizeof *c); return STATUS_BUFFER_TOO_SMALL; } RtlZeroMemory(c, sizeof *c); c->HighestAcceptableAddress.QuadPart = 0xFFFFFFFFF;      /* lewat unit memori GPU: 36 bit, RAM HP ini sampai di atas 4 GiB */
        c->ApertureSegmentCommitLimit = AP_N;
        c->PresentationCaps.NoScreenToScreenBlt = 1; c->PresentationCaps.NoOverlapScreenBlt = 1; c->PresentationCaps.MaxTextureWidthShift = 3; c->PresentationCaps.MaxTextureHeightShift = 3; c->PresentationCaps.NoCacheCoherentApertureMemory = 1; c->PresentationCaps.SupportSoftwareDeviceBitmaps = k->sdb;
        c->MaxQueuedFlipOnVSync = 1; c->FlipCaps.FlipOnVSyncMmIo = 1; c->FlipCaps.FlipOnVSyncWithNoWait = 1;
#if DXGKDDI_INTERFACE_VERSION >= 0x5023
        c->FlipCaps.FlipIndependent = 1;      /* syarat Windows untuk driver 1.3 ke atas */
#endif
        c->SchedulingCaps.MultiEngineAware = 1; c->SchedulingCaps.PreemptionAware = 1; c->SchedulingCaps.CancelCommandAware = 1; c->GpuEngineTopology.NbAsymetricProcessingNodes = ANTREAN;
        c->WDDMVersion = VERSI_WDDM; c->PreemptionCaps.GraphicsPreemptionGranularity = D3DKMDT_GRAPHICS_PREEMPTION_DMA_BUFFER_BOUNDARY; c->PreemptionCaps.ComputePreemptionGranularity = D3DKMDT_COMPUTE_PREEMPTION_DMA_BUFFER_BOUNDARY; c->SupportNonVGA = TRUE; return STATUS_SUCCESS; }
    case DXGKQAITYPE_QUERYSEGMENT3: {
        DXGK_QUERYSEGMENTOUT3 *o = q->pOutputData; if (q->OutputDataSize < sizeof *o) return STATUS_BUFFER_TOO_SMALL; if (!o->pSegmentDescriptor) { o->NbSegment = 2; return STATUS_SUCCESS; }
        o->PagingBufferSegmentId = SEG_AP; o->PagingBufferSize = 4096; o->PagingBufferPrivateDataSize = 32768; DXGK_SEGMENTDESCRIPTOR3 *d = o->pSegmentDescriptor; RtlZeroMemory(d, 2 * sizeof *d);
        d[0].Flags.Aperture = 1 /* bukan CpuVisible: CPU melihat halaman RAM-nya langsung, alamat di bawah ini tidak ada */; d[0].CpuTranslatedAddress.QuadPart = (LONGLONG)0xFFFFFFFE00000000; d[0].BaseAddress.QuadPart = 0x100000000; d[0].Size = d[0].CommitLimit = AP_N;
        d[1].Flags.CpuVisible = 1; d[1].Flags.DirectFlip = 0; d[1].BaseAddress.QuadPart = d[1].CpuTranslatedAddress.QuadPart = (LONGLONG)k->vr_fisik; d[1].Size = d[1].CommitLimit = k->vr_n; return STATUS_SUCCESS; }
#if DXGKDDI_INTERFACE_VERSION >= 0x5023
    case DXGKQAITYPE_QUERYSEGMENT4: {
        DXGK_QUERYSEGMENTOUT4 *o = q->pOutputData; if (q->OutputDataSize < sizeof *o) return STATUS_BUFFER_TOO_SMALL; if (!o->pSegmentDescriptor) { o->NbSegment = 2; return STATUS_SUCCESS; } SIZE_T l = o->SegmentDescriptorStride; if (l < FIELD_OFFSET(DXGK_SEGMENTDESCRIPTOR4, NumInvalidMemoryRanges)) return STATUS_INVALID_PARAMETER;
        o->PagingBufferSegmentId = SEG_AP; o->PagingBufferSize = 4096; o->PagingBufferPrivateDataSize = 32768; RtlZeroMemory(o->pSegmentDescriptor, 2 * l); DXGK_SEGMENTDESCRIPTOR4 *a = (void *)o->pSegmentDescriptor, *b = (void *)(o->pSegmentDescriptor + l);
        a->Flags.Aperture = 1; a->CpuTranslatedAddress.QuadPart = (LONGLONG)0xFFFFFFFE00000000; a->BaseAddress.QuadPart = 0x100000000; a->Size = a->CommitLimit = AP_N;
        b->Flags.CpuVisible = 1; b->BaseAddress.QuadPart = b->CpuTranslatedAddress.QuadPart = (LONGLONG)k->vr_fisik; b->Size = b->CommitLimit = k->vr_n; return STATUS_SUCCESS; }
    case DXGKQAITYPE_HISTORYBUFFERPRECISION: if (q->OutputDataSize < sizeof(DXGKARG_HISTORYBUFFERPRECISION)) return STATUS_BUFFER_TOO_SMALL; for (UINT i = 0; i < q->OutputDataSize / sizeof(DXGKARG_HISTORYBUFFERPRECISION); i++) ((DXGKARG_HISTORYBUFFERPRECISION *)q->pOutputData)[i].PrecisionBits = 64; return STATUS_SUCCESS;
    case DXGKQAITYPE_DISPLAY_DRIVERCAPS_EXTENSION: RtlZeroMemory(q->pOutputData, q->OutputDataSize); return STATUS_SUCCESS;
    case DXGKQAITYPE_PHYSICALADAPTERCAPS: { DXGK_PHYSICALADAPTERCAPS *c = q->pOutputData; if (q->OutputDataSize < sizeof *c) return STATUS_BUFFER_TOO_SMALL; c->NumExecutionNodes = ANTREAN; c->PagingNodeIndex = 0; c->Flags.Value = 0; return STATUS_SUCCESS; }
#endif
    default: if (q->Type < 32 && !(sudah >> q->Type & 1)) { sudah |= 1u << q->Type; h_log("pertanyaan kemampuan %d tidak dijawab\n", q->Type); } return STATUS_NOT_SUPPORTED;
    }
}
static NTSTATUS DdiCreateDevice(IN_CONST_HANDLE h, INOUT_PDXGKARG_CREATEDEVICE c) { struct konteks *d = ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof *d, TAG); if (!d) return STATUS_NO_MEMORY; d->k = K(h); c->hDevice = d; pita(PT_PERANGKAT, 1, (u32)(ULONG_PTR)PsGetCurrentProcessId()); JEJAK("  perangkat %x\n", c->Flags.Value); return STATUS_SUCCESS; }
static NTSTATUS DdiDestroyDevice(IN_CONST_HANDLE h) { pita(PT_PERANGKAT, 0, (u32)(ULONG_PTR)PsGetCurrentProcessId()); ExFreePoolWithTag(h, TAG); return STATUS_SUCCESS; }
static NTSTATUS DdiCreateContext(IN_CONST_HANDLE h, INOUT_PDXGKARG_CREATECONTEXT c) {
    struct konteks *d = ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof *d, TAG); if (!d) return STATUS_NO_MEMORY; d->k = ((struct konteks *)h)->k; c->hContext = d; JEJAK("  konteks node %d sifat %x\n", c->NodeOrdinal, c->Flags.Value); if (c->NodeOrdinal >= ANTREAN) { ExFreePoolWithTag(d, TAG); return STATUS_INVALID_PARAMETER; }
    c->ContextInfo.DmaBufferSegmentSet = 1u << (SEG_AP - 1); c->ContextInfo.DmaBufferSize = 4096; c->ContextInfo.DmaBufferPrivateDataSize = c->Flags.SystemContext ? 32768 : 8192; c->ContextInfo.AllocationListSize = c->Flags.GdiContext ? DXGK_ALLOCATION_LIST_SIZE_GDICONTEXT : 3072; c->ContextInfo.PatchLocationListSize = c->ContextInfo.AllocationListSize; return STATUS_SUCCESS;
}
static NTSTATUS DdiDestroyContext(IN_CONST_HANDLE h) { ExFreePoolWithTag(h, TAG); return STATUS_SUCCESS; }
static NTSTATUS DdiEscape(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_ESCAPE e) {
    struct kartu *k = K(h); struct ysl_escape *p = e->pPrivateDriverData; if (e->PrivateDriverDataSize < sizeof *p || p->tanda != YSL_TANDA) return STATUS_INVALID_PARAMETER; u32 sisa = e->PrivateDriverDataSize - (u32)sizeof *p; p->hasil = 0;
    if (p->perintah == YE_KEADAAN && sisa >= sizeof k->st) { k->st.versi = YSL_VERSI; k->st.palsu = (u32)k->palsu; k->st.mhz = k->g.mhz; k->st.pagar_kirim = k->g.pagar; k->st.pagar_sampai = k->g.catatan.va ? gpu_sampai(&k->g) : 0; RtlCopyMemory(p + 1, &k->st, sizeof k->st); p->panjang = sizeof k->st; return STATUS_SUCCESS; }
    if (p->perintah == YE_CATATAN) { if (k->gpu) gpu_lapor(&k->g, "diminta"); catatan_simpan(); return STATUS_SUCCESS; } return STATUS_NOT_SUPPORTED;
}
static NTSTATUS DdiSetPalette(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_SETPALETTE p) { (void)h; (void)p; return STATUS_NOT_SUPPORTED; }
static NTSTATUS DdiSetPointerPosition(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_SETPOINTERPOSITION p) { (void)h; (void)p; return STATUS_SUCCESS; }
static NTSTATUS DdiSetPointerShape(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_SETPOINTERSHAPE p) { (void)h; (void)p; return STATUS_NOT_SUPPORTED; }

DRIVER_INITIALIZE DriverEntry;
NTSTATUS DriverEntry(PDRIVER_OBJECT d, PUNICODE_STRING j) {
    static DRIVER_INITIALIZATION_DATA t; t.Version = DXGKDDI_INTERFACE_VERSION;
#define D(n) t.DxgkDdi##n = Ddi##n
    D(AddDevice); D(StartDevice); D(StopDevice); D(RemoveDevice); D(DispatchIoRequest); D(InterruptRoutine); D(DpcRoutine); D(QueryChildRelations); D(QueryChildStatus); D(QueryDeviceDescriptor); D(SetPowerState); D(NotifyAcpiEvent); D(ResetDevice); D(Unload); D(QueryInterface); D(ControlEtwLogging);
    D(QueryAdapterInfo); D(CreateDevice); D(CreateAllocation); D(DestroyAllocation); D(DescribeAllocation); D(GetStandardAllocationDriverData); D(Patch); D(SubmitCommand); D(PreemptCommand); D(BuildPagingBuffer); D(SetPalette); D(SetPointerPosition); D(SetPointerShape); D(ResetFromTimeout); D(RestartFromTimeout); D(Escape); D(CollectDbgInfo); D(QueryCurrentFence);
    D(IsSupportedVidPn); D(RecommendFunctionalVidPn); D(EnumVidPnCofuncModality); D(SetVidPnSourceAddress); D(SetVidPnSourceVisibility); D(CommitVidPn); D(UpdateActiveVidPnPresentPath); D(RecommendMonitorModes); D(GetScanLine); D(ControlInterrupt); D(DestroyDevice); D(OpenAllocation); D(CloseAllocation); D(Render); D(Present); D(CreateContext); D(DestroyContext);
#if DXGKDDI_INTERFACE_VERSION >= 0x5023
    D(GetNodeMetadata); D(CalibrateGpuClock); D(FormatHistoryBuffer); D(SetStablePowerState);
#endif
    D(QueryVidPnHWCapability); D(StopDeviceAndReleasePostDisplayOwnership); D(SystemDisplayEnable); D(SystemDisplayWrite); D(CancelCommand);
    NTSTATUS s = DxgkInitialize(d, j, &t); h_log("DxgkInitialize versi %x: %x\n", t.Version, s); catatan_simpan(); return s;
}
