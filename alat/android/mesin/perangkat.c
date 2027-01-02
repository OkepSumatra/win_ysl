/* Pengganti unix_io.c milik libntfs-3g, sekaligus satu-satunya jalan ke kartu. */
#include "perangkat.h"
#ifndef UJI_PC                             /* uji/uji_palsu.c memakai bagian kartunya saja, dengan kartu tiruan */
#include <fcntl.h>
#include <linux/fs.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>
#include <ntfs-3g/types.h>
#include <ntfs-3g/device.h>
#include <ntfs-3g/device_io.h>
#endif
#define BAGIAN (4u << 20)
#define ISI (BAGIAN / 4096)
struct kartu K = {.fd = -1}; static u32 **sidik; static u64 wil_awal, wil_n, wil_letak;

/* Kartu SD sangat lambat untuk tulisan kecil yang tercecer. Isi berkas mengalir berurutan dan ditulis langsung; halaman 4 KiB yang ditulis ulang atau hanya sebagian (MFT, indeks, peta) ditahan di memori, dibaca dari sana,
   lalu ditulis sekali secara terurut saat disiram atau kalau jatah memorinya habis. */
#define PETAK 256u                         /* halaman per pesanan memori */
static u8 ***tahan; static u8 **petak; static size_t npetak, kpetak, isi_petak, batas_tahan; static u64 alir_a, alir_z, tunggu_a; static bool semua;
static u8 *halaman(u64 q) { u8 **b = tahan[q / BAGIAN]; return b ? b[q % BAGIAN / 4096] : NULL; }
static u8 *halaman_baru(u64 q)
{
    u8 ***b = tahan + q / BAGIAN; if (!*b && !(*b = calloc(ISI, sizeof **b))) return NULL; if (isi_petak == npetak * PETAK) { if (npetak == kpetak) { u8 **t = realloc(petak, (kpetak + 64) * sizeof *t); if (!t) return NULL; petak = t; kpetak += 64; } if (!(petak[npetak] = malloc(PETAK * 4096))) return NULL; npetak++; }
    u8 *h = petak[isi_petak / PETAK] + isi_petak % PETAK * 4096; isi_petak++; return (*b)[q % BAGIAN / 4096] = h;
}
static void lepas_halaman(u64 q) { tahan[q / BAGIAN][q % BAGIAN / 4096] = NULL; }      /* yang baru dipesan tapi gagal diisi: jangan sampai dianggap isi kartu */
static void buang_tahan(void) { for (u64 i = 0; tahan && i <= K.ukuran / BAGIAN; i++) { free(tahan[i]); tahan[i] = NULL; } for (size_t i = 0; i < npetak; i++) free(petak[i]); npetak = isi_petak = 0; }
void kartu_tahan(bool x) { semua = x; }

static u32 hitung(const u8 *b) { u64 j = 1469598103934665603ull; for (int i = 0; i < 4096; i += 8) j = (j << 5 | j >> 59) * 1099511628211ull ^ b64(b + i); u32 v = (u32)(j ^ j >> 32); return v ? v : 1; }
static int catat(u64 q, const u8 *isi) { u32 **b = sidik + q / BAGIAN; if (!*b && !(*b = calloc(ISI, 4))) { errno = ENOMEM; return -1; } (*b)[q % BAGIAN / 4096] = hitung(isi); return 0; }      /* satu halaman utuh */
static int baca_langsung(u64 o, void *p, size_t n) { u8 *b = p; while (n) { ssize_t r = pread(K.fd, b, n, (off_t)o); if (r < 0 && errno == EINTR) continue; if (r <= 0) { if (!r) errno = EIO; return -1; } b += r; o += (u64)r; n -= (size_t)r; } return 0; }
static int tulis_langsung(u64 o, const u8 *b, size_t n) { while (n) { ssize_t r = pwrite(K.fd, b, n, (off_t)o); if (r < 0 && errno == EINTR) continue; if (r <= 0) { if (!r) errno = EIO; return -1; } b += r; o += (u64)r; n -= (size_t)r; } return 0; }

