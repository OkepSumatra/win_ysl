/* Windows palsu di PC: memanggil driver suara seperti portcls, dengan ADSP palsu, untuk mencari salah logika sebelum ke HP. */
#include "yslsuara.cpp"
#include <stdarg.h>
extern "C" { int printf(const char *, ...); void *malloc(size_t); void free(void *); void exit(int); int vprintf(const char *, va_list); void *calloc(size_t, size_t); }
static int salah; static void *Pakai[4096]; static int nPakai;
#define HARUS(x) do { if (!(x)) { printf("SALAH baris %d: %s\n", __LINE__, #x); salah++; } } while (0)
/* ---- ADSP palsu: mencatat urutan perintah dan memeriksa bahwa urutannya masuk akal ---- */
static void *Tetap[16]; static int nTetap;
static bool jalur_[2], buka_[2], jalan_[2], penguat_; static int gagal_di; static int hitung;
static int langkah(const char *n, int a, bool boleh) { hitung++; printf("  adsp %s(%d)%s\n", n, a, boleh ? "" : "  <== URUTAN SALAH"); if (!boleh) salah++; return gagal_di && --gagal_di == 0 ? -1 : 0; }
extern "C" {
int smem_siap(void) { return 0; } void smd_bersih(u32) {} int pas_nyalakan(const fw_kepala *f, u64) { return f->pas == 1 ? 0 : -5; } int pas_matikan(u32) { printf("  adsp mati\n"); return 0; }
int suara_siap(void) { return 0; } void suara_dengar(void) {}
int suara_jalur(int a, int n) { int r = langkah(n ? "jalur nyala" : "jalur mati", a, true); if (!r) jalur_[a] = n; return r; }
int suara_buka(int a, u64 c, u32 b, u64 p, u32 l, u32 s) { HARUS(c && !(c & 4095) && b && p && l == 48000 && s == (a ? 1u : 2u)); int r = langkah("buka", a, jalur_[a] && !buka_[a]); if (!r) buka_[a] = true; return r; }
int suara_jalan(int a) { int r = langkah("jalan", a, buka_[a] && !jalan_[a]); if (!r) jalan_[a] = true; return r; }
int suara_jeda(int a) { int r = langkah("jeda", a, jalan_[a]); jalan_[a] = false; return r; }
int suara_tutup(int a) { int r = langkah("tutup", a, !jalan_[a]); buka_[a] = false; return r; }
void suara_penguat(int n) { langkah(n ? "penguat nyala" : "penguat mati", 0, n ? buka_[0] && !jalan_[0] : !jalan_[0]); penguat_ = n; }
void suara_lepas(void) { langkah("lepas", 0, !jalan_[0] && !jalan_[1]); }
void h_log(const char *f, ...) { va_list v; va_start(v, f); printf("  catatan: "); vprintf(f, v); va_end(v); } void h_tunda(u32) {} void catatan_simpan(void) {} void hal_bubar(void) {}
void hal_nol(void *p, ULONG n) { memset(p, 0, n); } void hal_salin(void *t, const void *s, ULONG n) { memcpy(t, s, n); }
void *hal_ram_bersama(ULONG n, u64 *f) { void *p = calloc(1, n + 8192); p = (void *)(((u64)p + 4095) & ~4095ull); *f = (u64)p; Tetap[nTetap++] = p; return p; }
/* ---- kernel palsu ---- */
PVOID ExAllocatePool2(POOL_FLAGS, SIZE_T n, ULONG) { void *p = calloc(1, n); Pakai[nPakai++] = p; return p; }
void ExFreePoolWithTag(PVOID p, ULONG) { bool ada = false; for (int i = 0; i < nPakai; i++) if (Pakai[i] == p) { Pakai[i] = Pakai[--nPakai]; ada = true; break; } HARUS(ada); free(p); }
static EXT_CALLBACK *Panggil; static void *PanggilKe; static bool JamHidup;
PEX_TIMER ExAllocateTimer(PEXT_CALLBACK c, PVOID k, ULONG) { Panggil = c; PanggilKe = k; return (PEX_TIMER)1; } BOOLEAN ExSetTimer(PEX_TIMER, LONGLONG d, LONGLONG p, PEXT_SET_PARAMETERS) { HARUS(d < 0 && p >= 10000 && p <= 50000); JamHidup = true; return 0; }
BOOLEAN ExCancelTimer(PEX_TIMER, PEXT_CANCEL_PARAMETERS) { JamHidup = false; return 1; } BOOLEAN ExDeleteTimer(PEX_TIMER, BOOLEAN, BOOLEAN, PEXT_DELETE_PARAMETERS) { JamHidup = false; return 1; }
void KeInitializeEvent(PRKEVENT e, EVENT_TYPE, BOOLEAN s) { e->Header.SignalState = s; } NTSTATUS KeWaitForSingleObject(PVOID e, KWAIT_REASON, KPROCESSOR_MODE, BOOLEAN, PLARGE_INTEGER) { HARUS(((PRKEVENT)e)->Header.SignalState == 1); ((PRKEVENT)e)->Header.SignalState = 0; return 0; }
LONG KeSetEvent(PRKEVENT e, KPRIORITY, BOOLEAN) { LONG l = e->Header.SignalState; e->Header.SignalState = 1; return l; }
PMDL MmAllocatePagesForMdlEx(PHYSICAL_ADDRESS, PHYSICAL_ADDRESS, PHYSICAL_ADDRESS, SIZE_T n, MEMORY_CACHING_TYPE, ULONG) { static int kali; ULONG h = BYTES_TO_PAGES(n); auto m = (PMDL)ExAllocatePool2(0, sizeof(MDL) + 8 * h, 0); m->ByteCount = (ULONG)n; for (ULONG i = 0; i < h; i++) MmGetMdlPfnArray(m)[i] = 0xA0000 + i * (++kali > 3 ? 2 : 1); return m; }
void MmFreePagesFromMdl(PMDL) {} static void *peta_; PVOID MmMapLockedPagesSpecifyCache(PMDL m, KPROCESSOR_MODE, MEMORY_CACHING_TYPE, PVOID, ULONG, ULONG) { return peta_ = calloc(1, m->ByteCount + 4096); } void MmUnmapLockedPages(PVOID p, PMDL) { HARUS(p == peta_); free(p); }
PVOID MmAllocateContiguousNodeMemory(SIZE_T n, PHYSICAL_ADDRESS, PHYSICAL_ADDRESS, PHYSICAL_ADDRESS, ULONG, NODE_REQUIREMENT) { return ExAllocatePool2(0, n, 0); } void MmFreeContiguousMemory(PVOID p) { for (int i = 0; i < nTetap; i++) if (Tetap[i] == p) { Tetap[i] = Tetap[--nTetap]; return; } ExFreePool(p); }
PMDL IoAllocateMdl(PVOID, ULONG n, BOOLEAN, BOOLEAN, PIRP) { auto m = (PMDL)ExAllocatePool2(0, sizeof(MDL) + 8 * 300, 0); m->ByteCount = n; return m; } void IoFreeMdl(PMDL m) { ExFreePool(m); } void MmBuildMdlForNonPagedPool(PMDL) {} PHYSICAL_ADDRESS MmGetPhysicalAddress(PVOID) { PHYSICAL_ADDRESS a; a.QuadPart = 0xB0000000; return a; }
KAFFINITY KeSetSystemAffinityThreadEx(KAFFINITY) { return 0; } void KeRevertToUserAffinityThreadEx(KAFFINITY) {}
static ULONG RegMencoba, RegKeadaan = 77; NTSTATUS IoOpenDeviceRegistryKey(PDEVICE_OBJECT, ULONG, ACCESS_MASK, PHANDLE h) { *h = (HANDLE)5; return 0; } NTSTATUS ZwClose(HANDLE) { return 0; } NTSTATUS ZwFlushKey(HANDLE) { return 0; }
NTSTATUS ZwSetValueKey(HANDLE, PUNICODE_STRING n, ULONG, ULONG, PVOID d, ULONG) { *(n->Buffer[0] == 'M' ? &RegMencoba : &RegKeadaan) = *(ULONG *)d; return 0; }
NTSTATUS ZwQueryValueKey(HANDLE, PUNICODE_STRING n, KEY_VALUE_INFORMATION_CLASS, PVOID b, ULONG, PULONG) { auto *v = (KEY_VALUE_PARTIAL_INFORMATION *)b; v->DataLength = 4; *(ULONG *)v->Data = RegMencoba; return 0; }
NTSTATUS IoQueryFullDriverPath(PDRIVER_OBJECT, PUNICODE_STRING j) { static const WCHAR n[] = L"\\??\\C:\\Windows\\System32\\DriverStore\\x\\yslsuara.sys"; j->Buffer = (WCHAR *)ExAllocatePool2(0, sizeof n, 0); RtlCopyMemory(j->Buffer, n, sizeof n); j->Length = sizeof n - 2; return 0; }
static const char *Firmware; static int dibuka; void *fopen(const char *, const char *); size_t fread(void *, size_t, size_t, void *); int fseek(void *, long, int); long ftell(void *); static void *fw;
NTSTATUS ZwCreateFile(PHANDLE h, ACCESS_MASK, POBJECT_ATTRIBUTES o, PIO_STATUS_BLOCK, PLARGE_INTEGER, ULONG, ULONG, ULONG, ULONG, PVOID, ULONG) { dibuka++; printf("  buka berkas %.*S\n", o->ObjectName->Length / 2, o->ObjectName->Buffer); fw = fopen(Firmware, "rb"); *h = fw; return fw ? 0 : STATUS_OBJECT_NAME_NOT_FOUND; }
NTSTATUS ZwQueryInformationFile(HANDLE, PIO_STATUS_BLOCK, PVOID b, ULONG, FILE_INFORMATION_CLASS) { fseek(fw, 0, 2); ((FILE_STANDARD_INFORMATION *)b)->EndOfFile.QuadPart = ftell(fw); fseek(fw, 0, 0); return 0; } NTSTATUS ZwReadFile(HANDLE, HANDLE, PIO_APC_ROUTINE, PVOID, PIO_STATUS_BLOCK s, PVOID b, ULONG n, PLARGE_INTEGER, PULONG) { s->Information = fread(b, 1, n, fw); return 0; }
static int titip; void *hal_titipan(int mana, ULONG maks, ULONG *n, ULONG tag) { HARUS(mana == FW_ADSP && tag == JENIS); if (!titip) return NULL; void *f = fopen(Firmware, "rb"); if (!f) return NULL; fseek(f, 0, 2); *n = ftell(f); fseek(f, 0, 0); HARUS(*n <= maks); void *p = ExAllocatePool2(0, *n, tag); fread(p, 1, *n, f); if (titip == 2) *(u8 *)p ^= 1; return p; }
/* ---- portcls palsu ---- */
}
struct PortPalsu : IPort {
    LONG n = 1; IMiniportWaveRT *gel = NULL; IMiniportTopology *top = NULL; IMiniportAudioSignalProcessing *asp = NULL; PPCFILTER_DESCRIPTOR d = NULL; bool wave;
    PortPalsu(bool w) : wave(w) {}
    STDMETHODIMP_(NTSTATUS) QueryInterface(REFIID, PVOID *) override { return STATUS_NOT_SUPPORTED; } STDMETHODIMP_(ULONG) AddRef() override { return ++n; } STDMETHODIMP_(ULONG) Release() override { return --n; }
    STDMETHODIMP_(NTSTATUS) GetDeviceProperty(DEVICE_REGISTRY_PROPERTY, ULONG, PVOID, PULONG) override { return -1; } STDMETHODIMP_(NTSTATUS) NewRegistryKey(PREGISTRYKEY *, PUNKNOWN, ULONG, ACCESS_MASK, POBJECT_ATTRIBUTES, ULONG, PULONG) override { return -1; }
    STDMETHODIMP_(NTSTATUS) Init(PDEVICE_OBJECT, PIRP, PUNKNOWN m, PUNKNOWN, PRESOURCELIST) override {
        PVOID x; NTSTATUS r;
        if (wave) { HARUS(!m->QueryInterface(IID_IMiniportWaveRT, &x)); gel = (IMiniportWaveRT *)x; r = gel->Init(NULL, NULL, NULL); HARUS(!gel->GetDescription(&d)); HARUS(!m->QueryInterface(IID_IMiniportAudioSignalProcessing, &x)); asp = (IMiniportAudioSignalProcessing *)x; DEVICE_DESCRIPTION dd; HARUS(!gel->GetDeviceDescription(&dd)); }
        else { HARUS(!m->QueryInterface(IID_IMiniportTopology, &x)); top = (IMiniportTopology *)x; r = top->Init(NULL, NULL, NULL); HARUS(!top->GetDescription(&d)); }
        HARUS(d->PinCount == 2 && d->PinSize == sizeof(PCPIN_DESCRIPTOR) && d->Pins && d->Connections && d->NodeSize == sizeof(PCNODE_DESCRIPTOR)); int alir = 0;
        for (ULONG i = 0; i < d->PinCount; i++) { auto &p = d->Pins[i]; auto &k = p.KsPinDescriptor; HARUS(k.DataRangesCount >= 1 && k.DataRanges[0]->FormatSize >= sizeof(KSDATARANGE) && k.Category); alir += k.Communication == KSPIN_COMMUNICATION_SINK; HARUS((k.Communication == KSPIN_COMMUNICATION_SINK) == (p.MaxGlobalInstanceCount == 1));
            if (k.DataRanges[0]->Flags & KSDATARANGE_ATTRIBUTES) { HARUS(k.DataRangesCount == 2); auto *s = (PKSATTRIBUTE_LIST)k.DataRanges[1]; HARUS(s->Count == 1 && s->Attributes[0]->Size == sizeof(KSATTRIBUTE) && s->Attributes[0]->Attribute == KSATTRIBUTEID_AUDIOSIGNALPROCESSING_MODE); } }
        HARUS(alir == (wave ? 1 : 0)); for (ULONG i = 0; i < d->ConnectionCount; i++) { auto &c = d->Connections[i]; HARUS((c.FromNode == PCFILTER_NODE ? c.FromNodePin < 2 : c.FromNode < d->NodeCount) && (c.ToNode == PCFILTER_NODE ? c.ToNodePin < 2 : c.ToNode < d->NodeCount)); }
        return r;
    }
};
static PortPalsu *Port[4]; static int nPort; static PDRIVER_ADD_DEVICE TambahKe; static PCPFNSTARTDEVICE MulaiKe;
extern "C" {
NTSTATUS PcNewPort(PPORT *p, REFCLSID k) { bool w = IsEqualGUIDAligned(k, CLSID_PortWaveRT); HARUS(w || IsEqualGUIDAligned(k, CLSID_PortTopology)); Port[nPort] = new (malloc(sizeof(PortPalsu))) PortPalsu(w); *p = Port[nPort++]; return 0; }
NTSTATUS PcRegisterSubdevice(PDEVICE_OBJECT, PWSTR n, PUNKNOWN) { printf("  terdaftar %S\n", n); return 0; } NTSTATUS PcRegisterPhysicalConnection(PDEVICE_OBJECT, PUNKNOWN a, ULONG x, PUNKNOWN b, ULONG y) { auto *p = (PortPalsu *)a, *q = (PortPalsu *)b; printf("  sambungan %s:%d -> %s:%d\n", p->wave ? "gelombang" : "topologi", x, q->wave ? "gelombang" : "topologi", y); HARUS(p->d->Pins[x].KsPinDescriptor.DataFlow == KSPIN_DATAFLOW_OUT && q->d->Pins[y].KsPinDescriptor.DataFlow == KSPIN_DATAFLOW_IN && p->d->Pins[x].KsPinDescriptor.Communication == KSPIN_COMMUNICATION_NONE && q->d->Pins[y].KsPinDescriptor.Communication == KSPIN_COMMUNICATION_NONE); return 0; }
NTSTATUS PcInitializeAdapterDriver(PDRIVER_OBJECT, PUNICODE_STRING, PDRIVER_ADD_DEVICE a) { TambahKe = a; return 0; } NTSTATUS PcAddAdapterDevice(PDRIVER_OBJECT, PDEVICE_OBJECT, PCPFNSTARTDEVICE s, ULONG n, ULONG) { HARUS(n >= 4); MulaiKe = s; return 0; } NTSTATUS PcDispatchIrp(PDEVICE_OBJECT, PIRP) { return 0; }
PVOID MmGetSystemRoutineAddress(PUNICODE_STRING) { return NULL; } NTSTATUS RtlGetVersion(PRTL_OSVERSIONINFOW) { return 0; }
void RtlInitUnicodeString(PUNICODE_STRING u, PCWSTR s) { USHORT n = 0; while (s[n]) n++; u->Buffer = (PWSTR)s; u->Length = n * 2; u->MaximumLength = n * 2 + 2; }
#undef KeInitializeSpinLock
void KeInitializeSpinLock(PKSPIN_LOCK l) { *l = 0; } KIRQL KeAcquireSpinLockRaiseToDpc(PKSPIN_LOCK l) { HARUS(!*l); *l = 1; return 0; } void KeReleaseSpinLock(PKSPIN_LOCK l, KIRQL) { *l = 0; } void KeAcquireSpinLockAtDpcLevel(PKSPIN_LOCK l) { HARUS(!*l); *l = 1; } void KeReleaseSpinLockFromDpcLevel(PKSPIN_LOCK l) { *l = 0; }

static void letak(int a, u32 v) { Posisi[a][1] = v; Posisi[a][0] = Posisi[a][0] + 1; }
int main(int n, char **v) {
    Firmware = n > 1 ? v[1] : "ysladsp.bin"; titip = n > 2 ? v[2][0] - '0' : 0; DRIVER_OBJECT d = {};      /* titip: 0 = berkas di folder driver, 1 = dari UEFI, 2 = titipan rusak, jadi kembali ke berkas */ UNICODE_STRING k = {}; printf("== mulai\n"); HARUS(!DriverEntry(&d, &k)); HARUS(!TambahKe(&d, (PDEVICE_OBJECT)1)); HARUS(!MulaiKe(NULL, NULL, NULL)); HARUS(nPort == 4 && RegMencoba == 0 && RegKeadaan == 0 && dibuka == (titip != 1)); if (nPort != 4) return 1;
    for (int a = 0; a < 2; a++) {
        PortPalsu *w = Port[2 * a]; ULONG pin = a, sal = a ? 1 : 2; printf("== arah %d\n", a);
        ULONG nm = 0; HARUS(!w->asp->GetModes(pin, NULL, &nm) && nm == 1); GUID mode; HARUS(!w->asp->GetModes(pin, &mode, &nm) && mode == AUDIO_SIGNALPROCESSINGMODE_DEFAULT); HARUS(w->asp->GetModes(!pin, NULL, &nm) == STATUS_NOT_SUPPORTED); HARUS(w->asp->GetModes(2, NULL, &nm) == STATUS_INVALID_PARAMETER);
        KSDATARANGE_AUDIO r = Jangkauan[a]; r.MaximumChannels = 8; r.MinimumBitsPerSample = 8; r.MaximumBitsPerSample = 32; r.MinimumSampleFrequency = 8000; r.MaximumSampleFrequency = 192000; ULONG perlu = 0; KSDATAFORMAT_WAVEFORMATEXTENSIBLE b;
        HARUS(w->gel->DataRangeIntersection(pin, &r.DataRange, w->d->Pins[pin].KsPinDescriptor.DataRanges[0], 0, NULL, &perlu) == STATUS_BUFFER_OVERFLOW && perlu == sizeof b); HARUS(!w->gel->DataRangeIntersection(pin, &r.DataRange, w->d->Pins[pin].KsPinDescriptor.DataRanges[0], sizeof b, &b, &perlu) && b.WaveFormatExt.Format.nChannels == sal && b.WaveFormatExt.Format.nAvgBytesPerSec == 96000 * sal && b.WaveFormatExt.Format.cbSize == 22 && b.DataFormat.FormatSize == sizeof b);
        r.MaximumSampleFrequency = 44100; HARUS(w->gel->DataRangeIntersection(pin, &r.DataRange, NULL, sizeof b, &b, &perlu) == STATUS_NO_MATCH);
        /* pertanyaan bentuk */
        PCPROPERTY_REQUEST q = {}; q.MajorTarget = w->gel; q.PropertyItem = &w->d->AutomationTable->Properties[0]; struct { KSP_PIN p; KSMULTIPLE_ITEM m; KSATTRIBUTE_AUDIOSIGNALPROCESSING_MODE s; } ins = {}; ins.p.PinId = pin; ins.m.Size = sizeof ins.m + sizeof ins.s; ins.m.Count = 1; ins.s.AttributeHeader.Size = sizeof ins.s; ins.s.AttributeHeader.Attribute = KSATTRIBUTEID_AUDIOSIGNALPROCESSING_MODE; ins.s.SignalProcessingMode = AUDIO_SIGNALPROCESSINGMODE_DEFAULT;
        q.Instance = &ins.p.PinId; q.InstanceSize = sizeof(KSP_PIN) - sizeof(KSPROPERTY); q.Verb = KSPROPERTY_TYPE_SET; q.Value = &b; q.ValueSize = sizeof b; HARUS(!q.PropertyItem->Handler(&q)); b.WaveFormatExt.Format.nSamplesPerSec = 44100; HARUS(q.PropertyItem->Handler(&q) == STATUS_NO_MATCH); ins.p.PinId = !pin; HARUS(q.PropertyItem->Handler(&q) == STATUS_NOT_SUPPORTED); ins.p.PinId = pin;
        UCHAR ruang[512]; q.PropertyItem = &w->d->AutomationTable->Properties[1]; q.InstanceSize = sizeof ins - sizeof(KSPROPERTY); q.Verb = KSPROPERTY_TYPE_GET; q.Value = NULL; q.ValueSize = 0; HARUS(q.PropertyItem->Handler(&q) == STATUS_BUFFER_OVERFLOW && q.ValueSize > sizeof b && q.ValueSize < 512); q.Value = ruang; HARUS(!q.PropertyItem->Handler(&q)); HARUS(BentukCocok(a, (PKSDATAFORMAT)ruang) && ((PKSDATAFORMAT)ruang)->Flags == KSDATAFORMAT_ATTRIBUTES);
        q.Verb = KSPROPERTY_TYPE_BASICSUPPORT; q.ValueSize = 4; HARUS(!q.PropertyItem->Handler(&q) && *(ULONG *)ruang == (KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_BASICSUPPORT)); q.ValueSize = 512; HARUS(!q.PropertyItem->Handler(&q) && q.ValueSize == sizeof(KSPROPERTY_DESCRIPTION));
        /* aliran, dua kali: berhasil semua */
        for (int kali = 0; kali < 3; kali++) {
            PMINIPORTWAVERTSTREAM s = NULL, s2 = NULL; HARUS(!w->gel->NewStream(&s, NULL, pin, (BOOLEAN)a, &Bentuk[a].DataFormat)); HARUS(w->gel->NewStream(&s2, NULL, pin, (BOOLEAN)a, &Bentuk[a].DataFormat) == STATUS_INSUFFICIENT_RESOURCES && !s2); PVOID x; HARUS(!s->QueryInterface(IID_IMiniportWaveRTStreamNotification, &x)); auto *nt = (IMiniportWaveRTStreamNotification *)x; HARUS(s->QueryInterface(IID_IDrmAudioStream, &x) != 0 && !x);
            PMDL m; ULONG jadi, geser; MEMORY_CACHING_TYPE c; KSAUDIO_POSITION ps; KEVENT e = {}; HARUS(!nt->AllocateBufferWithNotification(2, 1920 * sal - 3, &m, &jadi, &geser, &c) && jadi == 1920 * sal && !geser && c == MmWriteCombined && m); HARUS(nt->AllocateBufferWithNotification(2, 1920, &m, &jadi, &geser, &c)); HARUS(!nt->RegisterNotificationEvent(&e));
            letak(a, 555); HARUS(!s->GetPosition(&ps) && ps.PlayOffset == 0); if (kali == 2) gagal_di = 1; HARUS(!s->SetState(KSSTATE_ACQUIRE)); NTSTATUS rp = s->SetState(KSSTATE_PAUSE); HARUS(kali == 2 ? rp != 0 : rp == 0);
            if (kali < 2) { HARUS(!s->GetPosition(&ps) && ps.PlayOffset == 0 && !JamHidup); HARUS(!s->SetState(KSSTATE_RUN) && JamHidup && !!penguat_ == !a); e.Header.SignalState = 0; Panggil((PEX_TIMER)1, PanggilKe); HARUS(!e.Header.SignalState); letak(a, 960 * sal); Panggil((PEX_TIMER)1, PanggilKe); HARUS(e.Header.SignalState); e.Header.SignalState = 0; letak(a, 960 * sal + 96 * sal); Panggil((PEX_TIMER)1, PanggilKe); HARUS(!e.Header.SignalState); letak(a, 96 * sal); Panggil((PEX_TIMER)1, PanggilKe); HARUS(e.Header.SignalState); HARUS(!s->GetPosition(&ps) && ps.PlayOffset == 96 * sal && ps.WriteOffset == 96 * sal);
                HARUS(!s->SetState(KSSTATE_PAUSE) && !JamHidup && !jalan_[a]); HARUS(!s->SetState(KSSTATE_RUN) && jalan_[a]); if (!kali) { HARUS(!s->SetState(KSSTATE_PAUSE) && !s->SetState(KSSTATE_ACQUIRE) && !s->SetState(KSSTATE_STOP) && !buka_[a] && !jalur_[a]); HARUS(!s->GetPosition(&ps) && ps.PlayOffset == 0); } }
            if (kali != 1) { HARUS(!nt->UnregisterNotificationEvent(&e)); nt->FreeBufferWithNotification(m, jadi); }
            nt->Release(); s->Release(); HARUS(!buka_[a] && !jalur_[a] && !penguat_ && !JamHidup);
        }
    }
    printf("== memori rendah: cara kedua\n"); { PMINIPORTWAVERTSTREAM s; HARUS(!Port[0]->gel->NewStream(&s, NULL, 0, FALSE, &Bentuk[0].DataFormat)); PMDL m; ULONG j, g_; MEMORY_CACHING_TYPE c; HARUS(!s->AllocateAudioBuffer(38400, &m, &j, &g_, &c) && ((Aliran *)s)->utuh); HARUS(!s->SetState(KSSTATE_RUN)); s->Release(); }
    printf("== lepas\n"); for (int i = 0; i < 4; i++) { if (Port[i]->gel) { Port[i]->gel->Release(); Port[i]->asp->Release(); } if (Port[i]->top) Port[i]->top->Release(); } d.DriverUnload(&d); HARUS(nPakai == 0 && nTetap == 0); if (nPakai) printf("memori tertinggal: %d\n", nPakai);
    printf("== percobaan yang jatuh dilewati\n"); RegMencoba = 1; nPort = 0; HARUS(MulaiKe(NULL, NULL, NULL) != 0 && nPort == 0 && RegMencoba == 1 && (int)RegKeadaan == -900);
    printf(salah ? "\n%d SALAH\n" : "\nSEMUA LULUS (%d perintah ADSP)\n", salah ? salah : hitung); return salah;
}
}
