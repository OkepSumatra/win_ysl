/** @file
  Redmi S2 (ysl): layar penjelasan kalau Windows di kartu SD tidak bisa dijalankan. Dipasang di tempat UEFI Shell, pilihan boot terakhir, yang di HP tanpa keyboard hanya membingungkan.

  Sebelum menyerah, program ini mencoba sendiri: kartu yang tidak terbaca dibaca sekali lagi (driver kartu dari firmware dijalankan ulang), lalu EFI\BOOT\BOOTAA64.EFI di kartu dijalankan.
  Kalau tetap gagal, sebabnya ditulis dengan kalimat biasa di separuh atas layar, dan rinciannya di separuh bawah, jadi satu foto cukup untuk mencari masalahnya.

  Berdiri sendiri: tidak butuh pohon sumber EDK2, dibangun di PC dengan clang (bangun.sh) dan dipasang ke image oleh pasang.py. Tidak menulis apa pun ke kartu atau ke HP.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
typedef unsigned char u8, UINT8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64, UINTN, EFI_STATUS; typedef void *EFI_HANDLE;
#include "../YslTouchDxe/font8x8.inc"
#include "versi.h"
typedef struct { u32 a; u16 b, c; u8 d[8]; } EFI_GUID;
struct media { u32 id; u8 bisa_lepas, ada, partisi, baca_saja, tembolok; u32 blok, rata; u64 akhir; };
struct blok { u64 revisi; struct media *m; void *Reset; EFI_STATUS (*ReadBlocks)(struct blok *, u32 id, u64 lba, UINTN n, void *isi); };
struct berkas { u64 revisi; EFI_STATUS (*Open)(struct berkas *, struct berkas **, const u16 *nama, u64 mode, u64 sifat); EFI_STATUS (*Close)(struct berkas *); void *Delete; EFI_STATUS (*Read)(struct berkas *, UINTN *n, void *isi); void *Write; EFI_STATUS (*GetPosition)(struct berkas *, u64 *); EFI_STATUS (*SetPosition)(struct berkas *, u64); };
struct volume { u64 revisi; EFI_STATUS (*OpenVolume)(struct volume *, struct berkas **akar); };
struct info { u32 versi, lebar, tinggi; }; struct mode { u32 maks, kini; struct info *info; };
struct layar { void *QueryMode, *SetMode; EFI_STATUS (*Blt)(struct layar *, u32 *isi, u32 cara, UINTN sx, UINTN sy, UINTN tx, UINTN ty, UINTN l, UINTN t, UINTN baris); struct mode *mode; };
struct masuk { void *Reset; EFI_STATUS (*ReadKeyStroke)(struct masuk *, u16 tombol[2]); };
struct fv { void *GetAttr, *SetAttr, *ReadFile; EFI_STATUS (*ReadSection)(struct fv *, const EFI_GUID *nama, u8 jenis, UINTN ke, void **isi, UINTN *n, u32 *status); };
typedef struct {
    u8 Hdr[24]; void *RaiseTPL, *RestoreTPL; EFI_STATUS (*AllocatePages)(u32 jenis, u32 memori, UINTN halaman, u64 *alamat); EFI_STATUS (*FreePages)(u64, UINTN); void *GetMemoryMap;
    EFI_STATUS (*AllocatePool)(u32 memori, UINTN n, void **isi); EFI_STATUS (*FreePool)(void *); void *Acara[6], *Protokol[3]; EFI_STATUS (*HandleProtocol)(EFI_HANDLE, const EFI_GUID *, void **); void *Lain[5];
    EFI_STATUS (*LoadImage)(u8 boot, EFI_HANDLE induk, void *jalur, void *isi, UINTN n, EFI_HANDLE *citra); EFI_STATUS (*StartImage)(EFI_HANDLE, UINTN *n, u16 **data); void *Exit; EFI_STATUS (*UnloadImage)(EFI_HANDLE); void *ExitBootServices, *GetNextMonotonicCount;
    EFI_STATUS (*Stall)(UINTN us); EFI_STATUS (*SetWatchdogTimer)(UINTN detik, u64 kode, UINTN n, u16 *data); EFI_STATUS (*ConnectController)(EFI_HANDLE, EFI_HANDLE *, void *, u8 semua); void *Lain2[5];
    EFI_STATUS (*LocateHandleBuffer)(u32 cara, const EFI_GUID *, void *kunci, UINTN *n, EFI_HANDLE **); EFI_STATUS (*LocateProtocol)(const EFI_GUID *, void *daftar, void **);
} EFI_BOOT_SERVICES;
typedef struct { u8 Hdr[24]; void *Lain[10]; void (*ResetSystem)(u32 jenis, EFI_STATUS, UINTN, void *); } EFI_RUNTIME_SERVICES;
typedef struct { u8 Hdr[24]; void *FirmwareVendor; u32 FirmwareRevision; void *Konsol[6]; EFI_RUNTIME_SERVICES *RuntimeServices; EFI_BOOT_SERVICES *BootServices; } EFI_SYSTEM_TABLE;
#define DI(t, m, o) _Static_assert(__builtin_offsetof(t, m) == o, "susunan tabel UEFI")
DI(EFI_BOOT_SERVICES, HandleProtocol, 152); DI(EFI_BOOT_SERVICES, LoadImage, 200); DI(EFI_BOOT_SERVICES, UnloadImage, 224); DI(EFI_BOOT_SERVICES, Stall, 248); DI(EFI_BOOT_SERVICES, ConnectController, 264); DI(EFI_BOOT_SERVICES, LocateProtocol, 320); DI(EFI_RUNTIME_SERVICES, ResetSystem, 104); DI(EFI_SYSTEM_TABLE, BootServices, 96); DI(struct media, akhir, 24);

static const EFI_GUID gBlok = {0x964E5B21, 0x6459, 0x11D2, {0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}}, gVolume = {0x964E5B22, 0x6459, 0x11D2, {0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}}, gJalur = {0x09576E91, 0x6D3F, 0x11D2, {0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}},
    gLayar = {0x9042A9DE, 0x23DC, 0x4A38, {0x96, 0xFB, 0x7A, 0xDE, 0xD0, 0x80, 0x51, 0x6A}}, gMasuk = {0x387477C1, 0x69C7, 0x11D2, {0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}}, gFv = {0x220E73B6, 0x6BDB, 0x4413, {0x84, 0x05, 0xB9, 0x74, 0xB1, 0x08, 0x61, 0x9A}},
    gKartu = {0xD2A7E6B1, 0x58C3, 0x4E0F, {0xA4, 0x6D, 0x93, 0x1C, 0x5B, 0x7E, 0x20, 0x64}} /* jalur perangkat yang dipasang YslSdDxe */, gDriverSd = {0x8E4B2F70, 0x1D6A, 0x4C39, {0x9F, 0x25, 0x6B, 0x0A, 0x7D, 0x13, 0xC5, 0xE8}} /* berkas YslSdDxe di firmware */;
