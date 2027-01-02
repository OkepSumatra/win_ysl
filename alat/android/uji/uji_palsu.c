/* Uji kartu_coba() dan pencocokan isi di perangkat.c terhadap kartu tiruan di memori. Dibangun untuk PC (uji_palsu.py), tanpa HP dan tanpa kartu.
   Jenis: bagus; "menelan" (tulisan di luar isi asli hilang, terbaca nol atau sampah); "berputar" (alamatnya kembali ke depan); satu halaman rusak. Semuanya dengan cache kartu beberapa MB yang menutupi kebohongannya sebentar. */
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <malloc.h>
typedef long long geser;
/* ---- pengganti Linux ---- */
#define O_RDONLY 0
#define O_RDWR 2
#define O_EXCL 0x80
#define O_CLOEXEC 0
#define O_DIRECT 0x4000
#define BLKDISCARD 1
#define BLKGETSIZE64 2
#define BLKROGET 3
#define BLKFLSBUF 4
#define BLKSSZGET 5
#define BLKBSZSET 6
#define POSIX_FADV_DONTNEED 4
#define SYNC_FILE_RANGE_WRITE 2
#define SYNC_FILE_RANGE_WAIT_BEFORE 1
#define SYNC_FILE_RANGE_WAIT_AFTER 4
#ifndef ENOTBLK
#define ENOTBLK 15
#endif
#ifndef S_ISBLK
#define S_ISBLK(m) (((m) & 0xF000) == 0x6000)
#endif
#undef S_IFBLK
#define S_IFBLK 0x6000
#define makedev(a, b) 0
enum { BAGUS, NOL_, SAMPAH, PUTAR, SATU }; static struct { int jenis; uint64_t ukuran, asli, rusak; } T; static uint64_t maks_cache;
#define HAL 4096u
struct lembar { uint64_t q; uint8_t *isi; }; static struct lembar *peta; static size_t kap = 1u << 18, isi_n; static uint64_t antre[4096]; static size_t na;      /* antre: halaman yang masih di cache kartu */
static struct lembar *cari(uint64_t q, bool buat) { if (!peta) peta = calloc(kap, sizeof *peta); size_t i = (size_t)(q * 0x9E3779B97F4A7C15ull >> 46); while (peta[i].isi && peta[i].q != q) i = (i + 1) % kap; if (!peta[i].isi) { if (!buat) return NULL; if (++isi_n > kap / 2) { puts("peta penuh"); exit(9); } peta[i].q = q; peta[i].isi = calloc(1, HAL); } return &peta[i]; }
static void bersih(void) { for (size_t i = 0; peta && i < kap; i++) { free(peta[i].isi); peta[i].isi = NULL; } isi_n = na = 0; }
#define CACHE (1ull << 62)      /* halaman di cache disimpan dengan alamat yang diminta */
static void ke_flash(uint64_t q) { struct lembar *c = cari(q | CACHE, false); if (!c) return; uint64_t f = q; if (T.jenis == NOL_ || T.jenis == SAMPAH) { if (q * HAL >= T.asli) return; } else if (T.jenis == PUTAR) f = q % (T.asli / HAL); memcpy(cari(f, true)->isi, c->isi, HAL); }
static bool di_cache(uint64_t q) { for (size_t i = 0; i < na; i++) if (antre[i] == q) return true; return false; }
static void tulis1(uint64_t q, const uint8_t *b) { if (!di_cache(q)) { while (na && (na == 4096 || na * HAL >= maks_cache)) { ke_flash(antre[0]); memmove(antre, antre + 1, --na * sizeof *antre); } antre[na++] = q; } memcpy(cari(q | CACHE, true)->isi, b, HAL); if (!maks_cache) { ke_flash(q); na = 0; } }
static void baca1(uint64_t q, uint8_t *b) { if (di_cache(q)) { memcpy(b, cari(q | CACHE, true)->isi, HAL); return; } uint64_t f = q; if ((T.jenis == NOL_ || T.jenis == SAMPAH) && q * HAL >= T.asli) { memset(b, 0, HAL); if (T.jenis == SAMPAH) for (unsigned i = 0; i < HAL; i++) b[i] = (uint8_t)(rand() >> 3); return; } if (T.jenis == PUTAR) f = q % (T.asli / HAL); struct lembar *x = cari(f, false); if (x) memcpy(b, x->isi, HAL); else memset(b, 0, HAL); if (T.jenis == SATU && q == T.rusak / HAL) b[1234] ^= 0x40; }
static geser x_pwrite(int f, const void *p, size_t n, geser o) { (void)f; if (o % HAL || n % HAL) { puts("tulisan tidak rata"); exit(8); } for (size_t i = 0; i < n; i += HAL) tulis1((uint64_t)(o + (geser)i) / HAL, (const uint8_t *)p + i); return (geser)n; }
static bool tolak_direct;
static geser x_pread(int f, void *p, size_t n, geser o) { if (tolak_direct && f == 4) { errno = EINVAL; return -1; } uint8_t t[HAL]; size_t s = 0; while (s < n && (uint64_t)o + s < T.ukuran) { uint64_t q = ((uint64_t)o + s) / HAL; size_t a = (size_t)((uint64_t)o + s) % HAL, m = HAL - a; if (m > n - s) m = n - s; baca1(q, t); memcpy((uint8_t *)p + s, t + a, m); s += m; } return (geser)s; }
static int x_open(const char *j, int f, ...) { return strcmp(j, "kartu") ? -1 : f & O_DIRECT ? 4 : 3; }
static int x_close(int f) { (void)f; return 0; } static int x_fsync(int f) { (void)f; return 0; } static int x_ioctl(int f, unsigned long k, void *p) { (void)f; if (k == BLKGETSIZE64) *(uint64_t *)p = T.ukuran; if (k == BLKROGET) *(int *)p = 0; return 0; }
struct x_stat { unsigned st_mode; geser st_size, st_rdev; }; static int x_stat(const char *j, struct x_stat *s) { (void)j; s->st_mode = S_IFBLK; s->st_size = 0; return 0; }
static int x_memalign(void **p, size_t a, size_t n) { (void)a; *p = malloc(n); return *p ? 0 : ENOMEM; } static geser x_read(int f, void *p, size_t n) { (void)f; (void)p; (void)n; return -1; } static FILE *x_fopen(const char *j, const char *m) { (void)j; (void)m; return NULL; }
#define open x_open
#define close x_close
#define read x_read
#define pread x_pread
#define pwrite x_pwrite
#define fsync x_fsync
#define ioctl x_ioctl
#define stat x_stat
#define fopen x_fopen
#define posix_memalign x_memalign
#define posix_fadvise(a, b, c, d) 0
#define sync_file_range(a, b, c, d) 0
#define usleep(x) 0
#define off_t geser
#define ssize_t geser
#define UJI_PC
#include "../mesin/perangkat.c"
volatile bool batal;
static int salah; static void harus(bool b, const char *s) { if (!b) { printf("   GAGAL: %s\n", s); salah++; } } static void maju(u64 a, u64 b) { if (a > b) harus(false, "kemajuan lewat 100%"); }
static void coba(const char *nama, int jenis, u64 ukuran, u64 asli, u64 cache)
{
    bersih(); T.jenis = jenis; T.ukuran = ukuran; T.asli = asli; maks_cache = cache; if (kartu_buka("kartu", true)) { harus(false, "buka"); return; } u64 nyata = 0; s64 r = kartu_coba(maju, &nyata);
    printf("%-34s mengaku %6.1f GB, asli %6.1f GB, cache %3.0f MB -> %lld contoh hilang, terbukti %.1f GB\n", nama, ukuran / 1e9, (jenis == BAGUS ? ukuran : asli) / 1e9, cache / 1e6, (long long)r, nyata / 1e9); harus(jenis == BAGUS ? r == 0 : r > 0, jenis == BAGUS ? "kartu bagus dituduh palsu" : "kartu palsu lolos"); if (jenis != BAGUS && nyata > asli + asli / 8) harus(false, "isi aslinya dilebihkan"); if (jenis == PUTAR && nyata != asli) harus(false, "isi asli kartu yang berputar meleset"); kartu_tutup();
}
int main(void)
{
    u64 G = 1000000000ull, M = 1ull << 20; setvbuf(stdout, NULL, _IONBF, 0);
    coba("bagus 32 GB", BAGUS, 31914983424ull, 0, 0); coba("bagus 64 GB", BAGUS, 63864569856ull, 0, 4 * M); coba("bagus 128 GB", BAGUS, 128 * G / 512 * 512 & ~4095ull, 0, 8 * M);
    tolak_direct = true; coba("bagus, kernel menolak O_DIRECT", BAGUS, 31914983424ull, 0, 4 * M); coba("palsu, kernel menolak O_DIRECT", NOL_, 32 * G & ~4095ull, 7440 * M, 8 * M); tolak_direct = false;
    for (int j = NOL_; j <= SAMPAH; j++) for (u64 a = 4; a <= 16; a *= 2) coba(j == NOL_ ? "menelan, terbaca nol" : "menelan, terbaca sampah", j, 32 * G & ~4095ull, a * G * 93 / 100 & ~4095ull, 8 * M);
    for (u64 a = 1; a <= 16; a *= 2) { coba("berputar tiap pangkat dua", PUTAR, 32 * G & ~4095ull, a << 30, 8 * M); } coba("berputar 512 GB palsu", PUTAR, 512 * G & ~4095ull, 32ull << 30, 8 * M);
    /* putaran yang jaraknya tidak lazim lolos uji awal, tapi pencocokan isi harus menangkapnya begitu bagian depan dibaca lagi */
    bersih(); T.jenis = PUTAR; T.ukuran = 32 * G & ~4095ull; T.asli = 7400 * G / 1000 & ~4095ull; maks_cache = 0; kartu_buka("kartu", true); { u8 *x = malloc(65536), *y = malloc(65536); memset(x, 0x5A, 65536); memset(y, 0xC3, 65536); harus(!kartu_tulis(300 * M, x, 65536) && !kartu_baca(300 * M, y, 65536) && !memcmp(x, y, 65536), "tulis-baca depan"); memset(y, 0xC3, 65536); harus(!kartu_tulis(300 * M + T.asli, y, 65536), "tulis belakang"); harus(kartu_baca(300 * M, y, 65536) == -1 && K.rusak && K.rusak_di == 300 * M, "putaran tidak lazim tidak ketahuan saat dibaca"); free(x); free(y); } kartu_tutup(); puts("berputar tiap 7,4 GB                tertangkap saat isinya dibaca lagi");
    /* pencocokan isi: satu halaman rusak harus ketahuan saat dibaca, dengan letak yang benar; yang lain tetap terbaca */
    bersih(); T.jenis = SATU; T.ukuran = 32 * G & ~4095ull; T.rusak = 700 * M + 5 * 4096; maks_cache = 0; kartu_buka("kartu", true); u8 *b = malloc(M), *c = malloc(M); for (u32 i = 0; i < M; i++) b[i] = (u8)(i * 31 >> 3); harus(!kartu_tulis(700 * M, b, M) && !kartu_tulis(900 * M, b, M) && !kartu_siram(), "tulis"); harus(!kartu_baca(900 * M, c, M) && !memcmp(b, c, M) && !K.rusak, "halaman baik dituduh rusak");
    harus(!kartu_baca(700 * M + 100, c, 20000) && !memcmp(b + 100, c, 20000) && !K.rusak, "bacaan tidak rata"); errno = 0; harus(kartu_baca(700 * M, c, M) == -1 && errno == EIO && K.rusak && K.rusak_di == T.rusak, "halaman rusak tidak ketahuan"); K.rusak = false; harus(kartu_baca(T.rusak + 1230, c, 10) == -1 && K.rusak, "halaman rusak tidak ketahuan di bacaan kecil"); K.rusak = false; harus(kartu_tulis(T.rusak + 8, b, 16) == -1 && K.rusak, "tulisan sebagian di atas halaman rusak"); harus(!halaman(T.rusak), "halaman gagal tertinggal di memori"); kartu_tutup();
    printf(salah ? "%d GAGAL\n" : "SEMUA LULUS\n", salah); return salah != 0;
}
