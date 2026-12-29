/* Driver Wi-Fi Windows untuk Redmi S2 (ysl): prosesor WCNSS Snapdragon 625 dan chip radionya, lewat WiFiCx 1.0 dan NetAdapterCx 2.2 (Windows 11 build 22000).
   Perangkat ACPI\YSLW0001 dilaporkan UEFI (boot-ysl-v13 ke atas). Satu utas mengurus semua yang menyentuh firmware; hanya paket kiriman yang langsung disalin ke penampung DMA dari antrean Windows.
   Interupsi sengaja belum dipakai: keadaannya dilihat berkala, jadi jalur interupsi yang macet tidak bisa membekukan HP.
   Firmware dan data kalibrasi radio dibaca UEFI dari partisi HP ini sendiri (alat/firmware); yslwcnss.bin dan yslwlan.bin di folder driver hanya dipakai kalau titipan itu tidak ada. */
#define INITGUID
#define YSL_WINDOWS
extern "C" {
#include "../wdi.h"
#include "../../inti/hal_win.h"
#include "../../firmware/baca_fw.h"
}
#define NDIS_MINIPORT_DRIVER 1
#define NDIS685_MINIPORT 1
#include <ndis.h>                                       /* hanya untuk bentuk datanya; tidak ada fungsi NDIS yang dipakai */
#include <wdf.h>
#include <netadaptercx.h>
#include <wificx.h>
#include <net/ringcollection.h>
#include <net/ring.h>
#include <net/packet.h>
#include <net/fragment.h>
#include <net/extension.h>
#include <net/virtualaddress.h>
#include <net/wifi/exemptionaction.h>
#define JENIS 'iwsY'
#define LAJU 72200000ull                                /* 802.11n satu aliran, 20 MHz */
UNICODE_STRING hal_berkas_catatan = RTL_CONSTANT_STRING(L"\\SystemRoot\\Temp\\yslwifi.log");

static PDRIVER_OBJECT Drv; static WDFDEVICE Dev; static WDFWORKITEM Penulis;
static struct wifi W; static struct wdi D;
static fw_kepala *Fw; static u8 *Nv; static ULONG NFw, NNv;
static KEVENT Bangun; static PEX_TIMER Jam; static PVOID Utas; static volatile LONG Berhenti;
enum { MATI, MENYALA, HIDUP, GAGAL }; static volatile LONG Keadaan;
struct Konteks { PVOID triage; };                       /* isian pertama harus alamat keterangan WDF, dipakai Windows saat membaca catatan jatuh */
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(Konteks, AmbilKonteks)

/* ================= yang disediakan untuk inti ================= */
static KSPIN_LOCK KunciKirim; static PVOID Dma[160]; static ULONG NDma;
extern "C" u64 h_gembok(void) { KIRQL i; KeAcquireSpinLock(&KunciKirim, &i); return i; }
extern "C" void h_buka_gembok(u64 tadi) { KeReleaseSpinLock(&KunciKirim, (KIRQL)tadi); }
extern "C" void *h_ram_dma(u32 n, u64 *fisik) { if (NDma == ARRAYSIZE(Dma)) return NULL; void *p = hal_ram_bersama(n, fisik); if (p) Dma[NDma++] = p; return p; }      /* dilepas saat driver dibongkar */

