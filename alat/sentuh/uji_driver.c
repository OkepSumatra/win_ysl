/* Menjalankan ysltouch.c yang asli di Linux. Windows dan WDF diganti tiruan kecil (folder tiruan/), HP-nya tiruan clock,
   pin, I2C dan chip dari uji_sentuh.c. Laporan yang keluar dibaca lewat deskriptor HID-nya, bukan lewat susunan byte
   yang diketahui, supaya deskriptor yang salah ikut ketahuan. Yang tidak dibuktikan: Windows asli dan HP asli. */
#define main UjiSentuhSaja
#include "uji_sentuh.c"
#undef main
#include <stdint.h>
#define REGISTER_READ(R)      Baca (0, (YSL_U32)(uintptr_t)(R))
#define REGISTER_WRITE(R, V)  Tulis (0, (YSL_U32)(uintptr_t)(R), (V))
#include "ysltouch.c"

/* ------------------------------------------------------------------ pembaca deskriptor HID */
typedef struct { int Rep, Jenis, Bit, Besar, Tetap, Kol; unsigned Usage; long LMin, LMax, PMin, PMax; int Unit, Exp; } RUAS;
static RUAS Ruas[200]; static int JmlRuas, BitRep[3][4], JmlKol; static unsigned KolUsage[40]; static int KolJenis[40], KolInduk[40];
static const char *Urai (const YSL_U8 *D, int N) {
  struct { unsigned Page; long LMin, LMax, PMin, PMax; int Unit, Exp, Besar, Banyak, Rep; } G = { 0 };
  unsigned U[16]; int JU = 0, Kol = -1, i = 0;
  JmlRuas = JmlKol = 0; memset (BitRep, 0, sizeof BitRep);
  while (i < N) {
    int P = D[i] & 3, Tag = D[i] & 0xFC, k; unsigned long V = 0; long S;
    if (P == 3) P = 4;
    if (i + 1 + P > N) return "deskriptor terpotong";
    for (k = 0; k < P; k++) V |= (unsigned long)D[i + 1 + k] << (8 * k);
    S = P == 1 ? (signed char)V : P == 2 ? (short)V : (long)(int32_t)V;
    i += 1 + P;
    switch (Tag) {
      case 0x04: G.Page = (unsigned)V; break;
      case 0x14: G.LMin = S; break; case 0x24: G.LMax = S; break; case 0x34: G.PMin = S; break; case 0x44: G.PMax = S; break;
      case 0x54: G.Exp = V > 7 ? (int)V - 16 : (int)V; break; case 0x64: G.Unit = (int)V; break;
      case 0x74: G.Besar = (int)V; break; case 0x84: G.Rep = (int)V; if (G.Rep < 1 || G.Rep > 3) return "nomor laporan di luar dugaan"; break; case 0x94: G.Banyak = (int)V; break;
      case 0x08: if (JU < 16) U[JU++] = G.Page << 16 | (unsigned)V; break;
      case 0xA0: if (JmlKol == 40) return "koleksi terlalu banyak"; if (JU != 1) return "koleksi tanpa satu usage"; KolUsage[JmlKol] = U[0]; KolJenis[JmlKol] = (int)V; KolInduk[JmlKol] = Kol; Kol = JmlKol++; JU = 0; break;
      case 0xC0: if (Kol < 0) return "koleksi ditutup terlalu banyak"; Kol = KolInduk[Kol]; break;
      case 0x80: case 0x90: case 0xB0: {
        int J = Tag == 0x80 ? 0 : Tag == 0x90 ? 1 : 2;
        if (Kol < 0) return "ruas di luar koleksi";
        if (!G.Rep) return "ruas tanpa nomor laporan";
        if (!(V & 1) && JU != G.Banyak) return "jumlah usage tidak sama dengan jumlah ruas";
        for (k = 0; k < G.Banyak; k++) {
          if (JmlRuas == 200) return "ruas terlalu banyak";
          Ruas[JmlRuas++] = (RUAS){ G.Rep, J, BitRep[J][G.Rep], G.Besar, (int)(V & 1), Kol, V & 1 ? 0 : U[k], G.LMin, G.LMax, G.PMin, G.PMax, G.Unit, G.Exp };
          BitRep[J][G.Rep] += G.Besar;
        }
        JU = 0; break; }
      default: return "item tidak dikenal";
    }
  }
  return Kol >= 0 ? "koleksi tidak ditutup" : NULL;
}
static long Nilai (const YSL_U8 *R, const RUAS *F) { long V = 0; for (int b = 0; b < F->Besar; b++) V |= (long)(R[1 + (F->Bit + b) / 8] >> ((F->Bit + b) % 8) & 1) << b; return V; }
static const RUAS *Cari (int Rep, int Jenis, int Kol, unsigned Usage) { for (int i = 0; i < JmlRuas; i++) if (Ruas[i].Rep == Rep && Ruas[i].Jenis == Jenis && Ruas[i].Usage == Usage && (Kol < 0 || Ruas[i].Kol == Kol)) return &Ruas[i]; return NULL; }

