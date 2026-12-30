/* Tabel partisi GPT: kepala (MBR pelindung + kepala + daftar) dan salinannya di ujung kartu. */
#include "umum.h"
u32 crc32_(u32 c, const void *p, size_t n) { const u8 *b = p; c = ~c; while (n--) { c ^= *b++; for (int i = 0; i < 8; i++) c = c >> 1 ^ (0xEDB88320u & -(c & 1)); } return ~c; }

void gpt_buat(u8 k[17408], u8 e[16896], u64 sektor, const u8 disk[16], const struct partisi *p, int n)
{
    memset(k, 0, 17408); memset(e, 0, 16896); u64 akhir = sektor - 1; k[446 + 2] = 2; k[446 + 4] = 0xEE; memset(k + 446 + 5, 0xFF, 3); t32(k + 446 + 8, 1); t32(k + 446 + 12, akhir > NOL ? NOL : (u32)akhir); k[510] = 0x55; k[511] = 0xAA;
    u8 *d = k + 1024, *h = k + 512; for (int i = 0; i < n; i++) { u8 *q = d + 128 * i; memcpy(q, p[i].jenis, 16); memcpy(q + 16, p[i].id, 16); t64(q + 32, p[i].awal); t64(q + 40, p[i].akhir); for (int j = 0; p[i].nama[j] && j < 35; j++) q[56 + 2 * j] = (u8)p[i].nama[j]; }
    memcpy(h, "EFI PART", 8); t32(h + 8, 0x10000); t32(h + 12, 92); t64(h + 24, 1); t64(h + 32, akhir); t64(h + 40, 34); t64(h + 48, akhir - 33); memcpy(h + 56, disk, 16); t64(h + 72, 2); t32(h + 80, 128); t32(h + 84, 128); t32(h + 88, crc32_(0, d, 16384)); t32(h + 16, crc32_(0, h, 92));
    memcpy(e, d, 16384); u8 *c = e + 16384; memcpy(c, h, 92); t64(c + 24, akhir); t64(c + 32, 1); t64(c + 72, akhir - 32); t32(c + 16, 0); t32(c + 16, crc32_(0, c, 92));
}
