#include "padat.h"
#include "umum.h"
#include <pthread.h>
#include <unistd.h>
#include <wimlib.h>
#define RUANG (256u << 10)
#define NRUANG 128u                        /* 32 MiB data asli + 32 MiB hasil */
#define PER (RUANG / PADAT_POTONG)
#define BESAR (NRUANG / 2 * (u64)RUANG)    /* lebih dari ini: ditulis sambil jalan */
#define UTAS 8
static struct ruang { u32 n, keluar, potong[PER]; bool selesai; } R[NRUANG];
struct berkas_ { u64 ukuran, awal; u32 ruang; unsigned n; u64 id[PADAT_TUJUAN]; };
static struct { pthread_mutex_t k; pthread_cond_t ada, jadi; pthread_t t[UTAS]; int utas; u32 kerja[NRUANG]; u64 antre, ambil; bool berhenti, salah; } W = {.k = PTHREAD_MUTEX_INITIALIZER, .ada = PTHREAD_COND_INITIALIZER, .jadi = PTHREAD_COND_INITIALIZER};
static struct padat_hasil H; static u8 *mentah, *hasil, *gabung; static struct berkas_ *Q, C; static u64 q0, q1, lepas, masuk;      /* Q[q0..q1) sudah lengkap, menunggu diserahkan; ruang sebelum "lepas" boleh dipakai lagi */
static struct { u32 *tabel; size_t kap; u64 tulis, keluar; bool mulai, padat; } A;      /* berkas besar */

static void *utas(void *x)
{
    struct wimlib_compressor *c = NULL; struct wimlib_decompressor *d = NULL; u8 *cek = malloc(PADAT_POTONG); if (!cek || wimlib_create_compressor(WIMLIB_COMPRESSION_TYPE_XPRESS, PADAT_POTONG, 0, &c) || wimlib_create_decompressor(WIMLIB_COMPRESSION_TYPE_XPRESS, PADAT_POTONG, &d)) W.salah = true; pthread_mutex_lock(&W.k);
    while (1)
    {
        while (W.ambil == W.antre && !W.berhenti) pthread_cond_wait(&W.ada, &W.k); if (W.berhenti) break; u32 i = W.kerja[W.ambil++ % NRUANG]; pthread_mutex_unlock(&W.k);
        const u8 *a = mentah + (size_t)i * RUANG; u8 *h = hasil + (size_t)i * RUANG; u32 o = 0;
        for (u32 j = 0; j * PADAT_POTONG < R[i].n; j++)
        {
            const u8 *p = a + j * PADAT_POTONG; u32 m = R[i].n - j * PADAT_POTONG; if (m > PADAT_POTONG) m = PADAT_POTONG; size_t r = m > 1 && !W.salah ? wimlib_compress(p, m, h + o, m - 1, c) : 0;
            if (!r || wimlib_decompress(h + o, r, cek, m, d) || memcmp(cek, p, m)) { memcpy(h + o, p, m); r = m; } R[i].potong[j] = (u32)r; o += (u32)r;      /* yang tidak mengecil disimpan apa adanya; hasilnya selalu dicoba diurai lagi */
        }
        R[i].keluar = o; pthread_mutex_lock(&W.k); R[i].selesai = true; pthread_cond_broadcast(&W.jadi);
    }
    pthread_mutex_unlock(&W.k); wimlib_free_compressor(c); wimlib_free_decompressor(d); free(cek); return NULL;
}
int padat_siap(const struct padat_hasil *h)
{
    H = *h; q0 = q1 = lepas = masuk = 0; W.antre = W.ambil = 0; memset(&C, 0, sizeof C); if (mentah) return 0; long n = sysconf(_SC_NPROCESSORS_ONLN) - 1; W.utas = n < 1 ? 1 : n > UTAS ? UTAS : (int)n; W.berhenti = W.salah = false;
    mentah = malloc((size_t)NRUANG * RUANG); hasil = malloc((size_t)NRUANG * RUANG); gabung = malloc((size_t)BESAR + 4 * NRUANG * PER); Q = calloc(NRUANG, sizeof *Q); if (!mentah || !hasil || !gabung || !Q) return -1; for (int i = 0; i < W.utas; i++) if (pthread_create(W.t + i, NULL, utas, NULL)) { W.utas = i; return -1; } return 0;
}
void padat_selesai(void) { if (!mentah) return; pthread_mutex_lock(&W.k); W.berhenti = true; pthread_cond_broadcast(&W.ada); pthread_mutex_unlock(&W.k); for (int i = 0; i < W.utas; i++) pthread_join(W.t[i], NULL); free(mentah); free(hasil); free(gabung); free(Q); free(A.tabel); mentah = hasil = gabung = NULL; Q = NULL; memset(&A, 0, sizeof A); }

