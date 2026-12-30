/* Partisi EFI: FAT32 dari nol dengan susunan yang sama seperti buatan diskpart (gugus 4 KiB, data mulai di 4 MiB). Semua berkas berurutan, jadi hasilnya satu potong yang tinggal ditulis. */
#include "umum.h"
#include <ctype.h>
#include <strings.h>
#define DATA 8192u                         /* sektor pertama data */
#define GUGUS 8u
struct simpul { char nama[200], pendek[12]; bool folder, panjang; int induk; const u8 *isi; u32 n, gugus, jml, ujung; };

static bool wajar(const char *n)      /* sudah berbentuk 8.3 huruf besar */
{
    size_t p = strlen(n); const char *t = strrchr(n, '.'); size_t a = t ? (size_t)(t - n) : p, e = t ? p - a - 1 : 0; if (!a || a > 8 || e > 3 || (t && !e) || (t && memchr(n, '.', a))) return false;
    for (; *n; n++) if (!(isupper((u8)*n) || isdigit((u8)*n) || *n == '.' || strchr("$%'-_@~`!(){}^#&", *n))) return false; return true;
}
static void pendekkan(struct simpul *s, int jml, int i)      /* nama 8.3, unik di foldernya */
{
    struct simpul *x = s + i; char a[9] = "", e[4] = ""; int na = 0, ne = 0; const char *t = strrchr(x->nama, '.'); x->panjang = !wajar(x->nama);
    for (const char *p = x->nama; *p && p != t; p++) if (na < 8 && *p != ' ' && *p != '.') a[na++] = (char)(isalnum((u8)*p) || strchr("$%'-_@~`!(){}^#&", *p) ? toupper((u8)*p) : '_');
    for (const char *p = t ? t + 1 : ""; *p && ne < 3; p++) if (*p != ' ') e[ne++] = (char)(isalnum((u8)*p) || strchr("$%'-_@~`!(){}^#&", *p) ? toupper((u8)*p) : '_');
    for (int no = x->panjang ? 1 : 0; ; no++)
    {
        char k[12], u[9] = ""; if (no) snprintf(u, sizeof u, "~%d", no); int nu = (int)strlen(u), pakai = na + nu > 8 ? 8 - nu : na; memset(k, ' ', 11); k[11] = 0; memcpy(k, a, (size_t)pakai); memcpy(k + pakai, u, (size_t)nu); memcpy(k + 8, e, (size_t)ne);
        int j = 0; while (j < jml && !(j != i && s[j].induk == x->induk && s[j].pendek[0] && !memcmp(s[j].pendek, k, 11))) j++; if (j == jml || !no) { memcpy(x->pendek, k, 12); return; }
    }
}
static u32 entri(const struct simpul *x) { return x->panjang ? 1 + ((u32)strlen(x->nama) + 12) / 13 : 1; }
static u8 *tulis_entri(u8 *e, const char *pendek, u8 sifat, u32 gugus, u32 n, u16 tanggal, u16 jam) { memcpy(e, pendek, 11); e[11] = sifat; t16(e + 14, jam); t16(e + 16, tanggal); t16(e + 18, tanggal); t16(e + 20, (u16)(gugus >> 16)); t16(e + 22, jam); t16(e + 24, tanggal); t16(e + 26, (u16)gugus); t32(e + 28, n); return e + 32; }
static u8 *daftar(u8 *e, const struct simpul *x, u16 tanggal, u16 jam)
{
    if (x->panjang)
    {
        static const u8 letak[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30}; u32 m = (u32)strlen(x->nama), b = (m + 12) / 13; u8 c = 0; for (int i = 0; i < 11; i++) c = (u8)((c & 1) << 7 | c >> 1) + (u8)x->pendek[i];
        for (u32 q = b; q; q--) { e[0] = (u8)(q | (q == b ? 0x40 : 0)); e[11] = 0x0F; e[13] = c; for (u32 i = 0; i < 13; i++) { u32 p = (q - 1) * 13 + i; t16(e + letak[i], p < m ? (u8)x->nama[p] : p == m ? 0 : 0xFFFF); } e += 32; }
    }
    return tulis_entri(e, x->pendek, x->folder ? 0x10 : 0x20, x->gugus, x->folder ? 0 : x->n, tanggal, jam);
}

