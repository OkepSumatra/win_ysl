/* Mesin Windows Redmi S2 untuk Android (root). Dipanggil aplikasinya:
     mesin info                                             keadaan HP dan kartu, baris "nama=isi"
     mesin baca <partisi> <berkas>                          menyalin partisi ke berkas
     mesin tulis <partisi> <berkas baru> <berkas lama>      menulis partisi hanya kalau isinya masih sama dengan salinan lama; dibaca ulang, dan dikembalikan kalau gagal
     mesin esd <berkas>                                     isi berkas Windows (.esd atau .wim) pilihan pemakai: edisi, versi, bahasa, dan bisa tidaknya dipakai di HP ini
     mesin kartu <kartu> <esd> <gambar> <isi> <status>      membuat kartu SD Windows dari gambar nomor sekian (jalan sendiri di belakang, kemajuannya di berkas status)
     mesin driver <kartu> <isi> <status>                    hanya mengganti driver di kartu yang sudah berisi Windows
   Kartu juga boleh berupa berkas biasa (untuk uji). Membuat <status>.batal membatalkan pekerjaan. */
#include <dirent.h>
#include <fcntl.h>
#include <linux/fs.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/ioctl.h>
#include <sched.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/system_properties.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wimlib.h>
#include "ntfs.h"
#include "padat.h"
#include "perangkat.h"
#define MIB (1u << 20)
#define KARTU_MIN 29000000000ull
#define EFI_AWAL 32768u                    /* sektor; MSR 16 MiB di depannya, sama dengan susunan diskpart */
#define EFI_N 614400u
#define WIN_AWAL 647168u
#define BUILD_MIN 22000                    /* Windows 11 21H2: driver Wi-Fi-nya butuh ini */
#define BUILD_MAKS 25900                   /* mulai sini Windows memakai instruksi atomik ARMv8.1 yang tidak ada di Cortex-A53 */
int mkntfs_main(int, char **);
extern int optind; extern bool ntfs_3g_padat;
volatile bool batal;

/* ---- keadaan pekerjaan, ditulis tiap 0,4 detik supaya aplikasinya tahu mesinnya masih hidup ---- */
static struct { pthread_mutex_t k; int f; char berhenti[512]; const char *langkah; char sebab[32], rinci[160]; u64 sudah, total; time_t mulai; u32 detak; bool usai; } S = {.k = PTHREAD_MUTEX_INITIALIZER, .f = -1, .langkah = "siap"};
static void tulis_status(void)
{
    char b[513]; pthread_mutex_lock(&S.k); int n = snprintf(b, sizeof b, "detak=%u\nlangkah=%s\nsudah=%llu\ntotal=%llu\nditulis=%llu\ndetik=%lld\nsebab=%s\nrinci=%s\n", ++S.detak, S.langkah, (unsigned long long)S.sudah, (unsigned long long)S.total, (unsigned long long)K.ditulis, (long long)(time(NULL) - S.mulai), S.sebab, S.rinci); pthread_mutex_unlock(&S.k);
    if (n > 510) n = 510; memset(b + n, '\n', (size_t)(512 - n)); if (S.f >= 0 && pwrite(S.f, b, 512, 0) != 512) fprintf(stderr, "status: %s\n", strerror(errno));
}
static void *pelapor(void *x) { while (!S.usai) { tulis_status(); if (S.berhenti[0] && !access(S.berhenti, F_OK)) batal = true; usleep(400000); } return NULL; }
static void langkah(const char *l, u64 total) { pthread_mutex_lock(&S.k); S.langkah = l; S.sudah = 0; S.total = total; pthread_mutex_unlock(&S.k); time_t t = time(NULL); fprintf(stderr, "== %s (%lld detik, %llu MB ditulis)\n", l, (long long)(t - S.mulai), (unsigned long long)(K.ditulis / 1000000)); }
static void maju(u64 a, u64 b) { S.sudah = a; S.total = b; }
/* Pesan umum wimlib ("NTFS-3G encountered an error") tidak menyebut apa yang salah; yang menyebutnya baris galat pertama di catatan. */
static char catatan[512];
static const char *galat_pertama(char *b, size_t n)
{
    fflush(stderr); *b = 0; FILE *f = fopen(catatan, "re"); char t[512]; while (f && !*b && fgets(t, sizeof t, f)) { char *p = strstr(t, "[ERROR] "); if (!p) continue; p += 8; p[strcspn(p, "\r\n")] = 0; snprintf(b, n, "%s", p); } if (f) fclose(f); return b;
}
static bool gagal(const char *sebab, const char *f, ...)      /* selalu false, supaya bisa dipakai di "return" */
{
    if (batal) sebab = "batal"; else if (K.rusak) { sebab = "kartu-rusak"; f = "%s"; }      /* kartunya sudah terbukti mengembalikan isi lain: itu sebabnya, apa pun galat yang muncul sesudahnya */ char ganti[64]; snprintf(ganti, sizeof ganti, "byte %llu", (unsigned long long)K.rusak_di);
    va_list a; va_start(a, f); pthread_mutex_lock(&S.k); if (!S.sebab[0]) { snprintf(S.sebab, sizeof S.sebab, "%s", sebab); if (K.rusak && !batal) snprintf(S.rinci, sizeof S.rinci, "%s", ganti); else vsnprintf(S.rinci, sizeof S.rinci, f, a); for (char *p = S.rinci; *p; p++) if (*p == '\n') *p = ' '; } pthread_mutex_unlock(&S.k); va_end(a); fprintf(stderr, "GAGAL %s: %s\n", S.sebab, S.rinci); return false;
}

