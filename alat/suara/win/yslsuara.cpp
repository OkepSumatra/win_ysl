/* Driver suara Windows untuk Redmi S2 (ysl): speaker dan mikrofon lewat prosesor audio (ADSP) Snapdragon 625.
   Perangkat ACPI\YSLA0001 dilaporkan UEFI (boot-ysl-v13 ke atas). PortCls WaveRT: memori yang diisi Windows dibaca langsung oleh ADSP, jadi tidak ada salin-menyalin.
   Firmware ADSP dibaca UEFI dari partisi modem HP ini sendiri (alat/firmware); ysladsp.bin di folder driver hanya dipakai kalau titipan itu tidak ada. */
#define INITGUID
#define YSL_WINDOWS
extern "C" {
#include "../../inti/suara.h"
#include "../../inti/hal_win.h"
#include "../../firmware/baca_fw.h"
}
#include <portcls.h>
#define JENIS 'ausY'
#define LAJU 48000
inline void *operator new(size_t, void *p) noexcept { return p; }
UNICODE_STRING hal_berkas_catatan = RTL_CONSTANT_STRING(L"\\SystemRoot\\Temp\\yslsuara.log");

/* ================= prosesor audio: satu untuk seluruh driver ================= */
static PDRIVER_OBJECT Driver; static PDEVICE_OBJECT Pdo;
static KEVENT Kunci;                                    /* perintah ke ADSP satu per satu */
static volatile u32 *Posisi[2]; static u64 PosisiFisik[2];
static bool AdspHidup;
struct Pegang { Pegang() { KeWaitForSingleObject(&Kunci, Executive, KernelMode, FALSE, NULL); } ~Pegang() { KeSetEvent(&Kunci, IO_NO_INCREMENT, FALSE); } };

