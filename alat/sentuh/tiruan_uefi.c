/* HP tiruan dari uji_sentuh.c sebagai satuan terpisah, untuk uji_touch_uefi.c (header EDK2 bentrok dengan stdio) */
#define TANPA_UJI
#include "uji_sentuh.c"
unsigned SimBaca (unsigned A) { return Baca (0, A); }
void SimTulis (unsigned A, unsigned V) { Tulis (0, A, V); }
void SimTunggu (unsigned Us) { Tunggu (0, Us); }
void SimMulai (void) { Mulai (); }
unsigned long long SimUs (void) { return H.Ns / 1000; }
void SimJumlah (int N) { H.Reg[2] = (YSL_U8)N; H.IntSts = 1; }
void SimJari (int i, int Id, int X, int Y) { Jari (i, Id, 2, X, Y); }
void SimCacat (int TanpaChip, int ClockMacet) { H.TanpaChip = TanpaChip; H.ClockMacet = ClockMacet; }
const char *SimSalah (void) { return Rusak ? Alasan : 0; }
int SimSiapUntukWindows (void) { return (H.Vote & 0x400) && (H.Cbcr & 1) && !H.ClockMacet && H.Pin[0] == 8 && H.Pin[1] == 8 && H.IntCfg == 0x9A && (H.Io[2] & 2); }
int SimCabang (void) { return (int)(H.Cbcr & 1); }