/* ---- berkas kecil di Android ---- */
static u8 *berkas_baca(const char *j, u32 *n)
{
    int f = open(j, O_RDONLY | O_CLOEXEC); struct stat s; if (f < 0 || fstat(f, &s) || s.st_size > 256 << 20) { if (f >= 0) close(f); return NULL; } u8 *b = malloc((size_t)s.st_size + 1); s64 o = 0;
    while (b && o < s.st_size) { ssize_t r = read(f, b + o, (size_t)(s.st_size - o)); if (r <= 0) { free(b); b = NULL; } else o += r; } close(f); if (b) { b[o] = 0; *n = (u32)o; } return b;
}
static bool teks_baca(char *b, size_t n, const char *f, ...) { char j[512]; va_list a; va_start(a, f); vsnprintf(j, sizeof j, f, a); va_end(a); int h = open(j, O_RDONLY | O_CLOEXEC); if (h < 0) return false; ssize_t r = read(h, b, n - 1); close(h); if (r < 0) return false; while (r && (b[r - 1] == '\n' || b[r - 1] == ' ' || !b[r - 1])) r--; b[r] = 0; return true; }
static void acak(void *p, size_t n) { int f = open("/dev/urandom", O_RDONLY | O_CLOEXEC); u8 *b = p; while (n) { ssize_t r = read(f, b, n); if (r <= 0) abort(); b += r; n -= (size_t)r; } close(f); }
static u64 waktu_windows(void) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); return ((u64)t.tv_sec + 11644473600ull) * 10000000ull + (u64)t.tv_nsec / 100; }

/* ---- kartu di Android: melepas volume yang terpasang ---- */
static bool milik_kartu(unsigned a, unsigned b, const char *kartu)      /* partisi a:b ada di kartu ini? */
{
    char j[64], t[512]; snprintf(j, sizeof j, "/sys/dev/block/%u:%u", a, b); ssize_t n = readlink(j, t, sizeof t - 1); if (n <= 0) return false; t[n] = 0; const char *d = strrchr(kartu, '/'); d = d ? d + 1 : kartu; char q[80]; snprintf(q, sizeof q, "/%s/", d); size_t m = strlen(q); return strstr(t, q) || ((size_t)n >= m - 1 && !strncmp(t + n - (m - 1), q, m - 1));
}
static int lepas(const char *kartu)      /* 0 = tidak ada lagi yang terpasang, 1 = kartu jadi memori internal, -1 gagal */
{
    for (int putaran = 0; putaran < 12; putaran++)
    {
        char v[24][64]; int n = 0; bool internal = false; FILE *p = popen("/system/bin/sm list-volumes all 2>/dev/null", "re"); char b[512];
        while (p && fgets(b, sizeof b, p)) { unsigned x, y; char s[32] = ""; if (sscanf(b, "private:%u,%u", &x, &y) == 2 && milik_kartu(x, y, kartu)) internal = true; if (sscanf(b, "public:%u,%u %31s", &x, &y, s) == 3 && milik_kartu(x, y, kartu) && strcmp(s, "unmounted") && strcmp(s, "bad_removal") && strcmp(s, "removed") && n < 24) snprintf(v[n++], 64, "public:%u,%u", x, y); }
        if (p) pclose(p); if (internal) return 1;
        for (int i = 0; i < n; i++) { char c[128]; snprintf(c, sizeof c, "/system/bin/sm unmount %s >&2", v[i]); fprintf(stderr, "%s\n", c); if (system(c)) fprintf(stderr, "sm unmount gagal\n"); }
        bool ada = false; p = fopen("/proc/mounts", "re"); while (p && fgets(b, sizeof b, p)) { char a[256], t[256]; struct stat s; unsigned x, y; if (sscanf(b, "%255s %255s", a, t) != 2) continue; bool k = sscanf(a, "/dev/block/vold/public:%u,%u", &x, &y) == 2 ? milik_kartu(x, y, kartu) : !strncmp(a, "/dev/", 5) && !stat(a, &s) && S_ISBLK(s.st_mode) && milik_kartu(major(s.st_rdev), minor(s.st_rdev), kartu); if (k) { ada = true; if (putaran > 5) umount2(t, MNT_DETACH); } }
        if (p) fclose(p); if (!ada && !n) return 0; usleep(500000);
    }
    return -1;
}
/* Pengaman terakhir, apa pun yang diminta aplikasinya: kartu harus kartu SD utuh (bukan memori internal, bukan satu partisi), dan partisi yang ditulis harus partisi boot. */
static bool kartu_sd(const char *j) { char t[32]; const char *n = strrchr(j, '/'); return n && !strncmp(n, "/mmcblk", 7) && strspn(n + 7, "0123456789") == strlen(n + 7) && teks_baca(t, sizeof t, "/sys/block%s/device/type", n) && !strcmp(t, "SD"); }
static bool partisi_boot(const char *j, char *k, size_t m)
{
    static const char *const letak[] = {"/dev/block/bootdevice/by-name/boot", "/dev/block/by-name/boot"}; for (int i = 0; i < 2; i++) { struct stat s; ssize_t n = readlink(letak[i], k, m - 1); if (n <= 0 || stat(letak[i], &s) || !S_ISBLK(s.st_mode)) continue; k[n] = 0; if (!j || !strcmp(j, k)) return true; } return false;
}
static bool buka(const char *kartu, bool tulis)
{
    struct stat s; if (stat(kartu, &s)) return gagal("kartu-hilang", "%s: %s", kartu, strerror(errno)); if (S_ISBLK(s.st_mode)) { if (!kartu_sd(kartu)) return gagal("bukan-kartu", "%s", kartu); int r = lepas(kartu); if (r == 1) return gagal("kartu-internal", "%s", kartu); }
    for (int i = 0; ; i++) { int r = kartu_buka(kartu, tulis); if (!r) return true; if (r != -EBUSY || i == 20) return gagal(r == -EBUSY ? "kartu-dipakai" : r == -EROFS ? "kartu-terkunci" : "kartu-buka", "%s: %s", kartu, strerror(-r)); usleep(500000); }
}

