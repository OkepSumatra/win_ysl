/* Driver tombol Redmi S2 (ysl): volume naik, volume turun, power - dan lampu layar yang ikut padam saat Windows mematikan layar.
   Volume naik = pin GPIO 85; volume turun dan power = chip daya PM8953 (blok PON 0x800); lampu layar = PMI8940 (WLED 0xD800).
   Keadaannya dilihat tiap 16 milidetik lalu dilaporkan sebagai papan tombol HID lewat vhf.sys bawaan Windows, bentuk laporannya sama dengan msgpiowin32.sys milik Microsoft. */
#define INITGUID
#define YSL_WINDOWS
#include "../inti/inti.h"
#include <wdf.h>
#include <hidclass.h>
#include <vhf.h>
#include "../inti/hal_win.h"

UNICODE_STRING hal_berkas_catatan = RTL_CONSTANT_STRING(L"\\SystemRoot\\Temp\\ysltombol.log");
enum { NAIK = 1, TURUN = 2, DAYA = 4 };
#define PIN_NAIK 85
typedef struct { VHFHANDLE vhf; WDFTIMER jam; WDFWORKITEM tulis; PVOID daftar; volatile u32 *pin; int pon, lampu; u8 awal; BOOLEAN padam, pernah, aman; u32 calon, kini, detak; volatile LONG hitung[3], dicatat; } TOMBOL;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(TOMBOL, Isi)

static const UCHAR Bentuk[] = {
    0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01, 0x85, 0x01, 0x09, 0xE9, 0x09, 0xEA, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x02, 0x81, 0x02, 0x95, 0x06, 0x81, 0x03, 0xC0,   /* Consumer Control: volume naik, turun */
    0x05, 0x01, 0x09, 0x80, 0xA1, 0x01, 0x85, 0x02, 0x09, 0x81, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x01, 0x81, 0x02, 0x95, 0x07, 0x81, 0x03, 0xC0};              /* System Control: power */

static void Kirim(TOMBOL *t, UCHAR nomor, UCHAR isi) { UCHAR b[2] = {nomor, isi}; HID_XFER_PACKET p = {b, sizeof b, nomor}; (void)VhfReadReportSubmit(t->vhf, &p); }

/* Penjaga: bila driver ini membuat HP jatuh saat menyala, percobaan berikutnya dilewati supaya Windows tetap bisa masuk. PASANG.cmd menghapus tandanya. */
static ULONG Penjaga(WDFDEVICE d, ULONG tulis) {               /* tulis: 0/1 = isi tandanya, 2 = baca saja */
    DECLARE_CONST_UNICODE_STRING(nama, L"Mencoba"); WDFKEY k; ULONG v = 0;
    if (!NT_SUCCESS(WdfDeviceOpenRegistryKey(d, PLUGPLAY_REGKEY_DEVICE, KEY_READ | KEY_WRITE, WDF_NO_OBJECT_ATTRIBUTES, &k))) return 0;
    if (tulis == 2) (void)WdfRegistryQueryULong(k, &nama, &v); else { (void)WdfRegistryAssignULong(k, &nama, tulis); (void)ZwFlushKey(WdfRegistryWdmGetHandle(k)); }
    WdfRegistryClose(k); return v;
}

