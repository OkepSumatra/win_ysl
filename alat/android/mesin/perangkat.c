/* Pengganti unix_io.c milik libntfs-3g, sekaligus satu-satunya jalan ke kartu. */
#include "perangkat.h"
#include <fcntl.h>
#include <linux/fs.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>
#include <ntfs-3g/types.h>
#include <ntfs-3g/device.h>
#include <ntfs-3g/device_io.h>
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
static void buang_tahan(void) { for (u64 i = 0; tahan && i <= K.ukuran / BAGIAN; i++) { free(tahan[i]); tahan[i] = NULL; } for (size_t i = 0; i < npetak; i++) free(petak[i]); npetak = isi_petak = 0; }
void kartu_tahan(bool x) { semua = x; }

static u32 hitung(const u8 *b) { u64 j = 1469598103934665603ull; for (int i = 0; i < 4096; i += 8) j = (j << 5 | j >> 59) * 1099511628211ull ^ b64(b + i); u32 v = (u32)(j ^ j >> 32); return v ? v : 1; }
static int catat(u64 q, const u8 *isi) { u32 **b = sidik + q / BAGIAN; if (!*b && !(*b = calloc(ISI, 4))) { errno = ENOMEM; return -1; } (*b)[q % BAGIAN / 4096] = hitung(isi); return 0; }      /* satu halaman utuh */
static int baca_langsung(u64 o, void *p, size_t n) { u8 *b = p; while (n) { ssize_t r = pread(K.fd, b, n, (off_t)o); if (r < 0 && errno == EINTR) continue; if (r <= 0) { if (!r) errno = EIO; return -1; } b += r; o += (u64)r; n -= (size_t)r; } return 0; }
static int tulis_langsung(u64 o, const u8 *b, size_t n) { while (n) { ssize_t r = pwrite(K.fd, b, n, (off_t)o); if (r < 0 && errno == EINTR) continue; if (r <= 0) { if (!r) errno = EIO; return -1; } b += r; o += (u64)r; n -= (size_t)r; } return 0; }

int kartu_buka(const char *jalur, bool tulis)
{
    struct stat s; if (stat(jalur, &s)) return -errno; K.maya = S_ISREG(s.st_mode); if (!K.maya && !S_ISBLK(s.st_mode)) return -ENOTBLK;
    K.fd = open(jalur, (tulis ? O_RDWR | (K.maya ? 0 : O_EXCL) : O_RDONLY) | O_CLOEXEC); if (K.fd < 0) return -errno; int ro = 0;
    if (K.maya) K.ukuran = (u64)s.st_size; else if (ioctl(K.fd, BLKGETSIZE64, &K.ukuran) || ioctl(K.fd, BLKROGET, &ro)) { int e = errno; close(K.fd); K.fd = -1; return -e; }
    if (tulis && ro) { close(K.fd); K.fd = -1; return -EROFS; } snprintf(K.jalur, sizeof K.jalur, "%s", jalur); K.ditulis = 0; sidik = calloc((size_t)(K.ukuran / BAGIAN + 1), sizeof *sidik); tahan = calloc((size_t)(K.ukuran / BAGIAN + 1), sizeof *tahan); alir_a = alir_z = tunggu_a = 0; semua = false; if (!sidik || !tahan) return -ENOMEM;
    u64 ada = 0; char t[128]; FILE *f = fopen("/proc/meminfo", "re"); while (f && fgets(t, sizeof t, f)) if (sscanf(t, "MemAvailable: %llu", (unsigned long long *)&ada) == 1) break; if (f) fclose(f); batas_tahan = (size_t)(ada / 2 * 1024); if (batas_tahan < 96u << 20) batas_tahan = 96u << 20; if (batas_tahan > 640u << 20) batas_tahan = 640u << 20; return 0;
}
void kartu_tutup(void) { if (K.fd >= 0) close(K.fd); K.fd = -1; if (sidik) { for (u64 i = 0; i <= K.ukuran / BAGIAN; i++) free(sidik[i]); free(sidik); sidik = NULL; } buang_tahan(); free(tahan); tahan = NULL; free(petak); petak = NULL; kpetak = 0; }

int kartu_baca(u64 o, void *p, size_t n)
{
    u8 *b = p; if (o + n > K.ukuran) { errno = EIO; return -1; }
    while (n)
    {
        u8 *h = halaman(o & ~4095ull); size_t m = 4096 - (size_t)(o & 4095); if (h) { if (m > n) m = n; memcpy(b, h + (o & 4095), m); } else { while (m < n && !halaman(o + m)) m += 4096; if (m > n) m = n; if (baca_langsung(o, b, m)) return -1; } b += m; o += m; n -= m;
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
            if (!h) { if (isi_petak * 4096 >= batas_tahan && siram_tahan()) return -1; if (!(h = halaman_baru(q))) { errno = ENOMEM; return -1; } if (m < 4096) { size_t u = K.ukuran - q < 4096 ? (size_t)(K.ukuran - q) : 4096; memset(h, 0, 4096); if (baca_langsung(q, h, u)) return -1; } }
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