/* ---- Windows dari berkas ESD ---- */
static const char *sifat_win(WIMStruct *w, int g, const char *n) { const char *s = wimlib_get_image_property(w, g, n); return s ? s : ""; }
static const char *tolak(WIMStruct *w, int g)      /* NULL = Windows ini bisa dicoba di Redmi S2 */
{
    const char *j = sifat_win(w, g, "WINDOWS/INSTALLATIONTYPE"), *e = sifat_win(w, g, "WINDOWS/EDITIONID"), *a = sifat_win(w, g, "WINDOWS/ARCH"); int b = atoi(sifat_win(w, g, "WINDOWS/VERSION/BUILD"));
    if (!*e || (*j && strcmp(j, "Client")) || !strcmp(e, "WindowsPE")) return "bukan-pemasangan"; if (strcmp(a, "12")) return "bukan-arm64"; return b < BUILD_MIN ? "terlalu-lama" : b >= BUILD_MAKS ? "terlalu-baru" : NULL;
}
static void bidang(const char *s) { putchar('|'); for (; *s; s++) putchar(*s == '|' || *s == '\n' || *s == '\r' ? ' ' : *s); }
static int isi_esd(const char *j)
{
    WIMStruct *w = NULL; struct wimlib_wim_info i; struct stat s; if (stat(j, &s) || !S_ISREG(s.st_mode)) return printf("sebab=hilang\nrinci=%s\n", strerror(errno)), 1; int r = wimlib_global_init(0); if (!r) r = wimlib_open_wim(j, 0, &w); if (!r) r = wimlib_get_wim_info(w, &i);
    if (r) return printf("sebab=%s\nrinci=%s\n", r == WIMLIB_ERR_NOT_A_WIM_FILE ? "bukan-windows" : "rusak", wimlib_get_error_string((enum wimlib_error_code)r)), 1; printf("ukuran=%lld\njumlah=%u\n", (long long)s.st_size, i.image_count);
    for (int g = 1; g <= (int)i.image_count; g++) { const char *t = tolak(w, g), *n = sifat_win(w, g, "DISPLAYNAME"); printf("g%d=%s", g, t ? t : "baik"); bidang(sifat_win(w, g, "WINDOWS/EDITIONID")); bidang(sifat_win(w, g, "WINDOWS/VERSION/BUILD")); bidang(sifat_win(w, g, "WINDOWS/VERSION/SPBUILD")); bidang(sifat_win(w, g, "WINDOWS/LANGUAGES/DEFAULT")); bidang(*n ? n : sifat_win(w, g, "NAME")); puts(""); }
    wimlib_free(w); return 0;
}
static enum wimlib_progress_status kemajuan(enum wimlib_progress_msg m, union wimlib_progress_info *i, void *x)
{
    if (m == WIMLIB_PROGRESS_MSG_EXTRACT_FILE_STRUCTURE) maju(i->extract.current_file_count, i->extract.end_file_count);
    else if (m == WIMLIB_PROGRESS_MSG_EXTRACT_STREAMS) { if (strcmp(S.langkah, "pasang")) { kartu_tahan(false); langkah("pasang", i->extract.total_bytes); } maju(i->extract.completed_bytes, i->extract.total_bytes); }
    return batal ? WIMLIB_PROGRESS_STATUS_ABORT : WIMLIB_PROGRESS_STATUS_CONTINUE;
}
static bool pasang(WIMStruct *w, int gambar)
{
    char sektor[24]; snprintf(sektor, sizeof sektor, "%u", WIN_AWAL); char *a[] = {"mkntfs", "-Q", "-F", "-s", "512", "-c", "4096", "-p", sektor, "-H", "255", "-S", "63", "-L", "WINDOWS_SD", "kartu", NULL}; optind = 1; langkah("format", 0);
    if (mkntfs_main(sizeof a / sizeof *a - 1, a)) return gagal("format", "%s", strerror(errno)); fflush(stdout); langkah("berkas", 0); kartu_tahan(true); ntfs_3g_padat = !getenv("WINYSL_BIASA"); errno = 0; int r = wimlib_extract_image(w, gambar, "kartu", WIMLIB_EXTRACT_FLAG_NTFS); padat_selesai(); bool rusak = r == WIMLIB_ERR_INVALID_RESOURCE_HASH || r == WIMLIB_ERR_DECOMPRESSION || r == WIMLIB_ERR_UNEXPECTED_END_OF_FILE || r == WIMLIB_ERR_INVALID_METADATA_RESOURCE || r == WIMLIB_ERR_RESOURCE_NOT_FOUND; if (r) { char g[140]; int e = errno; const char *u = wimlib_get_error_string((enum wimlib_error_code)r); return gagal(rusak ? "esd" : "pasang", "%s", *galat_pertama(g, sizeof g) ? g : e ? strerror(e) : u); } return !batal || gagal("batal", "-");
}

/* ---- penyesuaian untuk Redmi S2 ---- */
static bool setel_sarang(struct volume *v, const char *berkas, const char *nama, const char *setelan)
{
    u32 n; u8 *b = nt_baca(v, berkas, &n); if (!b) return gagal("setel", "%s tidak terbaca: %s", berkas, strerror(errno)); struct sarang s; int r = sarang_buka(&s, b, n, waktu_windows()); free(b); if (r) return gagal("setel", "%s tidak dikenal (%d)", berkas, r);
    r = sarang_setel(&s, setelan, nama); size_t m = r > 0 ? sarang_tutup(&s) : 0; bool ok = m && !nt_tulis(v, berkas, s.b, (u32)m); free(s.b); fprintf(stderr, "%s: %d nilai, %u -> %zu byte\n", berkas, r, n, m); return ok || gagal("setel", "%s tidak bisa ditulis (%d): %s", berkas, r, strerror(errno));
}
/* Tiga langkah sysprep tentang BCD gagal karena UEFI HP ini tidak menyimpan variabel, dan itu menghentikan penyiapan Windows. */
static bool setel_sysprep(struct volume *v)
{
    static const char j[] = "/Windows/System32/Sysprep/ActionFiles/Specialize.xml"; u32 n; char *b = (char *)nt_baca(v, j, &n), *t = b; if (!b) return gagal("setel", "Specialize.xml tidak terbaca"); int buang = 0;
    while ((t = strstr(t, "<imaging exclude="))) { char *z = strstr(t, "</imaging>"); if (!z) break; z += 10; char s = *z; *z = 0; bool kena = strcasestr(t, "spbcd") != NULL; *z = s; if (!kena) { t = z; continue; } while (*z == ' ' || *z == '\t' || *z == '\r' || *z == '\n') z++; memmove(t, z, (size_t)(b + n - z) + 1); n -= (u32)(z - t); buang++; }
    bool ok = !strcasestr(b, "spbcd") && (!buang || !nt_tulis(v, j, b, n)); fprintf(stderr, "Specialize.xml: %d langkah BCD dibuang\n", buang); free(b); return ok || gagal("setel", "Specialize.xml lain dari yang diuji (%d)", buang);
}

