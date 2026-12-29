/* Menjalankan ysltombol.c di PC dengan WDF, VHF, dan register palsu. Pakai: bash uji_tiruan.sh */
#include "ysltombol.c"
int printf(const char *, ...); void *memset(void *, int, size_t);
static int salah; 
#define HARUS(x) do { if (!(x)) { printf("SALAH baris %d: %s\n", __LINE__, #x); salah++; } } while (0)
static u32 pin_palsu[4] = {0, 1}; static int pon = 0, wled = 0x80, tulis_w, gagal_pon; static UCHAR L[64][2]; static int nL; static TOMBOL T; static int jam_hidup, kerja;
void h_log(const char *f, ...) { (void)f; } void catatan_simpan(void) {} void hal_bubar(void) {} void *h_peta(u64 a, u32 n) { (void)n; HARUS(a == 0x01055000); return pin_palsu; }
void pin_atur(u32 p, u32 c) { HARUS(p == 85 && c == 3); } int spmi_siap(u32 s, u32 b) { return s == 0 && b == 8 ? 5 : s == 3 && b == 0xD8 ? 6 : -1; }
int spmi_baca(int s, u32 r) { return s == 5 ? (r == 4 ? 1 : gagal_pon ? -1 : pon) : wled; } int spmi_tulis(int s, u32 r, u8 v) { HARUS(s == 6 && r == 0x46); wled = v; tulis_w++; return 0; }
NTSTATUS VhfCreate(PVHF_CONFIG c, VHFHANDLE *h) { HARUS(c->Size == sizeof(VHF_CONFIG) && c->ReportDescriptorLength == sizeof Bentuk && c->DeviceObject == (PDEVICE_OBJECT)9); *h = (VHFHANDLE)7; return 0; } NTSTATUS VhfStart(VHFHANDLE h) { HARUS(h == (VHFHANDLE)7); return 0; } void VhfDelete(VHFHANDLE h, BOOLEAN w) { HARUS(h && w); }
NTSTATUS VhfReadReportSubmit(VHFHANDLE h, PHID_XFER_PACKET p) { HARUS(h && p->reportBufferLen == 2 && p->reportBuffer[0] == p->reportId); L[nL][0] = p->reportBuffer[0]; L[nL++][1] = p->reportBuffer[1]; return 0; }
static PPOWER_SETTING_CALLBACK CB; NTSTATUS PoRegisterPowerSettingCallback(PDEVICE_OBJECT d, LPCGUID g, PPOWER_SETTING_CALLBACK c, PVOID k, PVOID *h) { (void)d; HARUS(g->Data1 == 0x6fe69556); CB = c; ULONG v = 0; c(g, &v, 4, k); *h = (PVOID)3; return 0; } NTSTATUS PoUnregisterPowerSettingCallback(PVOID h) { HARUS(h == (PVOID)3); return 0; }
/* WDF palsu: hanya fungsi yang dipakai */
static PFN_WDF_DRIVER_DEVICE_ADD AddKe; static WDF_PNPPOWER_EVENT_CALLBACKS Cb; static PFN_WDF_TIMER JamKe; static PFN_WDF_WORKITEM KerjaKe; static WDFFUNC Tabel[WdfFunctionTableNumEntries]; const WDFFUNC *WdfFunctions_01031 = Tabel; static WDF_DRIVER_GLOBALS G; PWDF_DRIVER_GLOBALS WdfDriverGlobals = &G; BOOLEAN WdfClientVersionHigherThanFramework = 0; ULONG WdfStructureCount = 0; size_t *WdfStructures = NULL;
static NTSTATUS f_drv(PWDF_DRIVER_GLOBALS g, PDRIVER_OBJECT d, PCUNICODE_STRING k, PWDF_OBJECT_ATTRIBUTES a, PWDF_DRIVER_CONFIG c, WDFDRIVER *o) { (void)g; (void)d; (void)k; (void)a; (void)o; AddKe = c->EvtDriverDeviceAdd; return 0; }
static void f_cb(PWDF_DRIVER_GLOBALS g, PWDFDEVICE_INIT i, PWDF_PNPPOWER_EVENT_CALLBACKS c) { (void)g; (void)i; Cb = *c; } static NTSTATUS f_dev(PWDF_DRIVER_GLOBALS g, PWDFDEVICE_INIT *i, PWDF_OBJECT_ATTRIBUTES a, WDFDEVICE *d) { (void)g; (void)i; HARUS(a->ContextTypeInfo->ContextSize == sizeof(TOMBOL)); *d = (WDFDEVICE)8; return 0; }
static PVOID f_ctx(PWDF_DRIVER_GLOBALS g, WDFOBJECT h, PCWDF_OBJECT_CONTEXT_TYPE_INFO t) { (void)g; (void)t; HARUS(h == (WDFOBJECT)8); return &T; } static NTSTATUS f_tc(PWDF_DRIVER_GLOBALS g, PWDF_TIMER_CONFIG c, PWDF_OBJECT_ATTRIBUTES a, WDFTIMER *t) { (void)g; HARUS(c->Period == 16 && a->ParentObject == (WDFOBJECT)8); JamKe = c->EvtTimerFunc; *t = (WDFTIMER)4; return 0; }
static NTSTATUS f_wc(PWDF_DRIVER_GLOBALS g, PWDF_WORKITEM_CONFIG c, PWDF_OBJECT_ATTRIBUTES a, WDFWORKITEM *w) { (void)g; (void)a; KerjaKe = c->EvtWorkItemFunc; *w = (WDFWORKITEM)2; return 0; } static BOOLEAN f_ts(PWDF_DRIVER_GLOBALS g, WDFTIMER t, LONGLONG d) { (void)g; (void)t; HARUS(d < 0); jam_hidup = 1; return 0; } static BOOLEAN f_te(PWDF_DRIVER_GLOBALS g, WDFTIMER t, BOOLEAN w) { (void)g; (void)t; HARUS(w); jam_hidup = 0; return 1; }
static WDFOBJECT f_tp(PWDF_DRIVER_GLOBALS g, WDFTIMER t) { (void)g; (void)t; return (WDFOBJECT)8; } static WDFOBJECT f_wp(PWDF_DRIVER_GLOBALS g, WDFWORKITEM t) { (void)g; (void)t; return (WDFOBJECT)8; } static void f_we(PWDF_DRIVER_GLOBALS g, WDFWORKITEM t) { (void)g; (void)t; kerja++; } static PDEVICE_OBJECT f_wd(PWDF_DRIVER_GLOBALS g, WDFDEVICE d) { (void)g; (void)d; return (PDEVICE_OBJECT)9; }
static ULONG tanda = 0; static int siram, kunci_buka; NTSTATUS ZwFlushKey(HANDLE h) { HARUS(h == (HANDLE)5); siram++; return 0; }
static NTSTATUS f_rk(PWDF_DRIVER_GLOBALS g, WDFDEVICE d, ULONG j, ACCESS_MASK m, PWDF_OBJECT_ATTRIBUTES a, WDFKEY *k) { (void)g; (void)m; (void)a; HARUS(d == (WDFDEVICE)8 && j == PLUGPLAY_REGKEY_DEVICE); kunci_buka++; *k = (WDFKEY)6; return 0; }
static NTSTATUS f_rq(PWDF_DRIVER_GLOBALS g, WDFKEY k, PCUNICODE_STRING n, PULONG v) { (void)g; HARUS(k == (WDFKEY)6 && n->Length == 14); *v = tanda; return 0; } static NTSTATUS f_ra(PWDF_DRIVER_GLOBALS g, WDFKEY k, PCUNICODE_STRING n, ULONG v) { (void)g; HARUS(k == (WDFKEY)6 && n->Length == 14); tanda = v; return 0; }
static HANDLE f_rh(PWDF_DRIVER_GLOBALS g, WDFKEY k) { (void)g; (void)k; return (HANDLE)5; } static void f_rc(PWDF_DRIVER_GLOBALS g, WDFKEY k) { (void)g; (void)k; kunci_buka--; }
static void detak(int n) { while (n--) JamKe((WDFTIMER)4); }
static void harap(const char *n, int k, const UCHAR (*m)[2]) { int ok = nL == k; for (int i = 0; ok && i < k; i++) ok = L[i][0] == m[i][0] && L[i][1] == m[i][1]; printf("%s %s\n", ok ? "lulus" : "SALAH", n); if (!ok) { salah++; for (int i = 0; i < nL; i++) printf("   %x %x\n", L[i][0], L[i][1]); } nL = 0; }
#define H(n, ...) do { static const UCHAR m[][2] = {__VA_ARGS__}; harap(n, sizeof m / 2, m); } while (0)
int main(void) {
#define P(n, f) Tabel[Wdf##n##TableIndex] = (WDFFUNC)f
    P(DriverCreate, f_drv); P(DeviceInitSetPnpPowerEventCallbacks, f_cb); P(DeviceCreate, f_dev); P(ObjectGetTypedContextWorker, f_ctx); P(TimerCreate, f_tc); P(WorkItemCreate, f_wc); P(TimerStart, f_ts); P(TimerStop, f_te); P(TimerGetParentObject, f_tp); P(WorkItemGetParentObject, f_wp); P(WorkItemEnqueue, f_we); P(DeviceWdmGetDeviceObject, f_wd);
    P(DeviceOpenRegistryKey, f_rk); P(RegistryQueryULong, f_rq); P(RegistryAssignULong, f_ra); P(RegistryWdmGetHandle, f_rh); P(RegistryClose, f_rc);
    tanda = 1; HARUS(!DriverEntry(NULL, NULL)); HARUS(AddKe(NULL, NULL) == STATUS_DEVICE_NOT_READY && tanda == 1 && !T.vhf); memset(&T, 0, sizeof T); tanda = 0; printf("lulus sesudah jatuh: dilewati\n");
    HARUS(!DriverEntry(NULL, NULL)); HARUS(!AddKe(NULL, NULL) && tanda == 1 && siram == 1); HARUS(!Cb.EvtDevicePrepareHardware((WDFDEVICE)8, NULL, NULL)); HARUS(wled == 0x80 && !tulis_w);       /* kabar "mati" pertama diabaikan */
    HARUS(!Cb.EvtDeviceD0Entry((WDFDEVICE)8, 0) && jam_hidup); detak(5); harap("diam: tidak ada laporan", 0, NULL);
    pin_palsu[1] = 0; detak(1); pin_palsu[1] = 1; detak(3); harap("getaran sesaat diabaikan", 0, NULL);
    pin_palsu[1] = 0; detak(5); pin_palsu[1] = 1; detak(3); H("volume naik", {1, 1}, {1, 0});
    pon = 2; detak(5); pon = 0; detak(3); H("volume turun", {1, 2}, {1, 0});
    pon = 1; detak(5); pon = 0; detak(3); H("power", {2, 1}, {2, 0});
    pon = 2; detak(3); pin_palsu[1] = 0; detak(3); pon = 3; detak(3); pon = 0; pin_palsu[1] = 1; detak(3); H("tiga tombol bertumpuk", {1, 2}, {1, 3}, {2, 1}, {1, 0}, {2, 0});
    pon = 1; detak(3); gagal_pon = 1; detak(9); gagal_pon = 0; pon = 0; detak(3); H("baca gagal: tombol tidak lepas sendiri", {2, 1}, {2, 0});
    HARUS(T.hitung[0] == 2 && T.hitung[1] == 2 && T.hitung[2] == 3 && kerja > 0); KerjaKe((WDFWORKITEM)2); HARUS(tanda == 1); kerja = 0; detak(300); HARUS(kerja == 1); KerjaKe((WDFWORKITEM)2); HARUS(tanda == 0 && T.aman && siram == 2); detak(300); HARUS(kerja == 1); harap("penjaga dilepas sesudah 5 detik", 0, NULL);
    ULONG v = 1; CB(&GUID_CONSOLE_DISPLAY_STATE, &v, 4, &T); HARUS(wled == 0x80 && !tulis_w); v = 0; CB(&GUID_CONSOLE_DISPLAY_STATE, &v, 4, &T); HARUS(wled == 0 && tulis_w == 1); CB(&GUID_CONSOLE_DISPLAY_STATE, &v, 4, &T); HARUS(tulis_w == 1); v = 2; CB(&GUID_CONSOLE_DISPLAY_STATE, &v, 4, &T); HARUS(wled == 0x80 && tulis_w == 2);
    v = 0; CB(&GUID_CONSOLE_DISPLAY_STATE, &v, 4, &T); HARUS(wled == 0); HARUS(!Cb.EvtDeviceD0Exit((WDFDEVICE)8, 0) && !jam_hidup && wled == 0x80); HARUS(!Cb.EvtDeviceReleaseHardware((WDFDEVICE)8, NULL) && !T.vhf && !T.daftar);
    memset(&T, 0, sizeof T); HARUS(!AddKe(NULL, NULL) && tanda == 1); HARUS(!Cb.EvtDevicePrepareHardware((WDFDEVICE)8, NULL, NULL)); HARUS(!Cb.EvtDeviceReleaseHardware((WDFDEVICE)8, NULL) && tanda == 0 && !kunci_buka);     /* dilepas sebelum 5 detik */
    printf(salah ? "%d SALAH\n" : "SEMUA LULUS\n", salah); return salah;
}