/* ================= berkas dan registry ================= */
static void *Baca(const WCHAR *nama, ULONG maks, ULONG *n) {      /* berkas di folder yang sama dengan driver */
    UNICODE_STRING jalan, berkas; if (!NT_SUCCESS(IoQueryFullDriverPath(Drv, &jalan))) return NULL;
    USHORT i = jalan.Length / 2, l = 0; while (nama[l]) l++; while (i && jalan.Buffer[i - 1] != L'\\') i--;
    void *f = NULL; berkas.Length = (USHORT)((i + l) * 2); berkas.MaximumLength = berkas.Length + 2; berkas.Buffer = (WCHAR *)ExAllocatePool2(POOL_FLAG_PAGED, berkas.MaximumLength, JENIS);
    if (berkas.Buffer) {
        RtlCopyMemory(berkas.Buffer, jalan.Buffer, i * 2); RtlCopyMemory(berkas.Buffer + i, nama, l * 2);
        OBJECT_ATTRIBUTES o; IO_STATUS_BLOCK s; HANDLE h; FILE_STANDARD_INFORMATION u; InitializeObjectAttributes(&o, &berkas, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
        NTSTATUS r = ZwCreateFile(&h, GENERIC_READ | SYNCHRONIZE, &o, &s, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN, FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE, NULL, 0);
        if (NT_SUCCESS(r)) {
            r = ZwQueryInformationFile(h, &s, &u, sizeof u, FileStandardInformation); *n = u.EndOfFile.LowPart;
            if (NT_SUCCESS(r) && !u.EndOfFile.HighPart && *n > 64 && *n <= maks && (f = ExAllocatePool2(POOL_FLAG_PAGED, *n, JENIS)) != NULL) { r = ZwReadFile(h, NULL, NULL, NULL, &s, f, *n, NULL, NULL); if (!NT_SUCCESS(r) || s.Information != *n) { ExFreePoolWithTag(f, JENIS); f = NULL; } }
            ZwClose(h); }
        h_log("berkas %wZ: %x, %d byte\n", &berkas, r, f ? *n : 0); ExFreePoolWithTag(berkas.Buffer, JENIS); }
    ExFreePool(jalan.Buffer); return f;
}
static bool FirmwareSah(const fw_kepala *f, ULONG n) {
    if (n <= sizeof *f || f->tanda != FW_TANDA || f->pas != 6 || f->n > 16 || f->meta > n || f->nmeta > n - f->meta) return false;
    for (u32 k = 0; k < f->n; k++) if (f->b[k].letak > n || f->b[k].isi > n - f->b[k].letak || f->b[k].isi > f->b[k].memori || f->b[k].tujuan > f->ukuran || f->b[k].memori > f->ukuran - f->b[k].tujuan) return false;
    return true;
}
static UNICODE_STRING NMencoba = RTL_CONSTANT_STRING(L"Mencoba"), NTerbukti = RTL_CONSTANT_STRING(L"Terbukti"), NKeadaan = RTL_CONSTANT_STRING(L"Keadaan"), NAlamat = RTL_CONSTANT_STRING(L"Alamat");
static PWDFDEVICE_INIT Awal;                            /* sedang mendaftar, perangkatnya belum dibuat */
static volatile LONG Senyap;                            /* Windows sedang dimatikan atau tidur: kartu SD mungkin sudah padam, menulis ke sana bisa menggantung selamanya */
static ULONG Angka(PCUNICODE_STRING nama, ULONG v, bool tulis) {
    WDFKEY k; const ACCESS_MASK m = KEY_READ | KEY_WRITE; if (Senyap || (!Dev && !Awal)) return 0;
    if (!NT_SUCCESS(Dev ? WdfDeviceOpenRegistryKey(Dev, PLUGPLAY_REGKEY_DEVICE, m, WDF_NO_OBJECT_ATTRIBUTES, &k) : WdfFdoInitOpenRegistryKey(Awal, PLUGPLAY_REGKEY_DEVICE, m, WDF_NO_OBJECT_ATTRIBUTES, &k))) return 0;
    if (tulis) { (void)WdfRegistryAssignULong(k, nama, v); (void)ZwFlushKey(WdfRegistryWdmGetHandle(k)); } else { v = 0; (void)WdfRegistryQueryULong(k, nama, &v); }
    WdfRegistryClose(k); return v;
}
static void Simpan(void) { if (!Senyap) catatan_simpan(); }
/* Penjaga: "Mencoba" dinaikkan sebelum satu pun fungsi jaringan Windows dipakai, dan dihapus sesudah semuanya jalan 20 detik, gagal dengan baik, atau dimatikan dengan baik.
   Masih terisi saat Windows menyala lagi = HP jatuh di tengah percobaan, jadi dilewati supaya Windows tetap bisa masuk. Versi yang sudah pernah jalan baik diberi tiga kesempatan, karena dimatikan paksa pun meninggalkan tanda. PASANG.cmd menghapus tandanya. */
#define VERSI 0x01000300ul                              /* sama dengan DriverVer di yslwifi.inf */
static ULONG Percobaan;
static bool BolehMencoba(void) { ULONG n = Angka(&NMencoba, 0, false); if (n >= (Angka(&NTerbukti, 0, false) == VERSI ? 3u : 1u)) { (void)Angka(&NKeadaan, (ULONG)-900, true); return false; } Percobaan = n + 1; (void)Angka(&NMencoba, Percobaan, true); return true; }
static void Aman(bool terbukti) { Percobaan = 0; (void)Angka(&NMencoba, 0, true); if (terbukti) (void)Angka(&NTerbukti, VERSI, true); }
static void Alamat(void) {                              /* alamat radio: buatan sendiri (berawalan 02), dibuat sekali lalu tetap */
    WDFKEY k; ULONG n = 0, t = 0; if (!NT_SUCCESS(WdfDeviceOpenRegistryKey(Dev, PLUGPLAY_REGKEY_DEVICE, KEY_READ | KEY_WRITE, WDF_NO_OBJECT_ATTRIBUTES, &k))) k = NULL;
    if (!k || !NT_SUCCESS(WdfRegistryQueryValue(k, &NAlamat, 6, W.mac, &n, &t)) || n != 6 || t != REG_BINARY || W.mac[0] != 2) {
        UUID u = {0}; LARGE_INTEGER w; (void)ExUuidCreate(&u); KeQuerySystemTimePrecise(&w); u64 h = 0xCBF29CE484222325ull ^ (u64)w.QuadPart;
        for (ULONG i = 0; i < sizeof u; i++) h = (h ^ ((u8 *)&u)[i]) * 0x100000001B3ull; h = (h ^ (u64)KeQueryPerformanceCounter(NULL).QuadPart) * 0x100000001B3ull;
        W.mac[0] = 2; for (int i = 1; i < 6; i++) W.mac[i] = (u8)(h >> (8 * i + 8)); if (k) (void)WdfRegistryAssignValue(k, &NAlamat, REG_BINARY, 6, W.mac); }
    if (k) WdfRegistryClose(k);
}

/* ================= antrean paket ================= */
struct Antrian { NET_RING_COLLECTION const *cincin; NET_EXTENSION alamat, bebas; };
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(Antrian, AmbilAntrian)
enum { KIRIM, TERIMA };
static struct { KSPIN_LOCK kunci; NETPACKETQUEUE q; volatile LONG beri; } Lonceng[2];      /* Windows minta diberi tahu */
static void Bunyikan(int a) {
    KIRQL i; KeAcquireSpinLock(&Lonceng[a].kunci, &i);
    if (Lonceng[a].q && InterlockedExchange(&Lonceng[a].beri, 0)) { if (a == TERIMA) NetRxQueueNotifyMoreReceivedPacketsAvailable(Lonceng[a].q); else NetTxQueueNotifyMoreCompletedPacketsAvailable(Lonceng[a].q); }
    KeReleaseSpinLock(&Lonceng[a].kunci, i);
}
static void Pasang(int a, NETPACKETQUEUE q) { KIRQL i; KeAcquireSpinLock(&Lonceng[a].kunci, &i); Lonceng[a].q = q; Lonceng[a].beri = 0; KeReleaseSpinLock(&Lonceng[a].kunci, i); }

/* paket masuk: utas radio menaruh, antrean Windows mengambil */
#define N_SLOT 256u
#define MUAT 2428u
struct Slot { u32 n; u8 isi[MUAT]; };
static Slot *Tampung; static volatile LONG Tulis, Ambil; static ULONG Hilang;
static void Naik(void *, const u8 *kepala, const u8 *isi, u32 n) {
    LONG t = Tulis; if (n + 24 > MUAT || (ULONG)(t - ReadAcquire(&Ambil)) >= N_SLOT) { Hilang++; return; }
    Slot *s = Tampung + (ULONG)t % N_SLOT; RtlCopyMemory(s->isi, kepala, 24); RtlCopyMemory(s->isi + 24, isi, n); s->n = n + 24; WriteRelease(&Tulis, t + 1);
}
static VOID NTAPI RxMaju(NETPACKETQUEUE q) {
    Antrian *a = AmbilAntrian(q); NET_RING *pr = NetRingCollectionGetPacketRing(a->cincin), *fr = NetRingCollectionGetFragmentRing(a->cincin); UINT32 p = pr->BeginIndex, f = fr->BeginIndex; LONG i = Ambil, t = ReadAcquire(&Tulis);
    for (; i != t && p != pr->EndIndex && f != fr->EndIndex; i++) {
        const Slot *s = Tampung + (ULONG)i % N_SLOT; NET_FRAGMENT *x = NetRingGetFragmentAtIndex(fr, f); if (s->n > x->Capacity - x->Offset) continue;
        RtlCopyMemory((u8 *)NetExtensionGetFragmentVirtualAddress(&a->alamat, f)->VirtualAddress + x->Offset, s->isi, s->n); x->ValidLength = s->n;
        NET_PACKET *k = NetRingGetPacketAtIndex(pr, p); k->FragmentIndex = f; k->FragmentCount = 1; k->Ignore = 0; RtlZeroMemory(&k->Layout, sizeof k->Layout);
        p = NetRingIncrementIndex(pr, p); f = NetRingIncrementIndex(fr, f); }
    WriteRelease(&Ambil, i); fr->BeginIndex = f; pr->BeginIndex = p;
}
static VOID NTAPI RxBatal(NETPACKETQUEUE q) {
    Antrian *a = AmbilAntrian(q); NET_RING *pr = NetRingCollectionGetPacketRing(a->cincin), *fr = NetRingCollectionGetFragmentRing(a->cincin);
    for (UINT32 p = pr->BeginIndex; p != pr->EndIndex; p = NetRingIncrementIndex(pr, p)) NetRingGetPacketAtIndex(pr, p)->Ignore = 1;
    pr->BeginIndex = pr->EndIndex; fr->BeginIndex = fr->EndIndex;
}
static VOID NTAPI RxKabari(NETPACKETQUEUE, BOOLEAN ya) { InterlockedExchange(&Lonceng[TERIMA].beri, ya); if (ya && Ambil != ReadAcquire(&Tulis)) Bunyikan(TERIMA); }
static VOID NTAPI RxMulai(NETPACKETQUEUE q) { WriteRelease(&Ambil, ReadAcquire(&Tulis)); Pasang(TERIMA, q); }
static VOID NTAPI RxSelesai(NETPACKETQUEUE) { Pasang(TERIMA, NULL); }

/* paket keluar */
static u8 Susun[2048]; static volatile LONG Penuh, AdaKirim; static ULONG Dibuang;
static VOID NTAPI TxMaju(NETPACKETQUEUE q) {
    Antrian *a = AmbilAntrian(q); NET_RING *pr = NetRingCollectionGetPacketRing(a->cincin), *fr = NetRingCollectionGetFragmentRing(a->cincin); UINT32 p = pr->BeginIndex; LONG terkirim = 0;
    for (; p != pr->EndIndex; p = NetRingIncrementIndex(pr, p)) {
        NET_PACKET *k = NetRingGetPacketAtIndex(pr, p); if (k->Ignore) continue;
        u32 n = 0; UINT32 f = k->FragmentIndex;
        for (u32 i = 0; i < k->FragmentCount; i++, f = NetRingIncrementIndex(fr, f)) {
            NET_FRAGMENT const *x = NetRingGetFragmentAtIndex(fr, f); u32 l = (u32)x->ValidLength; if (l > sizeof Susun - n) { n = 0; f = NetRingAdvanceIndex(fr, k->FragmentIndex, k->FragmentCount); break; }
            RtlCopyMemory(Susun + n, (u8 *)NetExtensionGetFragmentVirtualAddress(&a->alamat, f)->VirtualAddress + x->Offset, l); n += l; }
        int r = Keadaan == HIDUP ? jalur_kirim(&W, &D.j, Susun, n, a->bebas.Enabled ? (int)WifiExtensionGetExemptionAction(&a->bebas, p)->ExemptionAction : 0) : -2;
        if (r == -1) { if (!InterlockedExchange(&Penuh, 1)) KeSetEvent(&Bangun, IO_NO_INCREMENT, FALSE); break; }      /* penampung penuh: diteruskan sesudah ada yang terkirim */
        if (r) Dibuang++; else terkirim++; fr->BeginIndex = f; }
    pr->BeginIndex = p; if (terkirim && !InterlockedExchange(&AdaKirim, 1)) KeSetEvent(&Bangun, IO_NO_INCREMENT, FALSE);
}
static VOID NTAPI TxBatal(NETPACKETQUEUE q) { Antrian *a = AmbilAntrian(q); NET_RING *pr = NetRingCollectionGetPacketRing(a->cincin), *fr = NetRingCollectionGetFragmentRing(a->cincin); pr->BeginIndex = pr->EndIndex; fr->BeginIndex = fr->EndIndex; }
static VOID NTAPI TxKabari(NETPACKETQUEUE, BOOLEAN ya) { InterlockedExchange(&Lonceng[KIRIM].beri, ya); if (ya && Penuh) KeSetEvent(&Bangun, IO_NO_INCREMENT, FALSE); }
static VOID NTAPI TxMulai(NETPACKETQUEUE q) { InterlockedExchange(&Penuh, 0); Pasang(KIRIM, q); }
static VOID NTAPI TxSelesai(NETPACKETQUEUE) { Pasang(KIRIM, NULL); }

static NTSTATUS NTAPI BuatTx(NETADAPTER, NETTXQUEUE_INIT *init) {
    WDF_OBJECT_ATTRIBUTES o; WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&o, Antrian); NET_PACKET_QUEUE_CONFIG c; NET_PACKET_QUEUE_CONFIG_INIT(&c, TxMaju, TxKabari, TxBatal); c.EvtStart = TxMulai; c.EvtStop = TxSelesai;
    NETPACKETQUEUE q; NTSTATUS r = NetTxQueueCreate(init, &o, &c, &q); if (!NT_SUCCESS(r)) { h_log("antrean kirim: %x\n", r); return r; }
    Antrian *a = AmbilAntrian(q); NET_EXTENSION_QUERY e; a->cincin = NetTxQueueGetRingCollection(q);
    NET_EXTENSION_QUERY_INIT(&e, NET_FRAGMENT_EXTENSION_VIRTUAL_ADDRESS_NAME, NET_FRAGMENT_EXTENSION_VIRTUAL_ADDRESS_VERSION_1, NetExtensionTypeFragment); NetTxQueueGetExtension(q, &e, &a->alamat);
    NET_EXTENSION_QUERY_INIT(&e, NET_PACKET_EXTENSION_WIFI_EXEMPTION_ACTION_NAME, NET_PACKET_EXTENSION_WIFI_EXEMPTION_ACTION_VERSION_1, NetExtensionTypePacket); NetTxQueueGetExtension(q, &e, &a->bebas);
    h_log("antrean kirim: %d paket, alamat %d, tanda bebas %d\n", NetRingCollectionGetPacketRing(a->cincin)->NumberOfElements, a->alamat.Enabled, a->bebas.Enabled); return a->alamat.Enabled ? STATUS_SUCCESS : STATUS_NOT_SUPPORTED;
}
static NTSTATUS NTAPI BuatRx(NETADAPTER, NETRXQUEUE_INIT *init) {
    WDF_OBJECT_ATTRIBUTES o; WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&o, Antrian); NET_PACKET_QUEUE_CONFIG c; NET_PACKET_QUEUE_CONFIG_INIT(&c, RxMaju, RxKabari, RxBatal); c.EvtStart = RxMulai; c.EvtStop = RxSelesai;
    NETPACKETQUEUE q; NTSTATUS r = NetRxQueueCreate(init, &o, &c, &q); if (!NT_SUCCESS(r)) { h_log("antrean terima: %x\n", r); return r; }
    Antrian *a = AmbilAntrian(q); NET_EXTENSION_QUERY e; a->cincin = NetRxQueueGetRingCollection(q);
    NET_EXTENSION_QUERY_INIT(&e, NET_FRAGMENT_EXTENSION_VIRTUAL_ADDRESS_NAME, NET_FRAGMENT_EXTENSION_VIRTUAL_ADDRESS_VERSION_1, NetExtensionTypeFragment); NetRxQueueGetExtension(q, &e, &a->alamat);
    h_log("antrean terima: %d paket, alamat %d\n", NetRingCollectionGetPacketRing(a->cincin)->NumberOfElements, a->alamat.Enabled); return a->alamat.Enabled ? STATUS_SUCCESS : STATUS_NOT_SUPPORTED;
}

