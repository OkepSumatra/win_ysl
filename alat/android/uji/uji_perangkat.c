/* Uji perangkat.c: ribuan baca-tulis acak (berurutan besar, kecil tercecer, tidak rata) ke sebuah berkas, dibandingkan dengan salinan di memori; lalu disiram, dibaca ulang, dan dirusak. */
#include <fcntl.h>
#include <unistd.h>
#include "perangkat.h"
volatile bool batal; static u64 benih = 88172645463325252ull; static u64 acak(void) { benih ^= benih << 13; benih ^= benih >> 7; return benih ^= benih << 17; }
#define N ((96u << 20) + 1536)
static u8 *m, *t; static void mati(const char *s, u64 a) { printf("GAGAL %s (%llu)\n", s, (unsigned long long)a); exit(1); } static void maju(u64 a, u64 b) { if (a > b) mati("maju", a); }
int main(int c, char **v)
{
    benih += c > 2 ? strtoull(v[2], 0, 10) * 104729 : 0; const char *j = v[1]; int f = open(j, O_RDWR | O_CREAT | O_TRUNC, 0644); m = malloc(N); t = malloc(16 << 20); for (u32 i = 0; i < N; i++) m[i] = (u8)(i * 7 >> 9); if (write(f, m, N) != N) mati("siap", 0); fsync(f); if (kartu_buka(j, true)) mati("buka", 0); u64 arah = 4096 * (acak() % 1000), kecil = 0, besar = 0;
    for (int k = 0; k < 60000; k++)
    {
        u64 r = acak() % 100, o, n; if (k % 15000 == 0) kartu_tahan(k / 15000 % 2);
        if (r < 25) { n = acak() % 60 ? 4096 * (1 + acak() % 40) : 4096 * (1 + acak() % 2000); arah += acak() % 8 ? 0 : 4096 * (acak() % 9); if (arah + n > N) arah = 0; o = arah; arah += n; besar++; } else if (r < 70) { o = 1024 * (acak() % (N / 1024 / (acak() % 3 ? 20 : 1))); n = 1024 * (1 + acak() % 4); kecil++; } else { o = acak() % N; n = 1 + acak() % (acak() % 5 ? 9000 : 300000); } if (o + n > N) n = N - o;
        if (r < 82) { for (u64 i = 0; i < n; i += 8) { u64 x = acak(); memcpy(t + i, &x, 8); } if (kartu_tulis(o, t, n)) mati("tulis", o); memcpy(m + o, t, n); } else { if (kartu_baca(o, t, n)) mati("baca", o); if (memcmp(t, m + o, n)) mati("isi terbaca berbeda", o); } if (acak() % 9000 == 0 && kartu_siram()) mati("siram", 0);
    }
    if (kartu_siram()) mati("siram", 0); u8 *b = malloc(N); if (pread(f, b, N, 0) != N || memcmp(b, m, N)) mati("isi berkas", 0); u64 di = 0; s64 r = kartu_periksa(maju, &di); if (r) mati("periksa", (u64)r); u64 o = 4096 * (acak() % (N / 4096)); u8 x = (u8)~m[o + 77]; if (pwrite(f, &x, 1, (off_t)(o + 77)) != 1) mati("rusak", o); fsync(f); r = kartu_periksa(maju, &di); if (r != 1 || di != o) mati("kerusakan tidak ketahuan", o); if (pwrite(f, m + o + 77, 1, (off_t)(o + 77)) != 1) mati("pulih", o);
    batal = true; if (!kartu_tulis(0, m, 4096)) mati("batal diabaikan", 0); batal = false; if (!kartu_tulis(N - 100, m, 101)) mati("lewat ujung", 0); kartu_tutup(); close(f); unlink(j); printf("LULUS: %llu tulisan berurutan, %llu kecil, isi sama, satu byte rusak ketahuan\n", (unsigned long long)besar, (unsigned long long)kecil); return 0;
}