static VOID Lihat(WDFTIMER jam) {                            /* perubahan baru dipercaya setelah dua kali lihat berturut-turut sama */
    TOMBOL *t = Isi(WdfTimerGetParentObject(jam)); u32 k = t->kini & (TURUN | DAYA);
    if (!(rd(t->pin) & 1)) k |= NAIK;
    int r = t->pon < 0 ? -1 : spmi_baca(t->pon, 0x10); if (r >= 0) k = (k & NAIK) | (r & 2 ? TURUN : 0) | (r & 1 ? DAYA : 0);
    if (++t->detak == 300) WdfWorkItemEnqueue(t->tulis);
    if (k != t->calon) { t->calon = k; return; }
    u32 beda = k ^ t->kini; if (!beda) return;
    t->kini = k;
    if (beda & (NAIK | TURUN)) Kirim(t, 1, (UCHAR)(k & 3));
    if (beda & DAYA) Kirim(t, 2, (UCHAR)(k >> 2));
    for (int i = 0; i < 3; i++) if (beda & k & 1u << i) InterlockedIncrement(&t->hitung[i]);
    if (t->dicatat < 24) { t->dicatat++; WdfWorkItemEnqueue(t->tulis); }
}
static VOID Tulis(WDFWORKITEM w) {
    TOMBOL *t = Isi(WdfWorkItemGetParentObject(w)); if (t->detak >= 300 && !t->aman) { t->aman = TRUE; Penjaga(WdfWorkItemGetParentObject(w), 0); if (!t->dicatat) return; }
    h_log("ditekan: volume naik %d, turun %d, power %d kali\n", t->hitung[0], t->hitung[1], t->hitung[2]); catatan_simpan();
}

static void Lampu(TOMBOL *t, BOOLEAN padam) {
    if (t->lampu < 0 || padam == t->padam) return;
    int r = spmi_tulis(t->lampu, 0x46, padam ? t->awal & 0x7F : t->awal); if (!r) t->padam = padam;
}
static NTSTATUS NTAPI Layar(LPCGUID apa, PVOID isi, ULONG n, PVOID k) {   /* 0 = layar dimatikan, 1 = menyala, 2 = diredupkan */
    UNREFERENCED_PARAMETER(apa); TOMBOL *t = k; if (n < sizeof(ULONG)) return STATUS_SUCCESS;
    if (*(ULONG *)isi) t->pernah = TRUE;                                  /* sebelum Windows sekali saja melapor "menyala", kabar "mati" tidak dipercaya: layar tidak boleh gelap terus saat boot */
    if (t->pernah) Lampu(t, *(ULONG *)isi == 0);
    return STATUS_SUCCESS;
}

static NTSTATUS Siap(WDFDEVICE d, WDFCMRESLIST a, WDFCMRESLIST b) {
    UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(b); TOMBOL *t = Isi(d); u8 *p; if (!t->vhf) return STATUS_DEVICE_NOT_READY;
    pin_atur(PIN_NAIK, 3);                                                /* masukan, ditarik ke atas: ditekan = 0 */
    if (!(p = h_peta(0x01000000u + 0x1000 * PIN_NAIK, 16))) return STATUS_INSUFFICIENT_RESOURCES;
    t->pin = (volatile u32 *)(p + 4); t->pon = spmi_siap(0, 0x08); t->lampu = spmi_siap(3, 0xD8);
    int pon = t->pon < 0 ? -1 : spmi_baca(t->pon, 0x10), jenis = t->pon < 0 ? -1 : spmi_baca(t->pon, 0x04), w = t->lampu < 0 ? -1 : spmi_baca(t->lampu, 0x46);
    if (w < 0 || !(w & 0x80)) t->lampu = -1; else t->awal = (u8)w;           /* lampu yang tidak dinyalakan lewat jalur ini tidak kita sentuh */
    h_log("tombol: pin %x, chip daya jenis %x saluran %d keadaan %x, lampu layar saluran %d nilai %x\n", rd(t->pin), jenis, t->pon, pon, t->lampu, w);
    if (jenis != 1) t->pon = -1;                                          /* 0x804 = 1: blok PON */
    NTSTATUS r = VhfStart(t->vhf); h_log("papan tombol: %x\n", r); catatan_simpan(); if (!NT_SUCCESS(r)) return r;
    if (t->lampu >= 0 && !NT_SUCCESS(r = PoRegisterPowerSettingCallback(WdfDeviceWdmGetDeviceObject(d), &GUID_CONSOLE_DISPLAY_STATE, Layar, t, &t->daftar))) { h_log("lampu layar: %x\n", r); t->daftar = NULL; }
    return STATUS_SUCCESS;
}
static NTSTATUS Lepas(WDFDEVICE d, WDFCMRESLIST b) { UNREFERENCED_PARAMETER(b); TOMBOL *t = Isi(d); if (!t->aman) { t->aman = TRUE; Penjaga(d, 0); } if (t->daftar) { PoUnregisterPowerSettingCallback(t->daftar); t->daftar = NULL; } if (t->vhf) { VhfDelete(t->vhf, TRUE); t->vhf = NULL; } return STATUS_SUCCESS; }
static NTSTATUS Nyala(WDFDEVICE d, WDF_POWER_DEVICE_STATE s) { UNREFERENCED_PARAMETER(s); TOMBOL *t = Isi(d); t->kini = t->calon = 0; WdfTimerStart(t->jam, WDF_REL_TIMEOUT_IN_MS(16)); return STATUS_SUCCESS; }
static NTSTATUS Mati(WDFDEVICE d, WDF_POWER_DEVICE_STATE s) { UNREFERENCED_PARAMETER(s); TOMBOL *t = Isi(d); WdfTimerStop(t->jam, TRUE); Lampu(t, FALSE); return STATUS_SUCCESS; }