static EFI_BOOT_SERVICES *BS; static EFI_RUNTIME_SERVICES *RT; static EFI_HANDLE saya;

void *memcpy(void *t, const void *s, __SIZE_TYPE__ n) { volatile u8 *a = t; const u8 *b = s; while (n--) *a++ = *b++; return t; }
void *memset(void *t, int v, __SIZE_TYPE__ n) { volatile u8 *a = t; while (n--) *a++ = (u8)v; return t; }
int memcmp(const void *x, const void *y, __SIZE_TYPE__ n) { const u8 *a = x, *b = y; for (; n--; a++, b++) if (*a != *b) return *a - *b; return 0; }

/* ---------------- tulisan ---------------- */
#define KOLOM 44
static char rinci[14][KOLOM + 1]; static u32 n_rinci, n_kol;
static void huruf(char c) { if (n_rinci && n_kol < KOLOM) { rinci[n_rinci - 1][n_kol++] = c; rinci[n_rinci - 1][n_kol] = 0; } }
static void kata(const char *s) { while (*s) huruf(*s++); }
static void baris(const char *s) { if (n_rinci == 14) return; n_rinci++; n_kol = 0; rinci[n_rinci - 1][0] = 0; kata(s); }
static void angka(u64 v) { char t[21]; int n = 0; do t[n++] = (char)('0' + v % 10); while (v /= 10); while (n) huruf(t[--n]); }
static void heksa(u64 v) { int n = 60; while (n && !(v >> n)) n -= 4; for (; n >= 0; n -= 4) huruf("0123456789ABCDEF"[v >> n & 15]); }

