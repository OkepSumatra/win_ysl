/* Pembaca firmware dari partisi HP: GPT, FAT (partisi modem), ext2/ext4 (partisi persist dan vendor). Tanpa alokasi dan tanpa menulis ke disk; semua angka dari disk diperiksa dulu.
   Dipakai YslFirmwareDxe.c di UEFI, dan diuji di PC oleh uji_baca.py dengan sistem berkas sungguhan. */
#include "baca_fw.h"
void *memcpy(void *, const void *, __SIZE_TYPE__); void *memset(void *, int, __SIZE_TYPE__); int memcmp(const void *, const void *, __SIZE_TYPE__);
#define L2(p) ((u32)((const u8 *)(p))[0] | (u32)((const u8 *)(p))[1] << 8)
#define L4(p) (L2(p) | L2((const u8 *)(p) + 2) << 16)
#define L8(p) ((u64)L4(p) | (u64)L4((const u8 *)(p) + 4) << 32)
enum { G_BACA = -1, G_GPT = -2, G_SISTEM = -3, G_TIDAK_ADA = -4, G_BESAR = -5, G_RUSAK = -6, G_ELF = -7 };

/* penampung bantu: 0x20000 pertama untuk data, 0x1000 berikutnya untuk tabel FAT atau simpul ext4, 0x1000 untuk folder dan inode */
#define DATA_N 0x20000u
static int ambil(struct fw_bagian *b, u64 letak, u32 n, u8 *t) {      /* n byte dari letak mana pun di dalam partisi */
    u64 batas = b->jumlah * 512; if (letak > batas || n > batas - letak) return G_RUSAK;
    while (n) {
        u32 geser = (u32)(letak & 511), k = DATA_N - geser; if (k > n) k = n;
        u32 blok = (geser + k + 511) / 512; if (b->d->baca(b->d->k, b->awal + letak / 512, blok, b->d->bantu)) return G_BACA;
        memcpy(t, b->d->bantu + geser, k); t += k; letak += k; n -= k;
    }
    return 0;
}

/* ---------------- GPT ---------------- */
int fw_partisi(struct fw_disk *d, const char *nama, struct fw_bagian *b) {
    struct fw_bagian semua = {d, 0, d->jumlah}; u8 h[92], e[128]; int g = ambil(&semua, 512, sizeof h, h); if (g) return g;
    if (memcmp(h, "EFI PART", 8)) return G_GPT;
    u64 letak = L8(h + 72); u32 n = L4(h + 80), uk = L4(h + 84); if (uk < 128 || uk > 4096 || n > 1024 || letak >= d->jumlah) return G_GPT;
    for (u32 i = 0; i < n; i++) {
        if ((g = ambil(&semua, letak * 512 + (u64)i * uk, sizeof e, e))) return g;
        u32 j = 0; while (j < 36 && nama[j] && L2(e + 56 + 2 * j) == (u8)nama[j]) j++;
        if (j == 36 || nama[j] || L2(e + 56 + 2 * j)) continue;
        u64 a = L8(e + 32), z = L8(e + 40); if (!a || z < a || z >= d->jumlah) return G_GPT;
        b->d = d; b->awal = a; b->jumlah = z - a + 1; return 0;
    }
    return G_TIDAK_ADA;
}

