/* Uji ysl_sentuh.c terhadap tiruan clock, pin, pengendali I2C (QUP) dan chip FocalTech.
   Tiruan ini menolak urutan yang salah: register disentuh tanpa clock, diatur di luar keadaan RESET, FIFO diisi sebelum
   waktunya, hitungan baca tidak cocok, chip dipanggil saat masih reset. Yang dibuktikan: urutan kode, bukan HP aslinya. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ysl_sentuh.h"

typedef unsigned long long U64;

static struct {
  U64      Ns;
  YSL_U32  Vote, Cmd, Cfg, Cbcr, Pin[4], Io[4], IntCfg, IntSts;
  YSL_U32  Config, State, IoMode, Clock, ReadCount, Errors, Status, Ops;
  U64      ValidAt, DoneAt, ReadyAt, LowSince, LowFor;
  int      Clocked, Entries, Active, InCount, InRead, PernahRun;
  YSL_U16  Entry[64];
  YSL_U8   In[64];
  YSL_U8   Reg[256];
  /* cacat yang disuntik */
  int      TanpaChip, ClockMacet, SumberMacet, StateMacet, BusRusak, SclTertahan, TanpaInti;
} H;
static int Rusak, Gagal, Skenario;
static char Alasan[200];

static void Salah (const char *S) { unsigned i; if (Rusak++) return; for (i = 0; S[i] && i < sizeof Alasan - 1; i++) Alasan[i] = S[i]; Alasan[i] = 0; }

static int PinKe (YSL_U32 A, YSL_U32 *Off) {
  static const YSL_U32 N[4] = { YSL_SDA, YSL_SCL, YSL_TOUCH_RESET, YSL_TOUCH_INT };
  for (int i = 0; i < 4; i++) if (A >= YSL_GPIO (N[i]) && A < YSL_GPIO (N[i]) + 0x10) { *Off = A - YSL_GPIO (N[i]); return i; }
  return -1;
}

static void Jalankan (void) {
  /* menerjemahkan isi FIFO menjadi lalu lintas I2C */
  int i, Baca = 0, Tulis = 0, Ada = 0, Ptr = -1, Bit = 0; YSL_U8 Alamat = 0;
  H.Active = 1; H.InCount = H.InRead = 0;
  if (H.SclTertahan || (H.Pin[0] & 0x3F) != 8 || (H.Pin[1] & 0x3F) != 8) { H.DoneAt = ~0ULL; return; }
  if (H.Clock != 0x315) Salah ("kecepatan I2C bukan 400 kHz");
  for (i = 0; i < H.Entries; i++) {
    YSL_U32 T = H.Entry[i] >> 8, D = H.Entry[i] & 0xFF;
    Bit += 9;
    if (T == 0) { if (D) Salah ("isian NOP berisi data"); Bit -= 9; continue; }
    if (T == 1) {
      Alamat = (YSL_U8)(D >> 1); Baca = D & 1; Tulis = !Baca; Ada = 1;
      if (H.TanpaChip || Alamat != 0x38 || H.Ns < H.ReadyAt || !(H.Io[2] & 2) || !(H.Pin[2] & 0x200)) {
        H.Status |= 8; H.DoneAt = H.Ns + Bit * 2500; return;
      }
    } else if (T == 2 || T == 3) {
      if (!Ada || !Tulis) Salah ("data tanpa start tulis");
      if (Ptr < 0) Ptr = D; else H.Reg[(YSL_U8)Ptr++] = (YSL_U8)D;
      if (T == 3 && i + 1 < H.Entries && H.Entry[i + 1]) Salah ("ada isian sesudah stop");
      if (T == 2 && i + 1 == H.Entries) Salah ("tulisan tidak ditutup stop");
    } else if (T == 4) {
      if (!Baca) Salah ("terima tanpa start baca");
      if (D != H.ReadCount) Salah ("hitungan baca tidak sama dengan perintah terima");
      if (D > 32) Salah ("baca melebihi FIFO");
      for (YSL_U32 k = 0; k < D; k++) H.In[H.InCount++] = H.Reg[(YSL_U8)(Ptr + (int)k)];
      Bit += 9 * (int)D;
    } else Salah ("tag tidak dikenal");
  }
  if (H.BusRusak) H.Status |= 4;
  H.DoneAt = H.Ns + (U64)Bit * 2500;
}