static NTSTATUS Tambah(WDFDRIVER drv, PWDFDEVICE_INIT init) {
    UNREFERENCED_PARAMETER(drv); WDF_PNPPOWER_EVENT_CALLBACKS c; WDF_OBJECT_ATTRIBUTES a; WDFDEVICE d; WDF_TIMER_CONFIG j; WDF_WORKITEM_CONFIG w; VHF_CONFIG v; NTSTATUS r;
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&c); c.EvtDevicePrepareHardware = Siap; c.EvtDeviceReleaseHardware = Lepas; c.EvtDeviceD0Entry = Nyala; c.EvtDeviceD0Exit = Mati; WdfDeviceInitSetPnpPowerEventCallbacks(init, &c);
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&a, TOMBOL); if (!NT_SUCCESS(r = WdfDeviceCreate(&init, &a, &d))) return r;
    TOMBOL *t = Isi(d); t->pon = t->lampu = -1;
    if (Penjaga(d, 2)) { t->aman = TRUE; h_log("dilewati: percobaan terakhir membuat HP jatuh\n"); return STATUS_DEVICE_NOT_READY; }
    Penjaga(d, 1);
    WDF_TIMER_CONFIG_INIT_PERIODIC(&j, Lihat, 16); j.AutomaticSerialization = FALSE; WDF_OBJECT_ATTRIBUTES_INIT(&a); a.ParentObject = d; if (!NT_SUCCESS(r = WdfTimerCreate(&j, &a, &t->jam))) return r;
    WDF_WORKITEM_CONFIG_INIT(&w, Tulis); w.AutomaticSerialization = FALSE; if (!NT_SUCCESS(r = WdfWorkItemCreate(&w, &a, &t->tulis))) return r;
    VHF_CONFIG_INIT(&v, WdfDeviceWdmGetDeviceObject(d), sizeof Bentuk, (PUCHAR)Bentuk); v.VendorID = 0x594C; v.ProductID = 0x0002; v.VersionNumber = 1;
    r = VhfCreate(&v, &t->vhf); if (!NT_SUCCESS(r)) { t->aman = TRUE; Penjaga(d, 0); }
    return r;
}
static VOID Bongkar(WDFDRIVER d) { UNREFERENCED_PARAMETER(d); hal_bubar(); }
NTSTATUS DriverEntry(PDRIVER_OBJECT d, PUNICODE_STRING kunci) {
    WDF_DRIVER_CONFIG c; WDF_DRIVER_CONFIG_INIT(&c, Tambah); c.EvtDriverUnload = Bongkar; return WdfDriverCreate(d, kunci, WDF_NO_OBJECT_ATTRIBUTES, &c, WDF_NO_HANDLE);
}