/* ================= perintah dari Windows dan kabar untuknya ================= */
static KSPIN_LOCK KunciPerintah; static WIFIREQUEST Pesanan[64]; static ULONG PTulis, PAmbil;
static VOID NTAPI KirimPerintah(WDFDEVICE, WIFIREQUEST r) {
    KIRQL i; KeAcquireSpinLock(&KunciPerintah, &i); bool muat = (Keadaan == MENYALA || Keadaan == HIDUP) && PTulis - PAmbil < ARRAYSIZE(Pesanan); if (muat) Pesanan[PTulis++ % ARRAYSIZE(Pesanan)] = r; KeReleaseSpinLock(&KunciPerintah, i);
    if (muat) KeSetEvent(&Bangun, IO_NO_INCREMENT, FALSE); else WifiRequestComplete(r, STATUS_DEVICE_NOT_READY, WDI_KEPALA);
}
static WIFIREQUEST Berikutnya(void) { KIRQL i; WIFIREQUEST r = NULL; KeAcquireSpinLock(&KunciPerintah, &i); if (PAmbil != PTulis) r = Pesanan[PAmbil++ % ARRAYSIZE(Pesanan)]; KeReleaseSpinLock(&KunciPerintah, i); return r; }
static void Tolak(void) { while (WIFIREQUEST r = Berikutnya()) WifiRequestComplete(r, STATUS_DEVICE_NOT_READY, WDI_KEPALA); }
static void Lapor(void *, u16 pesan, const wdi_kepala *h, const u8 *isi, u32 n) {
    WDF_OBJECT_ATTRIBUTES o; WDF_OBJECT_ATTRIBUTES_INIT(&o); o.ParentObject = Dev; WDFMEMORY m; PVOID b;
    NTSTATUS r = WdfMemoryCreate(&o, NonPagedPoolNx, JENIS, WDI_KEPALA + n, &m, &b); if (!NT_SUCCESS(r)) { h_log("kabar %d: memori %x\n", pesan, r); return; }
    RtlCopyMemory(b, h, WDI_KEPALA); if (n) RtlCopyMemory((u8 *)b + WDI_KEPALA, isi, n); WifiDeviceReceiveIndication(Dev, pesan, m); WdfObjectDelete(m);
}
static void Terima(void *, const bingkai *b) { wdi_bingkai(&D, b); }
static void KabarFirmware(void *, u32 jenis, const u8 *isi, u32 n) { static ULONG kali; u32 a = 0; if (n >= 4) RtlCopyMemory(&a, isi, 4); if (kali++ < 40) h_log("firmware: kabar %d (%x)\n", jenis, a); }