static YSL_U32 Baca (void *C, YSL_U32 A) {
  YSL_U32 Off; int p; (void)C; H.Ns += 150;
  if (A == YSL_CLOCK_VOTE) return H.Vote;
  if (A == YSL_I2C_CLOCK_CMD) return H.Cmd;
  if (A == YSL_I2C_CLOCK_CFG) return H.Cfg;
  if (A == YSL_I2C_CLOCK_CBCR) return (H.Cbcr & 1) && !H.ClockMacet ? H.Cbcr : H.Cbcr | YSL_CBCR_OFF;
  if ((p = PinKe (A, &Off)) >= 0) return Off == 0 ? H.Pin[p] : Off == 4 ? H.Io[p] : Off == 8 ? H.IntCfg : H.IntSts;
  if (A < YSL_QUP || A >= YSL_QUP + 0x600) { Salah ("membaca alamat di luar daftar"); return 0; }
  if (!(H.Vote & 0x400) || !(H.Cbcr & 1) || H.ClockMacet) { Salah ("pengendali disentuh tanpa clock: HP hang"); return 0; }
  switch (A - YSL_QUP) {
    case 0x004: return H.State | (H.TanpaInti ? 0 : 0x10) | (H.Ns >= H.ValidAt && !H.StateMacet ? 4 : 0);
    case 0x018: {
      YSL_U32 F = 0;
      if (H.Active && H.Ns >= H.DoneAt && !(H.Status & 0xFC)) {
        if (H.InCount) F |= 0xA00;
        if (H.InRead < H.InCount) F |= 0x20;
      } else if (H.Entries && H.Ns < H.DoneAt) F |= 0x10;
      return F; }
    case 0x01C: return H.Errors;
    case 0x218: {
      YSL_U32 W;
      if (H.InRead >= H.InCount || H.Ns < H.DoneAt) { Salah ("FIFO masuk dibaca saat kosong"); return 0; }
      W = 0x500u | H.In[H.InRead++];
      if (H.InRead < H.InCount) W |= (0x500u | H.In[H.InRead++]) << 16;
      return W; }
    case 0x404: return ((H.Ns >= H.DoneAt || !(H.Status & 0xFC)) ? H.Status : 0) | (H.Active && H.Ns < H.DoneAt + 4000 ? 0x100 : 0);
  }
  Salah ("register pengendali tidak dikenal dibaca"); return 0;
}

