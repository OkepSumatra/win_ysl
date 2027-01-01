/* Lihat ysl_wddm.h. Memori diambil sendiri (write-combine, karena GPU tidak mengintip cache CPU) lalu didaftarkan ke Windows, jadi tidak pernah perlu dikunci.
   Pagar: tiap kiriman ditutup dengan perintah kecil yang menulis nomornya ke satu halaman yang terus dibaca. SPDX-License-Identifier: MIT */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef LONG NTSTATUS;
#include <d3dkmthk.h>
#include "bersama.h"
#include "ysl_wddm.h"

#define SLOT 512u                              /* perintah penutup: 8 kata tiap kiriman */
struct sampah { struct sampah *lanjut; uint32_t pagar, kmt; void *va; };      /* memori yang sudah dilepas Mesa tetapi mungkin masih dibaca GPU */
struct wddm { struct ysl_kmd k; struct ysl_jalur j; SRWLOCK kunci; LARGE_INTEGER f; struct ysl_mem tutup; uint32_t pagar; LONG no; struct sampah *awal, **akhir; };
static unsigned ganjil(uint32_t v) { v ^= v >> 16; v ^= v >> 8; v ^= v >> 4; return ~0x6996u >> (v & 15) & 1; }
static uint32_t pkt7(uint32_t op, uint32_t n) { return 7u << 28 | n | ganjil(n) << 15 | op << 16 | ganjil(op) << 23; }

static void tidur_sebentar(void) {      /* sekitar 0,3 ms; Sleep(1) bisa menjadi 15 ms */
   static __thread HANDLE t; if (!t) { t = CreateWaitableTimerExW(NULL, NULL, 2 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS); if (!t) t = INVALID_HANDLE_VALUE; }
   LARGE_INTEGER w; w.QuadPart = -3000; if (t == INVALID_HANDLE_VALUE || !SetWaitableTimer(t, &w, 0, NULL, NULL, FALSE)) Sleep(1); else WaitForSingleObject(t, 20);
}
void ysl_halaman_tunggu(const struct ysl_halaman *h) {      /* pagarnya 64 bit; 32 bit bawahnya cukup untuk membandingkan dan bisa dibaca sekaligus oleh program 32 bit */
   if (h->pagar) for (unsigned i = 0; (int32_t)(*h->pagar - (uint32_t)h->perlu) < 0 && i < 12000; i++) { if (i < 200) YieldProcessor(); else if (i < 300) SwitchToThread(); else tidur_sebentar(); }
}
static int info(struct ysl_kmd *k, struct ysl_info *i) { struct wddm *w = (void *)k; i->gpu_id = 506; i->chip_id = 0x05000600; i->gmem = 0x22000; i->mhz = w->j.mhz ? w->j.mhz : 400; return 0; }
static int minta_isi(struct wddm *w, struct ysl_alokasi a, struct ysl_mem *m) {
   uint64_t n = a.ukuran = (a.ukuran + 4095) & ~4095ull; void *v = VirtualAlloc(NULL, n, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE | PAGE_WRITECOMBINE); if (!v) return -1;
   unsigned h = 0; a.tanda = YSL_TANDA; a.sifat |= YA_CPU | YA_PROGRAM;
   if (w->j.alokasi(w->j.a, v, &a, sizeof a, &h) || !a.gva) { VirtualFree(v, 0, MEM_RELEASE); return -1; } if (w->j.pasang && w->j.pasang(w->j.a, h)) { w->j.bebas(w->j.a, h); VirtualFree(v, 0, MEM_RELEASE); return -1; }
   m->no = (uint32_t)InterlockedIncrement(&w->no); m->gva = a.gva; m->va = v; m->n = n; m->kmt = h; m->milik = v; return 0;
}
static int minta(struct ysl_kmd *k, uint64_t n, uint32_t s, struct ysl_mem *m) { return minta_isi((void *)k, (struct ysl_alokasi){.sifat = s & YSL_BACA_GPU ? YA_BACA_GPU : 0, .ukuran = n}, m); }
static int minta_layar(struct ysl_kmd *k, uint32_t l, uint32_t t, uint32_t pitch, uint32_t f, struct ysl_mem *m) { return minta_isi((void *)k, (struct ysl_alokasi){.ukuran = (uint64_t)pitch * ((t + 3) & ~3u), .lebar = l, .tinggi = t, .pitch = pitch, .format = f, .segar = 60}, m); }
static int tampilkan(struct ysl_kmd *k, const struct ysl_mem *m, void *j, uint32_t l, uint32_t t) { struct wddm *w = (void *)k; if (!w->j.tampil) return -1; AcquireSRWLockExclusive(&w->kunci); long r = w->j.tampil(w->j.a, m->kmt, j, l, t); ReleaseSRWLockExclusive(&w->kunci); return r < 0 ? -1 : 0; }
static void sapu(struct wddm *w, int semua) {      /* kunci dipegang pemanggil */
   uint32_t s = *(volatile uint32_t *)w->tutup.va; while (w->awal && (semua || (int32_t)(s - w->awal->pagar) >= 0)) { struct sampah *x = w->awal; if (!(w->awal = x->lanjut)) w->akhir = &w->awal; w->j.bebas(w->j.a, x->kmt); VirtualFree(x->va, 0, MEM_RELEASE); free(x); }
}
static void lepas(struct ysl_kmd *k, struct ysl_mem *m) {
   struct wddm *w = (void *)k; struct sampah *x = calloc(1, sizeof *x); AcquireSRWLockExclusive(&w->kunci); if (x) { x->pagar = w->pagar; x->kmt = m->kmt; x->va = m->milik; *w->akhir = x; w->akhir = &x->lanjut; } sapu(w, 0); ReleaseSRWLockExclusive(&w->kunci); m->no = 0;
}