/* berkas boot untuk partisi EFI diambil dari Windows yang baru dipasang */
struct boot { struct volume *v; char dari[400], ke[400]; struct berkas *b; int n, kap; };
static bool tambah(struct boot *q, const char *ke, u8 *isi, u32 n) { if (q->n == q->kap) { struct berkas *b = realloc(q->b, sizeof *b * (size_t)(q->kap += 64)); if (!b) return false; q->b = b; } char *s = strdup(ke); if (!s || !isi) return false; q->b[q->n++] = (struct berkas){s, isi, n}; return true; }
static int tiap_boot(void *d, const char *nama, bool folder)
{
    struct boot *q = d; size_t a = strlen(q->dari), k = strlen(q->ke); if (a + strlen(nama) + 2 > sizeof q->dari || k + strlen(nama) + 2 > sizeof q->ke) return -1; sprintf(q->dari + a, "/%s", nama); sprintf(q->ke + k, "/%s", nama); int r = 0;
    if (folder) r = nt_daftar(q->v, q->dari, tiap_boot, q); else { u32 n = 0; u8 *b = nt_baca(q->v, q->dari, &n); r = b && tambah(q, q->ke, b, n) ? 0 : -1; } q->dari[a] = 0; q->ke[k] = 0; return r;
}
static bool kumpul(struct boot *q, const char *dari, const char *ke) { snprintf(q->dari, sizeof q->dari, "%s", dari); snprintf(q->ke, sizeof q->ke, "%s", ke); return !nt_daftar(q->v, dari, tiap_boot, q) || gagal("boot", "%s tidak terbaca", dari); }

static bool tulis_efi(struct boot *q, const u8 disk[16], const struct partisi *p)
{
    u8 r[36], *b; acak(r, sizeof r); size_t n = bcd_buat(&b, disk, p[1].id, p[2].id, r, waktu_windows()); if (!n || !tambah(q, "EFI/Microsoft/Boot/BCD", b, (u32)n)) return gagal("boot", "BCD"); bool ada = false;
    for (int i = 0; i < q->n && !ada; i++) if (!strcasecmp(q->b[i].jalur, "EFI/Microsoft/Boot/bootmgfw.efi")) { u8 *s = malloc(q->b[i].n); if (s) memcpy(s, q->b[i].isi, q->b[i].n); ada = tambah(q, "EFI/Boot/BOOTAA64.EFI", s, q->b[i].n); } if (!ada || !tambah(q, "EFI/Microsoft/Boot/BOOTSTAT.DAT", calloc(1, 65536), 65536)) return gagal("boot", "bootmgfw.efi tidak ada");
    time_t t = time(NULL); struct tm m; localtime_r(&t, &m); if (m.tm_year < 100) m.tm_year = 126; n = fat_buat(&b, EFI_N, EFI_AWAL, q->b, q->n, "ESP_SD", b32(r + 32), (u16)((m.tm_year - 80) << 9 | (m.tm_mon + 1) << 5 | m.tm_mday), (u16)(m.tm_hour << 11 | m.tm_min << 5 | m.tm_sec / 2)); if (!n) return gagal("boot", "FAT32");
    bool ok = !kartu_tulis((u64)EFI_AWAL * 512, b, n); fprintf(stderr, "partisi EFI: %d berkas, %zu byte\n", q->n, n); free(b); return ok || gagal("tulis", "partisi EFI: %s", strerror(errno));
}
static void buang_boot(struct boot *q) { for (int i = 0; i < q->n; i++) { free((void *)q->b[i].jalur); free((void *)q->b[i].isi); } free(q->b); memset(q, 0, sizeof *q); }

static bool setel(const char *isi, struct boot *q)
{
    char j[512]; u32 n; snprintf(j, sizeof j, "%s/setelan.txt", isi); char *t = (char *)berkas_baca(j, &n); if (!t) return gagal("isi", "%s", j); langkah("setel", 0); struct volume *v = nt_buka(true); if (!v) { free(t); return gagal("setel", "volume: %s", strerror(errno)); } q->v = v;
    bool ok = (!nt_akar(v) || gagal("setel", "folder akar: %s", strerror(errno))) && setel_sarang(v, "/Windows/System32/config/SYSTEM", "SYSTEM", t) && setel_sarang(v, "/Windows/System32/config/SOFTWARE", "SOFTWARE", t) && setel_sarang(v, "/Users/Default/NTUSER.DAT", "PEMAKAI", t) && setel_sysprep(v); free(t);
    /* Android memasang partisi Windows sebagai penyimpanan biasa; tanpa ini pemindai medianya menelusuri 100 ribu berkas sistem setiap kali HP menyala */
    static const char *const sistem[] = {"/Windows", "/Program Files", "/Program Files (x86)", "/Program Files (Arm)", "/ProgramData"};
    for (int i = 0; ok && i < 5; i++) if (nt_ada(v, sistem[i])) { snprintf(j, sizeof j, "%s/.nomedia", sistem[i]); ok = !nt_tulis(v, j, "", 0) && !nt_sembunyi(v, j); if (!ok) gagal("setel", "%s: %s", j, strerror(errno)); }
    if (ok) { snprintf(j, sizeof j, "%s/ntfs", isi); int k = nt_salin(v, j, ""); fprintf(stderr, "%d berkas ditaruh di Windows\n", k); ok = k > 0 || gagal("isi", "berkas tidak bisa ditaruh: %s", strerror(errno)); }
    ok = ok && kumpul(q, "/Windows/Boot/EFI", "EFI/Microsoft/Boot") && kumpul(q, "/Windows/Boot/Fonts", "EFI/Microsoft/Boot/Fonts") && kumpul(q, "/Windows/Boot/Resources", "EFI/Microsoft/Boot/Resources"); if (nt_tutup(v) && ok) ok = gagal("setel", "volume tidak bisa ditutup: %s", strerror(errno));
    if (ok) { v = nt_buka(true); s64 r = v ? nt_rapikan(v) : -1; if ((v && nt_tutup(v)) || r < 0) ok = gagal("setel", "pemeriksaan klaster: %s", strerror(errno)); } return ok;
}