/* ------------------------------------------------------------------ kelas HID tiruan: menerima laporan */
struct REQ { YSL_U8 In[16], Out[256]; size_t NIn, NOut, Info; NTSTATUS St; int Selesai, Baca; };
typedef struct { int Ada; long X, Y; } TITIK;
static struct REQ Kolam[64], *Tunda[64]; static int JmlTunda, JmlLapor, IsiUlang, TepatUjung, Turun[10]; static long ScanLama; static U64 NsLama; static TITIK Titik[10]; static struct REQ Biasa;
static struct { WDFMEMORY M; size_t N; } Dummy; static int AntreanBaca, AntreanUtama; static int PetaGagal, JmlPeta, Penyaring, KunciGagal; static EVT_WDF_IO_QUEUE_IO_DEVICE_CONTROL *Urus; static WDF_PNPPOWER_EVENT_CALLBACKS Daya; static EVT_WDF_DRIVER_DEVICE_ADD *Tambah;
static struct { char Nama[16]; ULONG Nilai; } Reg[16]; static int JmlReg, JmlTulisReg, Timer, TimerSiap, Stop, Benang, Tutup; static int (*Langkah)(int); static int Detak;

static void Laporan (const YSL_U8 *R, size_t N) {
  /* aturan Windows untuk satu bingkai jari: nomor unik, ContactCount cocok, jari turun dulu baru naik */
  int Lihat[10] = { 0 }, n, i, j = 0; const RUAS *F;
  JmlLapor++;
  if (N != (size_t)(1 + BitRep[0][1] / 8) || R[0] != 1) { Salah ("ukuran atau nomor laporan salah"); return; }
  F = Cari (1, 0, -1, 0x0D0054); n = F ? (int)Nilai (R, F) : -1;
  if (n < 1 || n > 10) { Salah ("jumlah jari di laporan mustahil"); return; }
  F = Cari (1, 0, -1, 0x0D0056); if (!F) { Salah ("tidak ada scan time"); return; }
  { long S = Nilai (R, F); if (JmlLapor > 1) { long Beda = (S - ScanLama) & 0xFFFF; long Asli = (long)(((H.Ns - NsLama) / 100000) & 0xFFFF); if (labs (Beda - Asli) > 3) Salah ("scan time tidak sama dengan waktu berjalan"); } ScanLama = S; NsLama = H.Ns; }
  for (i = 0; i < JmlKol; i++) {
    long Id, Tip;
    if (KolUsage[i] != 0x0D0022) continue;
    if (j++ >= n) { if (Nilai (R, Cari (1, 0, i, 0x0D0042))) Salah ("jari di luar hitungan menyala"); continue; }
    Id = Nilai (R, Cari (1, 0, i, 0x0D0051)); Tip = Nilai (R, Cari (1, 0, i, 0x0D0042));
    if (Id > 9 || Lihat[Id]++) { Salah ("nomor jari ganda atau di luar batas"); return; }
    if (Tip) { if (!Titik[Id].Ada) Turun[Id]++; Titik[Id].Ada = 1; }
    else { if (!Titik[Id].Ada) Salah ("jari dilepas padahal tidak menempel"); if (Titik[Id].X != Nilai (R, Cari (1, 0, i, 0x010030)) || Titik[Id].Y != Nilai (R, Cari (1, 0, i, 0x010031))) Salah ("jari dilepas di tempat lain"); Titik[Id].Ada = 0; }
    Titik[Id].X = Nilai (R, Cari (1, 0, i, 0x010030)); Titik[Id].Y = Nilai (R, Cari (1, 0, i, 0x010031));
    if (Titik[Id].X > 719 || Titik[Id].Y > 1439) Salah ("koordinat di luar batas deskriptor");
  }
  for (i = 0; i < 10; i++) if (Titik[i].Ada && !Lihat[i]) Salah ("jari menempel hilang dari laporan tanpa dilepas");
}
static int Menempel (void) { int n = 0; for (int i = 0; i < 10; i++) n += Titik[i].Ada; return n; }
static void MintaBaca (void) {
  for (int i = 0; i < 64; i++) if (!Kolam[i].Baca) {
    Kolam[i] = (struct REQ){ .NOut = 64, .Baca = 1 };
    if (TepatUjung) { Kolam[i].NOut = 63; TepatUjung = 0; }
    Urus (&AntreanUtama, &Kolam[i], Kolam[i].NOut, 0, IOCTL_HID_READ_REPORT); return;
  }
  Salah ("permintaan baca tidak pernah diselesaikan");
}