/* Halaman yang pernah ditulis harus terbaca sama. Kartu palsu atau rusak mengembalikan isi lain, dan tanpa pemeriksaan ini yang muncul hanya galat NTFS yang menyesatkan. Salah sesaat diulang langsung dari kartunya. */
static int cocokkan(u64 q, u8 *h)
{
    u32 *b = sidik ? sidik[q / BAGIAN] : NULL, v = b ? b[q % BAGIAN / 4096] : 0; if (!v || q + 4096 > K.ukuran || hitung(h) == v) return 0;
    for (int i = 0; i < 3; i++) { fsync(K.fd); posix_fadvise(K.fd, (off_t)q, 4096, POSIX_FADV_DONTNEED); usleep(100000); if (baca_langsung(q, h, 4096)) return -1; if (hitung(h) == v) { fprintf(stderr, "kartu: halaman %llu baru benar di percobaan %d\n", (unsigned long long)q, i + 2); return 0; } }
    if (!K.rusak) { K.rusak = true; K.rusak_di = q; } fprintf(stderr, "KARTU RUSAK: isi di byte %llu berbeda dari yang ditulis\n", (unsigned long long)q); errno = EIO; return -1;
}
static int baca_kartu(u64 o, u8 *b, size_t n)      /* o dan n bebas; halaman yang hanya terbaca sebagian diambil utuh dulu */
{
    while (n)
    {
        u64 q = o & ~4095ull; size_t a = (size_t)(o - q), m;
        if (a || n < 4096) { u8 h[4096]; size_t u = K.ukuran - q < 4096 ? (size_t)(K.ukuran - q) : 4096; m = 4096 - a; if (m > n) m = n; memset(h, 0, sizeof h); if (baca_langsung(q, h, u) || cocokkan(q, h)) return -1; memcpy(b, h + a, m); }
        else { m = n & ~(size_t)4095; if (baca_langsung(o, b, m)) return -1; for (size_t i = 0; i < m; i += 4096) if (cocokkan(o + i, b + i)) return -1; }
        b += m; o += m; n -= m;
    }
    return 0;
}

int kartu_buka(const char *jalur, bool tulis)
{
    struct stat s; if (stat(jalur, &s)) return -errno; K.maya = S_ISREG(s.st_mode); if (!K.maya && !S_ISBLK(s.st_mode)) return -ENOTBLK;
    K.fd = open(jalur, (tulis ? O_RDWR | (K.maya ? 0 : O_EXCL) : O_RDONLY) | O_CLOEXEC); if (K.fd < 0) return -errno; int ro = 0;
    if (K.maya) K.ukuran = (u64)s.st_size; else if (ioctl(K.fd, BLKGETSIZE64, &K.ukuran) || ioctl(K.fd, BLKROGET, &ro)) { int e = errno; close(K.fd); K.fd = -1; return -e; }
    if (tulis && ro) { close(K.fd); K.fd = -1; return -EROFS; } snprintf(K.jalur, sizeof K.jalur, "%s", jalur); K.ditulis = 0; K.rusak = false; K.rusak_di = 0; sidik = calloc((size_t)(K.ukuran / BAGIAN + 1), sizeof *sidik); tahan = calloc((size_t)(K.ukuran / BAGIAN + 1), sizeof *tahan); alir_a = alir_z = tunggu_a = 0; semua = false; if (!sidik || !tahan) return -ENOMEM;
    u64 ada = 0; char t[128]; FILE *f = fopen("/proc/meminfo", "re"); while (f && fgets(t, sizeof t, f)) if (sscanf(t, "MemAvailable: %llu", (unsigned long long *)&ada) == 1) break; if (f) fclose(f); batas_tahan = (size_t)(ada / 2 * 1024); if (batas_tahan < 96u << 20) batas_tahan = 96u << 20; if (batas_tahan > 640u << 20) batas_tahan = 640u << 20; return 0;
}
void kartu_tutup(void) { if (K.fd >= 0) close(K.fd); K.fd = -1; if (sidik) { for (u64 i = 0; i <= K.ukuran / BAGIAN; i++) free(sidik[i]); free(sidik); sidik = NULL; } buang_tahan(); free(tahan); tahan = NULL; free(petak); petak = NULL; kpetak = 0; }

