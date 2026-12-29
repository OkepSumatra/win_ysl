/* Menu "Android atau Windows" yang disisipkan alat/buat_dualboot.py ke dalam boot.img Android. Jalan sebelum kernel; kernel, ramdisk dan device tree sudah ditaruh bootloader di RAM.
   Android: layar, pin dan register dikembalikan, lalu kernel jalan seperti tanpa menu. Windows: UEFI ditaruh di tempatnya, daya dan kecepatan CPU disiapkan, lalu BootShim.
   MMU dan cache data mati, jadi yang ditulis langsung sampai ke RAM. Warna hanya abu-abu: semua byte satu titik sama, jadi benar di format layar 16, 24 maupun 32 bit. */
#include "../inti/inti.h"
typedef u8 UINT8;
#include "../YslTouchDxe/font8x8.inc"
int buka_daya(void); int buka_cpu(void); int diamkan_interupsi(void);
enum { TUNGGU = 10, INGAT = 0x8D };          /* 0x88D: byte cadangan chip daya, tidak dipakai bootloader; bertahan saat restart, hilang kalau baterai dilepas */
#define FD      0x9C000000ull
#define FD_N    0x02000000ull
#define DTB     0x3400000u                   /* sesudah awal RAM: tempat bootloader menaruh device tree Android, dan yang disisihkan UEFI untuk miliknya */
#define LOGO    0xA0400000ull                /* salinan gambar bootloader, dikembalikan kalau Android yang dipilih */
#define R(a)    h_peta(a, 4)
#define PIN     0x01055000u                  /* volume naik, GPIO 85 */
struct muatan { u32 tanda, nfd, ndtb, nasli; u64 jumlah; u32 kode[2], ram, seri; };      /* nasli dan kode = panjang dan dua instruksi pertama kernel asli, supaya menu bisa dilepas lagi; ram dan seri = letak daftar RAM dan nomor seri di dalam device tree UEFI. Mulai byte 64: BootShim 0x110 byte, isi FD, device tree; semuanya rata 16 byte */
#define TANDA   0x574C5359u
extern const u8 _muatan[];

void h_log(const char *f, ...) { (void)f; }
u64 h_waktu(void) { u64 t; __asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(t)); return t * 10 / 192; }
__attribute__((noinline)) void h_tunda(u32 us) { u64 b = h_waktu() + us; while (h_waktu() < b) {} }
void *h_peta(u64 f, u32 n) { (void)n; return (void *)f; }
void *memcpy(void *t, const void *s, __SIZE_TYPE__ n) { u8 *a = t; const u8 *b = s; while (n--) *a++ = *b++; return t; }
void *memset(void *t, int v, __SIZE_TYPE__ n) { u8 *a = t; while (n--) *a++ = (u8)v; return t; }
int memcmp(const void *x, const void *y, __SIZE_TYPE__ n) { const u8 *a = x, *b = y; for (; n--; a++, b++) if (*a != *b) return *a - *b; return 0; }
__attribute__((noinline)) void isi16(u64 t, u64 v, u64 n) { for (u64 b = t + n; t < b; t += 16) __asm__ volatile("stp %1, %1, [%0]" :: "r"(t), "r"(v) : "memory"); }
__attribute__((noinline)) void salin16(u64 t, u64 s, u64 n) { for (u64 b = t + n; t < b; t += 16, s += 16) { u64 x, y; __asm__ volatile("ldp %0, %1, [%2]\n stp %0, %1, [%3]" : "=&r"(x), "=&r"(y) : "r"(s), "r"(t) : "memory"); } }
__attribute__((noinline)) u64 jumlah8(u64 a, u64 n) { u64 j = 0; for (u64 b = a + n; a < b; a += 8) j = (j << 1 | j >> 63) + *(const volatile u64 *)a; return j; }