/* ------------------------------------------------------------------ WDF tiruan */
NTSTATUS WdfDriverCreate (PDRIVER_OBJECT O, PUNICODE_STRING R, void *A, WDF_DRIVER_CONFIG *C, void *D) { (void)O; (void)R; (void)A; (void)D; Tambah = C->Add; return 0; }
void WdfFdoInitSetFilter (PWDFDEVICE_INIT I) { (void)I; Penyaring = 1; }
void WdfDeviceInitSetPnpPowerEventCallbacks (PWDFDEVICE_INIT I, WDF_PNPPOWER_EVENT_CALLBACKS *P) { (void)I; Daya = *P; }
NTSTATUS WdfDeviceCreate (PWDFDEVICE_INIT *I, WDF_OBJECT_ATTRIBUTES *A, WDFDEVICE *D) { (void)A; if (!Penyaring || !Daya.EvtDeviceD0Entry) Salah ("perangkat dibuat sebelum diatur"); *I = NULL; memset (&TouchOfData, 0, sizeof TouchOfData); *D = &Dummy; return 0; }
NTSTATUS WdfIoQueueCreate (WDFDEVICE D, WDF_IO_QUEUE_CONFIG *C, void *A, WDFQUEUE *Q) { (void)D; (void)A; if (C->Jenis == WdfIoQueueDispatchManual) *Q = &AntreanBaca; else Urus = C->EvtIoDeviceControl; return 0; }
WDFDEVICE WdfIoQueueGetDevice (WDFQUEUE Q) { (void)Q; return &Dummy; }
NTSTATUS WdfRequestForwardToIoQueue (WDFREQUEST R, WDFQUEUE Q) { if (Q != &AntreanBaca) Salah ("permintaan baca ke antrean yang salah"); Tunda[JmlTunda++] = R; return 0; }
NTSTATUS WdfIoQueueRetrieveNextRequest (WDFQUEUE Q, WDFREQUEST *R) { if (Q != &AntreanBaca) Salah ("mengambil dari antrean yang salah"); if (!JmlTunda) return STATUS_NO_MORE_ENTRIES; *R = Tunda[0]; memmove (Tunda, Tunda + 1, sizeof Tunda[0] * (size_t)--JmlTunda); return 0; }
void WdfRequestSetInformation (WDFREQUEST R, size_t N) { R->Info = N; }
void WdfRequestComplete (WDFREQUEST R, NTSTATUS S) { if (R->Selesai++) Salah ("permintaan diselesaikan dua kali"); R->St = S; if (R->Baca) { if (S >= 0) Laporan (R->Out, R->Info); R->Baca = 0; if (IsiUlang) MintaBaca (); } }
NTSTATUS WdfRequestRetrieveOutputBuffer (WDFREQUEST R, size_t Min, PVOID *B, size_t *N) { if (R->NOut < Min) return (NTSTATUS)0xC0000023; *B = R->Out; if (N) *N = R->NOut; return 0; }
static struct { void *P; size_t N; } MemIn, MemOut;
NTSTATUS WdfRequestRetrieveOutputMemory (WDFREQUEST R, WDFMEMORY *M) { if (!R->NOut) return (NTSTATUS)0xC0000023; MemOut.P = R->Out; MemOut.N = R->NOut; *M = (WDFMEMORY)&MemOut; return 0; }
NTSTATUS WdfRequestRetrieveInputMemory (WDFREQUEST R, WDFMEMORY *M) { if (!R->NIn) return (NTSTATUS)0xC0000023; MemIn.P = R->In; MemIn.N = R->NIn; *M = (WDFMEMORY)&MemIn; return 0; }
PVOID WdfMemoryGetBuffer (WDFMEMORY M, size_t *N) { if (N) *N = M->N; return M->P; }
NTSTATUS WdfMemoryCopyFromBuffer (WDFMEMORY M, size_t O, PVOID B, size_t N) { if (O + N > M->N) return STATUS_INVALID_BUFFER_SIZE; memcpy ((char *)M->P + O, B, N); return 0; }
NTSTATUS WdfMemoryCopyToBuffer (WDFMEMORY M, size_t O, PVOID B, size_t N) { if (O + N > M->N) return STATUS_INVALID_BUFFER_SIZE; memcpy (B, (char *)M->P + O, N); return 0; }
#define PETA 0x100000000ull
NTSTATUS WdfDeviceMapIoSpace (WDFDEVICE D, LARGE_INTEGER A, size_t N, MEMORY_CACHING_TYPE C, PVOID *P) { (void)D; (void)N; if (C != MmNonCached) Salah ("register dipetakan dengan cache"); if (PetaGagal && !--PetaGagal) return STATUS_INSUFFICIENT_RESOURCES; JmlPeta++; *P = (PVOID)(uintptr_t)(PETA | (U64)A.QuadPart); return 0; }
void WdfDeviceUnmapIoSpace (WDFDEVICE D, PVOID P, size_t N) { (void)D; (void)P; if (N != 0x1000 && N != 0x2000) Salah ("ukuran unmap salah"); JmlPeta--; }
PVOID WdfDeviceGetHardwareRegisterMappedAddress (WDFDEVICE D, PVOID P) { (void)D; return P; }
typedef struct { ULONG N; CM_PARTIAL_RESOURCE_DESCRIPTOR R[4]; } DAFTAR;
ULONG WdfCmResourceListGetCount (WDFCMRESLIST L) { return ((DAFTAR *)L)->N; }
PCM_PARTIAL_RESOURCE_DESCRIPTOR WdfCmResourceListGetDescriptor (WDFCMRESLIST L, ULONG i) { return &((DAFTAR *)L)->R[i]; }
NTSTATUS WdfDeviceOpenRegistryKey (WDFDEVICE D, ULONG J, ULONG A, void *O, WDFKEY *K) { (void)D; (void)O; if (J != 0x101 || A != 3) Salah ("kunci registry dibuka dengan cara yang ditolak UMDF"); if (KunciGagal) return (NTSTATUS)0xC0000022; JmlTulisReg++; *K = Reg; return 0; }
void RtlInitUnicodeString (UNICODE_STRING *U, PCWSTR S) { U->Buffer = S; }
void WdfRegistryClose (WDFKEY K) { (void)K; }
NTSTATUS WdfRegistryAssignULong (WDFKEY K, UNICODE_STRING *U, ULONG V) { char N[16] = { 0 }; int i; (void)K; for (i = 0; i < 15 && U->Buffer[i]; i++) N[i] = (char)U->Buffer[i]; for (i = 0; i < JmlReg && strcmp (Reg[i].Nama, N); i++) { } if (i == JmlReg) JmlReg++; strcpy (Reg[i].Nama, N); Reg[i].Nilai = V; return 0; }
static long DariReg (const char *N) { for (int i = 0; i < JmlReg; i++) if (!strcmp (Reg[i].Nama, N)) return (long)(int32_t)Reg[i].Nilai; return -99; }