static void Tulis (void *C, YSL_U32 A, YSL_U32 V) {
  YSL_U32 Off; int p; (void)C; H.Ns += 150;
  if (A == YSL_CLOCK_VOTE) { if ((V & H.Vote) != H.Vote) Salah ("suara clock lain ikut dicabut"); H.Vote = V; return; }
  if (A == YSL_I2C_CLOCK_CFG) { H.Cfg = V; return; }
  if (A == YSL_I2C_CLOCK_CMD) { if ((V & 1) && H.Cfg != 1) Salah ("sumber clock salah"); H.Cmd = H.SumberMacet ? V | 1 : V & ~1u; return; }
  if (A == YSL_I2C_CLOCK_CBCR) { H.Cbcr = V & ~YSL_CBCR_OFF; return; }
  if ((p = PinKe (A, &Off)) >= 0) {
    if (Off == 0) {
      if (p == 2 && (V & 0x200) && !(H.Pin[2] & 0x200) && (H.Io[2] & 2)) Salah ("pin reset sempat tinggi sebelum ditarik rendah");
      if (p == 3 && (V & 0x200)) Salah ("pin interupsi dijadikan keluaran");
      H.Pin[p] = V;
      if (p == 2 && (V & 0x200) && !(H.Io[2] & 2)) H.LowSince = H.Ns;
    } else if (Off == 4) {
      if (p == 2 && (V & 2) && !(H.Io[2] & 2)) { H.LowFor = H.LowSince ? H.Ns - H.LowSince : 0; if (H.LowFor < 5000000) Salah ("reset kurang dari 5 ms"); H.ReadyAt = H.Ns + 200000000ULL; }
      if (p < 2) Salah ("pin I2C digerakkan manual");
      H.Io[p] = V;
    } else if (Off == 8) { if (p != 3 || (V & 1)) Salah ("interupsi pin dikirim ke CPU"); H.IntCfg = V; }
    else H.IntSts = V & 1;
    return;
  }
  if (A < YSL_QUP || A >= YSL_QUP + 0x600) { Salah ("menulis alamat di luar daftar"); return; }
  if (!(H.Vote & 0x400) || !(H.Cbcr & 1) || H.ClockMacet) { Salah ("pengendali ditulis tanpa clock: HP hang"); return; }
  switch (A - YSL_QUP) {
    case 0x00C: H.State = 0; H.ValidAt = H.Ns + 3000; H.Entries = H.Active = H.InCount = H.InRead = H.PernahRun = 0; H.Status = H.Errors = 0; H.Clock = H.ReadCount = 0; return;
    case 0x004:
      if (H.Ns < H.ValidAt) Salah ("keadaan diganti saat belum sah");
      H.ValidAt = H.Ns + 2000;
      if (V == 1) { if (H.State == 3 && H.Entries) Jalankan (); H.PernahRun = 1; }
      if (V == 3 && H.State != 1) Salah ("PAUSE hanya boleh dari RUN");
      if (V == 0) H.Active = H.Entries = 0;
      H.State = V; return;
    case 0x000: if (H.State) Salah ("CONFIG di luar RESET"); if (V && V != 0x20F) Salah ("CONFIG salah"); H.Config = V; return;
    case 0x008: if (H.State) Salah ("IO_MODE di luar RESET"); if (V != 0xC000) Salah ("bukan mode FIFO dua isian"); H.IoMode = V; return;
    case 0x208: if (H.State) Salah ("hitungan baca di luar RESET"); H.ReadCount = V; return;
    case 0x018: case 0x01C: case 0x020: return;
    case 0x404: H.Status = 0; return;
    case 0x400: if (V && H.State != 1) Salah ("clock I2C diatur di luar RUN"); H.Clock = V; return;
    case 0x110:
      if (H.State != 3 || !H.PernahRun) Salah ("FIFO diisi di luar PAUSE");
      if (H.Config != 0x20F || H.IoMode != 0xC000) Salah ("FIFO diisi sebelum pengendali diatur");
      if (H.Entries >= 32) { Salah ("FIFO keluar meluap"); return; }
      H.Entry[H.Entries++] = (YSL_U16)V; H.Entry[H.Entries++] = (YSL_U16)(V >> 16); return;
  }
  Salah ("register pengendali tidak dikenal ditulis");
}

static void Tunggu (void *C, YSL_U32 Us) { (void)C; H.Ns += (U64)Us * 1000; }
static const YSL_HW Hw = { 0, Baca, Tulis, Tunggu };