static bool FirmwareSah(const fw_kepala *f, ULONG n) {
    if (n <= sizeof *f || f->tanda != FW_TANDA || f->pas != 1 || f->n > 16 || f->meta > n || f->nmeta > n - f->meta) return false;
    for (u32 k = 0; k < f->n; k++) if (f->b[k].letak > n || f->b[k].isi > n - f->b[k].letak || f->b[k].isi > f->b[k].memori || f->b[k].tujuan > f->ukuran || f->b[k].memori > f->ukuran - f->b[k].tujuan) return false;
    return true;
}
static fw_kepala *BacaFirmware() {                      /* titipan UEFI, atau ysladsp.bin di folder yang sama dengan driver */
    ULONG nt = 0; auto *t = (fw_kepala *)hal_titipan(FW_ADSP, FW_RAM_N, &nt, JENIS); if (t) { if (FirmwareSah(t, nt)) return t; h_log("firmware: titipan tidak sah\n"); ExFreePoolWithTag(t, JENIS); }
    UNICODE_STRING jalan; if (!NT_SUCCESS(IoQueryFullDriverPath(Driver, &jalan))) return NULL;
    static const WCHAR nama[] = L"ysladsp.bin"; USHORT i = jalan.Length / 2; while (i && jalan.Buffer[i - 1] != L'\\') i--;
    UNICODE_STRING berkas; berkas.MaximumLength = (USHORT)(i * 2 + sizeof nama); berkas.Length = berkas.MaximumLength - 2; fw_kepala *f = NULL;
    berkas.Buffer = (WCHAR *)ExAllocatePool2(POOL_FLAG_PAGED, berkas.MaximumLength, JENIS);
    if (berkas.Buffer) {
        RtlCopyMemory(berkas.Buffer, jalan.Buffer, i * 2); RtlCopyMemory(berkas.Buffer + i, nama, sizeof nama);
        OBJECT_ATTRIBUTES o; IO_STATUS_BLOCK s; HANDLE h; FILE_STANDARD_INFORMATION u; InitializeObjectAttributes(&o, &berkas, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
        NTSTATUS r = ZwCreateFile(&h, GENERIC_READ | SYNCHRONIZE, &o, &s, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN, FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE, NULL, 0);
        if (NT_SUCCESS(r)) {
            r = ZwQueryInformationFile(h, &s, &u, sizeof u, FileStandardInformation);
            ULONG n = u.EndOfFile.LowPart;
            if (NT_SUCCESS(r) && n > sizeof(fw_kepala) && n < 0x2000000 && (f = (fw_kepala *)ExAllocatePool2(POOL_FLAG_PAGED, n, JENIS)) != NULL) {
                r = ZwReadFile(h, NULL, NULL, NULL, &s, f, n, NULL, NULL); if (!NT_SUCCESS(r) || s.Information != n || !FirmwareSah(f, n)) { h_log("firmware: isi tidak sah\n"); ExFreePoolWithTag(f, JENIS); f = NULL; }
            }
            ZwClose(h);
        }
        h_log("firmware %wZ: %x, %d byte\n", &berkas, r, f ? u.EndOfFile.LowPart : 0);
        ExFreePoolWithTag(berkas.Buffer, JENIS);
    }
    ExFreePool(jalan.Buffer); return f;
}

/* Penjaga: bila menyalakan ADSP sempat membuat HP jatuh, percobaan berikutnya dilewati supaya Windows tetap bisa masuk. PASANG.cmd menghapus tandanya. */
static NTSTATUS Penjaga(const WCHAR *nama, ULONG *nilai, bool tulis) {
    HANDLE h; UNICODE_STRING n; RtlInitUnicodeString(&n, nama); NTSTATUS r = IoOpenDeviceRegistryKey(Pdo, PLUGPLAY_REGKEY_DEVICE, KEY_READ | KEY_WRITE, &h); if (!NT_SUCCESS(r)) return r;
    if (tulis) { r = ZwSetValueKey(h, &n, 0, REG_DWORD, nilai, 4); ZwFlushKey(h); }
    else { UCHAR b[sizeof(KEY_VALUE_PARTIAL_INFORMATION) + 8]; ULONG p; auto *v = (KEY_VALUE_PARTIAL_INFORMATION *)b; r = ZwQueryValueKey(h, &n, KeyValuePartialInformation, b, sizeof b, &p); if (NT_SUCCESS(r) && v->DataLength == 4) RtlCopyMemory(nilai, v->Data, 4); }
    ZwClose(h); return r;
}

static int NyalakanAdsp() {
    ULONG coba = 0; Penjaga(L"Mencoba", &coba, false);
    if (coba) return -900;                              /* catatan percobaan yang jatuh dibiarkan utuh */
    for (int a = 0; a < 2; a++) if (!Posisi[a] && !(Posisi[a] = (volatile u32 *)hal_ram_bersama(PAGE_SIZE, &PosisiFisik[a]))) return -901;
    fw_kepala *f = BacaFirmware(); if (!f) { catatan_simpan(); return -902; }
    u64 fisik; void *meta = hal_ram_bersama(f->nmeta, &fisik); int r = -903;
    if (meta) {
        hal_salin(meta, (u8 *)f + f->meta, f->nmeta);
        coba = 1; Penjaga(L"Mencoba", &coba, true); h_log("menyalakan prosesor audio\n"); catatan_simpan();
        KAFFINITY dulu = KeSetSystemAffinityThreadEx(1);
        r = smem_siap(); if (!r) { smd_bersih(2); r = pas_nyalakan(f, fisik); }
        KeRevertToUserAffinityThreadEx(dulu);
        if (!r) { AdspHidup = true; r = suara_siap(); }
        coba = 0; Penjaga(L"Mencoba", &coba, true); MmFreeContiguousMemory(meta);
    }
    ExFreePoolWithTag(f, JENIS); h_log("prosesor audio: %d\n", r); catatan_simpan(); return r;
}
static void MatikanAdsp() {
    Pegang p; if (!AdspHidup) return;
    suara_lepas(); KAFFINITY dulu = KeSetSystemAffinityThreadEx(1); h_tunda(50000); pas_matikan(1); KeRevertToUserAffinityThreadEx(dulu); AdspHidup = false; catatan_simpan();
}

/* ================= bentuk perangkat untuk Windows ================= */
static KSATTRIBUTE SifatMode = {sizeof(KSATTRIBUTE), 0, {STATIC_KSATTRIBUTEID_AUDIOSIGNALPROCESSING_MODE}};
static PKSATTRIBUTE DaftarSifat[] = {&SifatMode};
static KSATTRIBUTE_LIST SifatPin = {ARRAYSIZE(DaftarSifat), DaftarSifat};
#define JANGKAUAN(sal) {{sizeof(KSDATARANGE_AUDIO), KSDATARANGE_ATTRIBUTES, 0, 0, {STATIC_KSDATAFORMAT_TYPE_AUDIO}, {STATIC_KSDATAFORMAT_SUBTYPE_PCM}, {STATIC_KSDATAFORMAT_SPECIFIER_WAVEFORMATEX}}, sal, 16, 16, LAJU, LAJU}
static KSDATARANGE_AUDIO Jangkauan[2] = {JANGKAUAN(2), JANGKAUAN(1)};
static KSDATARANGE Analog = {{sizeof(KSDATARANGE), 0, 0, 0, {STATIC_KSDATAFORMAT_TYPE_AUDIO}, {STATIC_KSDATAFORMAT_SUBTYPE_ANALOG}, {STATIC_KSDATAFORMAT_SPECIFIER_NONE}}};
static const PKSDATARANGE JPutar[] = {(PKSDATARANGE)&Jangkauan[0], (PKSDATARANGE)&SifatPin}, JRekam[] = {(PKSDATARANGE)&Jangkauan[1], (PKSDATARANGE)&SifatPin}, JAnalog[] = {&Analog};
#define BENTUK(sal, topeng) {{sizeof(KSDATAFORMAT_WAVEFORMATEXTENSIBLE), 0, 0, 0, {STATIC_KSDATAFORMAT_TYPE_AUDIO}, {STATIC_KSDATAFORMAT_SUBTYPE_PCM}, {STATIC_KSDATAFORMAT_SPECIFIER_WAVEFORMATEX}}, \
    {{WAVE_FORMAT_EXTENSIBLE, sal, LAJU, LAJU * sal * 2, sal * 2, 16, sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX)}, {16}, topeng, {STATIC_KSDATAFORMAT_SUBTYPE_PCM}}}