/* ================= utas radio ================= */
static volatile LONG MintaPenjaga = -1; static bool Cepat_;
static VOID NTAPI Menulis(WDFWORKITEM) { if (!InterlockedExchange(&MintaPenjaga, -1)) Aman(true); Simpan(); }      /* kartu SD lambat, jadi tidak ditulis dari utas radio */
static VOID NTAPI Berdetak(PEX_TIMER, PVOID) { KeSetEvent(&Bangun, IO_NO_INCREMENT, FALSE); }
static void Cepat(bool ya) { if (ya == Cepat_) return; Cepat_ = ya; ExSetTimerResolution(ya ? 10000 : 0, ya); }      /* tidur 1 ms yang benar-benar 1 ms, hanya selama menyalakan dan menyambung */
static void Tidur(u32 us) {
    LARGE_INTEGER t; t.QuadPart = -(LONGLONG)(us < 20000 ? 100000 : us) * 10; if (us < 20000) ExSetTimer(Jam, -(LONGLONG)us * 10, 0, NULL);
    KeWaitForSingleObject(&Bangun, Executive, KernelMode, FALSE, &t);
}
static int Nyalakan(void) {
    if (!Percobaan) (void)Angka(&NMencoba, Percobaan = 1, true); h_log("menyalakan prosesor Wi-Fi\n"); Simpan();
    u64 fisik; void *meta = hal_ram_bersama(Fw->nmeta, &fisik); if (!meta) return -903; hal_salin(meta, (u8 *)Fw + Fw->meta, Fw->nmeta);
    W.cari = W.bisu = 0; W.terima = Terima; W.kabar = KabarFirmware; W.k = NULL; u64 a = h_waktu(); KAFFINITY dulu = KeSetSystemAffinityThreadEx(1);
    int r = wifi_nyalakan(&W, Fw, fisik, Nv, NNv); if (r) wifi_matikan(&W); KeRevertToUserAffinityThreadEx(dulu); MmFreeContiguousMemory(meta);
    h_log("prosesor Wi-Fi: %d dalam %d ms, alamat %02x:%02x:%02x:%02x:%02x:%02x\n", r, (u32)((h_waktu() - a) / 1000), W.mac[0], W.mac[1], W.mac[2], W.mac[3], W.mac[4], W.mac[5]); return r;
}
static void Perintah(u64 *aman, bool *pernah) {
    while (WIFIREQUEST r = Berikutnya()) {
        UINT in = 0, out = 0; u8 *b = (u8 *)WifiRequestGetInOutBuffer(r, &in, &out); UINT16 id = WifiRequestGetMessageId(r); u32 jawab = 0; NTSTATUS s = STATUS_INVALID_PARAMETER;
        if (b && in >= WDI_KEPALA) {
            if ((id == 6 || id == 100) && !*pernah) { *pernah = true; (void)Angka(&NMencoba, Percobaan = 1, true); *aman = h_waktu() + 25000000; }      /* sambungan pertama sejak menyala juga dijaga */
            wdi_kepala h; RtlCopyMemory(&h, b, WDI_KEPALA); s = wdi_perintah(&D, id, &h, b + WDI_KEPALA, in - WDI_KEPALA, out > WDI_KEPALA ? out - WDI_KEPALA : 0, &jawab); }
        if (s == STATUS_BUFFER_TOO_SMALL) { WifiRequestSetBytesNeeded(r, WDI_KEPALA + jawab); jawab = 0; }
        WifiRequestComplete(r, s, WDI_KEPALA + jawab); }
}
static void Siaran(const char *apa) { h_log("%s: siaran %d diterima %d diteruskan, kunci siaran %d jenis %d, paket %d masuk %d keluar, polos %d dobel %d pecahan %d rusak %d\n", apa, D.j.n_siaran, D.j.n_siaran_naik, D.j.grup, W.ap.sandi_grup, D.j.n_naik, W.n_kirim, D.j.n_polos, D.j.n_dobel, D.j.n_pecahan, D.j.n_rusak); }
static VOID NTAPI Bekerja(PVOID) {
    KeSetPriorityThread(KeGetCurrentThread(), LOW_REALTIME_PRIORITY); Cepat(true);
    int r = Nyalakan(); (void)Angka(&NKeadaan, (ULONG)r, true); u64 mulai = h_waktu(), aman = mulai + 20000000, simpan = 0, ramai = 0, lapor = 0, jeda = 0; bool pernah = false, tadi = false, dijaga = true;
    if (!r) { RtlZeroMemory(&D, sizeof D); D.lapor = Lapor; D.j.naik = Naik; wdi_mulai(&D, &W); InterlockedExchange(&Keadaan, HIDUP); }
    while (!r && !Berhenti) {
        bool dulu = pernah; Perintah(&aman, &pernah); if (pernah && !dulu) dijaga = true;
        int n = wifi_kerja(&W); wdi_kerja(&D); u64 t = h_waktu(); if (n || InterlockedExchange(&AdaKirim, 0)) ramai = t;
        if (Ambil != Tulis) Bunyikan(TERIMA);
        if (Penuh && wifi_ruang(&W) >= N_KIRIM_DATA / 4) { InterlockedExchange(&Penuh, 0); Bunyikan(KIRIM); }
        bool kini = D.s.keadaan == ST_TERSAMBUNG, sibuk = D.sambung.ada || W.cari || D.n_tugas || D.cari.ada; if (kini && !tadi) { aman = t + 15000000; lapor = t + (jeda = 20000000); h_log("tersambung, mutu %d\n", D.mutu); } tadi = kini;
        if (kini && t > lapor) { Siaran("lalu lintas"); lapor = t + (jeda *= 4); }      /* 20 detik, lalu makin jarang */
        if (dijaga && t > aman && !D.sambung.ada) { dijaga = false; InterlockedExchange(&MintaPenjaga, 0); WdfWorkItemEnqueue(Penulis); }
        else if (catatan_baru() && t > simpan + 3000000) { simpan = t; WdfWorkItemEnqueue(Penulis); }
        if (W.bisu >= 2) { h_log("firmware tidak menjawab lagi\n"); wifi_alasan(); r = -910; break; }
        Cepat(sibuk); Tidur(Penuh || sibuk || t < ramai + 100000 ? 1000 : kini ? 4000 : 100000); }
    if (r) { InterlockedExchange(&Keadaan, GAGAL); Tolak(); Aman(false); dijaga = false; (void)Angka(&NKeadaan, (ULONG)r, true); Simpan(); WdfDeviceSetFailed(Dev, r == -910 && h_waktu() > mulai + 60000000 ? WdfDeviceFailedAttemptRestart : WdfDeviceFailedNoRestart); }
    Cepat(false); while (!Berhenti) KeWaitForSingleObject(&Bangun, Executive, KernelMode, FALSE, NULL);
    if (!r || r == -910) {                              /* menutup dengan rapi: semua tugas yang masih ditunggu Windows dijawab dulu */
        InterlockedExchange(&Keadaan, MATI); Tolak(); if (D.sambung.ada) D.sambung.batal = 1; if (D.cari.ada) { D.cari.batal = 1; W.cari = 0; } wdi_kerja(&D); if (D.s.keadaan != ST_DIAM) sta_putus(&D.s, 3); jalur_ulang(&D.j, 1);
        KAFFINITY dulu = KeSetSystemAffinityThreadEx(1); wifi_matikan(&W); KeRevertToUserAffinityThreadEx(dulu); }
    InterlockedExchange(&Keadaan, MATI); Siaran("terakhir"); h_log("berhenti: %d paket masuk, %d hilang, %d kiriman dibuang, %d dikirim\n", D.j.n_naik, Hilang, Dibuang, W.n_kirim); if (dijaga) Aman(false); Simpan(); PsTerminateSystemThread(STATUS_SUCCESS);
}