static bool periksa(void) { langkah("siram", 0); if (kartu_siram()) return gagal("tulis", "fsync: %s", strerror(errno)); langkah("periksa", 0); u64 di = 0; s64 r = kartu_periksa(maju, &di); if (batal) return gagal("batal", "-"); if (r < 0) return gagal("baca", "%s", strerror(errno)); return !r || gagal("kartu-rusak", "%lld blok berbeda, mulai byte %llu", (long long)r, (unsigned long long)di); }

static bool kerja_kartu(const char *kartu, const char *esd, int gambar, const char *isi)
{
    static const u8 jenis[3][16] = {{0x16, 0xE3, 0xC9, 0xE3, 0x5C, 0x0B, 0xB8, 0x4D, 0x81, 0x7D, 0xF9, 0x2D, 0xF0, 0x02, 0x15, 0xAE}, {0x28, 0x73, 0x2A, 0xC1, 0x1F, 0xF8, 0xD2, 0x11, 0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B}, {0xA2, 0xA0, 0xD0, 0xEB, 0xE5, 0xB9, 0x33, 0x44, 0x87, 0xC0, 0x68, 0xB6, 0xB7, 0x26, 0x99, 0xC7}};
    WIMStruct *w = NULL; struct boot q = {0}; bool ok = false; if (wimlib_global_init(0)) return gagal("esd", "wimlib"); wimlib_set_print_errors(true); int r = wimlib_open_wim_with_progress(esd, 0, &w, kemajuan, NULL); if (r) return gagal("esd", "%s", wimlib_get_error_string((enum wimlib_error_code)r));
    struct wimlib_wim_info wi; const char *t = wimlib_get_wim_info(w, &wi) || gambar < 1 || gambar > (int)wi.image_count ? "gambar" : tolak(w, gambar);
    fprintf(stderr, "Windows: gambar %d, %s %s.%s %s\n", gambar, sifat_win(w, gambar, "WINDOWS/EDITIONID"), sifat_win(w, gambar, "WINDOWS/VERSION/BUILD"), sifat_win(w, gambar, "WINDOWS/VERSION/SPBUILD"), sifat_win(w, gambar, "WINDOWS/LANGUAGES/DEFAULT"));
    if (t) { gagal("esd", "%s", t); goto usai; } struct stat se, sk; if (!stat(esd, &se) && !stat(kartu, &sk) && S_ISBLK(sk.st_mode) && milik_kartu(major(se.st_dev), minor(se.st_dev), kartu)) { gagal("esd-di-kartu", "-"); goto usai; }      /* berkasnya akan ikut terhapus */
    if (!buka(kartu, true)) goto usai; if (K.ukuran < KARTU_MIN) { gagal("kartu-kecil", "%llu", (unsigned long long)K.ukuran); goto usai; } u64 sektor = K.ukuran / 512, akhir = (sektor - 34) / 2048 * 2048; fprintf(stderr, "kartu %s, %llu byte\n", kartu, (unsigned long long)K.ukuran);
    u8 disk[16], *kosong = calloc(1, MIB); struct partisi p[3] = {{.awal = 34, .akhir = EFI_AWAL - 1, .nama = "Microsoft reserved partition"}, {.awal = EFI_AWAL, .akhir = EFI_AWAL + EFI_N - 1, .nama = "EFI system partition"}, {.awal = WIN_AWAL, .akhir = akhir - 1, .nama = "Basic data partition"}};
    acak(disk, 16); for (int i = -1; i < 3; i++) { u8 *g = i < 0 ? disk : p[i].id; if (i >= 0) { acak(g, 16); memcpy(p[i].jenis, jenis[i], 16); } g[7] = (g[7] & 15) | 0x40; g[8] = (g[8] & 0x3F) | 0x80; }
    /* tabel partisi lama dihapus sekarang dan yang baru ditulis paling akhir: kartu yang prosesnya terputus terlihat kosong, bukan terlihat jadi */
    langkah("hapus", 0); for (u64 o = 0; !K.maya && o < K.ukuran && !batal; o += 1ull << 30)      /* kartu dikosongkan dulu: kartu yang penuh sering macet beberapa detik di tengah penulisan. Tidak didukung = dilewati */
    { u64 r[2] = {o, K.ukuran - o < 1ull << 30 ? K.ukuran - o : 1ull << 30}; if (ioctl(K.fd, BLKDISCARD, r)) { fprintf(stderr, "BLKDISCARD: %s\n", strerror(errno)); break; } maju(o + r[1], K.ukuran); }
    langkah("uji", 0); { u64 nyata = 0; s64 h = kartu_coba(maju, &nyata); if (h) { free(kosong); if (batal) gagal("batal", "-"); else if (h < 0) gagal("tulis", "%s", strerror(errno)); else if (nyata >= 1000000000u) gagal("kartu-palsu", "%llu", (unsigned long long)nyata); else gagal("kartu-rusak", "-"); goto usai; } }
    if (!kosong || kartu_tulis(0, kosong, MIB) || kartu_tulis(K.ukuran - MIB, kosong, MIB) || kartu_siram()) { free(kosong); gagal("tulis", "%s", strerror(errno)); goto usai; } free(kosong); if (!K.maya) ioctl(K.fd, BLKRRPART, 0);
    kartu_wilayah((u64)WIN_AWAL * 512, (akhir - WIN_AWAL) * 512); if (!pasang(w, gambar)) goto usai; wimlib_free(w); w = NULL; if (!setel(isi, &q) || !tulis_efi(&q, disk, p)) goto usai; buang_boot(&q); if (!periksa()) goto usai;
    static u8 k[17408], e[16896], b[17408]; gpt_buat(k, e, sektor, disk, p, 3); langkah("tutup", 0); if (kartu_tulis(K.ukuran - sizeof e, e, sizeof e) || kartu_tulis(0, k, sizeof k) || kartu_siram()) { gagal("tulis", "tabel partisi: %s", strerror(errno)); goto usai; }
    if (!K.maya) ioctl(K.fd, BLKFLSBUF, 0); posix_fadvise(K.fd, 0, 0, POSIX_FADV_DONTNEED); if (kartu_baca(0, b, sizeof k) || memcmp(b, k, sizeof k) || kartu_baca(K.ukuran - sizeof e, b, sizeof e) || memcmp(b, e, sizeof e)) { gagal("kartu-rusak", "tabel partisi tidak tersimpan"); goto usai; } if (!K.maya && ioctl(K.fd, BLKRRPART, 0)) fprintf(stderr, "BLKRRPART: %s\n", strerror(errno)); ok = true;
usai:
    if (w) wimlib_free(w); buang_boot(&q); kartu_tutup(); return ok;
}