static KSDATAFORMAT_WAVEFORMATEXTENSIBLE Bentuk[2] = {BENTUK(2, KSAUDIO_SPEAKER_STEREO), BENTUK(1, KSAUDIO_SPEAKER_MONO)};

#define PIN(maks, jangkauan, alir, hubungan, jenis) {maks, maks, 0, NULL, {0, NULL, 0, NULL, ARRAYSIZE(jangkauan), jangkauan, alir, hubungan, jenis, NULL, 0}}
#define MASUK KSPIN_DATAFLOW_IN
#define KELUAR KSPIN_DATAFLOW_OUT
#define JEMBATAN KSPIN_COMMUNICATION_NONE
enum { ALIR_PUTAR = 0, ALIR_REKAM = 1 };                /* nomor pin tempat Windows mengalirkan suara; pin satunya jembatan */
static NTSTATUS UrusBentuk(PPCPROPERTY_REQUEST);
static PCPROPERTY_ITEM SifatGelombang[] = {
    {&KSPROPSETID_Pin, KSPROPERTY_PIN_PROPOSEDATAFORMAT, KSPROPERTY_TYPE_SET | KSPROPERTY_TYPE_BASICSUPPORT, UrusBentuk},
    {&KSPROPSETID_Pin, KSPROPERTY_PIN_PROPOSEDATAFORMAT2, KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_BASICSUPPORT, UrusBentuk}};
DEFINE_PCAUTOMATION_TABLE_PROP(OtomatisGelombang, SifatGelombang);
static PCPIN_DESCRIPTOR PinGelombang[2][2] = {
    {PIN(1, JPutar, MASUK, KSPIN_COMMUNICATION_SINK, &KSCATEGORY_AUDIO), PIN(0, JAnalog, KELUAR, JEMBATAN, &KSCATEGORY_AUDIO)},
    {PIN(0, JAnalog, MASUK, JEMBATAN, &KSCATEGORY_AUDIO), PIN(1, JRekam, KELUAR, KSPIN_COMMUNICATION_SINK, &KSCATEGORY_AUDIO)}};
static PCPIN_DESCRIPTOR PinTopologi[2][2] = {
    {PIN(0, JAnalog, MASUK, JEMBATAN, &KSCATEGORY_AUDIO), PIN(0, JAnalog, KELUAR, JEMBATAN, &KSNODETYPE_SPEAKER)},
    {PIN(0, JAnalog, MASUK, JEMBATAN, &KSNODETYPE_MICROPHONE), PIN(0, JAnalog, KELUAR, JEMBATAN, &KSCATEGORY_AUDIO)}};
static PCNODE_DESCRIPTOR Pengubah[2] = {{0, NULL, &KSNODETYPE_DAC, NULL}, {0, NULL, &KSNODETYPE_ADC, NULL}};
static PCCONNECTION_DESCRIPTOR LewatPengubah[] = {{PCFILTER_NODE, 0, 0, 1}, {0, 0, PCFILTER_NODE, 1}}, Langsung[] = {{PCFILTER_NODE, 0, PCFILTER_NODE, 1}};
static PCFILTER_DESCRIPTOR Gelombang[2] = {
    {0, &OtomatisGelombang, sizeof(PCPIN_DESCRIPTOR), 2, PinGelombang[0], sizeof(PCNODE_DESCRIPTOR), 1, &Pengubah[0], 2, LewatPengubah, 0, NULL},
    {0, &OtomatisGelombang, sizeof(PCPIN_DESCRIPTOR), 2, PinGelombang[1], sizeof(PCNODE_DESCRIPTOR), 1, &Pengubah[1], 2, LewatPengubah, 0, NULL}};
static PCFILTER_DESCRIPTOR Topologi[2] = {
    {0, NULL, sizeof(PCPIN_DESCRIPTOR), 2, PinTopologi[0], sizeof(PCNODE_DESCRIPTOR), 0, NULL, 1, Langsung, 0, NULL},
    {0, NULL, sizeof(PCPIN_DESCRIPTOR), 2, PinTopologi[1], sizeof(PCNODE_DESCRIPTOR), 0, NULL, 1, Langsung, 0, NULL}};

static bool BentukCocok(int arah, const KSDATAFORMAT *f) {
    const WAVEFORMATEX *a = &Bentuk[arah].WaveFormatExt.Format, *w = (const WAVEFORMATEX *)(f + 1);
    if (f->FormatSize < sizeof(KSDATAFORMAT_WAVEFORMATEX) || f->MajorFormat != KSDATAFORMAT_TYPE_AUDIO || f->SubFormat != KSDATAFORMAT_SUBTYPE_PCM || f->Specifier != KSDATAFORMAT_SPECIFIER_WAVEFORMATEX) return false;
    if (w->nChannels != a->nChannels || w->nSamplesPerSec != LAJU || w->wBitsPerSample != 16 || w->nBlockAlign != a->nBlockAlign) return false;
    if (w->wFormatTag == WAVE_FORMAT_PCM) return true;
    if (w->wFormatTag != WAVE_FORMAT_EXTENSIBLE || w->cbSize < 22 || f->FormatSize < sizeof(KSDATAFORMAT_WAVEFORMATEXTENSIBLE)) return false;
    return ((const WAVEFORMATEXTENSIBLE *)w)->SubFormat == KSDATAFORMAT_SUBTYPE_PCM;
}