/* ------------------------------------------------------------------ Windows tiruan; waktu = waktu HP tiruan */
void Sleep (DWORD Ms) { H.Ns += (U64)Ms * 1000000; }
BOOL QueryPerformanceFrequency (LARGE_INTEGER *F) { F->QuadPart = 19200000; return 1; }
BOOL QueryPerformanceCounter (LARGE_INTEGER *C) { H.Ns += 100; C->QuadPart = (LONGLONG)(H.Ns * 24 / 1250); return 1; }
HANDLE CreateEventW (void *A, BOOL M, BOOL S, PCWSTR N) { (void)A; (void)N; if (!M || S) Salah ("event henti harus manual dan mulai mati"); Stop = 0; return &Stop; }
HANDLE CreateWaitableTimerExW (void *A, PCWSTR N, DWORD F, DWORD M) { (void)A; (void)N; (void)F; (void)M; return &Timer; }
BOOL SetWaitableTimer (HANDLE T, const LARGE_INTEGER *D, LONG P, void *R, void *C, BOOL S) { (void)R; (void)C; (void)S; if (T != &Timer || D->QuadPart != -80000 || P) Salah ("timer bukan 8 ms sekali"); TimerSiap = 1; return 1; }
DWORD WaitForMultipleObjects (DWORD N, const HANDLE *W, BOOL Semua, DWORD Ms) { if (N != 2 || W[0] != &Stop || W[1] != &Timer || Semua || Ms != INFINITE) Salah ("menunggu hal yang salah"); if (!TimerSiap) Salah ("timer lupa dipasang lagi"); TimerSiap = 0; H.Ns += 8000000; return Langkah (Detak++) ? 1 : 0; }
DWORD WaitForSingleObject (HANDLE HH, DWORD Ms) { if (HH != &Benang || Ms != INFINITE || !Stop) Salah ("thread tidak diminta berhenti dulu"); return 0; }
BOOL SetEvent (HANDLE E) { if (E == &Stop) Stop = 1; return 1; }
BOOL CloseHandle (HANDLE X) { (void)X; Tutup++; return 1; }
static DWORD (*Kerja)(PVOID); static PVOID KerjaCtx; static int BenangGagal;
HANDLE CreateThread (void *A, size_t S, DWORD (*F)(PVOID), PVOID C, DWORD Fl, DWORD *I) { (void)A; (void)S; (void)Fl; (void)I; if (BenangGagal) return NULL; Kerja = F; KerjaCtx = C; return &Benang; }
HANDLE GetCurrentThread (void) { return NULL; }
BOOL SetThreadPriority (HANDLE X, int P) { (void)X; (void)P; return 1; }