int kartu_baca(u64 o, void *p, size_t n)
{
    u8 *b = p; if (o + n > K.ukuran) { errno = EIO; return -1; }
    while (n)
    {
        u8 *h = halaman(o & ~4095ull); size_t m = 4096 - (size_t)(o & 4095); if (h) { if (m > n) m = n; memcpy(b, h + (o & 4095), m); } else { while (m < n && !halaman(o + m)) m += 4096; if (m > n) m = n; if (baca_kartu(o, b, m)) return -1; } b += m; o += m; n -= m;
    }
    return 0;
}

/* Isi berkas segera dikirim ke kartu sepotong-sepotong, supaya tidak menumpuk di memori HP dan kemajuannya nyata. */
static void alirkan(u64 o, size_t n) { if (o != alir_z) { if (alir_z > alir_a) sync_file_range(K.fd, (off_t)alir_a, (off_t)(alir_z - alir_a), SYNC_FILE_RANGE_WRITE); alir_a = o; } alir_z = o + n; if (alir_z - alir_a < 8u << 20) return; sync_file_range(K.fd, (off_t)alir_a, (off_t)(alir_z - alir_a), SYNC_FILE_RANGE_WRITE); alir_a = alir_z; if (tunggu_a > alir_z || alir_z - tunggu_a > 256u << 20) tunggu_a = alir_z - (8u << 20); if (alir_z - tunggu_a > 64u << 20) { u64 z = alir_z - (32u << 20); sync_file_range(K.fd, (off_t)tunggu_a, (off_t)(z - tunggu_a), SYNC_FILE_RANGE_WAIT_BEFORE | SYNC_FILE_RANGE_WRITE | SYNC_FILE_RANGE_WAIT_AFTER); posix_fadvise(K.fd, (off_t)tunggu_a, (off_t)(z - tunggu_a), POSIX_FADV_DONTNEED); tunggu_a = z; } }
static int siram_tahan(void)      /* terurut, digabung sampai 1 MiB sekali tulis */
{
    if (!isi_petak) return 0; u8 *g = malloc(1u << 20); if (!g) return -1; u64 a = 0, z = 0; int r = 0; fprintf(stderr, "menulis %zu MB catatan yang ditahan\n", isi_petak * 4096 >> 20);
    for (u64 i = 0; i <= K.ukuran / BAGIAN && !r; i++) if (tahan[i]) for (u32 j = 0; j < ISI && !r; j++) { u8 *h = tahan[i][j]; if (!h) continue; u64 q = i * BAGIAN + (u64)j * 4096; if (z > a && (q != z || z - a == 1u << 20)) { r = tulis_langsung(a, g, (size_t)(z - a)); a = z = q; } if (z == a) a = z = q; memcpy(g + (z - a), h, 4096); z += 4096; if (catat(q, h)) r = -1; }
    if (!r && z > a) { size_t n = (size_t)(z - a); if (a + n > K.ukuran) n = (size_t)(K.ukuran - a); r = tulis_langsung(a, g, n); } free(g); buang_tahan(); return r;
}
static bool pertama(u64 q) { u32 *b = sidik[q / BAGIAN]; return !b || !b[q % BAGIAN / 4096]; }      /* halaman ini belum pernah ditulis */
int kartu_tulis(u64 o, const void *p, size_t n)
{
    if (o + n > K.ukuran) { errno = ENOSPC; return -1; } if (batal) { errno = ECANCELED; return -1; } const u8 *b = p; K.ditulis += n;
    while (n)
    {
        u64 q = o & ~4095ull; size_t m = 4096 - (size_t)(o & 4095); if (m > n) m = n; u8 *h = halaman(q);
        if (!h && m == 4096 && !semua && (n >= 65536 || pertama(q))) { bool besar = n >= 65536; while (m + 4096 <= n && !halaman(q + m) && (besar || pertama(q + m))) m += 4096; if (tulis_langsung(o, b, m)) return -1; for (size_t i = 0; i < m; i += 4096) if (catat(q + i, b + i)) return -1; alirkan(o, m); }
        else
        {
            if (!h) { if (isi_petak * 4096 >= batas_tahan && siram_tahan()) return -1; if (!(h = halaman_baru(q))) { errno = ENOMEM; return -1; } if (m < 4096) { size_t u = K.ukuran - q < 4096 ? (size_t)(K.ukuran - q) : 4096; memset(h, 0, 4096); if (baca_langsung(q, h, u) || cocokkan(q, h)) { int e = errno; lepas_halaman(q); errno = e; return -1; } } }
            memcpy(h + (o & 4095), b, m);
        }
        b += m; o += m; n -= m;
    }
    return 0;
}
int kartu_siram(void) { return siram_tahan() || fsync(K.fd) ? -1 : 0; }
void kartu_wilayah(u64 awal, u64 n) { wil_awal = awal; wil_n = n; wil_letak = 0; }