static struct layar *layar; static u32 *titik, lebar, tinggi;
static int layar_siap(void) {
    u64 a; if (BS->LocateProtocol(&gLayar, 0, (void **)&layar)) return 0; lebar = layar->mode->info->lebar; tinggi = layar->mode->info->tinggi;
    if (lebar < 720 || tinggi < 1280 || lebar > 4096 || tinggi > 4096 || BS->AllocatePages(0, 4, ((u64)lebar * tinggi * 4 + 4095) / 4096, &a)) { layar = 0; return 0; } titik = (u32 *)a; return 1;
}
static void tulis(u32 x, u32 y, u32 k, u32 warna, const char *s) {
    for (; *s && x + 8 * k <= lebar; s++, x += 8 * k) for (u32 b = 0; b < 8 * k && y + b < tinggi; b++) for (u32 i = 0; i < 8 * k; i++) if (gFont8x8[*s & 127][b / k] >> (i / k) & 1) titik[(u64)(y + b) * lebar + x + i] = warna;
}
static void bersih(u32 y, u32 t) { for (u64 i = (u64)y * lebar; i < (u64)(y + t) * lebar; i++) titik[i] = 0; }
static void kirim(u32 y, u32 t) { layar->Blt(layar, titik + (u64)y * lebar, 2, 0, 0, 0, y, lebar, t, 0); }      /* EfiBltBufferToVideo */

