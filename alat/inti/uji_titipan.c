/* Uji titipan.c di PC dengan kernel tiruan yang ketat. Pakai: bash uji_titipan.sh */
#include "titipan.c"
int printf(const char *, ...); void *malloc(size_t); void free(void *); void *memcpy(void *, const void *, size_t); char *strstr(const char *, const char *);
static int salah, balok, petaan, tanpa_memori, ranges_mode; static u8 *ram; static char catat[4096]; static int nc;
#define HARUS(x) do { if (!(x)) { salah++; printf("SALAH baris %d: %s\n", __LINE__, #x); } } while (0)
void h_log(const char *f, ...) { for (; *f && nc < 4000; f++) catat[nc++] = *f; }
PPHYSICAL_MEMORY_RANGE MmGetPhysicalMemoryRanges(void) { static const u64 r[4][3][2] = {{{0x10000000, 0x74000000}, {0x90800000, 0x9A00000 - 0x200000}, {0x9B400000, 0x64C00000}}, {{0x10000000, 0xF0000000}}, {{0x9A000000 - 4096, 4096}, {0x9B400000, 4096}}, {{0x9B3FF000, 4096}}};
    if (ranges_mode == 4) return NULL; PHYSICAL_MEMORY_RANGE *p = malloc(4 * sizeof *p); for (int i = 0; i < 4; i++) { p[i].BaseAddress.QuadPart = i < 3 ? r[ranges_mode][i][0] : 0; p[i].NumberOfBytes.QuadPart = i < 3 ? r[ranges_mode][i][1] : 0; } balok++; return p; }
PVOID MmMapIoSpaceEx(PHYSICAL_ADDRESS a, SIZE_T n, ULONG s) { u64 x = (u64)a.QuadPart; HARUS(s == (PAGE_READONLY | PAGE_WRITECOMBINE) && !(x & 4095) && !(n & 4095) && n && x >= FW_RAM && x + n <= (u64)FW_RAM + FW_RAM_N); if (tanpa_memori == 1) return NULL; petaan++; return ram + (x - FW_RAM); }
void MmUnmapIoSpace(PVOID p, SIZE_T n) { HARUS((u8 *)p >= ram && n); petaan--; }
PVOID ExAllocatePool2(POOL_FLAGS f, SIZE_T n, ULONG t) { HARUS(f == POOL_FLAG_PAGED && t == 'ijuY'); if (tanpa_memori == 2) return NULL; balok++; u8 *p = malloc(n + 16); for (int i = 0; i < 16; i++) p[n + i] = 0xA5; return p; } void ExFreePoolWithTag(PVOID p, ULONG t) { (void)t; balok--; free(p); }
#undef ExFreePool
void ExFreePool(PVOID p) { balok--; free(p); }
static void isi(void) { struct fw_titipan *h = (void *)ram; memset(ram, 0, 4096); h->tanda = FW_TITIP; h->versi = 1; u32 l = 4096, u[7] = {1000003, 65536, 31723, 19652, 17108, 6684, 5188}; for (int i = 0; i < 7; i++) { h->b[i].letak = l; h->b[i].panjang = u[i]; for (u32 j = 0; j < u[i]; j++) ram[l + j] = (u8)(j * 31 + i + (j >> 8)); h->b[i].jumlah = fw_jumlah(ram + l, u[i]); l += u[i] + 4095 & ~4095u; } h->total = l; }
static ULONG n; static u8 *t; static u8 *COBA(int m, ULONG x) { nc = 0; n = 77; t = hal_titipan(m, x, &n, 'ijuY'); catat[nc] = 0; HARUS(!petaan); return t; }
int main(void) {
    ram = malloc(FW_RAM_N + 4096); ram = (u8 *)(((ULONG_PTR)ram + 4095) & ~4095ull); struct fw_titipan *h = (void *)ram; isi();
    for (int i = 0; i < 7; i++) { HARUS(COBA(i, 0x1000000) && n == h->b[i].panjang && !memcmp(t, ram + h->b[i].letak, n)); if (t) { for (int j = 0; j < 16; j++) HARUS(t[n + j] == 0xA5); ExFreePoolWithTag(t, 0); } } HARUS(!balok);
    ranges_mode = 2; HARUS(COBA(0, 0x1000000)); ExFreePoolWithTag(t, 0); ranges_mode = 1; HARUS(!COBA(0, 0x1000000)); ranges_mode = 3; HARUS(!COBA(0, 0x1000000)); ranges_mode = 4; HARUS(!COBA(0, 0x1000000)); ranges_mode = 0;      /* wilayahnya milik Windows: tidak dipetakan */
    HARUS(!COBA(0, 1000)); ram[h->b[1].letak + 500] ^= 4; HARUS(!COBA(1, 0x1000000)); isi(); h->b[2].hasil = -4; HARUS(!COBA(2, 0x10000)); HARUS(COBA(1, 0x1000000)); ExFreePoolWithTag(t, 0);
    static const u32 aneh[][2] = {{0, 100}, {4095, 100}, {4097, 100}, {4096, 0}, {FW_RAM_N, 1}, {FW_RAM_N - 4096, 4097}, {0xFFFFF000, 0x2000}, {4096, 0xFFFFFFFF}, {0x80000000, 4096}}; for (int i = 0; i < 9; i++) { isi(); h->b[0].letak = aneh[i][0]; h->b[0].panjang = aneh[i][1]; HARUS(!COBA(0, 0xFFFFFFFF)); }
    isi(); HARUS(hal_titipan_total() == h->total && !petaan); for (int i = 3; i < 7; i++) memset(&h->b[i], 0, sizeof h->b[i]); for (int i = 3; i < 7; i++) HARUS(!COBA(i, 65536) && strstr(catat, "perlu v%d")); HARUS(COBA(1, 0x1000000)); ExFreePoolWithTag(t, 0);      /* titipan UEFI v15 dan v16: suara dan Wi-Fi tetap jalan */
    isi(); h->tanda ^= 1; HARUS(!hal_titipan_total()); ranges_mode = 1; HARUS(!hal_titipan_total()); ranges_mode = 0; HARUS(!COBA(0, 0x1000000)); isi(); h->versi = 2; HARUS(!COBA(0, 0x1000000)); isi(); tanpa_memori = 1; HARUS(!COBA(0, 0x1000000)); tanpa_memori = 2; HARUS(!COBA(0, 0x1000000)); HARUS(!balok);
    printf(salah ? "%d SALAH\n" : "LULUS titipan firmware: 7 berkas utuh, UEFI lama dikenali, wilayah milik Windows tidak disentuh, 9 letak aneh dan isi berubah ditolak, tanpa kebocoran\n", salah); return salah != 0;
}