/* ---------------- FAT12/16/32 ---------------- */
struct fat { struct fw_bagian *b; u32 gugus, jenis, n_gugus, akar_n, akar; u64 tabel, folder, data; u64 di_bantu; u8 *jendela; };
static int fat_buka(struct fat *f, struct fw_bagian *b) {
    u8 s[512]; int g = ambil(b, 0, 512, s); if (g) return g;
    u32 sektor = L2(s + 11), per = s[13], simpan = L2(s + 14), kali = s[16], akar = L2(s + 17), total = L2(s + 19), tabel = L2(s + 22);
    if (!total) total = L4(s + 32); if (!tabel) tabel = L4(s + 36);
    if (s[510] != 0x55 || s[511] != 0xAA || (sektor != 512 && sektor != 1024 && sektor != 2048 && sektor != 4096) || !per || per & (per - 1) || !simpan || !kali || kali > 2 || !tabel) return G_SISTEM;
    u32 folder = (akar * 32 + sektor - 1) / sektor; u64 mulai = simpan + (u64)kali * tabel + folder; if (mulai >= total || (u64)total * sektor > b->jumlah * 512) return G_SISTEM;
    f->b = b; f->gugus = per * sektor; f->n_gugus = (u32)((total - mulai) / per); f->jenis = f->n_gugus < 4085 ? 12 : f->n_gugus < 65525 ? 16 : 32;
    f->tabel = (u64)simpan * sektor; f->folder = (simpan + (u64)kali * tabel) * sektor; f->data = mulai * sektor; f->akar_n = akar; f->akar = f->jenis == 32 ? L4(s + 44) : 0; f->jendela = b->d->bantu + DATA_N; f->di_bantu = ~0ull;
    if (((u64)f->n_gugus + 2) * f->jenis / 8 > (u64)tabel * sektor || (f->jenis == 32) != !akar) return G_SISTEM;
    return 0;
}
static u32 fat_lanjut(struct fat *f, u32 g) {      /* gugus berikutnya; 0 = akhir, 1 = rusak */
    u64 letak = f->tabel + (f->jenis == 12 ? g + g / 2 : (u64)g * f->jenis / 8), awal = letak & ~2047ull;
    if (awal != f->di_bantu) { f->di_bantu = ~0ull; if (ambil(f->b, awal, 4096, f->jendela)) return 1; f->di_bantu = awal; }      /* jendela 4 KiB, maju per 2 KiB: angka FAT12 yang terbelah tetap utuh */
    const u8 *p = f->jendela + (letak - awal); u32 v = f->jenis == 32 ? L4(p) & 0x0FFFFFFF : f->jenis == 16 ? L2(p) : g & 1 ? L2(p) >> 4 : L2(p) & 0xFFF, akhir = f->jenis == 32 ? 0x0FFFFFF8 : f->jenis == 16 ? 0xFFF8 : 0xFF8;
    return v >= akhir ? 0 : v < 2 || v >= f->n_gugus + 2 ? 1 : v;
}
static void nama83(const char *s, u8 *t) { memset(t, ' ', 11); u32 i = 0; for (; *s && *s != '/' && *s != '.' && i < 8; s++) t[i++] = (u8)*s; if (*s == '.') for (s++, i = 8; *s && *s != '/' && i < 11; s++) t[i++] = (u8)*s; }
static int fat_cari(struct fat *f, u32 folder, const char *nama, int harus_folder, u32 *awal, u32 *panjang) {      /* folder 0 = akar */
    u8 cari[11], e[32]; nama83(nama, cari); u32 g = folder ? folder : f->akar;
    for (u32 langkah = 0;; langkah++) {
        u32 n = g ? f->gugus / 32 : f->akar_n; u64 letak = g ? f->data + (u64)(g - 2) * f->gugus : f->folder; if (g == 1 || (g && (g < 2 || g >= f->n_gugus + 2)) || langkah > 4096) return G_RUSAK;
        for (u32 i = 0; i < n; i++) {
            int r = ambil(f->b, letak + 32ull * i, 32, e); if (r) return r;
            if (!e[0]) return G_TIDAK_ADA;
            if (e[0] == 0xE5 || e[11] & 8 || memcmp(e, cari, 11) || !(e[11] & 16) != !harus_folder) continue;
            *awal = L2(e + 26) | (f->jenis == 32 ? L2(e + 20) << 16 : 0); *panjang = L4(e + 28); return 0;
        }
        if (!g || !(g = fat_lanjut(f, g))) return G_TIDAK_ADA;
    }
}
int fw_fat(struct fw_bagian *b, const char *jalur, u8 *t, u32 maks) {
    struct fat f; u32 d = 0, g, n; int r = fat_buka(&f, b); if (r) return r;
    for (;;) {
        const char *s = jalur; while (*s && *s != '/') s++;
        if ((r = fat_cari(&f, d, jalur, *s != 0, &g, &n))) return r;
        if (!*s) break;
        d = g; jalur = s + 1; if (d < 2) return G_RUSAK;
    }
    if (n > maks) return G_BESAR;
    for (u32 sudah = 0; sudah < n;) {
        if (g < 2 || g >= f.n_gugus + 2) return G_RUSAK;
        u32 awal = g, m = 1, lanjut; while ((lanjut = fat_lanjut(&f, g)) == g + 1 && (u64)m * f.gugus < n - sudah) { g = lanjut; m++; }      /* gugus yang berurutan dibaca sekaligus */
        u64 k = (u64)m * f.gugus; if (k > n - sudah) k = n - sudah;
        if ((r = ambil(b, f.data + (u64)(awal - 2) * f.gugus, (u32)k, t + sudah))) return r;
        sudah += (u32)k; g = lanjut;
    }
    return (int)n;
}