/* ------------------------------------------------------------------ skenario */
static DAFTAR Sumber = { 3, { { 2, { { { 97 }, 0 } } }, { 3, { { { YSL_QUP }, 0x1000 } } }, { 3, { { { 0x01040000 }, 0x2000 } } } } };
static void Pasang (int Baca2) {
  Siap (); JmlTunda = JmlLapor = JmlReg = JmlTulisReg = Detak = PetaGagal = JmlPeta = Penyaring = Tutup = TimerSiap = KunciGagal = BenangGagal = TepatUjung = 0; IsiUlang = 1;
  memset (Kolam, 0, sizeof Kolam); memset (Titik, 0, sizeof Titik); memset (Turun, 0, sizeof Turun);
  DriverEntry (NULL, NULL); if (Tambah (NULL, &Dummy) || !Urus) Salah ("DeviceAdd gagal");
  if (Daya.EvtDevicePrepareHardware (&Dummy, &Sumber, &Sumber)) Salah ("PrepareHardware gagal");
  if (Daya.EvtDeviceD0Entry (&Dummy, 0)) Salah ("D0Entry gagal");
  while (Baca2--) MintaBaca ();
}
static void Jalan (int (*L)(int)) { Langkah = L; Kerja (KerjaCtx); if (Daya.EvtDeviceD0Exit (&Dummy, 0) || Tutup != 3) Salah ("D0Exit tidak menutup semua"); Daya.EvtDeviceReleaseHardware (&Dummy, &Sumber); if (JmlPeta) Salah ("pemetaan register bocor"); }
static NTSTATUS Tanya (ULONG Kode, const void *In, size_t NIn, size_t NOut) { Biasa = (struct REQ){ .NIn = NIn, .NOut = NOut }; memset (Biasa.Out, 0xEE, sizeof Biasa.Out); if (NIn) memcpy (Biasa.In, In, NIn); Urus (&AntreanUtama, &Biasa, NOut, NIn, Kode); if (Biasa.Selesai != 1) Salah ("permintaan tidak diselesaikan tepat sekali"); return Biasa.St; }

static int Diam (int t) { return t < 1000; }
static int Geser (int t) {            /* jari 0 menempel 1 detik sambil bergeser, lalu diangkat */
  if (t >= 50 && t < 175) { H.Reg[2] = 1; Jari (0, 0, t == 50 ? 0 : 2, 100 + t, 200 + 4 * t); H.IntSts = 1; }
  if (t == 175) { H.Reg[2] = 0; H.IntSts = 1; }
  if (t == 120 && (Titik[0].Ada != 1 || Titik[0].X != 219 || Titik[0].Y != 676)) Salah ("posisi tertinggal lebih dari satu putaran");
  return t < 300; }
static int Berdua (int t) {
  if (t >= 10 && t < 60) { H.Reg[2] = 2; Jari (0, 0, 2, 100, 100 + t); Jari (1, 1, 2, 600, 1300 - t); H.IntSts = 1; }
  if (t >= 60 && t < 90) { H.Reg[2] = 1; Jari (0, 1, 2, 600, 1200 - t); H.IntSts = 1; }
  if (t == 70 && (Titik[0].Ada || !Titik[1].Ada)) Salah ("jari pertama tidak terlepas sendiri");
  if (t == 90) { H.Reg[2] = 0; H.IntSts = 1; }
  return t < 120; }
static int Sepuluh (int t) { if (t == 10) { H.Reg[2] = 10; for (int i = 0; i < 10; i++) Jari (i, i, 2, 70 * i, 140 * i); H.IntSts = 1; } if (t == 20 && Menempel () != 10) Salah ("tidak sepuluh jari"); if (t == 30) { H.Reg[2] = 0; H.IntSts = 1; } return t < 40; }
static int GantiSepuluh (int t) { if (t == 10 || t == 20) { H.Reg[2] = 5; for (int i = 0; i < 5; i++) Jari (i, i + (t == 20 ? 5 : 0), 2, 70 * i, 140 * i); H.IntSts = 1; } if (t == 25 && (Menempel () != 5 || Titik[0].Ada || !Titik[9].Ada)) Salah ("pergantian lima jari salah"); if (t == 30) { H.Reg[2] = 0; H.IntSts = 1; } return t < 40; }
static int TanpaPembaca (int t) {     /* tidak ada permintaan baca saat jari diangkat; laporannya harus tetap sampai */
  if (t == 10) { H.Reg[2] = 1; Jari (0, 3, 2, 50, 60); H.IntSts = 1; }
  if (t == 20) IsiUlang = 0;
  if (t == 30) { H.Reg[2] = 0; H.IntSts = 1; }
  if (t == 60) { if (!Titik[3].Ada) Salah ("skenario tidak menahan laporan"); IsiUlang = 1; MintaBaca (); }
  return t < 80; }