s64 kartu_periksa(void (*maju)(u64, u64), u64 *beda)
{
    int f = open(K.jalur, O_RDONLY | O_CLOEXEC | O_DIRECT); if (f < 0) { f = open(K.jalur, O_RDONLY | O_CLOEXEC); if (f < 0) return -1; } if (!K.maya) ioctl(K.fd, BLKFLSBUF, 0); posix_fadvise(K.fd, 0, 0, POSIX_FADV_DONTNEED);
    u8 *b; if (posix_memalign((void **)&b, 4096, BAGIAN)) { close(f); return -1; } u64 total = 0, sudah = 0; s64 salah = 0; u64 m = K.ukuran / BAGIAN + 1;
    for (u64 i = 0; i < m; i++) if (sidik[i]) for (u32 j = 0; j < ISI; j++) total += sidik[i][j] ? 4096 : 0;
    for (u64 i = 0; i < m && !batal; i++)
    {
        if (!sidik[i]) continue; u32 a = 0, z = ISI; while (a < ISI && !sidik[i][a]) a++; while (z > a && !sidik[i][z - 1]) z--; if (a == z) continue;
        for (int coba = 0; ; coba++)      /* salah baca sesaat diulang; yang tetap berbeda berarti kartunya */
        {
            u64 o = i * BAGIAN + (u64)a * 4096; size_t n = (size_t)(z - a) * 4096; if (o + n > K.ukuran) n = (size_t)(K.ukuran - o); memset(b, 0, (size_t)(z - a) * 4096); size_t s = 0;
            while (s < n) { ssize_t r = pread(f, b + s, n - s, (off_t)(o + s)); if (r < 0 && errno == EINTR) continue; if (r <= 0) break; s += (size_t)r; } u32 k = 0; u64 di = 0;
            for (u32 j = a; j < z; j++) if (sidik[i][j] && hitung(b + (size_t)(j - a) * 4096) != sidik[i][j]) { if (!k) di = i * BAGIAN + (u64)j * 4096; k++; }
            if (!k) break; fprintf(stderr, "periksa: %u blok berbeda di %llu (percobaan %d, terbaca %zu dari %zu)\n", k, (unsigned long long)di, coba, s, n); if (coba == 3) { if (!salah && beda) *beda = di; salah += k; break; } usleep(200000);
        }
        for (u32 j = a; j < z; j++) sudah += sidik[i][j] ? 4096 : 0; maju(sudah, total); if (salah > 256) break;
    }
    free(b); close(f); return salah;
}

/* Kartu palsu mengaku lebih besar daripada isinya: tulisan di luar isi aslinya hilang, atau berputar dan menimpa bagian depan. Contoh 256 KiB berisi acak ditaruh merata di seluruh kartu, ditambah pasangan berjarak
   512 MiB, 1 GiB, 2 GiB dan seterusnya (jarak putaran yang lazim), lalu 48 MiB pembilas supaya tidak ada yang hanya tersimpan di cache kartu, lalu semuanya dibaca ulang langsung dari kartu. Beberapa detik, dibanding
   setengah jam memasang Windows sampai galatnya muncul. Putaran yang jaraknya tidak lazim lolos di sini, tapi tertangkap cocokkan() atau kartu_periksa(). */