/* ================= aliran: satu pemutaran atau satu perekaman ================= */
struct Aliran final : IMiniportWaveRTStreamNotification {
    LONG acuan = 1; const int arah; volatile LONG *terpakai;
    KSSTATE keadaan = KSSTATE_STOP; bool terbuka = false, berjalan = false, penguat = false;
    PMDL mdl = NULL; void *utuh = NULL; u64 fisik = 0; ULONG ukuran = 0, bagian = 0;
    KSPIN_LOCK gembok; PKEVENT tanda[8] = {}; PEX_TIMER jam = NULL; volatile LONG potong = 0;
    Aliran(int a, volatile LONG *t) : arah(a), terpakai(t) { KeInitializeSpinLock(&gembok); }

    STDMETHODIMP_(NTSTATUS) QueryInterface(REFIID i, PVOID *o) override {
        if (!IsEqualGUIDAligned(i, IID_IUnknown) && !IsEqualGUIDAligned(i, IID_IMiniportWaveRTStream) && !IsEqualGUIDAligned(i, IID_IMiniportWaveRTStreamNotification)) { *o = NULL; return STATUS_INVALID_PARAMETER; }
        *o = static_cast<IMiniportWaveRTStreamNotification *>(this); AddRef(); return STATUS_SUCCESS;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&acuan); }
    STDMETHODIMP_(ULONG) Release() override {
        LONG n = InterlockedDecrement(&acuan); if (n) return n;
        SetState(KSSTATE_STOP); if (jam) ExDeleteTimer(jam, TRUE, TRUE, NULL); Buang(); InterlockedExchange(terpakai, 0); ExFreePoolWithTag(this, JENIS); return 0;
    }

    static void NTAPI Detak(PEX_TIMER, PVOID k) {       /* tiap beberapa milidetik: beri tahu Windows begitu satu bagian cincin selesai dibaca/ditulis */
        auto *s = (Aliran *)k; LONG p = (LONG)(s->Letak() / s->bagian); if (InterlockedExchange(&s->potong, p) == p) return;
        KeAcquireSpinLockAtDpcLevel(&s->gembok); for (PKEVENT t : s->tanda) if (t) KeSetEvent(t, IO_NO_INCREMENT, FALSE); KeReleaseSpinLockFromDpcLevel(&s->gembok);
    }
    ULONG Letak() { if (!terbuka) return 0; volatile u32 *p = Posisi[arah]; u32 c, l; do { c = rd(p); l = rd(p + 1); } while (c != rd(p)); return l < ukuran ? l : 0; }

    void Buang() {
        if (!mdl) return;
        if (utuh) { IoFreeMdl(mdl); MmFreeContiguousMemory(utuh); utuh = NULL; } else { MmFreePagesFromMdl(mdl); ExFreePool(mdl); }
        mdl = NULL; ukuran = 0;
    }
    bool Pesan(ULONG n) {                               /* RAM berurutan di bawah 4 GB tanpa cache: ADSP membacanya lewat alamat fisik */
        PHYSICAL_ADDRESS a, b, c; a.QuadPart = 0; b.QuadPart = 0xFFFFFFFF; c.QuadPart = 0;
        PMDL x = MmAllocatePagesForMdlEx(a, b, c, n, MmWriteCombined, MM_ALLOCATE_REQUIRE_CONTIGUOUS_CHUNKS | MM_ALLOCATE_FULLY_REQUIRED);
        if (x) {
            PPFN_NUMBER h = MmGetMdlPfnArray(x); bool urut = MmGetMdlByteCount(x) >= n; for (ULONG i = 1; urut && i < BYTES_TO_PAGES(n); i++) urut = h[i] == h[0] + i;
            void *v = urut ? MmMapLockedPagesSpecifyCache(x, KernelMode, MmWriteCombined, NULL, FALSE, NormalPagePriority | MdlMappingNoExecute) : NULL;
            if (v) { hal_nol(v, ROUND_TO_PAGES(n)); MmUnmapLockedPages(v, x); mdl = x; fisik = (u64)h[0] << PAGE_SHIFT; return true; }
            MmFreePagesFromMdl(x); ExFreePool(x);
        }
        void *v = MmAllocateContiguousNodeMemory(ROUND_TO_PAGES(n), a, b, c, PAGE_READWRITE | PAGE_WRITECOMBINE, MM_ANY_NODE_OK); if (!v) return false;
        if (!(x = IoAllocateMdl(v, n, FALSE, FALSE, NULL))) { MmFreeContiguousMemory(v); return false; }
        MmBuildMdlForNonPagedPool(x); hal_nol(v, ROUND_TO_PAGES(n)); mdl = x; utuh = v; fisik = (u64)MmGetPhysicalAddress(v).QuadPart; return true;
    }
    NTSTATUS Siapkan(ULONG n, ULONG minta, PMDL *m, ULONG *jadi, ULONG *geser, MEMORY_CACHING_TYPE *cache) {
        ULONG butir = LAJU / 1000 * (arah ? 2 : 4) * n;     /* tiap bagian kelipatan 1 milidetik */
        if (mdl || !minta || minta > 0x100000) return STATUS_INVALID_PARAMETER;
        minta = (minta + butir - 1) / butir * butir; if (!Pesan(minta)) { h_log("memori aliran %d byte tidak didapat\n", minta); return STATUS_INSUFFICIENT_RESOURCES; }
        ukuran = minta; bagian = minta / n; *m = mdl; *jadi = minta; *geser = 0; *cache = MmWriteCombined; return STATUS_SUCCESS;
    }
    STDMETHODIMP_(NTSTATUS) AllocateAudioBuffer(ULONG minta, PMDL *m, ULONG *jadi, ULONG *geser, MEMORY_CACHING_TYPE *cache) override { return Siapkan(1, minta, m, jadi, geser, cache); }
    STDMETHODIMP_(VOID) FreeAudioBuffer(PMDL, ULONG) override { Buang(); }
    STDMETHODIMP_(NTSTATUS) AllocateBufferWithNotification(ULONG n, ULONG minta, PMDL *m, ULONG *jadi, ULONG *geser, MEMORY_CACHING_TYPE *cache) override {
        if (n != 1 && n != 2) return STATUS_INVALID_PARAMETER;
        if (!jam && !(jam = ExAllocateTimer(Detak, this, EX_TIMER_HIGH_RESOLUTION))) return STATUS_INSUFFICIENT_RESOURCES;
        return Siapkan(n, minta, m, jadi, geser, cache);
    }
    STDMETHODIMP_(VOID) FreeBufferWithNotification(PMDL, ULONG) override { Buang(); }
    STDMETHODIMP_(NTSTATUS) RegisterNotificationEvent(PKEVENT e) override {
        KIRQL i; NTSTATUS r = STATUS_INSUFFICIENT_RESOURCES; KeAcquireSpinLock(&gembok, &i); for (PKEVENT &t : tanda) if (!t) { t = e; r = STATUS_SUCCESS; break; } KeReleaseSpinLock(&gembok, i); return r;
    }
    STDMETHODIMP_(NTSTATUS) UnregisterNotificationEvent(PKEVENT e) override {
        KIRQL i; NTSTATUS r = STATUS_NOT_FOUND; KeAcquireSpinLock(&gembok, &i); for (PKEVENT &t : tanda) if (t == e) { t = NULL; r = STATUS_SUCCESS; } KeReleaseSpinLock(&gembok, i); return r;
    }

    STDMETHODIMP_(NTSTATUS) SetFormat(PKSDATAFORMAT f) override { return BentukCocok(arah, f) ? STATUS_SUCCESS : STATUS_NOT_SUPPORTED; }
    STDMETHODIMP_(NTSTATUS) GetPosition(PKSAUDIO_POSITION p) override { p->PlayOffset = p->WriteOffset = Letak(); return STATUS_SUCCESS; }
    STDMETHODIMP_(VOID) GetHWLatency(PKSRTAUDIO_HWLATENCY l) override { l->FifoSize = LAJU / 1000 * (arah ? 2 : 4); l->ChipsetDelay = 0; l->CodecDelay = 0; }
    STDMETHODIMP_(NTSTATUS) GetPositionRegister(PKSRTAUDIO_HWREGISTER) override { return STATUS_NOT_SUPPORTED; }
    STDMETHODIMP_(NTSTATUS) GetClockRegister(PKSRTAUDIO_HWREGISTER) override { return STATUS_NOT_SUPPORTED; }

    void Diam() { if (!berjalan) return; if (jam) ExCancelTimer(jam, NULL); suara_jeda(arah); berjalan = false; }
    void Tutup() { if (!terbuka) return; terbuka = false; if (penguat) { suara_penguat(0); penguat = false; } suara_tutup(arah); suara_jalur(arah, 0); }
    STDMETHODIMP_(NTSTATUS) SetState(KSSTATE baru) override {
        Pegang p; int g = 0; if (baru == keadaan) return STATUS_SUCCESS;
        if (baru != KSSTATE_RUN) Diam();
        if (baru < KSSTATE_PAUSE) Tutup();
        else if (!terbuka && ukuran) {
            Posisi[arah][0] = 0; Posisi[arah][1] = 0; sinkron();
            g = suara_jalur(arah, 1); if (!g) g = suara_buka(arah, fisik, ukuran, PosisiFisik[arah], LAJU, arah ? 1 : 2);
            terbuka = true; if (g) Tutup(); else h_log("%s: aliran %d byte di %x, bagian %d\n", arah ? "mikrofon" : "speaker", ukuran, (u32)fisik, bagian);
        }
        if (!g && baru == KSSTATE_RUN && !berjalan) {
            if (terbuka && !arah && !penguat) { suara_penguat(1); penguat = true; }     /* sebelum jalan: jalurnya masih sunyi, dan bunyi pertama tidak terpotong */
            g = terbuka ? suara_jalan(arah) : -904;
            if (!g) {
                berjalan = true; ULONG ms = bagian / (LAJU / 1000 * (arah ? 2 : 4)) / 5; LONGLONG detak = 10000ll * (ms < 1 ? 1 : ms > 5 ? 5 : ms);
                if (jam) { potong = (LONG)(Letak() / bagian); ExSetTimer(jam, -detak, detak, NULL); }
            }
        }
        if (g) { h_log("%s: keadaan %d -> %d gagal, kode %d\n", arah ? "mikrofon" : "speaker", keadaan, baru, g); catatan_simpan(); return STATUS_IO_DEVICE_ERROR; }
        static int simpan; if (simpan < 12 && baru == KSSTATE_RUN) { simpan++; h_log("%s: berjalan\n", arah ? "mikrofon" : "speaker"); catatan_simpan(); }
        keadaan = baru; return STATUS_SUCCESS;
    }
};