/* ---------------- kartu ---------------- */
static int di_kartu(EFI_HANDLE h) { const u8 *p = 0; return !BS->HandleProtocol(h, &gJalur, (void **)&p) && p && p[0] == 1 && p[1] == 4 && p[2] == 20 && !p[3] && !memcmp(p + 4, &gKartu, 16); }
static struct blok *kartu(EFI_HANDLE *di) {
    UINTN n = 0; EFI_HANDLE *h = 0; struct blok *b = 0, *k = 0; if (BS->LocateHandleBuffer(2, &gBlok, 0, &n, &h)) return 0;
    for (UINTN i = 0; i < n && !k; i++) if (di_kartu(h[i]) && !BS->HandleProtocol(h[i], &gBlok, (void **)&b) && b->m->ada && !b->m->partisi) { k = b; *di = h[i]; }
    BS->FreePool(h); return k;
}
static void driver_lagi(void) {      /* driver yang gagal sudah dibuang UEFI, jadi dimuat lagi dari firmware. Dia menggambar laporannya sendiri di separuh bawah layar */
    UINTN n = 0, m = 0; EFI_HANDLE *h = 0, c = 0; void *isi = 0; u32 s = 0; if (BS->LocateHandleBuffer(2, &gFv, 0, &n, &h)) return;
    for (UINTN i = 0; i < n && !isi; i++) { struct fv *f; if (BS->HandleProtocol(h[i], &gFv, (void **)&f) || f->ReadSection(f, &gDriverSd, 0x10, 0, &isi, &m, &s)) isi = 0; }      /* EFI_SECTION_PE32 */
    BS->FreePool(h); if (!isi) return; if (!BS->LoadImage(0, saya, 0, isi, m, &c)) (void)BS->StartImage(c, 0, 0); BS->FreePool(isi);
}
static u32 l4(const u8 *p) { return p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static u64 l8(const u8 *p) { return l4(p) | (u64)l4(p + 4) << 32; }
static void isi_kartu(struct blok *b) {      /* daftar partisi, untuk rincian */
    static u8 s[34 * 512]; baris("Kartu "); angka((b->m->akhir + 1) / 2048); kata(" MB"); if (b->m->blok != 512 || b->ReadBlocks(b, b->m->id, 0, sizeof s, s)) { kata(", tidak bisa dibaca"); return; }
    if (memcmp(s + 512, "EFI PART", 8)) {
        if (s[510] != 0x55 || s[511] != 0xAA) { kata(", tanpa tabel partisi"); return; } kata(", tabel partisi MBR");
        for (u32 i = 0; i < 4; i++) { const u8 *e = s + 446 + 16 * i; if (!e[4]) continue; baris("  "); angka(i + 1); kata(": jenis "); heksa(e[4]); kata(", "); angka(l4(e + 12) / 2048); kata(" MB"); } return;
    }
    kata(", tabel partisi GPT"); if (l8(s + 512 + 72) != 2 || l4(s + 512 + 84) != 128) return;
    for (u32 i = 0, t = 0; i < 128 && t < 5; i++) { const u8 *e = s + 1024 + 128 * i; u64 a = l8(e + 32), z = l8(e + 40); if (!z || z < a) continue; t++; baris("  "); angka(i + 1); kata(": "); for (u32 j = 0; j < 22 && e[56 + 2 * j]; j++) huruf(e[57 + 2 * j] ? '?' : (char)e[56 + 2 * j]); kata(", "); angka((z - a + 1) / 2048); kata(" MB"); }
}

enum { TAK_TERBACA, TANPA_WINDOWS, RUSAK, BERHENTI };
static u64 ukuran(struct berkas *akar, const u16 *nama, struct berkas **f) { u64 n = 0; if (akar->Open(akar, f, nama, 1, 0)) return ~0ull; if ((*f)->SetPosition(*f, ~0ull) || (*f)->GetPosition(*f, &n) || (*f)->SetPosition(*f, 0)) { (*f)->Close(*f); return ~0ull; } return n; }
static int jalankan(void) {      /* cari berkas boot di kartu lalu jalankan. Kembali hanya kalau gagal */
    static const u16 boot[] = u"\\EFI\\BOOT\\BOOTAA64.EFI", bcd[] = u"\\EFI\\Microsoft\\Boot\\BCD"; static u8 jalur[600];
    UINTN n = 0; EFI_HANDLE *h = 0, c = 0; int sebab = TANPA_WINDOWS; if (BS->LocateHandleBuffer(2, &gVolume, 0, &n, &h)) n = 0;
    for (UINTN i = 0; i < n && sebab == TANPA_WINDOWS; i++) {
        struct volume *v; struct berkas *akar, *f; void *isi = 0; u8 *p = 0; if (!di_kartu(h[i]) || BS->HandleProtocol(h[i], &gVolume, (void **)&v) || v->OpenVolume(v, &akar)) continue;
        u64 m = ukuran(akar, bcd, &f); if (m != ~0ull) { f->Close(f); baris("BCD "); angka(m); kata(" byte"); }
        m = ukuran(akar, boot, &f); if (m == ~0ull) { akar->Close(akar); continue; }
        sebab = RUSAK; baris("BOOTAA64.EFI "); angka(m); kata(" byte"); UINTN k = m; EFI_STATUS r = 1;
        if (m && m < 64u << 20 && !BS->AllocatePool(4, m, &isi) && !(r = f->Read(f, &k, isi)) && k == m && !BS->HandleProtocol(h[i], &gJalur, (void **)&p)) {
            u32 o = 0; while (p[o] != 0x7F && o + (p[o + 2] | p[o + 3] << 8) < 500 && (p[o + 2] | p[o + 3] << 8) >= 4) o += p[o + 2] | p[o + 3] << 8; memcpy(jalur, p, o);      /* jalur partisinya + nama berkas: dari sini Windows tahu dia dijalankan dari disk mana */
            jalur[o] = 4; jalur[o + 1] = 4; jalur[o + 2] = 4 + sizeof boot; jalur[o + 3] = 0; memcpy(jalur + o + 4, boot, sizeof boot); o += 4 + sizeof boot; jalur[o] = 0x7F; jalur[o + 1] = 0xFF; jalur[o + 2] = 4; jalur[o + 3] = 0;
            f->Close(f); akar->Close(akar); f = 0; r = BS->LoadImage(0, saya, jalur, isi, m, &c); BS->FreePool(isi); isi = 0;
            if (!r) { BS->SetWatchdogTimer(300, 0, 0, 0); r = BS->StartImage(c, 0, 0); BS->SetWatchdogTimer(0, 0, 0, 0); sebab = BERHENTI; }
        } else if (!r) r = 0x8000000000000007ull;      /* EFI_DEVICE_ERROR */
        baris(sebab == BERHENTI ? "Windows keluar, kode " : "Tidak bisa dimuat, kode "); heksa(r); if (isi) BS->FreePool(isi); if (f) { f->Close(f); akar->Close(akar); }
    }
    if (h) BS->FreePool(h); return sebab;
}

/* ---------------- layar dan tombol ---------------- */
static const char *const pesan[4][13] = {
    {"Kartu SD tidak terbaca.", "", "Lepas kartunya, pasang lagi,", "lalu tekan tombol Volume.", "", "Masih sama? Coba kartu lain.", 0, "The SD card cannot be read. Take it out,", "insert it again, then press Volume. If it", "stays the same, try another card.", 0},
    {"Belum ada Windows di kartu", "SD ini.", "", "Buat dulu kartunya di", "aplikasi Windows Redmi S2,", "bagian Kartu Windows.", 0, "There is no Windows on this SD card. First", "create the card with the Windows Redmi S2", "app (Windows card).", 0},
    {"Berkas Windows di kartu SD", "ini rusak.", "", "Buat ulang kartunya di", "aplikasi Windows Redmi S2,", "bagian Kartu Windows.", 0, "The Windows files on this SD card are", "damaged. Create the card again with the", "Windows Redmi S2 app (Windows card).", 0},
    {"Windows sudah dimulai dari", "kartu SD, lalu berhenti.", "", "Tekan Volume untuk coba", "lagi. Kalau berulang, buat", "ulang kartunya.", 0, "Windows was started from the SD card and", "stopped again. Press Volume to try again.", "If it keeps happening, recreate the card.", 0}};
static void tampil(int sebab) {
    if (!layar) return; u32 y = 40, b = sebab == TAK_TERBACA ? tinggi / 2 : tinggi; const char *const *s = pesan[sebab]; bersih(0, b);      /* laporan driver kartu di separuh bawah dibiarkan */
    tulis(28, y, 4, 0xFFFFFF, "Windows tidak jalan"); y += 64; for (; *s; s++, y += 34) tulis(28, y, 3, 0xE8E8E8, *s);
    y += 22; for (s++; *s; s++, y += 24) tulis(28, y, 2, 0x9A9AA4, *s);
    y = tinggi / 2 - 214; if (sebab == TAK_TERBACA || sebab == BERHENTI) { tulis(28, y, 3, 0xFFC040, "Volume: coba lagi"); tulis(28, y + 30, 2, 0x9A9AA4, "try again"); } y += 62;
    tulis(28, y, 3, 0xFFC040, "Power: restart HP"); tulis(28, y + 30, 2, 0x9A9AA4, "restart the phone"); tulis(28, y + 80, 2, 0x9A9AA4, "Butuh bantuan? Foto layar ini."); tulis(28, y + 104, 2, 0x9A9AA4, "Need help? Take a photo of this screen.");
    if (sebab != TAK_TERBACA) { y = tinggi / 2 + 10; for (u32 i = 0; i < lebar; i++) titik[(u64)(y - 10) * lebar + i] = 0x404048; tulis(8, y + 10, 2, 0x9A9AA4, "UEFI " VERSI); for (u32 i = 0; i < n_rinci; i++) tulis(8, y + 44 + 26 * i, 2, 0xC8C8D0, rinci[i]); }
    kirim(0, b);
}
static int tombol(void) {      /* 1 volume, 2 daya (Enter di keyboard) */
    UINTN n = 0; EFI_HANDLE *h = 0; int r = 0; if (BS->LocateHandleBuffer(2, &gMasuk, 0, &n, &h)) return 0;
    for (UINTN i = 0; i < n; i++) { struct masuk *m; u16 k[2] = {0, 0}; if (BS->HandleProtocol(h[i], &gMasuk, (void **)&m)) continue; for (int j = 0; j < 32 && !m->ReadKeyStroke(m, k); j++) r |= k[1] == 13 ? 2 : k[0] == 1 || k[0] == 2 || k[0] == 0x80 || k[0] == 0x81 ? 1 : 0; }
    BS->FreePool(h); return r;
}

EFI_STATUS efi_main(EFI_HANDLE citra, EFI_SYSTEM_TABLE *st) {
    saya = citra; BS = st->BootServices; RT = st->RuntimeServices; BS->SetWatchdogTimer(0, 0, 0, 0); (void)layar_siap();
    for (;;) {
        EFI_HANDLE h = 0; int sebab = TAK_TERBACA; n_rinci = 0; struct blok *b = kartu(&h);
        if (layar) { bersih(0, tinggi); tulis(28, 40, 4, 0xFFFFFF, b ? "Mencoba lagi..." : "Membaca kartu SD..."); kirim(0, tinggi); }
        if (!b) { driver_lagi(); b = kartu(&h); }
        if (b) { (void)BS->ConnectController(h, 0, 0, 1); isi_kartu(b); sebab = jalankan(); }
        tampil(sebab); (void)tombol();      /* yang sudah ditekan sebelumnya tidak dihitung */
        for (u32 t = 0;; t++) {
            BS->Stall(50000); int k = tombol(); if (k & 2) RT->ResetSystem(0, 0, 0, 0);
            if (t == 6000) RT->ResetSystem(2, 0, 0, 0);      /* 5 menit tanpa tombol: matikan, supaya baterai tidak habis */
            if (k & 1 && (sebab == TAK_TERBACA || sebab == BERHENTI)) break;
        }
    }
}