static bool rampung(const struct berkas_ *b, bool tunggu) { bool r = true; pthread_mutex_lock(&W.k); for (u32 i = 0; i < b->ruang && r; i++) { struct ruang *x = R + (b->awal + i) % NRUANG; while (tunggu && !x->selesai) pthread_cond_wait(&W.jadi, &W.k); r = x->selesai; } pthread_mutex_unlock(&W.k); return r; }
static int serahkan(void)      /* berkas paling depan, yang sudah rampung */
{
    struct berkas_ *b = Q + q0 % NRUANG; u32 a = (u32)(b->awal % NRUANG); u64 np = (b->ukuran + PADAT_POTONG - 1) / PADAT_POTONG, k = 0; size_t t = 4 * (size_t)(np - 1), o = t, p = t;      /* tabel letak potongan (selain yang pertama), lalu potongannya */
    for (u32 i = 0; i < b->ruang; i++) { struct ruang *x = R + a + i; for (u32 j = 0; j * PADAT_POTONG < x->n; j++, k++) { if (k) t32(gabung + 4 * (k - 1), (u32)(o - t)); o += x->potong[j]; } memcpy(gabung + p, hasil + (size_t)(a + i) * RUANG, x->keluar); p += x->keluar; }
    bool padat = (o + 4095) / 4096 < (b->ukuran + 4095) / 4096; int r = p == o && k == np ? H.jadi(H.d, b->id, b->n, b->ukuran, padat, padat ? gabung : mentah + (size_t)a * RUANG, padat ? o : (size_t)b->ukuran) : -1; lepas = b->awal + b->ruang; q0++; return r;
}
int padat_habis(void) { while (q0 < q1) { rampung(Q + q0 % NRUANG, true); if (serahkan()) return -1; } return 0; }

/* berkas besar: ruang tertua ditulis begitu perlu tempat. Kalau 32 MiB pertamanya tidak mengecil, semuanya ditulis apa adanya. */
static int alirkan(void)
{
    u64 no = C.awal + A.tulis; u32 i = (u32)(no % NRUANG); struct berkas_ satu = {.awal = no, .ruang = 1}; rampung(&satu, true); u64 np = (C.ukuran + PADAT_POTONG - 1) / PADAT_POTONG, t = 4 * (np - 1); int r;
    if (!A.mulai) { u64 a = 0, z = 0; for (u64 q = no; q < C.awal + C.ruang; q++) { struct ruang *x = R + q % NRUANG; struct berkas_ s = {.awal = q, .ruang = 1}; rampung(&s, true); a += x->n; z += x->keluar; } A.padat = z < a / 100 * 98; A.mulai = true; if (A.padat && np > A.kap) { u32 *b = realloc(A.tabel, 4 * np); if (!b) return -1; A.tabel = b; A.kap = np; } }
    if (!A.padat) r = H.alir(H.d, C.id, C.n, C.ukuran, false, A.tulis * RUANG, mentah + (size_t)i * RUANG, R[i].n);
    else { if (A.keluar + R[i].keluar > 0xFFFFFFFFu) return -1; u64 o = t + A.keluar; for (u32 j = 0; j * PADAT_POTONG < R[i].n; j++) { A.tabel[A.tulis * PER + j] = (u32)A.keluar; A.keluar += R[i].potong[j]; } r = H.alir(H.d, C.id, C.n, C.ukuran, true, o, hasil + (size_t)i * RUANG, R[i].keluar); }
    A.tulis++; lepas = no + 1; return r;
}

int padat_mulai(u64 ukuran, const u64 *id, unsigned n)
{
    if (!ukuran || !n || n > PADAT_TUJUAN) return -1; u64 ujung = q1 > q0 ? Q[(q1 - 1) % NRUANG].awal + Q[(q1 - 1) % NRUANG].ruang : lepas; u32 perlu = (u32)((ukuran + RUANG - 1) / RUANG); C.ukuran = ukuran; C.ruang = 0; C.n = n; memcpy(C.id, id, n * sizeof *id); masuk = 0; A.mulai = false; A.tulis = A.keluar = 0;
    if (ukuran > BESAR) { if (padat_habis()) return -1; } else if (ujung % NRUANG + perlu > NRUANG) ujung += NRUANG - ujung % NRUANG;      /* berkas kecil tidak melewati ujung ruang, supaya aslinya tetap satu potong */
    C.awal = ujung; if (q0 == q1) lepas = ujung; return 0;
}
int padat_isi(const void *isi, size_t n)
{
    const u8 *b = isi; if (masuk + n > C.ukuran) return -1;
    while (n)
    {
        u64 no = C.awal + masuk / RUANG; u32 i = (u32)(no % NRUANG), o = (u32)(masuk % RUANG), m = RUANG - o; if (!o) while (no - lepas >= NRUANG) { if (q0 < q1) { rampung(Q + q0 % NRUANG, true); if (serahkan()) return -1; } else if (C.ukuran > BESAR) { if (alirkan()) return -1; } else return -1; }
        if (m > n) m = (u32)n; memcpy(mentah + (size_t)i * RUANG + o, b, m); b += m; n -= m; masuk += m; if (masuk % RUANG && masuk != C.ukuran) continue;
        pthread_mutex_lock(&W.k); R[i].n = o + m; R[i].selesai = false; W.kerja[W.antre++ % NRUANG] = i; pthread_cond_signal(&W.ada); pthread_mutex_unlock(&W.k); C.ruang++;
    }
    return 0;
}
int padat_tutup(void)
{
    if (masuk != C.ukuran) return -1;
    if (C.ukuran > BESAR) { while (A.tulis < C.ruang) if (alirkan()) return -1; u64 np = (C.ukuran + PADAT_POTONG - 1) / PADAT_POTONG; if (A.padat && H.alir(H.d, C.id, C.n, C.ukuran, true, 0, A.tabel + 1, 4 * (np - 1))) return -1; return H.alir(H.d, C.id, C.n, C.ukuran, A.padat, 0, NULL, 0); }
    if (q1 - q0 == NRUANG) { rampung(Q + q0 % NRUANG, true); if (serahkan()) return -1; } Q[q1++ % NRUANG] = C; while (q0 < q1 && rampung(Q + q0 % NRUANG, false)) if (serahkan()) return -1; return 0;
}