/* ---------------- ext2/ext3/ext4 ---------------- */
struct ext { struct fw_bagian *b; u32 blok, per_grup, inode_n, uraian_n, grup, jumlah; u64 uraian; u8 *simpul; };
static int ext_buka(struct ext *x, struct fw_bagian *b) {
    u8 s[1024]; int g = ambil(b, 1024, sizeof s, s); if (g) return g;
    u32 fitur = L4(s + 96), geser = L4(s + 24); if (L2(s + 56) != 0xEF53 || geser > 6 || fitur & 0x19) return G_SISTEM;      /* 1 kompresi, 8 jurnal di luar, 0x10 meta_bg */
    x->b = b; x->blok = 1024u << geser; x->per_grup = L4(s + 40); x->inode_n = L4(s + 76) ? L2(s + 88) : 128; x->uraian_n = fitur & 0x80 ? L2(s + 254) : 32; x->jumlah = L4(s); x->uraian = (u64)(L4(s + 20) + 1) * x->blok; x->simpul = b->d->bantu + DATA_N;
    if (x->blok > 4096 || !x->per_grup || x->inode_n < 128 || x->inode_n > x->blok || x->inode_n & (x->inode_n - 1) || x->uraian_n < 32 || x->uraian_n > 1024) return G_SISTEM;
    return 0;
}
static int ext_inode(struct ext *x, u32 no, u8 *i) {
    u8 u[64]; if (!no || no > x->jumlah) return G_RUSAK;
    int g = ambil(x->b, x->uraian + (u64)((no - 1) / x->per_grup) * x->uraian_n, x->uraian_n < 64 ? 32 : 64, u); if (g) return g;
    u64 tabel = L4(u + 8) | (x->uraian_n >= 64 ? (u64)L4(u + 40) << 32 : 0);
    return ambil(x->b, tabel * x->blok + (u64)((no - 1) % x->per_grup) * x->inode_n, 128, i);
}
static int ext_petakan(struct ext *x, const u8 *i, u32 b, u64 *fisik, u32 *n) {      /* blok ke-b sebuah berkas; *fisik 0 = lubang (nol semua). *n = banyaknya blok yang berurutan */
    const u8 *p = i + 40; *n = 1; *fisik = 0;
    if (L4(i + 32) & 0x80000) {
        u32 maks = 60; for (int dalam = 0; dalam < 6; dalam++) {
            u32 k = L2(p + 2); if (L2(p) != 0xF30A || 12 * (k + 1) > maks) return G_RUSAK;
            const u8 *e = 0; for (u32 j = 0; j < k; j++) { if (L4(p + 12 + 12 * j) > b) break; e = p + 12 + 12 * j; }
            if (!L2(p + 6)) { if (!e) return 0; u32 m = L2(e + 4), kosong = m > 32768; if (kosong) m -= 32768; if (b - L4(e) >= m) return 0; *n = m - (b - L4(e)); if (!kosong) *fisik = ((u64)L2(e + 6) << 32 | L4(e + 8)) + (b - L4(e)); return 0; }
            if (!e) return 0;
            int g = ambil(x->b, ((u64)L2(e + 8) << 32 | L4(e + 4)) * x->blok, x->blok, x->simpul); if (g) return g;
            p = x->simpul; maks = x->blok;
        }
        return G_RUSAK;
    }
    if (b < 12) { *fisik = L4(p + 4 * b); return 0; }
    u32 a = x->blok / 4, tingkat = 1; u64 s = b - 12, isi = a; while (s >= isi) { s -= isi; isi *= a; if (++tingkat > 3) return G_BESAR; }
    u32 v = L4(p + 4 * (11 + tingkat)); u8 q[4];
    while (tingkat--) { if (!v) return 0; isi /= a; int g = ambil(x->b, (u64)v * x->blok + 4 * (s / isi), 4, q); if (g) return g; s %= isi; v = L4(q); }
    *fisik = v; return 0;
}
static int ext_isi(struct ext *x, const u8 *i, u32 letak, u32 n, u8 *t) {
    while (n) {
        u64 f; u32 m, geser = letak % x->blok; int g = ext_petakan(x, i, letak / x->blok, &f, &m); if (g) return g;
        u64 k = (u64)m * x->blok - geser; if (k > n) k = n;
        if (!f) { if (k > x->blok - geser) k = x->blok - geser; memset(t, 0, (u32)k); } else if ((g = ambil(x->b, f * x->blok + geser, (u32)k, t))) return g;
        t += k; letak += (u32)k; n -= (u32)k;
    }
    return 0;
}
int fw_ext4(struct fw_bagian *b, const char *jalur, u8 *t, u32 maks) {
    struct ext x; u8 i[128], *d; int g = ext_buka(&x, b); u32 no = 2; if (g) return g;
    d = b->d->bantu + DATA_N + 0x1000;      /* satu blok folder */
    for (;;) {
        if ((g = ext_inode(&x, no, i))) return g;
        u32 jenis = L2(i) >> 12, n = L4(i + 4);
        if (!*jalur) { if (jenis != 8) return G_TIDAK_ADA; if (L4(i + 108) || n > maks || n > 0x7FFFFFFF) return G_BESAR; g = ext_isi(&x, i, 0, n, t); return g ? g : (int)n; }
        if (jenis != 4) return G_TIDAK_ADA;
        u32 l = 0; while (jalur[l] && jalur[l] != '/') l++;
        u32 ketemu = 0; if (n > 0x4000000) return G_RUSAK;
        for (u32 o = 0; o < n && !ketemu; o += x.blok) {
            if ((g = ext_isi(&x, i, o, x.blok, d))) return g;
            for (u32 p = 0; p + 8 <= x.blok;) { u32 r = L2(d + p + 4); if (r < 8 || r & 3 || p + r > x.blok) return G_RUSAK; if (L4(d + p) && d[p + 6] == l && l + 8 <= r && !memcmp(d + p + 8, jalur, l)) { ketemu = L4(d + p); break; } p += r; }
        }
        if (!ketemu) return G_TIDAK_ADA;
        no = ketemu; jalur += l; while (*jalur == '/') jalur++;
    }
}

