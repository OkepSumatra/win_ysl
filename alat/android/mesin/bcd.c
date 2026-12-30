/* Menu boot Windows (BCD) untuk kartu SD, disusun dari nol: isinya sama dengan yang dibuat bcdboot + bcdedit di aplikasi PC, hanya pengenal disk dan partisinya milik kartu yang sedang dibuat. */
#include "umum.h"
enum { EFI_ = 1, WIN_, TEKS, OBJ, OBJ_SATU, BIT, ANGKA };
struct unsur { const char *objek, *kode; int jenis; const char *isi; u64 v; };
#define SAMBUNG "{23e05e4f-0000-0000-0000-000000000001}"
#define MUAT    "{23e05e50-0000-0000-0000-000000000002}"
#define BOOTMGR "{9dea862c-5cdd-4e70-acc1-f32b344d4795}"
#define GLOBAL  "{7ea2e1ac-2e61-4728-aaa3-896d9d0a9f0e}"
#define MUATSET "{6efb52bf-1766-41db-a6b3-0ee5eff72bd7}"
#define SAMBSET "{1afa9c49-16ab-4a5c-901b-212802da9460}"
#define DEBUG_  "{4636856e-540f-4170-a130-a84776f4c654}"
#define EMS     "{0ce4991b-e6b3-4b16-b23c-5e0d9250e5d9}"
#define BADMEM  "{5189b25c-5558-4bf2-bca4-289b11bd29e2}"
#define HIPER   "{7ff607e0-4395-11db-b0de-0800200c9a66}"
static const struct { const char *objek; u32 jenis; } objek[] = {{EMS, 0x20100000}, {SAMBSET, 0x20200004}, {SAMBUNG, 0x10200004}, {MUAT, 0x10200003}, {DEBUG_, 0x20100000}, {BADMEM, 0x20100000}, {MUATSET, 0x20200003}, {GLOBAL, 0x20100000}, {HIPER, 0x20200003}, {BOOTMGR, 0x10100002}};
static const struct unsur unsur[] = {
    {EMS, "16000020", BIT, 0, 0}, {SAMBSET, "14000006", OBJ, GLOBAL, 0},
    {SAMBUNG, "11000001", WIN_, 0, 0}, {SAMBUNG, "12000002", TEKS, "\\Windows\\system32\\winresume.efi", 0}, {SAMBUNG, "12000004", TEKS, "Windows Resume Application", 0}, {SAMBUNG, "12000005", TEKS, "en-us", 0}, {SAMBUNG, "14000006", OBJ, SAMBSET, 0},
    {SAMBUNG, "16000060", BIT, 0, 1}, {SAMBUNG, "17000077", ANGKA, 0, 0x15000075}, {SAMBUNG, "22000002", TEKS, "\\hiberfil.sys", 0}, {SAMBUNG, "25000008", ANGKA, 0, 1},
    {MUAT, "11000001", WIN_, 0, 0}, {MUAT, "12000002", TEKS, "\\Windows\\system32\\winload.efi", 0}, {MUAT, "12000004", TEKS, "Windows 11", 0}, {MUAT, "12000005", TEKS, "en-us", 0}, {MUAT, "14000006", OBJ, MUATSET, 0},
    {MUAT, "16000009", BIT, 0, 0},                  /* recoveryenabled no */
    {MUAT, "16000048", BIT, 0, 0},                  /* nointegritychecks off */
    {MUAT, "16000049", BIT, 0, 1},                  /* testsigning on: driver bertanda tangan sendiri */
    {MUAT, "16000060", BIT, 0, 1}, {MUAT, "17000077", ANGKA, 0, 0x15000075}, {MUAT, "21000001", WIN_, 0, 0}, {MUAT, "22000002", TEKS, "\\Windows", 0}, {MUAT, "23000003", OBJ_SATU, SAMBUNG, 0}, {MUAT, "25000020", ANGKA, 0, 0},
    {MUAT, "250000c2", ANGKA, 0, 1}, {MUAT, "250000e0", ANGKA, 0, 1},      /* bootstatuspolicy ignoreallfailures */
    {MUAT, "26000091", BIT, 0, 1},                  /* sos on */
    {DEBUG_, "15000011", ANGKA, 0, 4}, {MUATSET, "14000006", OBJ, GLOBAL HIPER, 0}, {GLOBAL, "14000006", OBJ, DEBUG_ EMS BADMEM, 0}, {HIPER, "250000f3", ANGKA, 0, 0}, {HIPER, "250000f4", ANGKA, 0, 1}, {HIPER, "250000f5", ANGKA, 0, 115200},
    {BOOTMGR, "11000001", EFI_, 0, 0}, {BOOTMGR, "12000002", TEKS, "\\EFI\\Microsoft\\Boot\\bootmgfw.efi", 0}, {BOOTMGR, "12000004", TEKS, "Windows Boot Manager", 0}, {BOOTMGR, "12000005", TEKS, "en-us", 0}, {BOOTMGR, "14000006", OBJ, GLOBAL, 0},
    {BOOTMGR, "23000003", OBJ_SATU, MUAT, 0}, {BOOTMGR, "23000006", OBJ_SATU, SAMBUNG, 0}, {BOOTMGR, "24000001", OBJ, MUAT, 0}, {BOOTMGR, "25000004", ANGKA, 0, 3}};      /* tunggu 3 detik */