size_t fat_buat(u8 **keluar, u32 sektor, u32 di_depan, const struct berkas *b, int n, const char *label, u32 seri, u16 tanggal, u16 jam)
{
    int kap = 1 + n * 4, jml = 1; struct simpul *s = calloc((size_t)kap, sizeof *s); if (!s) return 0; s[0].folder = true; s[0].induk = -1;
    for (int i = 0; i < n; i++)
    {
        int di = 0; const char *p = b[i].jalur;
        while (1)
        {
            size_t m = strcspn(p, "/"); bool akhir = !p[m]; if (!m || m >= sizeof s->nama) goto gagal; int j = 1; while (j < jml && !(s[j].induk == di && strlen(s[j].nama) == m && !strncasecmp(s[j].nama, p, m))) j++;
            if (j == jml) { if (jml == kap) goto gagal; memcpy(s[j].nama, p, m); s[j].induk = di; s[j].folder = !akhir; s[j].isi = b[i].isi; s[j].n = akhir ? b[i].n : 0; jml++; } else if (akhir || !s[j].folder) goto gagal;      /* berkas kembar */
            di = j; if (akhir) break; p += m + 1;
        }
    }
    for (int i = 1; i < jml; i++) pendekkan(s, jml, i);
    u32 gugus = 2, total = (sektor - DATA) / GUGUS; for (int i = 0; i < jml; i++) if (s[i].folder) { u32 e = i ? 2 : 1; for (int j = 1; j < jml; j++) if (s[j].induk == i) e += entri(s + j); s[i].n = 32 * (e + 1); }
    for (int i = 0; i < jml; i++) { s[i].jml = (s[i].n + 4095) / 4096; s[i].gugus = s[i].jml ? gugus : 0; gugus += s[i].jml; }
    u32 fat = ((total + 2) * 4 + 511) / 512, cadangan = DATA - 2 * fat; if (total < 65525 || gugus - 2 > total) goto gagal; size_t nh = ((size_t)DATA + (size_t)(gugus - 2) * GUGUS) * 512; u8 *h = calloc(1, nh); if (!h) goto gagal;
    u8 lb[11]; memset(lb, ' ', 11); memcpy(lb, label, strlen(label) < 11 ? strlen(label) : 11);
    u8 *v = h; memcpy(v, "\xEB\x58\x90MSDOS5.0", 11); t16(v + 11, 512); v[13] = GUGUS; t16(v + 14, (u16)cadangan); v[16] = 2; v[21] = 0xF8; t16(v + 24, 63); t16(v + 26, 255); t32(v + 28, di_depan); t32(v + 32, sektor); t32(v + 36, fat); t32(v + 44, 2); t16(v + 48, 1); t16(v + 50, 6);
    v[64] = 0x80; v[66] = 0x29; t32(v + 67, seri); memcpy(v + 71, lb, 11); memcpy(v + 82, "FAT32   ", 8); v[90] = 0xEB; v[91] = 0xFE; v[510] = 0x55; v[511] = 0xAA;
    u8 *f = h + 512; memcpy(f, "RRaA", 4); memcpy(f + 484, "rrAa", 4); t32(f + 488, total - (gugus - 2)); t32(f + 492, gugus); f[510] = 0x55; f[511] = 0xAA; h[1024 + 510] = 0x55; h[1024 + 511] = 0xAA; memcpy(h + 6 * 512, h, 3 * 512);
    u8 *t = h + (size_t)cadangan * 512; t32(t, 0x0FFFFFF8); t32(t + 4, 0x0FFFFFFF); for (int i = 0; i < jml; i++) for (u32 j = 0; j < s[i].jml; j++) t32(t + 4 * (s[i].gugus + j), j + 1 < s[i].jml ? s[i].gugus + j + 1 : 0x0FFFFFFF); memcpy(t + (size_t)fat * 512, t, (size_t)fat * 512);
    for (int i = 0; i < jml; i++)
    {
        u8 *d = h + ((size_t)DATA + (size_t)(s[i].gugus - 2) * GUGUS) * 512; if (!s[i].folder) { if (s[i].n) memcpy(d, s[i].isi, s[i].n); continue; }
        if (i) { d = tulis_entri(d, ".          ", 0x10, s[i].gugus, 0, tanggal, jam); d = tulis_entri(d, "..         ", 0x10, s[i].induk ? s[s[i].induk].gugus : 0, 0, tanggal, jam); } else d = tulis_entri(d, (const char *)lb, 8, 0, 0, tanggal, jam);
        for (int j = 1; j < jml; j++) if (s[j].induk == i) d = daftar(d, s + j, tanggal, jam);
    }
    free(s); *keluar = h; return nh;
gagal:
    free(s); return 0;
}