/* ---------------- .mdt + .bXX -> satu berkas ---------------- */
int fw_kemas(struct fw_bagian *modem, const char *nama, u32 pas, u32 dasar, u32 ruang, u8 *t, u32 maks) {
    char f[20] = "IMAGE/"; u32 l = 6; while (*nama && l < 14) f[l++] = *nama++;
    memcpy(f + l, ".MDT", 5); if (maks < 0x10000) return G_BESAR; memset(t, 0, 4096);
    u8 *m = t + 4096; int nm = fw_fat(modem, f, m, 0x8000); if (nm < 0) return nm;
    u32 letak = 4096 + ((u32)nm + 15 & ~15u); if (nm < 52 || memcmp(m, "\177ELF\1\1", 6)) return G_ELF; memset(m + nm, 0, letak - 4096 - (u32)nm);
    u32 o = L4(m + 28), n = L2(m + 44), awal = ~0u, akhir = 0, k = 0; if (L2(m + 42) != 32 || !n || n > 99 || o > (u32)nm || 32 * n > (u32)nm - o) return G_ELF;
    #define MUAT(p) (L4(p) == 1 && (L4((p) + 24) >> 24 & 7) != 2 && L4((p) + 20))
    for (u32 i = 0; i < n; i++) { const u8 *p = m + o + 32 * i; if (!MUAT(p)) continue; u32 a = L4(p + 12), u = L4(p + 20); if (a + u < a || L4(p + 16) > u) return G_ELF; if (a < awal) awal = a; if (a + u > akhir) akhir = a + u; k++; }
    if (!k || k > 16 || akhir > 0xFFFFF000u || (akhir = akhir + 4095 & ~4095u) - awal > ruang) return G_ELF;
    u32 h[8] = {0x464C5359, pas, dasar, akhir - awal, k, 4096, (u32)nm, 0}; memcpy(t, h, sizeof h); k = 0;
    for (u32 i = 0; i < n; i++) {
        const u8 *p = m + o + 32 * i; if (!MUAT(p)) continue;
        u32 isi = L4(p + 16), d[4] = {L4(p + 12) - awal, letak, isi, L4(p + 20)}; memcpy(t + 32 + 16 * k++, d, sizeof d);
        if (isi) { if (letak > maks || isi > maks - letak) return G_BESAR; f[l + 1] = 'B'; f[l + 2] = (char)('0' + i / 10); f[l + 3] = (char)('0' + i % 10); int r = fw_fat(modem, f, t + letak, maks - letak); if (r < 0) return r; if ((u32)r != isi) return G_ELF; }
        u32 ujung = letak + isi, rata = ujung + 15 & ~15u; if (rata > maks) return G_BESAR; memset(t + ujung, 0, rata - ujung); letak = rata;
    }
    return (int)letak;
}