/* Driver kernel mode palsu melewati perintah GPU, jadi di sini perintahnya ditelusuri: peristiwa penulisan memori dikerjakan supaya pagar Mesa tetap maju, dan kesalahan
   (paritas paket, register terlindung, alamat yang memorinya tidak disebut dalam kiriman) dilaporkan lewat ysl_keluhan. */
void (*ysl_keluhan)(const char *t);
static void keluh(const char *t, uint32_t a, uint32_t b) { static LONG n; char s[160]; if (InterlockedIncrement(&n) > 60) return; _snprintf(s, sizeof s, "SALAH: %s %08x %08x\n", t, a, b); s[sizeof s - 1] = 0; if (ysl_keluhan) ysl_keluhan(s); else OutputDebugStringA(s); }
static void *tiru_alamat(const struct ysl_mem *const *m, unsigned nm, uint32_t a, uint32_t n, const char *untuk) {      /* NULL: memori dalam GPU, atau memori Windows yang tidak dipetakan di sini */
   if (a >= 0x100000 && a < 0x122000) return NULL; for (unsigned i = 0; i < nm; i++) if (a - m[i]->gva < m[i]->n) { if (a - m[i]->gva + n > m[i]->n) keluh("melewati ujung memori", a, n); else return m[i]->va ? (uint8_t *)m[i]->va + (a - m[i]->gva) : NULL; return NULL; } keluh(untuk, a, n); return NULL;
}
static void tiru(const struct ysl_mem *const *m, unsigned nm, uint32_t gva, uint32_t n, int dalam, unsigned *gambar) {
   if (dalam > 3) { keluh("IB terlalu dalam", gva, n); return; } uint32_t *d = tiru_alamat(m, nm, gva, n * 4, "IB di luar memori"); if (!d) return;
   for (uint32_t i = 0; i < n;) {
      uint32_t h = d[i++], c, *a = d + i, *t;
      if (h >> 28 == 4) { c = h & 0x7F; uint32_t r = h >> 8 & 0x3FFFF; if ((h >> 7 & 1) != ganjil(c) || (h >> 27 & 1) != ganjil(r)) { keluh("paritas paket 4", h, gva + 4 * i); return; } if (r >= 0x800 && r < 0x840) keluh("register terlindung", r, d[i]); i += c; }
      else if (h >> 28 == 7) {
         c = h & 0x3FFF; uint32_t op = h >> 16 & 0x7F; if ((h >> 15 & 1) != ganjil(c) || (h >> 23 & 1) != ganjil(op)) { keluh("paritas paket 7", h, gva + 4 * i); return; } i += c; if (i > n) break;
         switch (op) {
         case 0x3F: case 0x37: case 0x57: if (a[1]) keluh("alamat IB di atas 4 GiB", a[0], a[1]); tiru(m, nm, a[0], a[2] & 0xFFFFF, dalam + 1, gambar); break;
         case 0x46: if (c >= 4 && (t = tiru_alamat(m, nm, a[1], 4, "tulisan peristiwa"))) *(volatile uint32_t *)t = a[3]; break;
         case 0x3D: if (c > 2 && (t = tiru_alamat(m, nm, a[0], (c - 2) * 4, "CP_MEM_WRITE"))) memcpy(t, a + 2, (c - 2) * 4); break;
         case 0x38: case 0x22: case 0x28: case 0x29: case 0x2A: ++*gambar; break;
         case 0x30: if (c > 3 && (a[0] >> 16 & 3) == 2) tiru_alamat(m, nm, a[1] & ~3u, 4, "status shader"); break;
         }
      } else { keluh("jenis paket", h, gva + 4 * i); return; }
   }
}
static int kirim(struct ysl_kmd *k, const struct ysl_ib *ib, unsigned n, const struct ysl_mem *const *m, const uint8_t *tulis, unsigned nm, uint32_t *pagar) {
   (void)tulis;
   struct wddm *w = (void *)k; int r = 0; AcquireSRWLockExclusive(&w->kunci); if (w->awal) sapu(w, 0); uint32_t p = ++w->pagar; if (!p) p = ++w->pagar;
   uint32_t s = p % SLOT, *t = (uint32_t *)w->tutup.va + 16 + 8 * s; for (unsigned i = 0; (int32_t)(*(volatile uint32_t *)w->tutup.va - (p - SLOT + 1)) < 0 && p >= SLOT && i < 15000; i++) tidur_sebentar();
   t[0] = pkt7(0x46, 4); t[1] = 4; t[2] = w->tutup.gva; t[3] = 0; t[4] = p; MemoryBarrier();
   for (unsigned i = 0; i <= n && !r;) {      /* perintah penutup dihitung sebagai IB terakhir */
      struct ysl_render *c = w->j.q.perintah; unsigned muat = (w->j.q.n_perintah - 8) / 8, b = 0; if (muat > YSL_IB_MAKS) muat = YSL_IB_MAKS; D3DDDI_ALLOCATIONLIST *l = w->j.q.daftar; if (nm + 1 > w->j.q.n_daftar) { r = -1; break; }
      c->tanda = YSL_TANDA; while (i <= n && b < muat) { c->ib[b].gva = i < n ? ib[i].gva : w->tutup.gva + 64 + 32 * s; c->ib[b++].kata = i < n ? ib[i].kata : 5; i++; } c->n = b;
      for (unsigned q = 0; q < nm; q++) { l[q].hAllocation = m[q]->kmt; l[q].Value = 0; l[q].WriteOperation = tulis[q]; } l[nm].hAllocation = w->tutup.kmt; l[nm].Value = 0; l[nm].WriteOperation = 1;
      if (w->j.jalankan(w->j.a, 8 + 8 * b, nm + 1, &w->j.q)) r = -1;
   }
   if (!r && w->j.palsu) { unsigned g = 0; for (unsigned i = 0; i < n; i++) tiru(m, nm, ib[i].gva, ib[i].kata, 1, &g); *(volatile uint32_t *)w->tutup.va = p; }
   *pagar = p; ReleaseSRWLockExclusive(&w->kunci); return r;
}
static int tunggu(struct ysl_kmd *k, uint32_t pagar, uint64_t ns) {
   struct wddm *w = (void *)k; volatile uint32_t *s = w->tutup.va; LARGE_INTEGER a, b; for (int i = 0; i < 2000; i++) { if ((int32_t)(*s - pagar) >= 0) return 0; YieldProcessor(); } QueryPerformanceCounter(&a);
   int lama = 0; for (unsigned i = 0;; i++) { if ((int32_t)(*s - pagar) >= 0) return 0; if (i < 20) SwitchToThread(); else tidur_sebentar(); QueryPerformanceCounter(&b); uint64_t l = (uint64_t)(b.QuadPart - a.QuadPart) * 1000 / (uint64_t)w->f.QuadPart; if (l >= 400 && !lama) { lama = 1; char x[120]; snprintf(x, sizeof x, "[yslumd] menunggu GPU lebih dari 400 ms: pagar %u, sampai %u\n", pagar, *s); if (ysl_keluhan) ysl_keluhan(x); } if (l >= ns / 1000000 && ns != ~0ull) return -1; if (i % 256 == 255 && w->j.hilang(w->j.a)) return -2; if (l > 10000) return -2; }
}
static uint64_t waktu(struct ysl_kmd *k) { LARGE_INTEGER c; QueryPerformanceCounter(&c); int64_t f = ((struct wddm *)k)->f.QuadPart; return (uint64_t)(c.QuadPart / f) * 1000000000 + (uint64_t)(c.QuadPart % f) * 1000000000 / f; }
static void tutup(struct ysl_kmd *k) { struct wddm *w = (void *)k; if (w->pagar) tunggu(k, w->pagar, 2000000000); sapu(w, 1); w->j.bebas(w->j.a, w->tutup.kmt); VirtualFree(w->tutup.milik, 0, MEM_RELEASE); w->j.tutup(w->j.a); free(w); }
struct ysl_kmd *ysl_kmd_wddm(const struct ysl_jalur *j) {
   struct wddm *w = calloc(1, sizeof *w); if (!w) { j->tutup(j->a); return NULL; } w->k = (struct ysl_kmd){info, minta, lepas, kirim, tunggu, waktu, tutup, minta_layar, j->tampil ? tampilkan : NULL}; w->j = *j; w->akhir = &w->awal; InitializeSRWLock(&w->kunci); QueryPerformanceFrequency(&w->f);
   if (minta(&w->k, 64 + 32 * SLOT, 0, &w->tutup)) { j->tutup(j->a); free(w); return NULL; } *(volatile uint32_t *)w->tutup.va = 0; return &w->k;
}

