/* ysltouch.dll dengan HP tiruan di dalamnya, HANYA untuk uji di Windows ARM64 di emulator (paket_tiruan/). Kodenya sama
   dengan driver asli; yang diganti cuma register: dibaca dari tiruan di uji_sentuh.c. Tiap 15 detik memainkan: satu jari
   berjalan membentuk kotak, dua jari merenggang, dua ketukan, lalu sepuluh jari sekaligus. */
#include <windows.h>
#include <wdf.h>
#define TANPA_UJI
#define Rusak     TiruanRusak
#include "uji_sentuh.c"

static void
Waktu (void)
{
  LARGE_INTEGER  C, F;
  U64            Ns;

  QueryPerformanceCounter (&C);
  QueryPerformanceFrequency (&F);
  Ns = (U64)C.QuadPart / (U64)F.QuadPart * 1000000000u + (U64)C.QuadPart % (U64)F.QuadPart * 1000000000u / (U64)F.QuadPart;
  if (Ns > H.Ns) H.Ns = Ns;
}

static int Antara (int A, int B, int T, int Dari, int Sampai) { return A + (B - A) * (T - Dari) / (Sampai - Dari); }

static void
Mainkan (void)
{
  static U64  Awal;
  static int  Lama = -1;
  int         T, S, i;

  if (Awal == 0) { Awal = H.Ns; H.Reg[0xA3] = 0x54; H.Reg[0x9F] = 0x22; H.Reg[0xA6] = 0x0C; H.Vote = 0x421; H.Cbcr = 1; H.Pin[0] = H.Pin[1] = 8; H.Pin[2] = 0x2C3; H.Io[2] = 2; }
  T = (int)((H.Ns - Awal) / 1000000 % 15000) / 10;          /* satuan 10 ms, seperti chip aslinya */
  if (T == Lama) return;
  S    = H.Reg[2];
  Lama = T;
  H.Reg[2] = 0;
  if (T >= 300 && T < 700) {
    static const int  Kotak[5][2] = { { 60, 420 }, { 660, 420 }, { 660, 1020 }, { 60, 1020 }, { 60, 420 } };
    i = (T - 300) / 100; H.Reg[2] = 1;
    Jari (0, 0, 2, Antara (Kotak[i][0], Kotak[i + 1][0], (T - 300) % 100, 0, 100), Antara (Kotak[i][1], Kotak[i + 1][1], (T - 300) % 100, 0, 100));
  } else if (T >= 750 && T < 900) {
    H.Reg[2] = 2; Jari (0, 0, 2, Antara (340, 40, T, 750, 900), 720); Jari (1, 1, 2, Antara (380, 680, T, 750, 900), 720);
  } else if ((T >= 950 && T < 960) || (T >= 1000 && T < 1010)) {
    H.Reg[2] = 1; Jari (0, 0, 2, T < 1000 ? 100 : 620, T < 1000 ? 100 : 1340);
  } else if (T >= 1100 && T < 1150) {
    H.Reg[2] = 10; for (i = 0; i < 10; i++) Jari (i, i, 2, 60 + i % 5 * 150, 300 + i / 5 * 600);
  }
  if (S || H.Reg[2]) H.IntSts = 1;
}

static YSL_U32 BacaHidup (ULONG_PTR A) { Waktu (); if ((YSL_U32)A == YSL_GPIO_INT_STS (YSL_TOUCH_INT)) Mainkan (); return Baca (0, (YSL_U32)A); }
static void TulisHidup (ULONG_PTR A, YSL_U32 V) { Waktu (); Tulis (0, (YSL_U32)A, V); }
#define REGISTER_READ(R)      BacaHidup ((ULONG_PTR)(R))
#define REGISTER_WRITE(R, V)  TulisHidup ((ULONG_PTR)(R), (V))

static CM_PARTIAL_RESOURCE_DESCRIPTOR  SumberTiruan[2];
static PCM_PARTIAL_RESOURCE_DESCRIPTOR
AmbilSumber (ULONG i)
{
  SumberTiruan[i].Type                          = CmResourceTypeMemory;
  SumberTiruan[i].u.Memory.Start.QuadPart = i ? YSL_GPIO (64) : YSL_QUP;
  SumberTiruan[i].u.Memory.Length         = i ? 0x2000 : 0x1000;
  return &SumberTiruan[i];
}
#define WdfCmResourceListGetCount(L)                     2
#define WdfCmResourceListGetDescriptor(L, i)             AmbilSumber (i)
#define WdfDeviceMapIoSpace(D, A, N, C, P)               (*(P) = (PVOID)(ULONG_PTR)(0x100000000ull | (ULONGLONG)(A).QuadPart), STATUS_SUCCESS)
#define WdfDeviceUnmapIoSpace(D, P, N)                   ((void)0)
#define WdfDeviceGetHardwareRegisterMappedAddress(D, P)  (P)
#include "ysltouch.c"
