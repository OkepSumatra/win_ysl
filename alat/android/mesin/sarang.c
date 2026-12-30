/* Penyunting registry Windows tanpa Windows: membuka sarang regf, menambah kunci dan nilai, menghitung ulang kepalanya. Sel baru selalu ditaruh di bin baru di ujung, yang lama hanya dibebaskan. */
#include "umum.h"
#define DAUN_MAKS 506u                         /* isi terbanyak satu daftar anak berhash, sama dengan batas Windows */
#define SEL(s, o) ((s)->b + 4100 + (o))

static u32 besar(u32 c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static u32 muat(const struct sarang *s, u32 o) { if (o == NOL || (o & 7) || o + 8 > s->ujung) return 0; s64 n = -(s64)(int32_t)b32(s->b + 4096 + o); return n < 8 || o + n > s->ujung ? 0 : (u32)n - 4; }      /* 0 = bukan sel terpakai */
static bool jenis(const struct sarang *s, u32 o, const char *t, u32 min) { return muat(s, o) >= min && !memcmp(SEL(s, o), t, 2); }
static u32 cek(const u8 *b) { u32 x = 0; for (int i = 0; i < 508; i += 4) x ^= b32(b + i); return x == 0 ? 1 : x == NOL ? NOL - 1 : x; }

int sarang_buka(struct sarang *s, const void *isi, size_t n, u64 waktu)
{
    const u8 *b = isi; if (n < 8192 || memcmp(b, "regf", 4) || b32(b + 508) != cek(b) || b32(b + 20) != 1 || b32(b + 24) < 3 || b32(b + 24) > 6) return -1;
    u32 u = b32(b + 40); if (u < 4096 || (u & 4095) || (u64)u + 4096 > n || u > 1u << 30) return -1; if (b32(b + 4) != b32(b + 8)) return -2;
    s->kap = (size_t)u + 4096 + (1 << 16); s->b = malloc(s->kap); if (!s->b) return -3; memcpy(s->b, b, (size_t)u + 4096); s->bebas = s->ujung = u; s->minor = (u16)b32(b + 24); s->waktu = waktu;
    if (jenis(s, b32(b + 36), "nk", 76)) return 0; free(s->b); s->b = NULL; return -1;
}

static void sisakan(struct sarang *s) { if (s->bebas < s->ujung) t32(s->b + 4096 + s->bebas, s->ujung - s->bebas); s->bebas = s->ujung; }
static u32 pesan(struct sarang *s, u32 n)      /* sel baru berisi nol; penunjuk lama ke s->b tidak berlaku lagi sesudahnya */
{
    u32 u = (n + 11) & ~7u;
    if (s->ujung - s->bebas < u)
    {
        u32 h = (u + 32 + 4095) & ~4095u; size_t perlu = (size_t)s->ujung + h + 4096; sisakan(s);
        if (perlu > s->kap) { u8 *q = realloc(s->b, perlu + (1 << 16)); if (!q) return NOL; s->b = q; s->kap = perlu + (1 << 16); }
        u8 *p = s->b + 4096 + s->ujung; memset(p, 0, h); memcpy(p, "hbin", 4); t32(p + 4, s->ujung); t32(p + 8, h); if (!s->ujung) t64(p + 20, s->waktu); s->bebas = s->ujung + 32; s->ujung += h;
    }
    u32 o = s->bebas; s->bebas += u; t32(s->b + 4096 + o, (u32)-(int32_t)u); return o;
}
static void bebaskan(struct sarang *s, u32 o) { if (muat(s, o)) t32(s->b + 4096 + o, muat(s, o) + 4); }

/* nama kunci di sel nk dibandingkan dengan nama ASCII, huruf besar-kecil dianggap sama: <0, 0, >0 */
static int banding(const struct sarang *s, u32 o, const char *nama, size_t n)
{
    const u8 *k = SEL(s, o); u32 m = b16(k + 72); bool ascii = b16(k + 2) & 0x20; if (!ascii) m /= 2;
    for (u32 i = 0; i < m && i < n; i++) { u32 a = besar(ascii ? k[76 + i] : b16(k + 76 + 2 * i)), b = besar((u8)nama[i]); if (a != b) return a < b ? -1 : 1; }
    return m < n ? -1 : m > n;
}
static u32 lebar(const u8 *d) { return d[0] == 'l' && (d[1] == 'f' || d[1] == 'h') ? 8 : d[0] == 'l' && d[1] == 'i' ? 4 : 0; }
static bool sah(const struct sarang *s, u32 d, u32 *n, u32 *w) { u32 u = muat(s, d); if (u < 4) return false; const u8 *p = SEL(s, d); *n = b16(p + 2); *w = !memcmp(p, "ri", 2) ? 0 : lebar(p); return (*w || !memcmp(p, "ri", 2)) && 4 + (u64)*n * (*w ? *w : 4) <= u; }

static u32 cari(const struct sarang *s, u32 d, const char *nama, size_t m, int dalam)
{
    u32 n, w; if (d == NOL || dalam > 2 || !sah(s, d, &n, &w)) return NOL;
    for (u32 i = 0; i < n; i++) { u32 o = b32(SEL(s, d) + 4 + i * (w ? w : 4)); if (!w) { o = cari(s, o, nama, m, dalam + 1); if (o != NOL) return o; } else if (jenis(s, o, "nk", 76) && !banding(s, o, nama, m)) return o; }
    return NOL;
}

/* Menyisipkan anak ke satu daun, terurut menurut nama. Kalau daunnya penuh, dibelah: bagian kedua dikembalikan lewat *lain. */
static u32 sisip(struct sarang *s, u32 d, u32 anak, const char *nama, size_t m, u32 *lain)
{
    u32 n = 0, w = 8, letak = 0; char j[2] = {'l', s->minor < 5 ? 'f' : 'h'}; *lain = NOL; if (d != NOL) { if (!sah(s, d, &n, &w) || !w) return NOL; memcpy(j, SEL(s, d), 2); }
    while (letak < n) { u32 o = b32(SEL(s, d) + 4 + letak * w); if (!jenis(s, o, "nk", 76)) return NOL; if (banding(s, o, nama, m) > 0) break; letak++; }
    u8 baru[8] = {0}; t32(baru, anak); if (j[1] == 'f') memcpy(baru + 4, nama, m < 4 ? m : 4); else if (j[1] == 'h') { u32 h = 0; for (size_t i = 0; i < m; i++) h = h * 37 + besar((u8)nama[i]); t32(baru + 4, h); }
    u32 jml = n + 1, a = jml > DAUN_MAKS ? jml / 2 : jml, bagian[2] = {a, jml - a}, hasil[2] = {NOL, NOL};
    for (int q = 0; q < 2 && bagian[q]; q++) { if ((hasil[q] = pesan(s, 4 + bagian[q] * w)) == NOL) return NOL; memcpy(SEL(s, hasil[q]), j, 2); t16(SEL(s, hasil[q]) + 2, (u16)bagian[q]); }
    for (u32 i = 0; i < jml; i++) { u32 q = i >= a; memcpy(SEL(s, hasil[q]) + 4 + (i - (q ? a : 0)) * w, i == letak ? baru : SEL(s, d) + 4 + (i - (i > letak)) * w, w); }
    if (d != NOL) bebaskan(s, d); *lain = hasil[1]; return hasil[0];
}
static u32 daftarkan(struct sarang *s, u32 d, u32 anak, const char *nama, size_t m)      /* daftar anak yang baru, NOL = gagal */
{
    u32 n, w, lain, h; if (d == NOL || (sah(s, d, &n, &w) && w))
    {
        if ((h = sisip(s, d, anak, nama, m, &lain)) == NOL || lain == NOL) return h;
        u32 r = pesan(s, 12); if (r == NOL) return NOL; memcpy(SEL(s, r), "ri", 2); t16(SEL(s, r) + 2, 2); t32(SEL(s, r) + 4, h); t32(SEL(s, r) + 8, lain); return r;
    }
    if (!sah(s, d, &n, &w) || !n) return NOL; u32 i = 0;      /* ri: pilih daun terakhir yang nama pertamanya tidak melewati nama baru */
    for (u32 k = 1; k < n; k++) { u32 daun = b32(SEL(s, d) + 4 + 4 * k), dn, dw; if (!sah(s, daun, &dn, &dw) || !dw || !dn || !jenis(s, b32(SEL(s, daun) + 4), "nk", 76)) return NOL; if (banding(s, b32(SEL(s, daun) + 4), nama, m) > 0) break; i = k; }
    if ((h = sisip(s, b32(SEL(s, d) + 4 + 4 * i), anak, nama, m, &lain)) == NOL) return NOL; t32(SEL(s, d) + 4 + 4 * i, h); if (lain == NOL) return d;
    u32 r = pesan(s, 4 + 4 * (n + 1)); if (r == NOL) return NOL; memcpy(SEL(s, r), "ri", 2); t16(SEL(s, r) + 2, (u16)(n + 1));
    for (u32 k = 0; k <= n; k++) t32(SEL(s, r) + 4 + 4 * k, k == i + 1 ? lain : b32(SEL(s, d) + 4 + 4 * (k - (k > i)))); bebaskan(s, d); return r;
}
static void lebih(u8 *p, u32 v) { if (b16(p) < v) t16(p, (u16)v); }

static u32 kunci_baru(struct sarang *s, u32 induk, const char *nama, size_t m)
{
    u32 o = pesan(s, 76 + (u32)m); if (o == NOL) return NOL; u8 *k = SEL(s, o); memcpy(k, "nk", 2); t16(k + 2, 0x20); t64(k + 4, s->waktu); t32(k + 16, induk);
    t32(k + 28, NOL); t32(k + 32, NOL); t32(k + 40, NOL); t32(k + 44, b32(SEL(s, induk) + 44)); t32(k + 48, NOL); t16(k + 72, (u16)m); memcpy(k + 76, nama, m);
    u32 sk = b32(SEL(s, induk) + 44); if (!jenis(s, sk, "sk", 20)) return NOL; u32 lama = b32(SEL(s, induk) + 20) ? b32(SEL(s, induk) + 28) : NOL, d = daftarkan(s, lama, o, nama, m); if (d == NOL) return NOL;
    t32(SEL(s, sk) + 12, b32(SEL(s, sk) + 12) + 1); u8 *p = SEL(s, induk); t32(p + 28, d); t32(p + 20, b32(p + 20) + 1); lebih(p + 52, 2 * (u32)m); t64(p + 4, s->waktu); return o;
}
u32 sarang_kunci(struct sarang *s, u32 k, const char *jalur, bool buat)
{
    if (k == NOL) k = b32(s->b + 36);
    while (*jalur)
    {
        size_t m = strcspn(jalur, "\\"); if (m) { if (m > 255 || !jenis(s, k, "nk", 76)) return NOL; u32 o = b32(SEL(s, k) + 20) ? cari(s, b32(SEL(s, k) + 28), jalur, m, 0) : NOL; if (o == NOL && buat) o = kunci_baru(s, k, jalur, m); if (o == NOL) return NOL; k = o; }
        jalur += m; if (*jalur) jalur++;
    }
    return k;
}

static u32 cari_nilai(const struct sarang *s, u32 k, const char *nama)
{
    size_t m = strlen(nama); u32 n = b32(SEL(s, k) + 36), d = b32(SEL(s, k) + 40); if (!n || muat(s, d) < 4 * (u64)n) return NOL;
    for (u32 i = 0; i < n; i++)
    {
        u32 o = b32(SEL(s, d) + 4 * i); if (!jenis(s, o, "vk", 20)) continue; const u8 *v = SEL(s, o); u32 p = b16(v + 2); bool ascii = b16(v + 16) & 1; if (20 + p > muat(s, o) || (ascii ? p : p / 2) != m) continue;
        size_t q = 0; while (q < m && besar(ascii ? v[20 + q] : b16(v + 20 + 2 * q)) == besar((u8)nama[q])) q++; if (q == m) return o;
    }
    return NOL;
}
int sarang_nilai(struct sarang *s, u32 k, const char *nama, u32 tipe, const void *isi, u32 n)
{
    size_t m = strlen(nama); if (n > 16344 || !jenis(s, k, "nk", 76)) return -1; u32 o = cari_nilai(s, k, nama), data = NOL; if (n > 4) { if ((data = pesan(s, n)) == NOL) return -1; memcpy(SEL(s, data), isi, n); }
    if (o == NOL)
    {
        u32 jml = b32(SEL(s, k) + 36), lama = b32(SEL(s, k) + 40); if ((o = pesan(s, 20 + (u32)m)) == NOL) return -1; u32 d = pesan(s, 4 * (jml + 1)); if (d == NOL) return -1;
        u8 *v = SEL(s, o); memcpy(v, "vk", 2); t16(v + 2, (u16)m); t16(v + 16, m ? 1 : 0); memcpy(v + 20, nama, m); if (jml) { memcpy(SEL(s, d), SEL(s, lama), 4 * (size_t)jml); bebaskan(s, lama); } t32(SEL(s, d) + 4 * jml, o); t32(SEL(s, k) + 36, jml + 1); t32(SEL(s, k) + 40, d);
    }
    else if (!(b32(SEL(s, o) + 4) & 0x80000000u) && b32(SEL(s, o) + 4)) { if (b32(SEL(s, o) + 4) > 16344 && s->minor > 3) return -1; bebaskan(s, b32(SEL(s, o) + 8)); }
    u8 *v = SEL(s, o); t32(v + 4, n > 4 ? n : n | 0x80000000u); t32(v + 8, 0); if (n > 4) t32(v + 8, data); else memcpy(v + 8, isi, n); t32(v + 12, tipe);
    u8 *p = SEL(s, k); if (b32(p + 60) < 2 * m) t32(p + 60, 2 * (u32)m); if (b32(p + 64) < n) t32(p + 64, n); t64(p + 4, s->waktu); return 0;
}
int sarang_baca(struct sarang *s, u32 k, const char *nama, u32 *tipe, void *isi, u32 maks)
{
    if (!jenis(s, k, "nk", 76)) return -1; u32 o = cari_nilai(s, k, nama); if (o == NOL) return -1; const u8 *v = SEL(s, o); u32 n = b32(v + 4) & 0x7FFFFFFF; if (tipe) *tipe = b32(v + 12); if (n > maks) return -1;
    if (b32(v + 4) & 0x80000000u) { if (n > 4) return -1; memcpy(isi, v + 8, n); } else { if (n && muat(s, b32(v + 8)) < n) return -1; if (n) memcpy(isi, SEL(s, b32(v + 8)), n); } return (int)n;
}

size_t sarang_tutup(struct sarang *s)
{
    sisakan(s); u8 *b = s->b; u32 q = b32(b + 4) + 1; t32(b + 4, q); t32(b + 8, q); t64(b + 12, s->waktu); t32(b + 40, s->ujung); t32(b + 508, cek(b)); return (size_t)s->ujung + 4096;
}
int sarang_baru(struct sarang *s, const char *nama, const void *sd, u32 nsd, u64 waktu)
{
    s->kap = 1 << 17; s->b = calloc(1, s->kap); if (!s->b) return -3; s->bebas = s->ujung = 0; s->minor = 3; s->waktu = waktu; u8 *b = s->b; memcpy(b, "regf", 4); t32(b + 20, 1); t32(b + 24, 3); t32(b + 32, 1); t32(b + 44, 1);
    const char *a = nama; for (int i = 0; *a && i < 31; i++) b[48 + 2 * i] = (u8)*a++;
    static const char akar[] = "NewStoreRoot"; u32 k = pesan(s, 76 + sizeof akar - 1), sk = pesan(s, 20 + nsd); if (k == NOL || sk == NOL) return -3; t32(s->b + 36, k); u8 *p = SEL(s, k); memcpy(p, "nk", 2); t16(p + 2, 0x2C); t64(p + 4, waktu); t32(p + 16, NOL);
    t32(p + 28, NOL); t32(p + 32, NOL); t32(p + 40, NOL); t32(p + 44, sk); t32(p + 48, NOL); t16(p + 72, sizeof akar - 1); memcpy(p + 76, akar, sizeof akar - 1);
    p = SEL(s, sk); memcpy(p, "sk", 2); t32(p + 4, sk); t32(p + 8, sk); t32(p + 12, 1); t32(p + 16, nsd); memcpy(p + 20, sd, nsd); return 0;
}

int sarang_setel(struct sarang *s, const char *t, const char *nama)
{
    int jml = 0; size_t nn = strlen(nama);
    while (*t)
    {
        size_t n = strcspn(t, "\r\n"); const char *baris = t; t += n; while (*t == '\r' || *t == '\n') t++; if (!n || *baris == '#') continue;
        char b[600], *k[5]; if (n >= sizeof b) return -10; memcpy(b, baris, n); b[n] = 0; int i = 0; for (char *p = b; i < 5; i++) { k[i] = p; if (i < 4) { p = strchr(p, '|'); if (!p) return -11; *p++ = 0; } }
        if (strlen(k[0]) != nn || memcmp(k[0], nama, nn)) continue; u32 o = sarang_kunci(s, NOL, k[1], true); if (o == NOL) return -12;
        if (!strcmp(k[3], "dword")) { u32 v = (u32)strtoul(k[4], NULL, 0); if (sarang_nilai(s, o, k[2], 4, &v, 4)) return -13; }
        else if (!strcmp(k[3], "sz") || !strcmp(k[3], "expand")) { u16 w[600]; u32 m = 0; for (const char *p = k[4]; ; p++) { w[m++] = (u8)*p; if (!*p) break; } if (sarang_nilai(s, o, k[2], *k[3] == 's' ? 1 : 2, w, 2 * m)) return -13; }
        else return -14; jml++;
    }
    return jml;
}