/* ================= pendaftaran ke Windows ================= */
static NTSTATUS Kemampuan(void) {
    WIFI_DEVICE_CAPABILITIES d; WIFI_DEVICE_CAPABILITIES_INIT(&d); d.HardwareRadioState = d.SoftwareRadioState = TRUE; RtlCopyMemory(d.FirmwareVersion, "WCNSS", 6); d.NumRxStreams = d.NumTxStreams = 1; d.BluetoothCoexistenceSupport = WDI_BLUETOOTH_COEXISTENCE_PERFORMANCE_MAINTAINED;
    NTSTATUS r = WifiDeviceSetDeviceCapabilities(Dev, &d); if (!NT_SUCCESS(r)) { h_log("kemampuan perangkat: %x\n", r); return r; }
    static DOT11_AUTH_CIPHER_PAIR satu[] = {{DOT11_AUTH_ALGO_80211_OPEN, DOT11_CIPHER_ALGO_NONE}, {DOT11_AUTH_ALGO_RSNA_PSK, DOT11_CIPHER_ALGO_CCMP}}, siar[] = {{DOT11_AUTH_ALGO_80211_OPEN, DOT11_CIPHER_ALGO_NONE}, {DOT11_AUTH_ALGO_RSNA_PSK, DOT11_CIPHER_ALGO_CCMP}, {DOT11_AUTH_ALGO_RSNA_PSK, DOT11_CIPHER_ALGO_TKIP}}, atur[] = {{DOT11_AUTH_ALGO_80211_OPEN, DOT11_CIPHER_ALGO_NONE}};
    WIFI_STATION_CAPABILITIES s; WIFI_STATION_CAPABILITIES_INIT(&s); s.ScanSSIDListSize = 4; s.DesiredSSIDListSize = 1; s.PrivacyExemptionListSize = 32; s.KeyMappingTableSize = 32; s.DefaultKeyTableSize = 4; s.WEPKeyValueMaxLength = 0x20; s.MaxNumPerSTA = 4;
    s.NumSupportedUnicastAlgorithms = ARRAYSIZE(satu); s.UnicastAlgorithmsList = satu; s.NumSupportedMulticastDataAlgorithms = ARRAYSIZE(siar); s.MulticastDataAlgorithmsList = siar; s.NumSupportedMulticastMgmtAlgorithms = ARRAYSIZE(atur); s.MulticastMgmtAlgorithmsList = atur;
    r = WifiDeviceSetStationCapabilities(Dev, &s); if (!NT_SUCCESS(r)) { h_log("kemampuan stasiun: %x\n", r); return r; }
    static WDI_PHY_TYPE jenis[] = {WDI_PHY_TYPE_HRDSSS, WDI_PHY_TYPE_ERP, WDI_PHY_TYPE_HT}; static WDI_CHANNEL_MAPPING_ENTRY kanal[13]; for (UINT32 i = 0; i < 13; i++) { kanal[i].ChannelNumber = i + 1; kanal[i].ChannelCenterFrequency = 2412 + 5 * i; } static UINT32 lebar = 20;
    WIFI_BAND_INFO p = {}; p.BandID = WDI_BAND_ID_2400; p.BandState = TRUE; p.NumValidPhyTypes = ARRAYSIZE(jenis); p.ValidPhyTypeList = jenis; p.NumValidChannelTypes = ARRAYSIZE(kanal); p.ValidChannelTypes = kanal; p.NumChannelWidths = 1; p.ChannelWidthList = &lebar;
    WIFI_BAND_CAPABILITIES b = {}; b.Size = sizeof b; b.NumBands = 1; b.BandInfoList = &p; r = WifiDeviceSetBandCapabilities(Dev, &b); if (!NT_SUCCESS(r)) { h_log("kemampuan pita: %x\n", r); return r; }
    static WIFI_PHY_INFO f[3]; static const UINT16 laju[] = {2, 4, 11, 22, 12, 18, 24, 36, 48, 72, 96, 108, 144}; static const UINT8 banyak[] = {4, 12, 13};      /* kelipatan 0,5 Mb/s */
    for (int i = 0; i < 3; i++) { f[i].PhyType = jenis[i]; f[i].NumberDataRateEntries = banyak[i]; for (int k = 0; k < banyak[i]; k++) { f[i].DataRateList[k].DataRateFlag = WDI_DATA_RATE_RX_RATE | WDI_DATA_RATE_TX_RATE; f[i].DataRateList[k].DataRateValue = laju[k]; } }
    WIFI_PHY_CAPABILITIES c = {}; c.Size = sizeof c; c.NumPhyTypes = 3; c.PhyInfoList = f; r = WifiDeviceSetPhyCapabilities(Dev, &c); if (!NT_SUCCESS(r)) h_log("kemampuan radio: %x\n", r); return r;
}
static VOID NTAPI Saringan(NETADAPTER, NETRECEIVEFILTER) {}      /* semua siaran diteruskan; Windows sendiri yang memilah */
static NTSTATUS NTAPI BuatAdapter(WDFDEVICE, NETADAPTER_INIT *init) {
    WIFI_ADAPTER_TYPE jenis = WifiAdapterInitGetType(init); if (jenis != WIFI_ADAPTER_EXTENSIBLE_STATION) { h_log("adapter jenis %d tidak didukung\n", jenis); return STATUS_NOT_SUPPORTED; }
    NET_ADAPTER_DATAPATH_CALLBACKS c; NET_ADAPTER_DATAPATH_CALLBACKS_INIT(&c, BuatTx, BuatRx); NetAdapterInitSetDatapathCallbacks(init, &c);
    NETADAPTER a; NTSTATUS r = NetAdapterCreate(init, WDF_NO_OBJECT_ATTRIBUTES, &a); if (NT_SUCCESS(r)) r = WifiAdapterInitialize(a); if (!NT_SUCCESS(r)) { h_log("adapter: %x\n", r); return r; }
    NET_ADAPTER_LINK_STATE k; NET_ADAPTER_LINK_STATE_INIT(&k, LAJU, MediaConnectStateConnected, MediaDuplexStateFull, NetAdapterPauseFunctionTypeUnsupported, NetAdapterAutoNegotiationFlagNone); NetAdapterSetLinkState(a, &k);      /* adapternya sendiri selalu ada; tersambung atau tidak ke router dikabarkan lewat pesan Wi-Fi */
    NET_ADAPTER_TX_CAPABILITIES tx; NET_ADAPTER_TX_CAPABILITIES_INIT(&tx, 1); NET_ADAPTER_RX_CAPABILITIES rx; NET_ADAPTER_RX_CAPABILITIES_INIT_SYSTEM_MANAGED(&rx, MUAT, 1);
    NET_ADAPTER_LINK_LAYER_CAPABILITIES l; NET_ADAPTER_LINK_LAYER_CAPABILITIES_INIT(&l, LAJU, LAJU); NetAdapterSetLinkLayerCapabilities(a, &l); NetAdapterSetLinkLayerMtuSize(a, 1500); NetAdapterSetDataPathCapabilities(a, &tx, &rx);
    NET_ADAPTER_RECEIVE_FILTER_CAPABILITIES s; NET_ADAPTER_RECEIVE_FILTER_CAPABILITIES_INIT(&s, Saringan); s.SupportedPacketFilters = NetPacketFilterFlagDirected | NetPacketFilterFlagMulticast | NetPacketFilterFlagAllMulticast | NetPacketFilterFlagBroadcast; s.MaximumMulticastAddresses = 32; NetAdapterSetReceiveFilterCapabilities(a, &s);
    NET_ADAPTER_LINK_LAYER_ADDRESS m; NET_ADAPTER_LINK_LAYER_ADDRESS_INIT(&m, 6, W.mac); NetAdapterSetPermanentLinkLayerAddress(a, &m); NetAdapterSetCurrentLinkLayerAddress(a, &m);
    r = NetAdapterStart(a); h_log("adapter Wi-Fi, pintu %d: %x\n", WifiAdapterGetPortId(a), r); return r;
}
static NTSTATUS NTAPI BuatLangsung(WDFDEVICE, WIFIDIRECT_DEVICE_INIT *) { return STATUS_SUCCESS; }      /* Wi-Fi Direct tidak ditawarkan */