static int PembacaTelat (int t) { if (t == 5) { H.Reg[2] = 1; Jari (0, 2, 2, 11, 12); H.IntSts = 1; } if (t == 40) { IsiUlang = 1; MintaBaca (); MintaBaca (); } if (t == 45 && !Titik[2].Ada) Salah ("jari yang sudah menempel tidak dilaporkan"); if (t == 50) { H.Reg[2] = 0; H.IntSts = 1; } return t < 60; }
static int Bintik (int t) { if (t == 10) { H.Reg[2] = 1; Jari (0, 0, 2, 5, 6); H.IntSts = 1; } H.BusRusak = t >= 30 && t < 34; if (t == 36 && (!Titik[0].Ada || Turun[0] != 1)) Salah ("jari terlepas karena beberapa bacaan gagal"); if (t == 60) { H.Reg[2] = 0; H.IntSts = 1; } return t < 80; }
static int Putus (int t) { if (t == 10) { H.Reg[2] = 1; Jari (0, 0, 2, 5, 6); H.IntSts = 1; } if (t == 30) H.TanpaChip = 1; if (t == 45 && Titik[0].Ada) Salah ("jari tetap menempel padahal chip hilang"); if (t == 3000) { H.TanpaChip = 0; H.Reg[2] = 0; } if (t == 20000) { H.Reg[2] = 1; Jari (0, 0, 2, 7, 8); H.IntSts = 1; } if (t == 20005 && Titik[0].X != 7) Salah ("tidak pulih sesudah chip kembali"); if (t == 20010) { H.Reg[2] = 0; H.IntSts = 1; } return t < 20020; }
static int Mati (int t) { return t < 75000; }
static int TanpaTanda (int t) { if (t == 100) { H.Reg[2] = 1; Jari (0, 0, 2, 9, 9); } if (t == 113 && !Titik[0].Ada) Salah ("tanpa tanda interupsi jari tidak ketemu dalam 100 ms"); if (t == 150) H.Reg[2] = 0; return t < 170; }
static int Terpotong (int t) { if (t == 10) { H.Reg[2] = 1; Jari (0, 0, 2, 9, 9); H.IntSts = 1; } return t < 20; }