/* ================= perangkat gelombang dan topologi ================= */
struct MiniGelombang final : IMiniportWaveRT, IMiniportAudioSignalProcessing {
    using Muka = IMiniportWaveRT; LONG acuan = 1; const int arah; volatile LONG terpakai = 0;
    MiniGelombang(int a) : arah(a) {}
    STDMETHODIMP_(NTSTATUS) QueryInterface(REFIID i, PVOID *o) override {
        if (IsEqualGUIDAligned(i, IID_IUnknown) || IsEqualGUIDAligned(i, IID_IMiniport) || IsEqualGUIDAligned(i, IID_IMiniportWaveRT)) *o = static_cast<IMiniportWaveRT *>(this);
        else if (IsEqualGUIDAligned(i, IID_IMiniportAudioSignalProcessing)) *o = static_cast<IMiniportAudioSignalProcessing *>(this);
        else { *o = NULL; return STATUS_INVALID_PARAMETER; }
        AddRef(); return STATUS_SUCCESS;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&acuan); }
    STDMETHODIMP_(ULONG) Release() override { LONG n = InterlockedDecrement(&acuan); if (!n) ExFreePoolWithTag(this, JENIS); return n; }
    STDMETHODIMP_(NTSTATUS) GetDescription(PPCFILTER_DESCRIPTOR *d) override { *d = &Gelombang[arah]; return STATUS_SUCCESS; }
    STDMETHODIMP_(NTSTATUS) Init(PUNKNOWN, PRESOURCELIST, PPORTWAVERT) override { return STATUS_SUCCESS; }
    STDMETHODIMP_(NTSTATUS) GetDeviceDescription(PDEVICE_DESCRIPTION d) override {
        RtlZeroMemory(d, sizeof *d); d->Master = TRUE; d->ScatterGather = TRUE; d->Dma32BitAddresses = TRUE; d->InterfaceType = PCIBus; d->MaximumLength = 0xFFFFFFFF; return STATUS_SUCCESS;
    }
    STDMETHODIMP_(NTSTATUS) GetModes(ULONG pin, GUID *mode, ULONG *n) override {
        if (pin > 1) return STATUS_INVALID_PARAMETER;
        if (pin != (arah ? ALIR_REKAM : ALIR_PUTAR)) return STATUS_NOT_SUPPORTED;
        NTSTATUS r = STATUS_SUCCESS; if (mode) { if (*n < 1) r = STATUS_BUFFER_TOO_SMALL; else mode[0] = AUDIO_SIGNALPROCESSINGMODE_DEFAULT; }
        *n = 1; return r;
    }
    STDMETHODIMP_(NTSTATUS) DataRangeIntersection(ULONG pin, PKSDATARANGE minta, PKSDATARANGE, ULONG besar, PVOID hasil, PULONG perlu) override {
        if (pin != (arah ? ALIR_REKAM : ALIR_PUTAR)) return STATUS_NOT_IMPLEMENTED;
        if (minta->Specifier != KSDATAFORMAT_SPECIFIER_WAVEFORMATEX || minta->FormatSize < sizeof(KSDATARANGE_AUDIO)) return STATUS_NOT_IMPLEMENTED;
        auto *a = (PKSDATARANGE_AUDIO)minta; if (a->MaximumChannels < Bentuk[arah].WaveFormatExt.Format.nChannels || a->MinimumBitsPerSample > 16 || a->MaximumBitsPerSample < 16 || a->MinimumSampleFrequency > LAJU || a->MaximumSampleFrequency < LAJU) return STATUS_NO_MATCH;
        *perlu = sizeof Bentuk[arah]; if (!besar) return STATUS_BUFFER_OVERFLOW; if (besar < *perlu) return STATUS_BUFFER_TOO_SMALL;
        RtlCopyMemory(hasil, &Bentuk[arah], *perlu); return STATUS_SUCCESS;
    }
    STDMETHODIMP_(NTSTATUS) NewStream(PMINIPORTWAVERTSTREAM *keluar, PPORTWAVERTSTREAM, ULONG pin, BOOLEAN rekam, PKSDATAFORMAT f) override {
        *keluar = NULL; if (pin != (arah ? ALIR_REKAM : ALIR_PUTAR) || !rekam != !arah) return STATUS_INVALID_PARAMETER;
        if (!BentukCocok(arah, f)) return STATUS_NO_MATCH;
        if (InterlockedExchange(&terpakai, 1)) return STATUS_INSUFFICIENT_RESOURCES;
        void *p = ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(Aliran), JENIS); if (!p) { terpakai = 0; return STATUS_INSUFFICIENT_RESOURCES; }
        *keluar = new (p) Aliran(arah, &terpakai); return STATUS_SUCCESS;
    }
};
struct MiniTopologi final : IMiniportTopology {
    using Muka = IMiniportTopology; LONG acuan = 1; const int arah;
    MiniTopologi(int a) : arah(a) {}
    STDMETHODIMP_(NTSTATUS) QueryInterface(REFIID i, PVOID *o) override {
        if (!IsEqualGUIDAligned(i, IID_IUnknown) && !IsEqualGUIDAligned(i, IID_IMiniport) && !IsEqualGUIDAligned(i, IID_IMiniportTopology)) { *o = NULL; return STATUS_INVALID_PARAMETER; }
        *o = static_cast<IMiniportTopology *>(this); AddRef(); return STATUS_SUCCESS;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&acuan); }
    STDMETHODIMP_(ULONG) Release() override { LONG n = InterlockedDecrement(&acuan); if (!n) ExFreePoolWithTag(this, JENIS); return n; }
    STDMETHODIMP_(NTSTATUS) GetDescription(PPCFILTER_DESCRIPTOR *d) override { *d = &Topologi[arah]; return STATUS_SUCCESS; }
    STDMETHODIMP_(NTSTATUS) Init(PUNKNOWN, PRESOURCELIST, PPORTTOPOLOGY) override { return STATUS_SUCCESS; }
    STDMETHODIMP_(NTSTATUS) DataRangeIntersection(ULONG, PKSDATARANGE, PKSDATARANGE, ULONG, PVOID, PULONG) override { return STATUS_NOT_IMPLEMENTED; }
};