/* ---- lewat D3DKMT ---- */
struct kmt { D3DKMT_HANDLE kartu, alat, konteks; struct ysl_halaman h; SRWLOCK kunci; };
static long k_alokasi(void *a, void *v, void *p, unsigned n, unsigned *h) { struct kmt *t = a; D3DDDI_ALLOCATIONINFO i = {.pSystemMem = v, .pPrivateDriverData = p, .PrivateDriverDataSize = n}; D3DKMT_CREATEALLOCATION c = {.hDevice = t->alat, .NumAllocations = 1, .pAllocationInfo = &i}; long r = D3DKMTCreateAllocation(&c); *h = i.hAllocation; return r; }
static long k_bebas(void *a, unsigned h) { struct kmt *t = a; D3DKMT_HANDLE g = h; D3DKMT_DESTROYALLOCATION d = {.hDevice = t->alat, .phAllocationList = &g, .AllocationCount = 1}; return D3DKMTDestroyAllocation(&d); }
static long k_pasang(void *a, unsigned g) {
   struct kmt *t = a; D3DKMT_HANDLE x = g; long r = 0; AcquireSRWLockExclusive(&t->kunci);
   if (!t->h.antrean) { D3DKMT_CREATEPAGINGQUEUE q = {.hDevice = t->alat}; if ((r = D3DKMTCreatePagingQueue(&q)) >= 0) { t->h.pagar = q.FenceValueCPUVirtualAddress; t->h.antrean = q.hPagingQueue; } }
   if (r >= 0) { D3DDDI_MAKERESIDENT m = {.hPagingQueue = t->h.antrean, .NumAllocations = 1, .AllocationList = &x, .Flags.CantTrimFurther = 1}; r = D3DKMTMakeResident(&m); if (r >= 0 && m.PagingFenceValue > t->h.perlu) t->h.perlu = m.PagingFenceValue; }
   ReleaseSRWLockExclusive(&t->kunci); return r < 0 ? r : 0;
}
static long k_jalankan(void *a, unsigned p, unsigned n, struct ysl_antre *q) {
   struct kmt *t = a; ysl_halaman_tunggu(&t->h); D3DKMT_RENDER r = {.hContext = t->konteks, .CommandLength = p, .AllocationCount = n, .NewCommandBufferSize = q->n_perintah, .NewAllocationListSize = q->n_daftar, .NewPatchLocationListSize = q->n_tambal}; long s = D3DKMTRender(&r); if (s < 0) return s;
   q->perintah = r.pNewCommandBuffer; q->n_perintah = r.NewCommandBufferSize; q->daftar = r.pNewAllocationList; q->n_daftar = r.NewAllocationListSize; q->tambal = r.pNewPatchLocationList; q->n_tambal = r.NewPatchLocationListSize; return 0;
}
static int k_hilang(void *a) { struct kmt *t = a; D3DKMT_GETDEVICESTATE g = {.hDevice = t->alat, .StateType = D3DKMT_DEVICESTATE_EXECUTION}; return D3DKMTGetDeviceState(&g) < 0 || g.ExecutionState != D3DKMT_DEVICEEXECUTION_ACTIVE; }
static long k_tampil(void *a, unsigned h, void *j, unsigned l, unsigned t) {
   D3DKMT_PRESENT p = {.hContext = ((struct kmt *)a)->konteks, .hWindow = j, .hSource = h, .SrcRect = {0, 0, l, t}, .DstRect = {0, 0, l, t}}; RECT r = {0, 0, l, t}; p.SubRectCnt = 1; p.pSrcSubRects = &r; p.Flags.Blt = p.Flags.SrcRectValid = p.Flags.DstRectValid = 1; ysl_halaman_tunggu(&((struct kmt *)a)->h); return D3DKMTPresent(&p);
}
static void k_tutup(void *a) { struct kmt *t = a; if (t->h.antrean) { D3DDDI_DESTROYPAGINGQUEUE d = {t->h.antrean}; D3DKMTDestroyPagingQueue(&d); } if (t->konteks) { D3DKMT_DESTROYCONTEXT d = {t->konteks}; D3DKMTDestroyContext(&d); } if (t->alat) { D3DKMT_DESTROYDEVICE d = {t->alat}; D3DKMTDestroyDevice(&d); } if (t->kartu) { D3DKMT_CLOSEADAPTER d = {t->kartu}; D3DKMTCloseAdapter(&d); } free(t); }
struct ysl_kmd *ysl_kmd_wddm_buka(void *hdc) {
   struct kmt *t = calloc(1, sizeof *t); if (!t) return NULL; HDC d = hdc ? hdc : GetDC(NULL); D3DKMT_OPENADAPTERFROMHDC o = {.hDc = d}; long s = D3DKMTOpenAdapterFromHdc(&o); if (!hdc) ReleaseDC(NULL, d); if (s < 0) { free(t); return NULL; } t->kartu = o.hAdapter;
   struct ysl_adapter y = {0}; D3DKMT_QUERYADAPTERINFO q = {.hAdapter = t->kartu, .Type = KMTQAITYPE_UMDRIVERPRIVATE, .pPrivateDriverData = &y, .PrivateDriverDataSize = sizeof y}; if (D3DKMTQueryAdapterInfo(&q) < 0 || y.tanda != YSL_TANDA || y.versi != YSL_VERSI) goto gagal;
   D3DKMT_CREATEDEVICE c = {.hAdapter = t->kartu}; if (D3DKMTCreateDevice(&c) < 0) goto gagal; t->alat = c.hDevice;
   D3DKMT_CREATECONTEXT x = {.hDevice = t->alat, .ClientHint = D3DKMT_CLIENTHINT_OPENGL}; if (D3DKMTCreateContext(&x) < 0) goto gagal; t->konteks = x.hContext;
   InitializeSRWLock(&t->kunci); struct ysl_jalur j = {t, k_alokasi, k_bebas, k_jalankan, k_hilang, k_tutup, k_tampil, y.pasang ? k_pasang : NULL, {x.pCommandBuffer, x.CommandBufferSize, x.pAllocationList, x.AllocationListSize, x.pPatchLocationList, x.PatchLocationListSize}, .palsu = y.gpu ? 0 : y.palsu ? y.palsu : 1, .mhz = y.mhz}; return ysl_kmd_wddm(&j);
gagal:
   k_tutup(t); return NULL;
}