static NTSTATUS NTAPI Siap(WDFDEVICE, WDFCMRESLIST, WDFCMRESLIST) {
    Alamat(); if (!Fw) Fw = (fw_kepala *)hal_titipan(FW_WCNSS, 0x1000000, &NFw, JENIS); if (!Nv) Nv = (u8 *)hal_titipan(FW_WLAN, 0x10000, &NNv, JENIS);
    if (!Fw) Fw = (fw_kepala *)Baca(L"yslwcnss.bin", 0x1000000, &NFw); if (!Nv) Nv = (u8 *)Baca(L"yslwlan.bin", 0x10000, &NNv);
    NTSTATUS r = STATUS_FILE_INVALID; int kode = -902; if (Fw && Nv && FirmwareSah(Fw, NFw)) kode = r = Kemampuan(); else h_log("berkas firmware tidak lengkap\n");
    if (!NT_SUCCESS(r)) { (void)Angka(&NKeadaan, (ULONG)kode, true); Aman(false); Simpan(); } return r;
}
static NTSTATUS NTAPI Lepas(WDFDEVICE, WDFCMRESLIST) { WdfWorkItemFlush(Penulis); if (Fw) ExFreePoolWithTag(Fw, JENIS); if (Nv) ExFreePoolWithTag(Nv, JENIS); Fw = NULL; Nv = NULL; return STATUS_SUCCESS; }
static NTSTATUS NTAPI Nyala(WDFDEVICE, WDF_POWER_DEVICE_STATE) {
    HANDLE h; Berhenti = 0; Senyap = 0; KeClearEvent(&Bangun); InterlockedExchange(&Keadaan, MENYALA); OBJECT_ATTRIBUTES o; InitializeObjectAttributes(&o, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    NTSTATUS r = PsCreateSystemThread(&h, THREAD_ALL_ACCESS, &o, NULL, NULL, Bekerja, NULL); if (!NT_SUCCESS(r)) { InterlockedExchange(&Keadaan, MATI); return r; }
    r = ObReferenceObjectByHandle(h, THREAD_ALL_ACCESS, *PsThreadType, KernelMode, &Utas, NULL); ZwClose(h); return r;
}
static NTSTATUS NTAPI Mati(WDFDEVICE d, WDF_POWER_DEVICE_STATE) { if (WdfDeviceGetSystemPowerAction(d) != PowerActionNone) InterlockedExchange(&Senyap, 1); if (Utas) { InterlockedExchange(&Berhenti, 1); KeSetEvent(&Bangun, IO_NO_INCREMENT, FALSE); KeWaitForSingleObject(Utas, Executive, KernelMode, FALSE, NULL); ObDereferenceObject(Utas); Utas = NULL; } Tolak(); return STATUS_SUCCESS; }
static NTSTATUS Daftar(PWDFDEVICE_INIT init) {
    NTSTATUS r = NetDeviceInitConfig(init); if (NT_SUCCESS(r)) r = WifiDeviceInitConfig(init); if (!NT_SUCCESS(r)) { h_log("persiapan: %x\n", r); return r; }
    WDF_PNPPOWER_EVENT_CALLBACKS c; WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&c); c.EvtDevicePrepareHardware = Siap; c.EvtDeviceReleaseHardware = Lepas; c.EvtDeviceD0Entry = Nyala; c.EvtDeviceD0Exit = Mati; WdfDeviceInitSetPnpPowerEventCallbacks(init, &c);
    WDF_OBJECT_ATTRIBUTES o; WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&o, Konteks); o.EvtCleanupCallback = [](WDFOBJECT) { Dev = NULL; }; if (!NT_SUCCESS(r = WdfDeviceCreate(&init, &o, &Dev))) { Dev = NULL; return r; }
    AmbilKonteks(Dev)->triage = WdfGetTriageInfo();
    WIFI_DEVICE_CONFIG w; WIFI_DEVICE_CONFIG_INIT(&w, WDI_VERSI, KirimPerintah, BuatAdapter, BuatLangsung); r = WifiDeviceInitialize(Dev, &w); h_log("perangkat Wi-Fi: %x, Windows memakai WDI %x\n", r, WifiDeviceGetOsWdiVersion(Dev));
    WDF_WORKITEM_CONFIG p; WDF_WORKITEM_CONFIG_INIT(&p, Menulis); WDF_OBJECT_ATTRIBUTES_INIT(&o); o.ParentObject = Dev; if (NT_SUCCESS(r)) r = WdfWorkItemCreate(&p, &o, &Penulis); return r;
}
static NTSTATUS NTAPI Tambah(WDFDRIVER, PWDFDEVICE_INIT init) {
    if (Dev) return STATUS_DEVICE_BUSY;                 /* radionya hanya satu */
    NTSTATUS r = STATUS_DEVICE_NOT_READY; Awal = init; Senyap = 0; if (BolehMencoba() && !NT_SUCCESS(r = Daftar(init))) { (void)Angka(&NKeadaan, (ULONG)r, true); Aman(false); Simpan(); } Awal = NULL; return r;
}
static VOID NTAPI Bongkar(WDFDRIVER) { while (NDma) MmFreeContiguousMemory(Dma[--NDma]); if (Tampung) ExFreePoolWithTag(Tampung, JENIS); if (Jam) ExDeleteTimer(Jam, TRUE, TRUE, NULL); hal_bubar(); }
extern "C" NTSTATUS DriverEntry(PDRIVER_OBJECT d, PUNICODE_STRING kunci) {
    Drv = d; KeInitializeEvent(&Bangun, SynchronizationEvent, FALSE); KeInitializeSpinLock(&KunciKirim); KeInitializeSpinLock(&KunciPerintah); for (auto &l : Lonceng) KeInitializeSpinLock(&l.kunci);
    static_assert(sizeof(wdi_kepala) == sizeof(WDI_MESSAGE_HEADER) && sizeof(WDI_MESSAGE_HEADER) == WDI_KEPALA && WDI_VERSI == WDI_VERSION_2_0_2);
    Tampung = (Slot *)ExAllocatePool2(POOL_FLAG_NON_PAGED, N_SLOT * sizeof(Slot), JENIS); Jam = ExAllocateTimer(Berdetak, NULL, EX_TIMER_HIGH_RESOLUTION); NTSTATUS r = Tampung && Jam ? STATUS_SUCCESS : STATUS_INSUFFICIENT_RESOURCES;
    WDF_DRIVER_CONFIG c; WDF_DRIVER_CONFIG_INIT(&c, Tambah); c.EvtDriverUnload = Bongkar; c.DriverPoolTag = JENIS; if (NT_SUCCESS(r)) r = WdfDriverCreate(d, kunci, WDF_NO_OBJECT_ATTRIBUTES, &c, WDF_NO_HANDLE); if (!NT_SUCCESS(r)) Bongkar(NULL); return r;
}