int main (void) {
  const char *S; NTSTATUS St; const RUAS *F; int i, n, ok; UCHAR Id; ULONG Str; char N[120]; U64 Ops;

  S = Urai (YslReportDescriptor, YslReportDescriptorSize); Rusak = 0; if (S) Salah (S);
  Cek ("deskriptor HID terurai", !S);
  Cek ("layar sentuh, laporan 64 byte, fitur 2 byte", KolUsage[0] == 0x0D0004 && KolJenis[0] == 1 && BitRep[0][1] == 63 * 8 && BitRep[2][2] == 8 && !BitRep[0][2] && !BitRep[2][1] && !BitRep[1][1] && !BitRep[1][2]);
  for (i = n = 0, ok = 1; i < JmlKol; i++) if (KolUsage[i] == 0x0D0022) {
    n++; if (KolInduk[i] || KolJenis[i] != 2) ok = 0;
    F = Cari (1, 0, i, 0x0D0042); if (!F || F->Besar != 1 || F->LMin || F->LMax != 1) ok = 0;
    F = Cari (1, 0, i, 0x0D0051); if (!F || F->Besar != 8 || F->LMax != 9 || F->Unit) ok = 0;
    F = Cari (1, 0, i, 0x010030); if (!F || F->Besar != 16 || F->LMin || F->LMax != 719 || F->PMin || F->PMax != 680 || F->Unit != 0x11 || F->Exp != -2 || F->Bit % 8) ok = 0;
    F = Cari (1, 0, i, 0x010031); if (!F || F->Besar != 16 || F->LMin || F->LMax != 1439 || F->PMin || F->PMax != 1360 || F->Unit != 0x11 || F->Exp != -2 || F->Bit % 8) ok = 0;
  }
  Cek ("sepuluh jari: ujung, nomor, X dan Y dengan ukuran layar", ok && n == 10);
  F = Cari (1, 0, 0, 0x0D0056); ok = F && F->Besar == 16 && F->LMax == 65535 && F->PMax == 65535 && F->Unit == 0x1001 && F->Exp == -4;
  F = Cari (1, 0, 0, 0x0D0054); ok = ok && F && F->Besar == 8 && F->LMax == 10 && !F->Unit; F = Cari (2, 2, 0, 0x0D0055); ok = ok && F && F->Besar == 8 && F->LMax == 10;
  Cek ("scan time 100 us, jumlah jari, batas jumlah jari", ok);

  { YSL_FRAME Lama = { 10, { { 0 } } }, Baru = { 10, { { 0 } } }; YSL_U8 L[YSL_REPORT_SIZE + 16]; memset (L, 0xEE, sizeof L); for (i = 0; i < 10; i++) { Lama.Contact[i].Id = (YSL_U8)i; Baru.Contact[i].Id = (YSL_U8)(i + 10); }
    ok = YslReport (&Lama, &Baru, 1, L) && L[63] == 10 && L[55] == 1 && L[56] == 19; for (i = 64; i < 80; i++) ok = ok && L[i] == 0xEE; Cek ("dua puluh nomor berbeda: laporan tidak meluber", ok); }

  Pasang (0);
  St = Tanya (IOCTL_HID_GET_DEVICE_DESCRIPTOR, 0, 0, 9); Cek ("deskriptor perangkat", !St && Biasa.Info == 9 && Biasa.Out[0] == 9 && Biasa.Out[1] == 0x21 && Biasa.Out[5] == 1 && Biasa.Out[6] == 0x22 && (Biasa.Out[7] | Biasa.Out[8] << 8) == YslReportDescriptorSize && Biasa.Out[9] == 0xEE);
  St = Tanya (IOCTL_HID_GET_REPORT_DESCRIPTOR, 0, 0, sizeof Biasa.Out); Cek ("deskriptor laporan muat dan sama (batas tiruan 256 byte)", YslReportDescriptorSize > 256 ? St == STATUS_INVALID_BUFFER_SIZE : (!St && !memcmp (Biasa.Out, YslReportDescriptor, YslReportDescriptorSize)));
  St = Tanya (IOCTL_HID_GET_DEVICE_ATTRIBUTES, 0, 0, 32); Cek ("atribut perangkat", !St && Biasa.Info == 32 && Biasa.Out[0] == 32 && Biasa.Out[4] == 0x08 && Biasa.Out[5] == 0x28);
  St = Tanya (IOCTL_HID_GET_DEVICE_ATTRIBUTES, 0, 0, 31); Cek ("tempat kurang ditolak tanpa meluber", St == STATUS_INVALID_BUFFER_SIZE && Biasa.Out[0] == 0xEE);
  Id = 2; St = Tanya (IOCTL_UMDF_HID_GET_FEATURE, &Id, 1, 64); Cek ("fitur: paling banyak sepuluh jari", !St && Biasa.Info == 2 && Biasa.Out[0] == 2 && Biasa.Out[1] == 10 && Biasa.Out[2] == 0xEE);
  Id = 1; Cek ("fitur dengan nomor lain ditolak", Tanya (IOCTL_UMDF_HID_GET_FEATURE, &Id, 1, 64) == STATUS_INVALID_PARAMETER && Tanya (IOCTL_UMDF_HID_GET_FEATURE, 0, 0, 64) < 0);
  Str = 0x0409000F; St = Tanya (IOCTL_HID_GET_STRING, &Str, 4, 200); Cek ("nama perangkat", !St && Biasa.Info == sizeof (L"Redmi S2 touch screen") && !memcmp (Biasa.Out, L"Redmi S2 touch screen", Biasa.Info));
  Str = 99; Cek ("nama lain dan perintah lain ditolak", Tanya (IOCTL_HID_GET_STRING, &Str, 4, 200) < 0 && Tanya (IOCTL_HID_GET_STRING, &Str, 2, 200) < 0 && Tanya (0xB9999, 0, 0, 64) == STATUS_NOT_IMPLEMENTED);
  Jalan (Diam);

  Pasang (2); Ops = H.Ns; Jalan (Diam); Cek ("tanpa sentuhan tidak ada laporan", JmlLapor == 0 && H.Ns - Ops > 8000000000ull);
  Cek ("nomor chip dan versi tercatat", DariReg ("ChipId") == 0x5422 && DariReg ("Firmware") == 0x0C && DariReg ("StartStatus") == 0 && DariReg ("Resets") == 0 && DariReg ("Errors") == 0);
  Pasang (2); Jalan (Geser); Cek ("satu jari turun, bergeser, naik", !Menempel () && Turun[0] == 1 && JmlLapor >= 100 && JmlLapor <= 130 && DariReg ("Reports") == JmlLapor && DariReg ("Errors") == 0);
  Pasang (2); Jalan (Berdua); Cek ("dua jari, satu diangkat duluan", !Menempel () && Turun[0] == 1 && Turun[1] == 1);
  Pasang (1); Jalan (Sepuluh); Cek ("sepuluh jari sekaligus", !Menempel () && Turun[9] == 1);
  Pasang (1); Jalan (GantiSepuluh); Cek ("lima jari berganti lima nomor lain", !Menempel () && Turun[0] == 1 && Turun[9] == 1);
  Pasang (1); Jalan (TanpaPembaca); Cek ("jari diangkat saat Windows tidak membaca", !Menempel () && Turun[3] == 1);
  Pasang (0); IsiUlang = 0; Jalan (PembacaTelat); Cek ("Windows baru mulai membaca belakangan", !Menempel () && Turun[2] == 1);
  Pasang (2); Jalan (Bintik); Cek ("beberapa bacaan gagal tidak melepas jari", !Menempel () && Turun[0] == 1 && DariReg ("Errors") > 0 && DariReg ("LastError") == YSL_E_BUS);
  Pasang (2); Jalan (Putus); Cek ("chip hilang lalu kembali", !Menempel () && Turun[0] == 2 && DariReg ("Resets") >= 1 && DariReg ("StartStatus") == 0);
  Pasang (2); H.TanpaChip = 1; Jalan (Mati); snprintf (N, sizeof N, "chip tidak pernah menjawab: %ld reset dalam 10 menit", DariReg ("Resets")); Cek (N, JmlLapor == 0 && DariReg ("Resets") >= 3 && DariReg ("Resets") <= 14 && DariReg ("StartStatus") == YSL_E_NO_ANSWER && JmlTulisReg <= 80);
  Pasang (2); Jalan (TanpaTanda); Cek ("tanda interupsi hilang: tetap ketemu", !Menempel () && Turun[0] == 1);
  Pasang (2); Jalan (Terpotong); Cek ("driver berhenti saat jari menempel: jari dilepas", !Menempel () && Turun[0] == 1);
  Pasang (0); TepatUjung = 1; MintaBaca (); MintaBaca (); Jalan (Geser); Cek ("permintaan yang terlalu kecil ditolak, berikutnya jalan", !Menempel () && Turun[0] == 1);
  Pasang (2); KunciGagal = 1; Jalan (Geser); Cek ("registry tidak bisa ditulis: sentuhan tetap jalan", !Menempel () && Turun[0] == 1);
  Pasang (2); Jalan (Geser); i = JmlLapor; Tutup = Detak = 0; if (Daya.EvtDevicePrepareHardware (&Dummy, &Sumber, &Sumber) || Daya.EvtDeviceD0Entry (&Dummy, 0)) Salah ("tidak bisa dihidupkan lagi"); Jalan (Geser); Cek ("tidur lalu bangun", !Menempel () && Turun[0] == 2 && JmlLapor == 2 * i);

  for (i = 1; i <= 2; i++) { Pasang (0); Daya.EvtDeviceReleaseHardware (&Dummy, &Sumber); PetaGagal = i; St = Daya.EvtDevicePrepareHardware (&Dummy, &Sumber, &Sumber); Daya.EvtDeviceReleaseHardware (&Dummy, &Sumber); Cek (i == 1 ? "pemetaan pertama gagal: bersih" : "pemetaan kedua gagal: bersih", St < 0 && !JmlPeta); }
  { DAFTAR Kurang = Sumber; Kurang.N = 2; Pasang (0); Daya.EvtDeviceReleaseHardware (&Dummy, &Sumber); St = Daya.EvtDevicePrepareHardware (&Dummy, &Kurang, &Kurang); Daya.EvtDeviceReleaseHardware (&Dummy, &Kurang); Cek ("daftar register kurang satu ditolak", St == STATUS_DEVICE_CONFIGURATION_ERROR && !JmlPeta); }
  { DAFTAR Balik = Sumber; Balik.R[1] = Sumber.R[2]; Balik.R[2] = Sumber.R[1]; Pasang (2); Daya.EvtDeviceReleaseHardware (&Dummy, &Sumber); St = Daya.EvtDevicePrepareHardware (&Dummy, &Balik, &Balik); Jalan (Geser); Cek ("urutan register dibalik tetap jalan", !St && Turun[0] == 1 && !Menempel ()); }
  Pasang (0); BenangGagal = 1; Tutup = 0; St = Daya.EvtDeviceD0Entry (&Dummy, 0); Cek ("thread gagal dibuat: gagal dengan rapi", St < 0 && Tutup == 2);

  printf ("HASIL UJI DRIVER: %d skenario, %s; deskriptor %d byte\n", Skenario, Gagal ? "ADA YANG GAGAL" : "semua lulus", YslReportDescriptorSize);
  return Gagal != 0;
}