/* ---- kartu yang sudah berisi Windows: driver diganti, lalu dipasang Windows sendiri lewat layanan sekali jalan saat menyala ---- */
#define TABEL_GPU "/Windows/System32/acpitabl.dat"      /* tabel ACPI tambahan: tanpa ini Windows tidak melihat GPU-nya, jadi drivernya tidak jalan */
static bool tabel_kita(struct volume *v) { u32 n = 0; u8 *b = nt_ada(v, TABEL_GPU) ? nt_baca(v, TABEL_GPU, &n) : NULL; bool ya = false; for (u32 i = 36; b && i + 8 <= n && n < 4096 && !ya; i++) ya = !memcmp(b + i, "YSLG0001", 8); free(b); return ya; }
static bool mau_gpu(struct volume *v) { u32 n = 0; u8 *b = nt_ada(v, "/ysl/gpu.txt") ? nt_baca(v, "/ysl/gpu.txt", &n) : NULL; bool ya = b && n >= 6 && !memcmp(b, "pasang", 6); free(b); return ya; }      /* dipilih di aplikasi, belum dikerjakan Windows */
/* Ada perintah untuk GPU, memasang atau melepas: tabelnya dicabut dulu. Jadi driver yang sedang dipakai tidak pernah diganti waktu layarnya menyala; PASANG-GPU.cmd menaruh tabelnya lagi, dan GPU baru dipakai di restart berikutnya. */
static bool cabut_tabel(struct volume *v, const char *isi) { char j[512]; snprintf(j, sizeof j, "%s/ntfs/ysl/gpu.txt", isi); if (access(j, R_OK) || !tabel_kita(v)) return true; int r = nt_hapus(v, TABEL_GPU); fprintf(stderr, "tabel GPU dicabut: %d\n", r); return !r; }
static bool ada_gpu;
static bool cari_windows(u64 *awal, u64 *n, u64 *efi, u64 *nefi)
{
    u8 k[17408]; if (kartu_baca(0, k, sizeof k) || memcmp(k + 512, "EFI PART", 8) || b64(k + 512 + 72) != 2 || b32(k + 512 + 84) != 128) return false; bool ada = false; *efi = 0;
    for (int i = 0; i < 128; i++) { const u8 *e = k + 1024 + 128 * i; u64 a = b64(e + 32), z = b64(e + 40); if (z <= a || z >= K.ukuran / 512) continue; if (b32(e) == 0xC12A7328u) { *efi = a * 512; *nefi = (z - a + 1) * 512; } if (b32(e) != 0xEBD0A0A2u || ada) continue; kartu_wilayah(a * 512, (z - a + 1) * 512); struct volume *v = nt_buka(false); if (!v) continue; ada = nt_ada(v, "/Windows/System32/ntoskrnl.exe") && nt_ada(v, "/Windows/System32/config/SYSTEM"); ada_gpu = ada && (tabel_kita(v) || mau_gpu(v)); nt_tutup(v); if (ada) { *awal = a * 512; *n = (z - a + 1) * 512; } }
    return ada;
}
static bool uji_boot(u64 efi, const char *kartu)      /* BCD harus mengizinkan driver bertanda tangan sendiri. ESP dipasang sebentar lewat kernel */
{
    char dev[300], titik[] = "/data/local/tmp/winysl-XXXXXX", j[400]; struct stat s; DIR *d; bool ok = false; if (!efi || K.maya || stat(kartu, &s)) return true; const char *nm = strrchr(kartu, '/') + 1; dev[0] = 0; snprintf(j, sizeof j, "/sys/block/%s", nm); d = opendir(j); struct dirent *e;
    while (d && (e = readdir(d))) { char t[32]; if (!strncmp(e->d_name, nm, strlen(nm)) && teks_baca(t, sizeof t, "/sys/block/%s/%s/start", nm, e->d_name) && strtoull(t, NULL, 10) * 512 == efi) snprintf(dev, sizeof dev, "/dev/block/%s", e->d_name); } if (d) closedir(d); if (!dev[0] || !mkdtemp(titik)) return gagal("boot", "partisi EFI"); if (mount(dev, titik, "vfat", MS_NOATIME, "")) { rmdir(titik); return gagal("boot", "mount %s: %s", dev, strerror(errno)); }
    snprintf(j, sizeof j, "%s/EFI/Microsoft/Boot/BCD", titik); u32 n = 0; u8 *b = berkas_baca(j, &n); struct sarang r; char id[80] = "", ks[200]; u16 w[40] = {0}; if (b && !sarang_buka(&r, b, n, waktu_windows()))
    {
        u32 o = sarang_kunci(&r, NOL, "Objects\\{9dea862c-5cdd-4e70-acc1-f32b344d4795}\\Elements\\23000003", false); if (o != NOL && sarang_baca(&r, o, "Element", NULL, w, 78) == 78) { for (int i = 0; i < 38; i++) id[i] = (char)w[i]; snprintf(ks, sizeof ks, "Objects\\%s\\Elements\\16000049", id); u8 v = 0; o = sarang_kunci(&r, NOL, ks, false); ok = o != NOL && sarang_baca(&r, o, "Element", NULL, &v, 1) == 1 && v == 1;
            if (!ok && (o = sarang_kunci(&r, NOL, ks, true)) != NOL && (v = 1) && !sarang_nilai(&r, o, "Element", 3, &v, 1)) { size_t m = sarang_tutup(&r); int f = open(j, O_WRONLY | O_TRUNC | O_CLOEXEC); ok = f >= 0 && write(f, r.b, m) == (ssize_t)m && !fsync(f); if (f >= 0) close(f); fprintf(stderr, "testsigning dinyalakan: %d\n", ok); } } free(r.b);
    }
    free(b); sync(); if (umount(titik)) umount2(titik, MNT_DETACH); rmdir(titik); return ok || gagal("boot", "menu boot Windows di kartu ini tidak dikenal");
}
static bool kerja_driver(const char *kartu, const char *isi)
{
    langkah("driver", 0); if (!buka(kartu, true)) return false; u64 a = 0, n = 0, efi = 0, nefi = 0; bool ok = false; if (!cari_windows(&a, &n, &efi, &nefi)) { gagal("tanpa-windows", "%s", kartu); goto usai; } kartu_wilayah(a, n);
    struct volume *v = nt_buka(true); if (!v) { gagal(errno == EPERM || errno == EOPNOTSUPP ? "belum-ditutup" : "driver", "volume: %s", strerror(errno)); goto usai; } u32 m; u8 *b = nt_baca(v, "/Windows/System32/ntoskrnl.exe", &m); bool arm = b && m > 1024 && b32(b + 60) < m - 6 && b16(b + b32(b + 60) + 4) == 0xAA64; free(b);
    if (!arm) gagal("bukan-arm64", "-"); else { char j[512], t[600]; snprintf(j, sizeof j, "%s/ntfs", isi); int k = nt_salin(v, j, ""); b = k > 0 && cabut_tabel(v, isi) ? nt_baca(v, "/Windows/System32/config/SYSTEM", &m) : NULL; struct sarang s; if (b && !sarang_buka(&s, b, m, waktu_windows())) {
        u32 c = 1, o = sarang_kunci(&s, NOL, "Select", false); if (o != NOL) sarang_baca(&s, o, "Current", NULL, &c, 4);      /* pasang.cmd menghapus layanan ini sendiri */
        snprintf(t, sizeof t, "S|ControlSet%03u\\Services\\YslPasang|Type|dword|16\nS|ControlSet%03u\\Services\\YslPasang|Start|dword|2\nS|ControlSet%03u\\Services\\YslPasang|ErrorControl|dword|0\nS|ControlSet%03u\\Services\\YslPasang|ImagePath|expand|%%SystemRoot%%\\System32\\cmd.exe /c start \"\" /b cmd.exe /c C:\\ysl\\pasang.cmd\nS|ControlSet%03u\\Services\\YslPasang|ObjectName|sz|LocalSystem\n", c, c, c, c, c);
        ok = sarang_setel(&s, t, "S") == 5; size_t z = sarang_tutup(&s); ok = ok && !nt_tulis(v, "/Windows/System32/config/SYSTEM", s.b, (u32)z); free(s.b); } free(b); if (!ok) gagal("driver", "%d berkas, %s", k, strerror(errno)); }
    if (nt_tutup(v)) ok = gagal("driver", "volume tidak bisa ditutup"); ok = ok && periksa();
usai:
    kartu_tutup(); return ok && uji_boot(efi, kartu);
}