/* D:P(A;;KRWDSD...;;;BA)(A;;KA;;;SY), pemilik Administrators, kelompok SYSTEM */
static const u8 sd[] = {1, 0, 4, 0x80, 0x48, 0, 0, 0, 0x58, 0, 0, 0, 0, 0, 0, 0, 0x14, 0, 0, 0, 2, 0, 0x34, 0, 2, 0, 0, 0, 0, 0, 0x18, 0, 0x19, 0, 6, 0, 1, 2, 0, 0, 0, 0, 0, 5, 0x20, 0, 0, 0, 0x20, 2, 0, 0, 0, 0, 0x14, 0, 0x3f, 0, 0x0f, 0,
    1, 1, 0, 0, 0, 0, 0, 5, 0x12, 0, 0, 0, 1, 2, 0, 0, 0, 0, 0, 5, 0x20, 0, 0, 0, 0x20, 2, 0, 0, 1, 1, 0, 0, 0, 0, 0, 5, 0x12, 0, 0, 0};

/* dua pengenal contoh diganti pengenal acak kartu ini */
static void nama_objek(char *k, const char *o, const char id[2][39]) { strcpy(k, !strcmp(o, SAMBUNG) ? id[0] : !strcmp(o, MUAT) ? id[1] : o); }

size_t bcd_buat(u8 **keluar, const u8 disk[16], const u8 efi[16], const u8 windows[16], const u8 acak[32], u64 waktu)
{
    struct sarang s; char id[2][39], k[160], o[39]; u32 satu = 1; if (sarang_baru(&s, "\\EFI\\Microsoft\\Boot\\BCD", sd, sizeof sd, waktu)) return 0;
    for (int i = 0; i < 2; i++) { const u8 *a = acak + 16 * i; snprintf(id[i], 39, "{%02x%02x%02x%02x-%02x%02x-4%01x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x}", a[0], a[1], a[2], a[3], a[4], a[5], a[6] & 15, a[7], 0x80 | (a[8] & 0x3F), a[9], a[10], a[11], a[12], a[13], a[14], a[15]); }
    u16 nk[12]; for (int i = 0; i < 12; i++) nk[i] = (u8)"BCD00000001"[i]; u32 d = sarang_kunci(&s, NOL, "Description", true); if (d == NOL || sarang_nilai(&s, d, "KeyName", 1, nk, 24) || sarang_nilai(&s, d, "System", 4, &satu, 4) || sarang_nilai(&s, d, "FirmwareModified", 4, &satu, 4)) goto gagal;
    for (size_t i = 0; i < sizeof objek / sizeof *objek; i++) { nama_objek(o, objek[i].objek, id); snprintf(k, sizeof k, "Objects\\%s\\Description", o); d = sarang_kunci(&s, NOL, k, true); if (d == NOL || sarang_nilai(&s, d, "Type", 4, &objek[i].jenis, 4)) goto gagal; snprintf(k, sizeof k, "Objects\\%s\\Elements", o); if (sarang_kunci(&s, NOL, k, true) == NOL) goto gagal; }
    for (size_t i = 0; i < sizeof unsur / sizeof *unsur; i++)
    {
        const struct unsur *u = unsur + i; u8 b[512] = {0}; u32 n = 0, tipe = 3; u16 *w = (u16 *)b; nama_objek(o, u->objek, id); snprintf(k, sizeof k, "Objects\\%s\\Elements\\%s", o, u->kode); d = sarang_kunci(&s, NOL, k, true); if (d == NOL) goto gagal;
        if (u->jenis == EFI_ || u->jenis == WIN_) { b[16] = 6; b[24] = 0x48; memcpy(b + 32, u->jenis == EFI_ ? efi : windows, 16); memcpy(b + 56, disk, 16); n = 88; }
        else if (u->jenis == TEKS) { tipe = 1; for (const char *p = u->isi; ; p++) { w[n++] = (u8)*p; if (!*p) break; } n *= 2; }
        else if (u->jenis == OBJ || u->jenis == OBJ_SATU) { tipe = u->jenis == OBJ ? 7 : 1; for (const char *p = u->isi; *p; p += 38) { char q[39]; memcpy(q, p, 38); q[38] = 0; nama_objek(o, q, id); for (int j = 0; j < 39; j++) w[n++] = (u8)o[j]; } if (tipe == 7) w[n++] = 0; n *= 2; }
        else if (u->jenis == BIT) { b[0] = (u8)u->v; n = 1; } else { t64(b, u->v); n = 8; }
        if (sarang_nilai(&s, d, "Element", tipe, b, n)) goto gagal;
    }
    *keluar = s.b; return sarang_tutup(&s);
gagal:
    free(s.b); return 0;
}