static void Mulai (void) {
  memset (&H, 0, sizeof H); H.Vote = 0x21; H.Io[2] = 2; H.Pin[2] = 0x1; H.Cbcr = 0; Rusak = 0; Alasan[0] = 0;
  H.Reg[0xA3] = 0x54; H.Reg[0x9F] = 0x22; H.Reg[0xA6] = 0x0C;
}
static void Siap (void) { Mulai (); if (YslTouchPrepare (&Hw)) Salah ("Prepare gagal"); YslTouchReset (&Hw); }
static void Jari (int i, int Id, int Flag, int X, int Y) {
  YSL_U8 *P = &H.Reg[3 + 6 * i]; P[0] = (YSL_U8)(Flag << 6 | X >> 8); P[1] = (YSL_U8)X; P[2] = (YSL_U8)(Id << 4 | Y >> 8); P[3] = (YSL_U8)Y; P[4] = 0x3F; P[5] = 0x10;
}
#ifndef TANPA_UJI   /* tiruan_win.c hanya butuh HP tiruannya */
static void Cek (const char *Nama, int Benar) {
  Skenario++;
  if (Benar && !Rusak) printf ("  lulus  %s\n", Nama); else { Gagal++; printf ("  GAGAL  %s%s%s\n", Nama, Rusak ? ": " : "", Alasan); }
}

#ifdef TIRUAN_DLL
/* HP tiruan untuk menguji periksa_sentuh.py */
__declspec(dllexport) unsigned TiruanBaca (unsigned A) { return Baca (0, A); }
__declspec(dllexport) void TiruanTulis (unsigned A, unsigned V) { Tulis (0, A, V); }
__declspec(dllexport) void TiruanTunggu (unsigned Us) { Tunggu (0, Us); }
__declspec(dllexport) void TiruanMulai (void) { Mulai (); H.Reg[2] = 2; Jari (0, 0, 2, 100, 200); Jari (1, 1, 0, 300, 1400); }
#endif