int fw_titipkan(struct fw_disk *d, u8 *t, u32 maks) {
    static const struct { char nama[8]; u32 pas, dasar, ruang; } p[2] = {{"adsp", 1, 0x8D600000, 0x1200000}, {"wcnss", 6, 0x8E800000, 0x700000}};
    static const struct { char nama[8], jalur[24]; } v[FW_BANYAK - FW_GPU] = {{"gpu-pm4", "firmware/a530_pm4.fw"}, {"gpu-pfp", "firmware/a530_pfp.fw"}, {"gpu-mdt", "firmware/a506_zap.mdt"}, {"gpu-b02", "firmware/a506_zap.b02"}};
    struct fw_titipan *h = (void *)t; struct fw_bagian modem, persist, vendor; u32 letak = 4096, batas = maks < FW_BATAS ? maks : FW_BATAS; int g; if (maks < 0x20000) return G_BESAR;
    memset(t, 0, 4096); int gm = fw_partisi(d, "modem", &modem), gp = fw_partisi(d, "persist", &persist), gv = fw_partisi(d, "vendor", &vendor);
    for (u32 i = 0; i < FW_BANYAK; i++) {
        if (i < 2) { char b[9] = {0}; for (u32 j = 0; p[i].nama[j]; j++) b[j] = (char)(p[i].nama[j] - 32); g = gm ? gm : fw_kemas(&modem, b, p[i].pas, p[i].dasar, p[i].ruang, t + letak, maks - letak); memcpy(h->b[i].nama, p[i].nama, 8); }
        else if (i >= FW_GPU) {      /* tambahan saja: gagalnya tidak ikut ke h->hasil */
            g = gv ? gv : letak >= batas ? G_BESAR : fw_ext4(&vendor, v[i - FW_GPU].jalur, t + letak, 0x10000 < batas - letak ? 0x10000 : batas - letak); memcpy(h->b[i].nama, v[i - FW_GPU].nama, 8); if (g < 0) { h->b[i].hasil = g; continue; } }
        else { g = gp ? gp : fw_ext4(&persist, "WCNSS_qcom_wlan_nv.bin", t + letak, 0x10000 < maks - letak ? 0x10000 : maks - letak); memcpy(h->b[i].nama, "wlan\0\0\0", 8); }
        h->b[i].hasil = g < 0 ? g : 0; if (g < 0) { h->hasil = g; continue; }
        h->b[i].letak = letak; h->b[i].panjang = (u32)g; h->b[i].jumlah = fw_jumlah(t + letak, (u32)g); letak += (u32)g + 4095 & ~4095u; if (letak > maks) return h->hasil = G_BESAR;
    }
    h->versi = 1; h->total = letak; h->tanda = FW_TITIP; return h->hasil;
}