/* Windows bertanya: bentuk ini bisa? (SET) atau: bentuk bawaannya apa? (GET) */
static NTSTATUS UrusBentuk(PPCPROPERTY_REQUEST q) {
    int arah = static_cast<MiniGelombang *>((IMiniportWaveRT *)q->MajorTarget)->arah;
    if (q->InstanceSize < sizeof(KSP_PIN) - sizeof(KSPROPERTY)) return STATUS_INVALID_PARAMETER;
    auto *pin = CONTAINING_RECORD(q->Instance, KSP_PIN, PinId); if (pin->PinId > 1) return STATUS_INVALID_PARAMETER;
    if (pin->PinId != (ULONG)(arah ? ALIR_REKAM : ALIR_PUTAR)) return STATUS_NOT_SUPPORTED;
    if (q->Verb & KSPROPERTY_TYPE_BASICSUPPORT) {
        if (q->ValueSize >= sizeof(KSPROPERTY_DESCRIPTION)) {
            auto *d = (PKSPROPERTY_DESCRIPTION)q->Value; RtlZeroMemory(d, sizeof *d); d->AccessFlags = q->PropertyItem->Flags; d->DescriptionSize = sizeof *d;
            d->PropTypeSet.Set = KSPROPTYPESETID_General; d->PropTypeSet.Id = VT_ILLEGAL; q->ValueSize = sizeof *d; return STATUS_SUCCESS;
        }
        if (q->ValueSize >= sizeof(ULONG)) { *(ULONG *)q->Value = q->PropertyItem->Flags; q->ValueSize = sizeof(ULONG); return STATUS_SUCCESS; }
        q->ValueSize = 0; return STATUS_BUFFER_TOO_SMALL;
    }
    if (q->PropertyItem->Id == KSPROPERTY_PIN_PROPOSEDATAFORMAT) {
        if (!(q->Verb & KSPROPERTY_TYPE_SET)) return STATUS_INVALID_DEVICE_REQUEST;
        if (!q->ValueSize) { q->ValueSize = sizeof(KSDATAFORMAT_WAVEFORMATEXTENSIBLE); return STATUS_BUFFER_OVERFLOW; }
        if (q->ValueSize < sizeof(KSDATAFORMAT_WAVEFORMATEX)) return STATUS_BUFFER_TOO_SMALL;
        auto *f = (PKSDATAFORMAT)q->Value; return f->FormatSize <= q->ValueSize && BentukCocok(arah, f) ? STATUS_SUCCESS : STATUS_NO_MATCH;
    }
    /* PROPOSEDATAFORMAT2: jawabannya bentuk bawaan, disusul daftar sifat yang dikirim penanya */
    auto *sifat = (PKSMULTIPLE_ITEM)(pin + 1); LONG_PTR n = (PUCHAR)q->Instance + q->InstanceSize - (PUCHAR)sifat; if (n < (LONG_PTR)sizeof(KSMULTIPLE_ITEM) || n > 4096) return STATUS_INVALID_PARAMETER;
    ULONG b = (sizeof Bentuk[arah] + 7) & ~7u, perlu = b + (ULONG)n;
    if (!q->ValueSize) { q->ValueSize = perlu; return STATUS_BUFFER_OVERFLOW; }
    if (q->ValueSize < perlu) return STATUS_BUFFER_TOO_SMALL;
    RtlZeroMemory(q->Value, b); RtlCopyMemory(q->Value, &Bentuk[arah], sizeof Bentuk[arah]); ((PKSDATAFORMAT)q->Value)->Flags = KSDATAFORMAT_ATTRIBUTES;
    RtlCopyMemory((PUCHAR)q->Value + b, sifat, n); q->ValueSize = perlu; return STATUS_SUCCESS;
}