int main (void) {
  YSL_CONTACT K[YSL_MAX_CONTACTS]; YSL_U8 V, B[40], T[3] = { 0xA5, 0x01, 0 }; int r, i, ok; char N[80];

  Siap (); r = YslTouchRegister (&Hw, 0xA3, &V); Cek ("nomor chip terbaca", r == 0 && V == 0x54);
  Cek ("reset 10 ms, clock lain tidak dicabut", H.LowFor >= 9000000 && H.Vote == 0x421);
  Siap (); H.TanpaChip = 1; r = YslTouchRegister (&Hw, 0xA3, &V); H.TanpaChip = 0; i = YslTouchRegister (&Hw, 0xA3, &V);
  Cek ("tanpa chip: NO_ANSWER, lalu pulih", r == YSL_E_NO_ANSWER && i == 0 && V == 0x54);
  Mulai (); YslTouchPrepare (&Hw); Cek ("tanpa reset tetap terbaca bila sudah hidup", (H.Pin[2] = 0x2C3, YslTouchRegister (&Hw, 0xA3, &V)) == 0 && V == 0x54);
  Mulai (); H.ClockMacet = 1; Cek ("clock tidak mau hidup", YslTouchPrepare (&Hw) == YSL_E_CLOCK);
  Mulai (); H.SumberMacet = 1; Cek ("sumber clock macet", YslTouchPrepare (&Hw) == YSL_E_CLOCK);
  Siap (); H.StateMacet = 1; Cek ("pengendali tidak menjawab", YslTouchRegister (&Hw, 0xA3, &V) == YSL_E_CONTROLLER);
  Siap (); H.TanpaInti = 1; Cek ("bukan pengendali I2C", YslTouchRegister (&Hw, 0xA3, &V) == YSL_E_CONTROLLER);
  Siap (); H.BusRusak = 1; r = YslTouchRegister (&Hw, 0xA3, &V); H.BusRusak = 0; Cek ("bus error, lalu pulih", r == YSL_E_BUS && YslTouchRegister (&Hw, 0xA3, &V) == 0);
  Siap (); H.SclTertahan = 1; r = YslTouchRegister (&Hw, 0xA3, &V); H.SclTertahan = 0; Cek ("SCL tertahan: TIMEOUT, lalu pulih", r == YSL_E_TIMEOUT && YslTouchRegister (&Hw, 0xA3, &V) == 0);
  Siap (); ok = 1; for (i = 0; i < 256; i++) H.Reg[i] = (YSL_U8)(i * 7 + 1);
  for (i = 1; i <= 32; i++) { V = 0x40; memset (B, 0xEE, sizeof B); if (YslI2c (&Hw, 0x38, &V, 1, B, (YSL_U32)i) || memcmp (B, &H.Reg[0x40], (size_t)i) || B[i] != 0xEE) ok = 0; }
  Cek ("panjang baca 1 sampai 32 byte, tidak meluber", ok);
  Cek ("panjang tidak sah ditolak", YslI2c (&Hw, 0x38, &V, 1, B, 33) == YSL_E_LENGTH && YslI2c (&Hw, 0x38, &V, 0, B, 1) == YSL_E_LENGTH && YslI2c (&Hw, 0x38, B, 30, B, 1) == YSL_E_LENGTH);
  Siap (); r = YslI2c (&Hw, 0x38, T, 2, 0, 0); i = H.Reg[0xA5]; r |= YslI2c (&Hw, 0x38, T, 3, 0, 0); Cek ("tulis register, genap dan ganjil", r == 0 && i == 1 && H.Reg[0xA5] == 1 && H.Reg[0xA6] == 0);

  for (int n = 0; n <= 10; n++) {
    Siap (); H.Reg[2] = (YSL_U8)n; ok = 1;
    for (i = 0; i < n; i++) Jari (i, (i * 3) % 10, i & 1 ? 2 : 0, 10 + 70 * i, 1439 - 140 * i);
    r = YslTouchContacts (&Hw, K);
    for (i = 0; i < n; i++) if (K[i].Id != (i * 3) % 10 || K[i].X != 10 + 70 * i || K[i].Y != 1439 - 140 * i) ok = 0;
    snprintf (N, sizeof N, "%d jari", n); Cek (N, r == n && ok);
  }
  Siap (); H.Reg[2] = 3; Jari (0, 0, 2, 5, 6); Jari (1, 1, 1, 7, 8); Jari (2, 2, 0, 9, 10); r = YslTouchContacts (&Hw, K);
  Cek ("jari yang baru diangkat tidak dihitung", r == 2 && K[0].X == 5 && K[1].Id == 2 && K[1].Y == 10);
  Siap (); H.Reg[2] = 1; Jari (0, 0, 2, 800, 2000); r = YslTouchContacts (&Hw, K); Cek ("koordinat di luar layar dijepit", r == 1 && K[0].X == 719 && K[0].Y == 1439);
  Siap (); H.Reg[2] = 0xFF; r = YslTouchContacts (&Hw, K); Cek ("jumlah jari mustahil ditolak", r == YSL_E_DATA);
  Siap (); H.Reg[2] = 2; Jari (0, 4, 2, 5, 6); Jari (1, 4, 2, 7, 8); r = YslTouchContacts (&Hw, K); Cek ("nomor jari ganda ditolak", r == YSL_E_DATA);
  Siap (); H.Reg[2] = 1; Jari (0, 15, 2, 5, 6); r = YslTouchContacts (&Hw, K); Cek ("nomor jari 15 ditolak", r == YSL_E_DATA);
  Siap (); H.IntSts = 1; r = YslTouchEvent (&Hw); i = YslTouchEvent (&Hw); Cek ("tanda interupsi terbaca sekali", r == 1 && i == 0 && H.IntCfg == 0x9A);
  { U64 a; Siap (); H.Reg[2] = 1; Jari (0, 0, 2, 5, 6); a = H.Ns; YslTouchContacts (&Hw, K); a = H.Ns - a; snprintf (N, sizeof N, "satu jari selesai dalam %llu us", a / 1000); Cek (N, a < 700000); }

  printf ("HASIL UJI SENTUH: %d skenario, %s\n", Skenario, Gagal ? "ADA YANG GAGAL" : "semua lulus");
  return Gagal != 0;
}
#endif
