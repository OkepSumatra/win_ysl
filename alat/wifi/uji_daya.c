/* Uji di PC: permintaan tegangan ke prosesor daya (RPM) lewat wifi.c dan inti.c yang asli, dengan RPM tiruan.
   Tiruannya seperti yang asli: baru bangun 150 mikrodetik sesudah diketuk, hanya bereaksi pada PERUBAHAN yang sempat ia lihat, dan baru mau membuka lagi sesudah pernah melihat 0.
   Kelakuan ini disalin dari catatan uji_rpm.img di HP, 29 Des 19.07: 4 lalu 2 tanpa 0 yang terlihat = berhenti di 1, dan 2-0-1-2 tanpa jeda = tidak ada perubahan. */
#include "wifi.c"
int printf(const char *, ...); int vprintf(const char *, __builtin_va_list); void exit(int);
static u32 mem[0x400], ketuk; static u64 waktu; static int rinci, salah, cacat_tutup, bisu;
static u64 bangun; static struct { u32 keadaan, lihat, kepala, ekor, n, rusak; struct { u32 jenis, id, nyala, kali; } suara[8]; } R = {.keadaan = 4, .lihat = 0};
#define T(f) mem[f]
#define L(f) mem[11 + (f)]
enum { KE = 0, EK = 9, KP = 10 };
void h_log(const char *f, ...) { if (!rinci) return; __builtin_va_list v; __builtin_va_start(v, f); printf("    "); vprintf(f, v); __builtin_va_end(v); }
u64 h_waktu(void) { return waktu; }
static u32 ambil(u32 o) { return mem[0x200 + ((R.ekor + o) & 1023) / 4]; }
static void balas(const u32 *p, u32 n) { u32 kep[5] = {n}; for (u32 i = 0; i < 20 + n; i += 4) { mem[0x300 + R.kepala / 4] = i < 20 ? kep[i / 4] : p[i / 4 - 5]; R.kepala = (R.kepala + 4) & 1023; } L(KP) = R.kepala; }
static void rpm_tiruan(void) {
    if (!ketuk || bisu) return; if (!bangun) bangun = waktu + 150; if (waktu < bangun) return;
    bangun = 0; ketuk = 0; u32 s = T(KE), dulu = R.lihat; R.lihat = s;
    if (s != dulu) {
        if (R.keadaan == 2 && s != 2) { if (!cacat_tutup) L(KE) = R.keadaan = 4; return; }
        if (R.keadaan != 2 && (s == 1 || s == 2)) { if (dulu == 0 || (dulu == 1 && s == 2 && R.keadaan == 1)) { if (dulu == 0) { R.kepala = R.ekor = 0; L(KP) = 0; T(EK) = 0; } L(KE) = R.keadaan = s; } else L(KE) = R.keadaan = 1; }
    }
    if (R.keadaan != 2) return;
    for (;;) {
        u32 ada = (T(KP) - R.ekor) & 1023, n = ambil(0); if (ada < 20) break; if (n < 24 || n > 200 || n & 3 || ada < 20 + n) { R.rusak++; break; }
        u32 q[50]; for (u32 i = 0; i < n; i += 4) q[i / 4] = ambil(20 + i); R.ekor = (R.ekor + 20 + n) & 1023; T(EK) = R.ekor;
        int baik = q[0] == 0x00716572 && q[1] == n - 8 && q[6] == n - 28 && q[4 + 3] != 0; u32 a[8] = {0, 0, 0x2367736D, 4, q[2], 0x00727265, 0}; balas(a, baik ? 20 : 28); if (!baik) { R.rusak++; continue; }
        R.n++; u32 i = 0; while (i < 7 && R.suara[i].kali && (R.suara[i].jenis != q[4] || R.suara[i].id != q[5])) i++; R.suara[i].jenis = q[4]; R.suara[i].id = q[5]; R.suara[i].nyala = q[9]; R.suara[i].kali++;
    }
}
void h_tunda(u32 us) { while (us) { u32 d = us < 50 ? us : 50; waktu += d; us -= d; rpm_tiruan(); } }
void *h_peta(u64 f, u32 n) { return f == 0x60000 && n == 0x1000 ? (void *)mem : f == 0x0B011008 ? (void *)&ketuk : NULL; }
void *h_ram(u64 f, u32 n) { (void)f; (void)n; return NULL; }
void h_lepas(void *p, u32 n) { (void)p; (void)n; }
void *h_ram_dma(u32 n, u64 *f) { (void)n; *f = 0; return NULL; }
void h_smc(u64 r[8]) { (void)r; }
u64 h_genting(void) { return 0; }
void h_santai(u64 t) { (void)t; }
void h_dunia(int m) { (void)m; }
#define HARUS(x) do { if (!(x)) { printf("SALAH baris %d: %s\n", __LINE__, #x); salah++; } } while (0)
static u32 nyala(u32 id) { for (int i = 0; i < 8; i++) if (R.suara[i].jenis == LDOA && R.suara[i].id == id) return R.suara[i].nyala; return 99; }
static void sekali(void) {      /* satu kali radio dinyalakan lalu dimatikan: tiap permintaan sampai tepat sekali dan tidak ada yang rusak */
    u32 a = R.n, k = R.rusak; HARUS(daya(1) == 0); HARUS(R.n == a + 6 && R.rusak == k); HARUS(nyala(7) == 1 && nyala(19) == 1 && nyala(9) == 1 && nyala(5) == 1);
    a = R.n; HARUS(daya(0) == 0); HARUS(R.n == a + 3 && R.rusak == k); HARUS(nyala(7) == 0 && nyala(19) == 0 && nyala(9) == 0 && nyala(5) == 1);
}
static void driver_baru(void) { memset(&rpm, 0, sizeof rpm); rpm_no = 0; }
int main(int n, char **v) {
    (void)v; rinci = n > 1; T(KE) = 0; L(KE) = 4;
    for (int i = 0; i < 20; i++) sekali();                                                                       /* driver yang sama, berkali-kali */
    for (int i = 0; i < 300 && !salah; i++) { driver_baru(); sekali(); if (i % 3 == 0) sekali(); u32 b = (u32)(i * 7 % 13); while (b--) rpm_minta(LDOA, 7, SWEN, 0, UV, 1800000, MA, 0); }      /* driver diganti di segala letak antrean */
    driver_baru(); sekali(); rpm_minta(LDOA, 7, SWEN, 0, 0, 0, 0, 0); T(KP) = 0; L(EK) = 0; h_tunda(100); driver_baru(); sekali();                                                           /* jalur sudah dirusak driver lama */
    u32 a = R.n; u64 m = waktu; driver_baru(); cacat_tutup = 1; HARUS(daya(1) != 0); HARUS(R.n == a && waktu - m < 8000000); cacat_tutup = 0;                                               /* RPM tidak mau menutup: gagal rapi, tidak mengirim apa pun */
    driver_baru(); sekali(); m = waktu; driver_baru(); bisu = 1; HARUS(daya(1) != 0); HARUS(waktu - m < 8000000); bisu = 0; driver_baru(); sekali();                                          /* RPM diam, lalu pulih */
    printf("%s: %d permintaan diterima RPM tiruan, %d rusak\n", salah ? "GAGAL" : "SEMUA LULUS", R.n, R.rusak); return salah != 0;
}