/* ---- partisi boot ---- */
static int salin_baca(const char *partisi, const char *ke)
{
    if (kartu_buka(partisi, false)) return perror(partisi), 1; if (K.ukuran > 256u << 20) return fprintf(stderr, "%s terlalu besar\n", partisi), 1; u8 *b = malloc((size_t)K.ukuran); struct stat s; char atas[512]; snprintf(atas, sizeof atas, "%s", ke); char *g = strrchr(atas, '/'); if (g) *g = 0;
    int f = open(ke, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644), r = 1; if (b && f >= 0 && !kartu_baca(0, b, (size_t)K.ukuran) && write(f, b, (size_t)K.ukuran) == (ssize_t)K.ukuran && !fsync(f)) r = 0; else perror(ke); if (f >= 0) { if (g && !stat(atas, &s) && fchown(f, s.st_uid, s.st_gid)) perror("chown"); fchmod(f, 0644); close(f); } if (!r) printf("ukuran=%llu\n", (unsigned long long)K.ukuran); return r;
}
static bool sama(const u8 *a, u32 n) { int f = open(K.jalur, O_RDONLY | O_DIRECT | O_CLOEXEC); if (f < 0) f = open(K.jalur, O_RDONLY | O_CLOEXEC); u8 *b; size_t m = ((size_t)n + 4095) & ~4095ul, s = 0; if (m > K.ukuran) m = (size_t)K.ukuran; if (f < 0 || posix_memalign((void **)&b, 4096, m)) return false; while (s < m) { ssize_t r = pread(f, b + s, m - s, (off_t)s); if (r <= 0) break; s += (size_t)r; } close(f); bool ok = s == m && !memcmp(a, b, n); free(b); return ok; }
static int salin_tulis(const char *partisi, const char *baru, const char *lama)
{
    u32 n, m; char k[256]; struct stat s; if (stat(partisi, &s) || (S_ISBLK(s.st_mode) && !partisi_boot(partisi, k, sizeof k))) return printf("sebab=bukan-boot\n"), 1; u8 *b = berkas_baca(baru, &n), *l = berkas_baca(lama, &m); if (!b || !l) return printf("sebab=berkas\n"), 1; int r = kartu_buka(partisi, true); if (r) return printf("sebab=buka\nrinci=%s\n", strerror(-r)), 1; if (n < 4096 || n > K.ukuran || m > K.ukuran || memcmp(b, "ANDROID!", 8)) return printf("sebab=ukuran\n"), 1;
    if (!sama(l, m)) return printf("sebab=berubah\n"), 1; bool ok = !kartu_tulis(0, b, n) && !kartu_siram(); if (!K.maya) ioctl(K.fd, BLKFLSBUF, 0); if (ok && sama(b, n)) return printf("hasil=baik\n"), 0; ok = !kartu_tulis(0, l, m) && !kartu_siram() && sama(l, m); printf("sebab=tulis\nkembali=%d\n", ok); return 1;
}

