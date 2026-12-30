/* Uji padat.c di PC: berkas acak berbagai ukuran dan isi, beberapa sekaligus; setiap hasil diurai lagi menurut format WOF dan dibandingkan dengan aslinya. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wimlib.h>
#include "padat.h"
#include "umum.h"
struct asal { u8 *b; u64 n; int serah; u64 dapat; u8 *besar; u64 nbesar; bool padat; }; static struct asal *F; static int nf, urut, npadat, nbiasa, nalir; static struct wimlib_decompressor *D;
static u64 benih = 88172645463325252ull; static u64 acak(void) { benih ^= benih << 13; benih ^= benih >> 7; return benih ^= benih << 17; }
static void mati(const char *s, int i) { printf("GAGAL %s di berkas %d (%llu byte)\n", s, i, (unsigned long long)(i >= 0 ? F[i].n : 0)); exit(1); }
static void cek(int i, const u8 *s, u64 m)
{
    u64 n = F[i].n, np = (n + 8191) / 8192, t = 4 * (np - 1); static u8 o[8192]; if (m < t) mati("terlalu pendek", i);
    for (u64 k = 0; k < np; k++) { u64 a = k ? b32(s + 4 * (k - 1)) : 0, z = k + 1 < np ? b32(s + 4 * k) : m - t, u = k + 1 < np ? 8192 : n - k * 8192; if (z < a || z > m - t || z - a > u) mati("tabel", i); if (z - a == u) memcpy(o, s + t + a, u); else if (wimlib_decompress(s + t + a, z - a, o, u, D)) mati("urai", i); if (memcmp(o, F[i].b + k * 8192, u)) mati("isi", i); }
}
static int jadi(void *d, const u64 *id, unsigned n, u64 ukuran, bool padat, const void *isi, size_t m)
{
    int i = (int)id[0]; if (i != urut++) mati("urutan", i); if (ukuran != F[i].n || n != 1u + i % 3 || (n > 1 && id[1] != 1000000u + i)) mati("id", i); if (padat) { if ((m + 4095) / 4096 >= (ukuran + 4095) / 4096) mati("tidak menghemat", i); cek(i, isi, m); npadat++; } else { if (m != ukuran || memcmp(isi, F[i].b, m)) mati("asli", i); nbiasa++; } F[i].serah = 1; return 0;
}
static int alir(void *d, const u64 *id, unsigned n, u64 ukuran, bool padat, u64 letak, const void *isi, size_t m)
{
    int i = (int)id[0]; struct asal *f = F + i; if (f->serah) mati("sudah selesai", i); if (!f->besar) { if (i != urut++) mati("urutan", i); f->besar = calloc(1, ukuran + 4 * (ukuran / 8192 + 2)); f->padat = padat; } if (m) { memcpy(f->besar + letak, isi, m); if (letak + m > f->nbesar) f->nbesar = letak + m; return 0; }
    if (f->padat) cek(i, f->besar, f->nbesar); else if (f->nbesar != ukuran || memcmp(f->besar, f->b, ukuran)) mati("asli besar", i); f->serah = 1; nalir++; free(f->besar); return 0;
}
int main(int c, char **v)
{
    if (c > 1) benih += strtoull(v[1], NULL, 10) * 7919; static const u64 khusus[] = {1, 4095, 4097, 8191, 8192, 8193, 16384, 262143, 262144, 262145, 524288, 16777215, 16777216, 16777217, 33554432, 33554433, 40000000}; nf = 700; F = calloc(nf, sizeof *F); wimlib_create_decompressor(WIMLIB_COMPRESSION_TYPE_XPRESS, 8192, &D); struct padat_hasil h = {NULL, jadi, alir}; if (padat_siap(&h)) mati("siap", -1); u64 total = 0;
    for (int i = 0; i < nf; i++)
    {
        struct asal *f = F + i; f->n = i % 40 == 7 ? khusus[acak() % 17] : 4097 + acak() % (acak() % 4 ? 90000 : 3000000); if (!(f->b = malloc(f->n + 1))) mati("malloc", i); int jenis = (int)(acak() % 4); for (u64 q = 0; q < f->n; q++) f->b[q] = jenis == 0 ? (u8)acak() : jenis == 1 ? 0 : jenis == 2 ? (u8)("Windows pada kartu SD "[(q * q / 700 + q) % 22]) : (q >> 15 & 1 ? (u8)acak() : (u8)(q >> 9)); total += f->n;
        u64 id[3] = {(u64)i, 1000000u + i, 2000000u + i}; if (padat_mulai(f->n, id, 1u + i % 3)) mati("mulai", i); u64 o = 0; while (o < f->n) { u64 m = acak() % (acak() % 2 ? 70000 : 9000000) + 1; if (m > f->n - o) m = f->n - o; if (padat_isi(f->b + o, m)) mati("isi()", i); o += m; } if (padat_tutup()) mati("tutup", i); if (acak() % 50 == 0 && padat_habis()) mati("habis", i);
        for (int j = i > 400 ? i - 400 : 0; j < i; j++) if (F[j].serah && F[j].b) { free(F[j].b); F[j].b = NULL; }
    }
    if (padat_habis()) mati("habis", -1); for (int i = 0; i < nf; i++) if (!F[i].serah) mati("tidak diserahkan", i); padat_selesai(); printf("LULUS: %d berkas, %llu MB: %d padat, %d apa adanya, %d besar\n", nf, (unsigned long long)(total >> 20), npadat, nbiasa, nalir); return 0;
}