/* ---- layar: persis seperti yang sedang ditampilkan bootloader */
static struct { u64 dasar, isi; u32 baris, byte, lebar; } layar;
static int layar_siap(void) {
    static const u32 pipa[3] = {0x01A15000, 0x01A05000, 0x01A25000};
    if (!(rd(R(0x0184D078)) >> 31) || rd(R(0x0184D07C)) >> 31) return 0;      /* daya dan clock pengendali layar */
    for (int i = 0; i < 3; i++) {
        u32 a = rd(R(pipa[i] + 0x14)), u = rd(R(pipa[i] + 4)); if (!a) continue;
        layar.dasar = a; layar.baris = rd(R(pipa[i] + 0x24)) & 0xFFFF; layar.byte = (rd(R(pipa[i] + 0x30)) >> 9 & 3) + 1; layar.lebar = u & 0xFFFF; layar.isi = (u64)layar.baris * (u >> 16);
        return a >= 0x80000000u && !(a & 15) && !(layar.baris & 15) && !(layar.isi & 15) && layar.isi <= 0x800000 && layar.byte > 1 && layar.lebar >= 720 && layar.lebar * layar.byte <= layar.baris && u >> 16 >= 1280;
    }
    return 0;
}
__attribute__((noinline)) void kotak(u32 x, u32 y, u32 l, u32 t, u32 abu) {      /* x dan l kelipatan 4 titik */
    for (u32 b = y; b < y + t; b++) { volatile u32 *p = (volatile u32 *)(layar.dasar + b * layar.baris + x * layar.byte); for (u32 i = 0; i < l * layar.byte / 4; i++) p[i] = abu * 0x01010101u; }
}
static void tulisan(u32 y, u32 k, const char *s, u32 abu) {   /* di tengah; k = 4 atau 8 */
    u32 n = 0; while (s[n]) n++;
    for (u32 x = (layar.lebar - n * 8 * k) / 2 & ~3u; *s; s++, x += 8 * k)
        for (u32 b = 0; b < 8; b++) for (u32 i = 0; i < 8; i++) if (gFont8x8[*s & 127][b] >> i & 1) kotak(x + i * k, y + b * k, k, k, abu);
}
static void pilihan(int no, int terpilih) {
    u32 y = no ? 640 : 360; kotak(40, y, 640, 240, terpilih ? 0xFF : 0x28); tulisan(y + 88, 8, no ? "Windows" : "Android", terpilih ? 0 : 0xA0);
}
static void hitungan(u32 d) {
    char t[24] = "Mulai dalam "; u32 n = 12; if (d > 9) t[n++] = (char)('0' + d / 10); t[n++] = (char)('0' + d % 10); memcpy(t + n, " detik", 7); kotak(0, 1120, 720, 32, 0); tulisan(1120, 4, t, 0xFF);
}

/* ---- tombol */
static int pon;
static int tombol(void) { int p = spmi_baca(pon, 0x10); return (rd(R(PIN + 4)) & 1 ? 0 : 1) | (p > 0 ? (p & 2) | (p & 1) << 2 : 0); }      /* 1 naik, 2 turun, 4 daya */

__attribute__((noinline)) u32 cari(const u8 *d, u32 n, const char *s) { u32 m = 0; while (s[m]) m++; for (u32 i = 0; i + m <= n; i++) if (d[i] == (u8)s[0] && !memcmp(d + i, s, m)) return i + m; return 0; }      /* letak tepat sesudah teksnya, 0 = tidak ada */
static u32 panjang_dtb(const u8 *d) {
    if (d[0] != 0xD0 || d[1] != 0x0D || d[2] != 0xFE || d[3] != 0xED) return 0;
    u32 n = (u32)d[4] << 24 | d[5] << 16 | d[6] << 8 | d[7]; return n > 0x200000 ? 0x200000 : n;
}
static int tanpa_menu(const u8 *d) {         /* HP mati yang dicolok pengecas, atau alarm: langsung Android */
    u32 n = panjang_dtb(d); return cari(d, n, "androidboot.mode=charger") || cari(d, n, "androidboot.alarmboot=true");
}
static u32 seri_hp(const u8 *d, u8 t[16]) {  /* nomor seri HP ini, dari baris perintah yang disusun bootloader untuk Android. Windows memakainya sebagai nomor seri perangkat */
    u32 n = panjang_dtb(d), a = cari(d, n, "androidboot.serialno="), j = 0; memset(t, 0, 16); if (!a) return 0;
    for (; j < 16 && a + j < n; j++) { u8 c = d[a + j]; if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) break; t[j] = c; }
    return j;
}