static int info(void)
{
    char t[256], q[256]; printf("versi=1\nuid=%d\nperangkat=", getuid()); static const char *const sifat[] = {"ro.product.device", "ro.product.vendor.device", "ro.product.odm.device", "ro.build.product", "ro.product.system.device"}; for (int i = 0; i < 5; i++) { char v[PROP_VALUE_MAX] = ""; __system_property_get(sifat[i], v); printf("%s%s", i ? "," : "", v); } puts(""); if (partisi_boot(NULL, t, sizeof t)) printf("boot=%s\n", t);
    DIR *d = opendir("/sys/block"); struct dirent *e;
    while (d && (e = readdir(d)))
    {
        if (strncmp(e->d_name, "mmcblk", 6) || strchr(e->d_name + 6, 'b') || strchr(e->d_name + 6, 'r') || !teks_baca(t, sizeof t, "/sys/block/%s/device/type", e->d_name) || strcmp(t, "SD")) continue; char nama[64] = "?", ro[8] = "0"; teks_baca(q, sizeof q, "/sys/block/%s/size", e->d_name); teks_baca(nama, sizeof nama, "/sys/block/%s/device/name", e->d_name); teks_baca(ro, sizeof ro, "/sys/block/%s/ro", e->d_name); bool aneh = false; for (char *p = nama; *p; p++) if (*p < 32 || *p > 126) { aneh = true; *p = '?'; }
        printf("kartu=/dev/block/%s\nukuran=%llu\nnama=%s\nterkunci=%s\naneh=%d\n", e->d_name, strtoull(q, NULL, 10) * 512, aneh ? "" : nama, ro, aneh); snprintf(t, sizeof t, "/dev/block/%s", e->d_name); u64 a, n, x, y; if (!kartu_buka(t, false)) { bool w = cari_windows(&a, &n, &x, &y); printf("windows=%d\ngpu=%d\n", w, ada_gpu); kartu_tutup(); } break;
    }
    if (d) closedir(d); return 0;
}

/* su bisa memberi ruang mount milik aplikasinya; volume yang terpasang harus dilihat dari ruang utama */
static void ruang_utama(void) { int f = open("/proc/1/ns/mnt", O_RDONLY | O_CLOEXEC); if (f < 0) return; if (setns(f, CLONE_NEWNS)) fprintf(stderr, "setns: %s\n", strerror(errno)); close(f); }

int main(int argc, char **argv)
{
    ruang_utama();
    if (argc == 2 && !strcmp(argv[1], "info")) return info(); if (argc == 4 && !strcmp(argv[1], "baca")) return salin_baca(argv[2], argv[3]); if (argc == 5 && !strcmp(argv[1], "tulis")) return salin_tulis(argv[2], argv[3], argv[4]);
    if (argc == 3 && !strcmp(argv[1], "esd")) return isi_esd(argv[2]); bool k = argc == 7 && !strcmp(argv[1], "kartu"), d = argc == 5 && !strcmp(argv[1], "driver"); if (!k && !d) return fprintf(stderr, "mesin info | baca | tulis | esd | kartu | driver\n"), 2;
    const char *status = argv[argc - 1]; char j[512]; snprintf(S.berhenti, sizeof S.berhenti, "%s.batal", status); unlink(S.berhenti); S.f = open(status, O_WRONLY | O_CREAT | O_CLOEXEC, 0644); if (S.f < 0) return perror(status), 1; S.mulai = time(NULL); tulis_status(); fchmod(S.f, 0644);
    snprintf(j, sizeof j, "%s.catatan", status); snprintf(catatan, sizeof catatan, "%s", j); fflush(NULL); pid_t p = fork(); if (p < 0) return perror("fork"), 1; if (p) { printf("pid=%d\n", p); return 0; } setsid(); signal(SIGPIPE, SIG_IGN); signal(SIGHUP, SIG_IGN); chdir("/");
    int c = open(j, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644), nol = open("/dev/null", O_RDONLY); if (c >= 0) { fchmod(c, 0644); dup2(c, 1); dup2(c, 2); } if (nol >= 0) dup2(nol, 0); setvbuf(stderr, NULL, _IOLBF, 0); setvbuf(stdout, NULL, _IOLBF, 0); umask(022);
    int bangun = open("/sys/power/wake_lock", O_WRONLY | O_CLOEXEC); if (bangun >= 0) { if (write(bangun, "winysl", 6) != 6) perror("wake_lock"); close(bangun); } pthread_t th; pthread_create(&th, NULL, pelapor, NULL);
    bool ok = k ? kerja_kartu(argv[2], argv[3], atoi(argv[4]), argv[5]) : kerja_driver(argv[2], argv[3]); langkah(ok ? "selesai" : "gagal", 0); S.usai = true; pthread_join(th, NULL); tulis_status();
    bangun = open("/sys/power/wake_unlock", O_WRONLY | O_CLOEXEC); if (bangun >= 0) { if (write(bangun, "winysl", 6) != 6) perror("wake_unlock"); close(bangun); } return !ok;
}