#define CONTOH (256u << 10)
#define BILAS_AWAL (8ull << 20)
#define BILAS_N (48ull << 20)
#define PASANG_K0 29
#define PASANG_KZ 42
static u64 pasangan(u32 k) { return (u64)(64 + 5 * k) << 20; }
static u64 langkah_acak(u64 x) { x ^= x << 13; x ^= x >> 7; return x ^ x << 17; }
static u64 benih_contoh(u64 o, u64 benih) { return (o ^ benih) * 0x9E3779B97F4A7C15ull | 1; }
static void isi_contoh(u8 *b, u64 o, u64 benih) { u64 x = benih_contoh(o, benih); for (u32 i = 0; i < CONTOH; i += 8) t64(b + i, x = langkah_acak(x)); }
s64 kartu_coba(void (*maju)(u64, u64), u64 *nyata)
{
    u64 L[128], kata[128] = {0}, benih, baik = 0; bool ada[128] = {false}, putus = false; u32 n = 0; s64 hilang = 0; int f = open("/dev/urandom", O_RDONLY | O_CLOEXEC); if (f < 0 || read(f, &benih, 8) != 8) benih = 0x59534C32ull ^ K.ukuran; if (f >= 0) close(f); f = -1; if (K.ukuran < 1ull << 30) return 0; u64 atas = (K.ukuran - 2 * CONTOH) & ~(u64)(CONTOH - 1);
    for (u32 i = 0; i < 64; i++) { u64 o = (CONTOH + (atas - CONTOH) / 64 * i) & ~(u64)(CONTOH - 1); if (o + CONTOH <= BILAS_AWAL || o >= BILAS_AWAL + BILAS_N) L[n++] = o; } for (u32 k = PASANG_K0; k < PASANG_KZ && pasangan(k) + (1ull << k) + CONTOH <= atas; k++) { L[n++] = pasangan(k); L[n++] = pasangan(k) + (1ull << k); } L[n++] = atas;
    for (u32 i = 1; i < n; i++) for (u32 j = i; j && L[j] < L[j - 1]; j--) { u64 t = L[j]; L[j] = L[j - 1]; L[j - 1] = t; } u32 m = 1; for (u32 i = 1; i < n; i++) if (L[i] != L[m - 1]) L[m++] = L[i]; n = m; u32 nb = (u32)(BILAS_N / CONTOH), total = 2 * n + nb, sudah = 0;
    u8 *b, *c = malloc(CONTOH); if (posix_memalign((void **)&b, 4096, CONTOH)) b = NULL; if (!b || !c) { free(b); free(c); errno = ENOMEM; return -1; }
    for (u32 i = 0; i < n + nb; i++) { u64 o = i < n ? L[i] : BILAS_AWAL + (u64)(i - n) * CONTOH; if (batal) { errno = ECANCELED; goto gagal; } isi_contoh(b, o, benih); if (tulis_langsung(o, b, CONTOH)) goto gagal; maju(++sudah, total); if (i == n - 1 && fsync(K.fd)) goto gagal; } if (fsync(K.fd)) goto gagal;
    if (!K.maya) ioctl(K.fd, BLKFLSBUF, 0); posix_fadvise(K.fd, 0, 0, POSIX_FADV_DONTNEED); f = open(K.jalur, O_RDONLY | O_CLOEXEC | O_DIRECT); bool langsung = f >= 0; if (f < 0) f = open(K.jalur, O_RDONLY | O_CLOEXEC); if (f < 0) goto gagal;
    for (u32 i = 0; i < n; i++)
    {
        for (int coba = 0; coba < 3 && !ada[i]; coba++) { if (batal) { errno = ECANCELED; goto gagal; } if (coba) usleep(150000); size_t s = 0; while (s < CONTOH) { ssize_t r = pread(f, b + s, CONTOH - s, (off_t)(L[i] + s)); if (r < 0 && errno == EINTR) continue; if (r < 0 && errno == EINVAL && langsung) { int g = open(K.jalur, O_RDONLY | O_CLOEXEC); if (g < 0) goto gagal; close(f); f = g; langsung = false; continue; } if (r <= 0) break; s += (size_t)r; } isi_contoh(c, L[i], benih);      /* kernel yang menolak O_DIRECT: baca biasa, cache-nya sudah dikosongkan */ ada[i] = s == CONTOH && !memcmp(b, c, CONTOH); kata[i] = b64(b); }
        if (!ada[i]) { hilang++; fprintf(stderr, "uji kartu: contoh di byte %llu hilang\n", (unsigned long long)L[i]); putus = true; } else if (!putus) baik = L[i] + CONTOH; maju(++sudah, total);
    }
    /* berputar: yang terbaca di tempat contoh yang hilang adalah contoh milik alamat lain. Jaraknya selalu kelipatan isi aslinya, jadi pembagi bersama terbesarnya = isi aslinya */
    u64 g = 0; for (u32 i = 0; i < n; i++) if (!ada[i]) for (u32 j = 0; j < n; j++) if (j != i && kata[i] == langkah_acak(benih_contoh(L[j], benih))) { u64 x = L[j] > L[i] ? L[j] - L[i] : L[i] - L[j]; while (x) { u64 t = g % x; g = x; x = t; } } if (g) baik = g;
    close(f); free(b); free(c); if (nyata) *nyata = baik; fprintf(stderr, "uji kartu: %u contoh, %lld hilang, terbukti menyimpan %llu MB\n", n, (long long)hilang, (unsigned long long)(baik / 1000000)); return hilang;
gagal:
    { int e = errno; if (f >= 0) close(f); free(b); free(c); errno = e; } return -1;
}