/* ---- RAM: bootloader menulis daftarnya ke node "memory" di device tree Android. Tabel UEFI mengenal dua varian Redmi S2, dan keduanya berakhir di 4 GiB: 4 GB mulai 0x10000000, 3 GB mulai 0x40000000. */
static u32 be(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u64 sel(const u8 *p, u32 n) { return n == 2 ? (u64)be(p) << 32 | be(p + 4) : be(p); }
static int nama(const u8 *p, const u8 *batas, const char *s) { do { if (p >= batas || *p != (u8)*s) return 0; p++; } while (*s++); return 1; }
__attribute__((noinline)) u64 ram_mulai(const u8 *d, u32 maks, int *banyak) {      /* awal RAM yang tersambung terus sampai 4 GiB; 4 GiB = tidak ada */
    u64 r[16][2], ujung = 1ull << 32; int n = 0, dalam = 0, memori = 0; u32 ka = 2, ku = 1; *banyak = 0;
    if (be(d) != 0xD00DFEED) return ujung;
    u32 uk = be(d + 4), st = be(d + 8), ss = be(d + 12); if (uk > maks || st >= uk || ss >= uk || st & 3) return ujung;
    const u8 *b = d + uk;
    for (u32 p = st; p + 4 <= uk;) {
        u32 t = be(d + p); p += 4;
        if (t == 1) { memori = ++dalam == 2 && uk - p > 6 && !memcmp(d + p, "memory", 6) && (!d[p + 6] || d[p + 6] == '@'); while (p < uk && d[p]) p++; p = (p + 4) & ~3u; }
        else if (t == 2) { memori = 0; if (--dalam < 1) break; }
        else if (t == 3) {
            if (uk - p < 8) break;
            u32 m = be(d + p), q = be(d + p + 4); const u8 *v = d + p + 8; if (m > uk - p - 8 || q >= uk - ss) break;
            const u8 *s = d + ss + q; p = (p + 8 + m + 3) & ~3u;
            if (dalam == 1 && m == 4 && nama(s, b, "#address-cells")) ka = be(v);
            if (dalam == 1 && m == 4 && nama(s, b, "#size-cells")) ku = be(v);
            if (memori && nama(s, b, "reg") && ka - 1 < 2 && ku - 1 < 2) for (u32 i = 0, l = 4 * (ka + ku); i + l <= m && n < 16; i += l) { r[n][0] = sel(v + i, ka); r[n][1] = r[n][0] + sel(v + i + 4 * ka, ku); if (r[n][1] > r[n][0]) n++; }
        } else if (t != 4) break;
    }
    *banyak = n;
    for (int lagi = 1; lagi;) { lagi = 0; for (int i = 0; i < n; i++) if (r[i][0] < ujung && r[i][1] >= ujung) { ujung = r[i][0]; lagi = 1; } }
    return ujung;
}
static u32 ram_uefi(const u8 *dtb) {         /* awal RAM menurut tabel UEFI yang cocok; 0 = susunannya tidak dikenal, jadi Windows tidak dijalankan */
    int n; u64 a = ram_mulai(dtb, 0x200000, &n), letak = (u64)dtb - DTB;
    if (a <= 0x10000000) return 0x10000000;
    if (a <= 0x40000000) return 0x40000000;
    if (letak == 0x10000000) return 0x10000000;      /* bootloader sendiri memakai RAM di sana, jadi ini 4 GB; terbukti di HP */
    return !n && letak == 0x40000000 ? 0x40000000 : 0;
}
static int menu(int pilih) {                 /* 0 = Android, 1 = Windows */
    int stabil = tombol(), calon = stabil, kali = 0; u32 tampil = TUNGGU;
    isi16(layar.dasar, 0, layar.isi); tulisan(220, 4, "Pilih sistem", 0xFF); pilihan(0, !pilih); pilihan(1, pilih);
    tulisan(940, 4, "Volume: pindah", 0xA0); tulisan(996, 4, "Power: mulai", 0xA0); hitungan(tampil);
    for (u64 batas = h_waktu() + TUNGGU * 1000000ull;;) {
        h_tunda(10000); wr(R(0x0B017004), 1); int t = tombol(), baru = 0;      /* pengawas macet, kalau bootloader menyalakannya */
        if (t != calon) { calon = t; kali = 0; } else if (t != stabil && ++kali == 3) { baru = t & ~stabil; stabil = t; }      /* yang sudah ditekan sejak awal tidak dihitung */
        if (baru & 4) return pilih;
        if (baru & 3) { pilih = !(baru & 1); pilihan(0, !pilih); pilihan(1, pilih); batas = h_waktu() + TUNGGU * 1000000ull; }
        u64 kini = h_waktu(); if (kini >= batas) return pilih;
        u32 d = (u32)((batas - kini + 999999) / 1000000); if (d != tampil) hitungan(tampil = d);
    }
}
static u32 windows(const u8 *dtb, u32 ram, int ingat) {      /* alamat device tree untuk UEFI; 0 = isinya rusak, belum ada yang diubah */
    const struct muatan *m = (const void *)_muatan; u64 isi = (u64)_muatan + 64 + 0x110; if (m->tanda != TANDA) return 0;
    salin16(FD, isi, m->nfd); isi16(FD + m->nfd, ~0ull, FD_N - m->nfd); sinkron(); if (jumlah8(FD, m->nfd) != m->jumlah) return 0;
    (void)buka_daya(); (void)buka_cpu(); if (ingat != 'W') (void)spmi_tulis(pon, INGAT, 'W');
    u8 seri[16]; u32 d = ram + DTB, n = seri_hp(dtb, seri); salin16(d, isi + m->nfd, m->ndtb);      /* menimpa device tree Android, jadi paling akhir */
    if (n) memcpy((u8 *)(u64)(d + m->seri), seri, 16);
    wr(R(d + m->ram + 4), __builtin_bswap32(ram)); wr(R(d + m->ram + 12), __builtin_bswap32(0x80000000u - ram)); sinkron();      /* RAM di bawah 2 GiB; 2 GiB di atasnya sama di kedua varian */
    int i = diamkan_interupsi(); if (i) { char t[] = "Interupsi 0000"; for (int j = 13, a = i - 1; j > 9; j--, a /= 10) t[j] = (char)('0' + a % 10); tulisan(760, 4, t, 0xFF); h_tunda(3000000); }      /* tidak pernah terjadi, kecuali ada yang belum kita kenal */
    return d;
}
u32 pemilih(const u8 *dtb) {                 /* 0 = Android, selain itu Windows: alamat device tree untuk UEFI */
    if (tanpa_menu(dtb) || !layar_siap()) return 0;
    u32 pin = rd(R(PIN)); pin_atur(85, 3); pon = spmi_siap(0, 8); h_tunda(1000); salin16(LOGO, layar.dasar, layar.isi);
    int ingat = spmi_baca(pon, INGAT), pilih = menu(ingat == 'W');
    if (pilih) {
        u32 ram = ram_uefi(dtb), d = 0; isi16(layar.dasar, 0, layar.isi); tulisan(704, 4, "Memulai Windows", 0xFF); if (ram && (d = windows(dtb, ram, ingat))) return d;
        tulisan(760, 4, ram ? "Isinya rusak" : "RAM belum didukung", 0xFF); h_tunda(3000000);
    }
    if (ingat == 'W') (void)spmi_tulis(pon, INGAT, 0);
    salin16(layar.dasar, LOGO, layar.isi); wr(R(PIN), pin); sinkron(); return 0;
}