/* ================= pendaftaran ke Windows ================= */
static NTSTATUS Daftarkan(PDEVICE_OBJECT d, PIRP irp, PRESOURCELIST sumber, const WCHAR *nama, REFCLSID kelas, PUNKNOWN mini, PPORT *port) {
    if (!mini) return STATUS_INSUFFICIENT_RESOURCES;
    NTSTATUS r = PcNewPort(port, kelas); if (NT_SUCCESS(r)) r = (*port)->Init(d, irp, mini, NULL, sumber);
    if (NT_SUCCESS(r)) r = PcRegisterSubdevice(d, (PWSTR)nama, *port);
    mini->Release(); if (!NT_SUCCESS(r)) h_log("%S: %x\n", nama, r);
    return r;
}
template <class T> static PUNKNOWN Buat(int arah) { void *p = ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(T), JENIS); return p ? (PUNKNOWN)(typename T::Muka *)new (p) T(arah) : NULL; }

static NTSTATUS Mulai(PDEVICE_OBJECT d, PIRP irp, PRESOURCELIST sumber) {
    int g; { Pegang p; g = AdspHidup ? 0 : NyalakanAdsp(); }
    if (g) { ULONG k = (ULONG)g; Penjaga(L"Keadaan", &k, true); return STATUS_DEVICE_HARDWARE_ERROR; }
    static const WCHAR *const nama[2][2] = {{L"WaveSpeaker", L"TopologySpeaker"}, {L"WaveMic", L"TopologyMic"}}; NTSTATUS r = STATUS_SUCCESS;
    for (int a = 0; NT_SUCCESS(r) && a < 2; a++) {
        PPORT gel = NULL, top = NULL;
        r = Daftarkan(d, irp, sumber, nama[a][0], CLSID_PortWaveRT, Buat<MiniGelombang>(a), &gel);
        if (NT_SUCCESS(r)) r = Daftarkan(d, irp, sumber, nama[a][1], CLSID_PortTopology, Buat<MiniTopologi>(a), &top);
        if (NT_SUCCESS(r)) r = a ? PcRegisterPhysicalConnection(d, top, 1, gel, 0) : PcRegisterPhysicalConnection(d, gel, 1, top, 0);
        if (gel) gel->Release(); if (top) top->Release();
    }
    ULONG k = (ULONG)r; Penjaga(L"Keadaan", &k, true); h_log("perangkat suara: %x\n", r); catatan_simpan(); return r;
}
static NTSTATUS Tambah(PDRIVER_OBJECT drv, PDEVICE_OBJECT pdo) { Pdo = pdo; return PcAddAdapterDevice(drv, pdo, Mulai, 4, 0); }
static NTSTATUS Pnp(PDEVICE_OBJECT d, PIRP irp) {
    UCHAR m = IoGetCurrentIrpStackLocation(irp)->MinorFunction; NTSTATUS r = PcDispatchIrp(d, irp);
    if (m == IRP_MN_REMOVE_DEVICE || m == IRP_MN_STOP_DEVICE) MatikanAdsp();
    return r;
}
static PDRIVER_UNLOAD BongkarPc;
static void Bongkar(PDRIVER_OBJECT d) {
    if (BongkarPc) BongkarPc(d);
    MatikanAdsp(); for (int a = 0; a < 2; a++) if (Posisi[a]) MmFreeContiguousMemory((PVOID)Posisi[a]);
    hal_bubar();
}
extern "C" NTSTATUS DriverEntry(PDRIVER_OBJECT d, PUNICODE_STRING kunci) {
    Driver = d; KeInitializeEvent(&Kunci, SynchronizationEvent, TRUE); ExInitializeDriverRuntime(DrvRtPoolNxOptIn);
    NTSTATUS r = PcInitializeAdapterDriver(d, kunci, Tambah); if (!NT_SUCCESS(r)) return r;
    d->MajorFunction[IRP_MJ_PNP] = Pnp; BongkarPc = d->DriverUnload; d->DriverUnload = Bongkar; return r;
}