#ifndef UJI_PC
/* ---- sambungan ke libntfs-3g ---- */
static int d_buka(struct ntfs_device *d, int f) { if (NDevOpen(d)) { errno = EBUSY; return -1; } if ((f & O_RDWR) != O_RDWR) NDevSetReadOnly(d); NDevSetBlock(d); NDevSetOpen(d); wil_letak = 0; return 0; }
static int d_tutup(struct ntfs_device *d) { if (!NDevOpen(d)) { errno = EBADF; return -1; } NDevClearOpen(d); return 0; }
static s64 d_pread(struct ntfs_device *d, void *p, s64 n, s64 o) { if (o < 0 || n < 0) { errno = EINVAL; return -1; } if ((u64)o >= wil_n) return 0; if ((u64)n > wil_n - (u64)o) n = (s64)(wil_n - (u64)o); return kartu_baca(wil_awal + (u64)o, p, (size_t)n) ? -1 : n; }
static s64 d_pwrite(struct ntfs_device *d, const void *p, s64 n, s64 o) { if (NDevReadOnly(d)) { errno = EROFS; return -1; } if (o < 0 || n < 0 || (u64)o + (u64)n > wil_n) { errno = ENOSPC; return -1; } NDevSetDirty(d); return kartu_tulis(wil_awal + (u64)o, p, (size_t)n) ? -1 : n; }
static s64 d_letak(struct ntfs_device *d, s64 o, int dari) { s64 b = dari == SEEK_SET ? o : dari == SEEK_CUR ? (s64)wil_letak + o : (s64)wil_n + o; if (b < 0) { errno = EINVAL; return -1; } wil_letak = (u64)b; return b; }
static s64 d_read(struct ntfs_device *d, void *p, s64 n) { s64 r = d_pread(d, p, n, (s64)wil_letak); if (r > 0) wil_letak += (u64)r; return r; }
static s64 d_write(struct ntfs_device *d, const void *p, s64 n) { s64 r = d_pwrite(d, p, n, (s64)wil_letak); if (r > 0) wil_letak += (u64)r; return r; }
static int d_sinkron(struct ntfs_device *d) { NDevClearDirty(d); return 0; }      /* disiram sekali di akhir, lalu dibaca ulang */
static int d_stat(struct ntfs_device *d, struct stat *s) { memset(s, 0, sizeof *s); s->st_mode = S_IFBLK | 0600; s->st_rdev = makedev(179, 1); s->st_size = (off_t)wil_n; return 0; }
static int d_ioctl(struct ntfs_device *d, unsigned long k, void *p) { switch (k) { case BLKGETSIZE64: *(u64 *)p = wil_n; return 0; case BLKSSZGET: *(int *)p = 512; return 0; case BLKBSZSET: return 0; } errno = EOPNOTSUPP; return -1; }
struct ntfs_device_operations ntfs_device_unix_io_ops = {.open = d_buka, .close = d_tutup, .seek = d_letak, .read = d_read, .write = d_write, .pread = d_pread, .pwrite = d_pwrite, .sync = d_sinkron, .stat = d_stat, .ioctl = d_ioctl};
#endif
