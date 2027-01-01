/* Antrean perintah untuk yslgpu.sys. Lihat yslgpu.h. SPDX-License-Identifier: GPL-2.0-only */
#include "yslgpu.h"
#define K(h) ((struct kartu *)(h))
#define RATA(v, n) (((v) + (n) - 1) & ~((n) - 1))
#define TERBANG 256u
static struct { u32 g_pagar; UINT pagar; int bisu /* bagian GPU dari kiriman campuran: belum boleh dilaporkan */, antrean; } F[TERBANG]; static volatile LONG kepala, ekor;      /* kiriman yang sedang dikerjakan GPU: diisi utas antrean, dikosongkan interupsi */

/* ---- kabar ke Windows: harus di tingkat interupsi ----
   Catatan "selesai sampai mana" (kepala, pagar_selesai) dan laporannya hanya boleh berubah di bawah satu kunci, dan utas antrean baru boleh menganggap GPU diam SESUDAH laporannya masuk. Kalau tidak, laporan
   pemotongan bisa menyebut pagar yang lebih tua dari laporan sebelumnya. Driver WDDM 1.2 tidak pernah dipotong; driver 2.0 dipotong tiap ada pekerjaan halaman, lalu penjadwal Windows berputar selamanya sambil
   memegang kuncinya (HP beku, 0x133) atau berhenti dengan 0x119/1. Terbukti dengan adu.exe di Windows tiruan. */
static volatile LONG kunci_lapor;
static u64 lapor_kunci(void) { u64 d; __asm__ volatile("mrs %0, daif\n\tmsr daifset, #2" : "=r"(d) : : "memory"); while (InterlockedExchange(&kunci_lapor, 1)) YieldProcessor(); return d; }      /* hanya dipanggil di tingkat interupsi; interupsi ditutup supaya rutin interupsi lain di prosesor yang sama tidak masuk */
static void lapor_buka(u64 d) { InterlockedExchange(&kunci_lapor, 0); __asm__ volatile("msr daif, %0" : : "r"(d) : "memory"); }
static BOOLEAN kabari(PVOID p) {
    struct kartu *k = p; DXGKARGCB_NOTIFY_INTERRUPT_DATA *d = &k->kabar; u64 s = lapor_kunci();
    if (d->InterruptType == DXGK_INTERRUPT_DMA_PREEMPTED) d->DmaPreempted.LastCompletedFenceId = (UINT)k->pagar_selesai[d->DmaPreempted.NodeOrdinal]; else { k->pagar_selesai[d->DmaCompleted.NodeOrdinal] = (LONG)d->DmaCompleted.SubmissionFenceId; k->st.selesai++; }
    k->dx.DxgkCbNotifyInterrupt(k->dx.DeviceHandle, d); k->dx.DxgkCbQueueDpc(k->dx.DeviceHandle); lapor_buka(s); return TRUE;
}
static void lapor(struct kartu *k, UINT pagar, int potong, int antrean) { pita(PT_LAPOR, pagar, (u32)potong);
    BOOLEAN b; RtlZeroMemory(&k->kabar, sizeof k->kabar);
    if (potong) { k->kabar.InterruptType = DXGK_INTERRUPT_DMA_PREEMPTED; k->kabar.DmaPreempted.PreemptionFenceId = pagar; k->kabar.DmaPreempted.NodeOrdinal = (UINT)antrean; } else { k->kabar.InterruptType = DXGK_INTERRUPT_DMA_COMPLETED; k->kabar.DmaCompleted.SubmissionFenceId = pagar; k->kabar.DmaCompleted.NodeOrdinal = (UINT)antrean; }
    NTSTATUS s = k->dx.DxgkCbSynchronizeExecution(k->dx.DeviceHandle, kabari, k, 0, &b); if (!NT_SUCCESS(s)) { KIRQL q; static int n; if (n++ < 3) h_log("tanpa interupsi untuk melapor (%x)\n", s); KeRaiseIrql(HIGH_LEVEL - 2, &q); kabari(k); KeLowerIrql(q); }
}
static volatile LONG t_masuk, t_selesai; static KEVENT t_ada;      /* GPU tiruan berjeda, lihat utas_tiruan */
static BOOLEAN petik(PVOID p) {      /* tingkat interupsi: laporkan semua yang sudah selesai di GPU */
    struct kartu *k = p; u64 s = lapor_kunci(); u32 sampai = k->lambat ? (u32)t_selesai : gpu_sampai(&k->g); LONG i = kepala; int ada[2] = {0, 0}; UINT terakhir[2] = {0, 0};
    for (; i != ekor && (s32)(sampai - F[(u32)i % TERBANG].g_pagar) >= 0; i++) if (!F[(u32)i % TERBANG].bisu) { int a = F[(u32)i % TERBANG].antrean; terakhir[a] = F[(u32)i % TERBANG].pagar; ada[a] = 1; k->st.selesai++; }
    for (UINT a = 0; a < ANTREAN; a++) if (ada[a]) { DXGKARGCB_NOTIFY_INTERRUPT_DATA d; RtlZeroMemory(&d, sizeof d); d.InterruptType = DXGK_INTERRUPT_DMA_COMPLETED; d.DmaCompleted.SubmissionFenceId = terakhir[a]; d.DmaCompleted.NodeOrdinal = a; k->pagar_selesai[a] = (LONG)terakhir[a]; k->dx.DxgkCbNotifyInterrupt(k->dx.DeviceHandle, &d); k->dx.DxgkCbQueueDpc(k->dx.DeviceHandle); }
    int maju = i != kepala; MemoryBarrier(); kepala = i; lapor_buka(s); return (BOOLEAN)maju;
}
void kirim_sela(struct kartu *k) { petik(k); }
static void petik_paksa(struct kartu *k) { BOOLEAN b; if (kepala != ekor && !NT_SUCCESS(k->dx.DxgkCbSynchronizeExecution(k->dx.DeviceHandle, petik, k, 0, &b))) { KIRQL q; KeRaiseIrql(HIGH_LEVEL - 2, &q); petik(k); KeLowerIrql(q); } }
int kirim_diam(struct kartu *k, u32 ms) {      /* tunggu semua yang sudah masuk GPU selesai dan terlapor; PASSIVE_LEVEL */
    for (u64 b = h_waktu() + (u64)ms * 1000; kepala != ekor;) { LARGE_INTEGER t; t.QuadPart = -10000; (void)KeWaitForSingleObject(&k->sampai, Executive, KernelMode, FALSE, &t); if (k->batal) return -1; petik_paksa(k); if (h_waktu() > b) return -1; }      /* 1 ms: tetap jalan walau interupsinya hilang */
    return 0;
}

/* ---- salinan gambar ---- */
static u32 fmt_gpu(u32 f, u32 *urut) {      /* D3DDDIFORMAT -> format dan urutan warna mesin 2D */
    *urut = 0; switch (f) { case D3DDDIFMT_A8R8G8B8: case D3DDDIFMT_X8R8G8B8: *urut = 1; return 48; case D3DDDIFMT_A8B8G8R8: case D3DDDIFMT_X8B8G8R8: return 48; case D3DDDIFMT_A2B10G10R10: return 55; case D3DDDIFMT_A2R10G10B10: *urut = 1; return 55; case D3DDDIFMT_R5G6B5: *urut = 1; return 14; case D3DDDIFMT_A16B16G16R16F: return 98; default: return 0; }
}
static u32 byte_titik(u32 f) { return f == D3DDDIFMT_R5G6B5 ? 2 : f == D3DDDIFMT_A16B16G16R16F ? 8 : 4; }
static void salin_cpu(struct kartu *k, const struct k_salin *s) {
    PMDL m1, m2; struct alok *a = s->dari, *b = s->k.a; u32 u = byte_titik(b->a.format); u8 *p = mem_cpu(k, a, &m1), *q = mem_cpu(k, b, &m2); if (!p || !q) { static int n; if (n++ < 10) h_log("salin: memori belum terpasang (%p %p)\n", p, q); }
    else for (u32 i = 0; i < s->k.n; i++) for (int y = 0; y < s->r[i].t; y++) { int ky = s->r[i].y + y, ay = ky + s->geser_y, ax = s->r[i].x + s->geser_x; if (ky < 0 || ay < 0 || ax < 0 || (u32)ky >= b->a.tinggi || (u32)ay >= a->a.tinggi || (u32)(ax + s->r[i].l) > a->a.lebar || (u32)(s->r[i].x + s->r[i].l) > b->a.lebar) continue; RtlCopyMemory(q + (SIZE_T)ky * b->a.pitch + s->r[i].x * u, p + (SIZE_T)ay * a->a.pitch + ax * u, s->r[i].l * u); }
    if (p) mem_cpu_lepas(p, m1); if (q) mem_cpu_lepas(q, m2);
}
static void warna_cpu(struct kartu *k, const struct k_warna *s) { PMDL m; struct alok *b = s->k.a; u8 *q = mem_cpu(k, b, &m); if (!q) return; for (u32 i = 0; i < s->k.n; i++) for (int y = 0; y < s->r[i].t; y++) for (int x = 0; x < s->r[i].l; x++) if ((u32)(s->r[i].y + y) < b->a.tinggi && (u32)(s->r[i].x + x) < b->a.lebar) ((u32 *)(q + (SIZE_T)(s->r[i].y + y) * b->a.pitch))[s->r[i].x + x] = s->warna; mem_cpu_lepas(q, m); }
static int ruang(struct kartu *k, u32 kata) { for (u64 b = h_waktu() + 2000000; gpu_ada_tempat(&k->g) < kata;) { gpu_dorong(&k->g); h_tunda(200); if (k->batal) return -1; petik_paksa(k); if (h_waktu() > b) return -1; } return 0; }
/* Perintah salin disusun di bufer perintah sendiri (IB), 64 petak 4 KiB bergiliran, bukan langsung di cincin: kalau langsung di cincin, kiriman aplikasi sesudahnya ditolak pemroses perintah (terbukti di HP). */
#define PETAK 64u
#define PETAK_KATA 1024u
static struct { u32 petak, isi, pagar[PETAK]; } P2;
static void petak_kirim(struct kartu *k) { if (!P2.isi) return; sinkron(); if (!ruang(k, KIRIMAN_KATA + 4)) gpu_perintah(&k->g, k->ib2d.gva + P2.petak * PETAK_KATA * 4, P2.isi); P2.pagar[P2.petak] = k->g.pagar + 1; P2.petak = (P2.petak + 1) % PETAK; P2.isi = 0; }
static u32 *petak(struct kartu *k, u32 kata) {      /* tempat untuk sekian kata; petak yang masih dibaca GPU ditunggu dulu */
    if (P2.isi + kata > PETAK_KATA) petak_kirim(k); if (!P2.isi) for (u64 b = h_waktu() + 2000000; P2.pagar[P2.petak] && (s32)(gpu_sampai(&k->g) - P2.pagar[P2.petak]) < 0;) { gpu_dorong(&k->g); h_tunda(200); if (k->batal || h_waktu() > b) return NULL; petik_paksa(k); } u32 *p = (u32 *)k->ib2d.va + P2.petak * PETAK_KATA + P2.isi; P2.isi += kata; return p;
}
static void salin_gpu(struct kartu *k, const struct k_salin *s) {
    struct alok *a = s->dari, *b = s->k.a; u32 u1, u2, f1 = fmt_gpu(a->a.format, &u1), f2 = fmt_gpu(b->a.format, &u2), t[96]; if (!f1 || !f2) { static int n; if (n++ < 10) h_log("salin: format %d -> %d belum didukung\n", a->a.format, b->a.format); return; }
    struct gambar2d x = {a->a.gva, a->a.pitch, (u8)f1, (u8)u1, a->a.tinggi}, y = {b->a.gva, b->a.pitch, (u8)f2, (u8)u2, b->a.tinggi};
    for (u32 i = 0; i < s->k.n; i++) { int ax = s->r[i].x + s->geser_x, ay = s->r[i].y + s->geser_y; if (ax < 0 || ay < 0 || s->r[i].x < 0 || s->r[i].y < 0 || s->r[i].l <= 0 || s->r[i].t <= 0) continue; u32 n = gpu_2d_salin(t, &x, (u32)ax, (u32)ay, &y, (u32)s->r[i].x, (u32)s->r[i].y, (u32)s->r[i].l, (u32)s->r[i].t), *q = petak(k, n); if (!q) return; for (u32 j = 0; j < n; j++) q[j] = t[j]; k->st.salin++; }
}
static void siram(struct kartu *k) { u32 t[8], n = gpu_2d_siram(t, k->g.catatan.gva + 4 * CT_UJI, 0), *q = petak(k, n); if (q) for (u32 j = 0; j < n; j++) q[j] = t[j]; petak_kirim(k); }

/* ---- kotak hitam: kiriman yang membuat GPU macet disimpan utuh (perintah dan keadaan register) ke C:\Windows\Temp\yslgpu-macet.bin, dibongkar alat/gpu/emulator/bongkar_macet.py ---- */
#define REKAM 32u
static struct { u32 g_pagar, n; struct { u32 gva, kata; } ib[YSL_IB_MAKS]; } Rk[REKAM]; static u32 rk_n;
static void rekam(const struct k_gpu *g, u32 n, u32 g_pagar) { u32 i = rk_n++ % REKAM; Rk[i].g_pagar = g_pagar; Rk[i].n = n < YSL_IB_MAKS ? n : YSL_IB_MAKS; RtlCopyMemory(Rk[i].ib, g->ib, Rk[i].n * 8); }
static void macet_simpan(struct kartu *k) {
    static const UNICODE_STRING nama = RTL_CONSTANT_STRING(L"\\SystemRoot\\Temp\\yslgpu-macet.bin"); enum { MAKS = 2 << 20 }; u32 *b = ExAllocatePool2(POOL_FLAG_NON_PAGED, MAKS, TAG), w = 0, sampai = gpu_sampai(&k->g), ada = 0; if (!b) return;
    b[w++] = 0x4C505359; b[w++] = sampai; b[w++] = k->g.pagar; u32 *nr = &b[w++]; *nr = 0; static const struct { u16 a, z; } D[] = {{0x0, 0x3}, {0x4D2, 0x4D4}, {0x4E0, 0x4F6}, {0x4F8, 0x52A}, {0x530, 0x534}, {0x800, 0x81B}, {0x81F, 0x842}, {0xB00, 0xB13}, {0xB15, 0xB1D}, {0xB1E, 0xB29}, {0xB78, 0xB80}};      /* hanya register yang pasti ada (daftar a5xx di driver kgsl) */
    for (u32 i = 0; i < sizeof D / sizeof *D; i++) for (u32 r = D[i].a; r < D[i].z; r++) { b[w++] = r; b[w++] = rd(k->g.r + 4 * r); ++*nr; }
    struct { u32 gva, kata, dalam; } *a = (void *)(b + MAKS / 4 - 3 * 1024); u32 na = 0; for (u32 i = 0; i < REKAM; i++) if (Rk[i].g_pagar == sampai + 1 && Rk[i].n) { ada = 1; for (u32 j = 0; j < Rk[i].n; j++) { a[na].gva = Rk[i].ib[j].gva; a[na].kata = Rk[i].ib[j].kata; a[na++].dalam = 1; } }
    u32 *ni = &b[w++]; *ni = 0; for (u32 i = 0; i < na; i++) {
        if (w + 3 + a[i].kata > MAKS / 4 - 3 * 1024 - 8) break; u32 kep = w; b[w++] = a[i].gva; b[w++] = a[i].dalam; w++; u32 n = mem_baca(k, a[i].gva, b + w, a[i].kata); b[kep + 2] = n; ++*ni; const u32 *c = b + w; w += n;
        for (u32 j = 0; j < n && a[i].dalam < 4;) { u32 h = c[j++], l = h >> 28 == 4 ? h & 0x7F : h & 0x3FFF, op = h >> 16 & 0x7F; if (h >> 28 != 4 && h >> 28 != 7) break; if (h >> 28 == 7 && (op == 0x3F || op == 0x37 || op == 0x57) && j + 2 < n && na < 1020) { int dua = 0; for (u32 q = 0; q < na; q++) dua |= a[q].gva == c[j]; if (!dua) { a[na].gva = c[j]; a[na].kata = c[j + 2] & 0xFFFFF; a[na++].dalam = a[i].dalam + 1; } } j += l; } }
    OBJECT_ATTRIBUTES o; IO_STATUS_BLOCK s; HANDLE h; InitializeObjectAttributes(&o, (PUNICODE_STRING)&nama, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL); if (NT_SUCCESS(ZwCreateFile(&h, GENERIC_WRITE | SYNCHRONIZE, &o, &s, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OVERWRITE_IF, FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE | FILE_WRITE_THROUGH, NULL, 0))) { ZwWriteFile(h, NULL, NULL, NULL, &s, b, 4 * w, NULL, NULL); ZwClose(h); }
    h_log("kotak hitam: kiriman %d, %d bufer perintah, %d kata%s\n", sampai + 1, *ni, w, ada ? "" : " (bukan kiriman aplikasi)"); ExFreePoolWithTag(b, TAG);
}

/* ---- utas antrean ---- */
static void kerjakan(struct kartu *k, struct kiriman *q) {
    if (q->potong) { if (kirim_diam(k, 3000)) return; lapor(k, q->pagar, 1, q->antrean); return; }      /* semua yang sudah dikirim selesai dulu, baru permintaan berhenti dijawab */
    pita(PT_KERJA, q->pagar, q->n); int gpu = 0, tiru = 0; const u8 *p = q->isi, *z = p + q->n; if (!k->gpu && !k->lambat) (void)kirim_diam(k, 1000);
    while (p + sizeof(struct kerja) <= z) {
        const struct kerja *j = (const void *)p; if (j->panjang < sizeof *j || p + j->panjang > z) { h_log("catatan kerja rusak di pagar %d\n", q->pagar); k->st.galat++; break; } p += j->panjang;
        if (j->jenis == K_GPU || j->jenis == K_SALIN || j->jenis == K_WARNA) {
            if (!k->gpu && k->lambat && j->jenis == K_GPU) { tiru = 1; continue; } if (!k->gpu) { if (k->lambat) (void)kirim_diam(k, 3000); if (j->jenis == K_SALIN) salin_cpu(k, (const void *)j); else if (j->jenis == K_WARNA) warna_cpu(k, (const void *)j); continue; }
            k->pelan = 0; if (k->g.mhz != k->mhz_boleh && !kirim_diam(k, 1000)) { pita(PT_CLOCK, k->mhz_boleh, 0); gpu_clock(&k->g, k->mhz_boleh); pita(PT_CLOCK_Z, k->g.mhz, 0); }
            if (!gpu) { if (ruang(k, KIRIMAN_KATA + 16)) { h_log("cincin GPU penuh terus\n"); k->st.galat++; return; } gpu_buka(&k->g); gpu = 1; }
            if (j->jenis == K_GPU) { const struct k_gpu *g = (const void *)j; static int lihat; if (jejak_sisa > 0 && lihat < 6) { lihat++; h_log("  kiriman aplikasi, pagar %d, %d IB\n", q->pagar, j->n); for (u32 i = 0; i < j->n && i < 4; i++) mem_intip(k, g->ib[i].gva, g->ib[i].kata, "IB"); } rekam(g, j->n, k->g.pagar + 1); for (u32 i = 0; i < j->n; i++) { if (ruang(k, KIRIMAN_KATA + 4)) return; gpu_perintah(&k->g, g->ib[i].gva, g->ib[i].kata); } }
            else if (j->jenis == K_SALIN) { salin_gpu(k, (const void *)j); siram(k); }
        } else {
            if (gpu) { F[ekor % TERBANG].g_pagar = gpu_tutup(&k->g); F[ekor % TERBANG].bisu = 1; MemoryBarrier(); InterlockedIncrement(&ekor); gpu = 0; }
            if (kirim_diam(k, 3000)) { h_log("GPU tidak selesai sebelum pekerjaan halaman\n"); k->st.galat++; } pita(PT_HAL, j->jenis, j->n); mem_kerjakan(k, j); pita(PT_HAL_Z, j->jenis, 0);
        }
    }
    if (gpu) { while (ekor - kepala >= (LONG)TERBANG - 2) if (kirim_diam(k, 1000)) return; u32 e = (u32)ekor % TERBANG; F[e].pagar = q->pagar; F[e].antrean = q->antrean; F[e].bisu = 0; F[e].g_pagar = k->g.pagar + 1; MemoryBarrier(); InterlockedIncrement(&ekor); (void)gpu_tutup(&k->g); pita(PT_KIRIM, k->g.pagar, k->g.tulis); }      /* dicatat sebelum dikirim: interupsinya bisa datang seketika */
    else if (tiru) { u32 e = (u32)ekor % TERBANG; F[e].pagar = q->pagar; F[e].antrean = q->antrean; F[e].bisu = 0; F[e].g_pagar = (u32)t_masuk + 1; MemoryBarrier(); InterlockedIncrement(&ekor); InterlockedIncrement(&t_masuk); pita(PT_KIRIM, (u32)t_masuk, 0); KeSetEvent(&t_ada, IO_NO_INCREMENT, FALSE); }
    else if (!kirim_diam(k, 3000)) lapor(k, q->pagar, 0, q->antrean);
}
/* Hanya untuk Windows tiruan (Palsu=2, Lambat=mikrodetik): kiriman selesai belakangan lewat "interupsi" buatan, kadang beberapa sekaligus, supaya urutan kejadian di penjadwal Windows seperti GPU asli. */
static void utas_tiruan(PVOID p) {
    struct kartu *k = p; KeSetPriorityThread(KeGetCurrentThread(), LOW_REALTIME_PRIORITY + 2); u32 acak = 1;
    while (!k->berhenti) {
        LARGE_INTEGER t; t.QuadPart = -5000000; (void)KeWaitForSingleObject(&t_ada, Executive, KernelMode, FALSE, &t);
        while (!k->berhenti && t_selesai != t_masuk) { acak = acak * 1103515245 + 12345; LARGE_INTEGER j; j.QuadPart = -(LONGLONG)(k->lambat / 4 + (acak >> 16) % k->lambat) * 10; (void)KeDelayExecutionThread(KernelMode, FALSE, &j); if (acak >> 28 & 1) InterlockedExchange(&t_selesai, t_masuk); else InterlockedIncrement(&t_selesai); BOOLEAN b; (void)k->dx.DxgkCbSynchronizeExecution(k->dx.DeviceHandle, petik, k, 0, &b); }
    }
    PsTerminateSystemThread(STATUS_SUCCESS);
}
static void utas(PVOID p) {
    struct kartu *k = p; KeSetPriorityThread(KeGetCurrentThread(), LOW_REALTIME_PRIORITY);
    while (!k->berhenti) {
        LARGE_INTEGER t; t.QuadPart = kepala != ekor ? k->ada_sela ? -20000 : -10000 : -5000000; (void)KeWaitForSingleObject(&k->ada, Executive, KernelMode, FALSE, &t); LIST_ENTRY *e;
        while (!k->berhenti && (e = ExInterlockedRemoveHeadList(&k->antre, &k->kunci))) { struct kiriman *q = CONTAINING_RECORD(e, struct kiriman, antre); (void)KeWaitForSingleObject(&k->kerja, Executive, KernelMode, FALSE, NULL); if (!k->batal) kerjakan(k, q); KeSetEvent(&k->kerja, IO_NO_INCREMENT, FALSE); ExInterlockedInsertTailList(&k->bebas, e, &k->kunci); k->terakhir = h_waktu(); }
        if (InterlockedExchange(&k->tampilkan, 0)) layar_palsu(k); if (k->sela_mati == 1) { k->sela_mati = 2; h_log("interupsi membanjir: dibungkam, mulai sekarang dipantau pewaktu\n"); k->ada_sela = 0; (void)ExSetTimerResolution(10000, TRUE); if (k->vsync_nyala) layar_detak(k, 1); } if (!k->batal) petik_paksa(k);
        if (k->hemat && k->gpu && !k->pelan && kepala == ekor && h_waktu() - k->terakhir > 300000) { (void)KeWaitForSingleObject(&k->kerja, Executive, KernelMode, FALSE, NULL); if (!k->batal) { k->pelan = 1; pita(PT_CLOCK, 133, 1); gpu_clock(&k->g, 133); pita(PT_CLOCK_Z, 133, 1); } KeSetEvent(&k->kerja, IO_NO_INCREMENT, FALSE); }
    }
    PsTerminateSystemThread(STATUS_SUCCESS);
}
static void utas_tulis(PVOID p) {      /* disk dan registry bisa tertahan berdetik-detik (saat boot, kartu SD); kalau itu di utas antrean, Windows mengira GPU macet */
    struct kartu *k = p; LARGE_INTEGER t; t.QuadPart = jejak_sisa > 0 ? -2000000 : -10000000; while (!k->berhenti) { (void)KeWaitForSingleObject(&k->bangun, Executive, KernelMode, FALSE, &t); pita(PT_DETAK, (u32)kepala, (u32)ekor); jaga_tepuk(); penjaga_aman(k); tegangan_pantau(k); if (catatan_baru()) catatan_simpan(); } PsTerminateSystemThread(STATUS_SUCCESS);
}
static NTSTATUS utas_baru(struct kartu *k, PKSTART_ROUTINE f, PKTHREAD *o) { HANDLE h; OBJECT_ATTRIBUTES a; InitializeObjectAttributes(&a, NULL, OBJ_KERNEL_HANDLE, NULL, NULL); NTSTATUS s = PsCreateSystemThread(&h, THREAD_ALL_ACCESS, &a, NULL, NULL, f, k); if (!NT_SUCCESS(s)) return s; s = ObReferenceObjectByHandle(h, THREAD_ALL_ACCESS, *PsThreadType, KernelMode, (PVOID *)o, NULL); ZwClose(h); return s; }
NTSTATUS kirim_mulai(struct kartu *k) {
    InitializeListHead(&k->bebas); InitializeListHead(&k->antre); KeInitializeSpinLock(&k->kunci); KeInitializeEvent(&k->ada, SynchronizationEvent, FALSE); KeInitializeEvent(&k->sampai, SynchronizationEvent, FALSE); KeInitializeEvent(&k->bangun, SynchronizationEvent, FALSE); KeInitializeEvent(&k->kerja, SynchronizationEvent, TRUE); k->batal = 0; k->pelan = 0; k->terakhir = h_waktu(); kepala = ekor = 0; RtlZeroMemory(&P2, sizeof P2); for (int i = 0; i < KIRIMAN_N; i++) InsertTailList(&k->bebas, &k->kr[i].antre);
    k->berhenti = 0; NTSTATUS s = utas_baru(k, utas, &k->utas); if (NT_SUCCESS(s)) s = utas_baru(k, utas_tulis, &k->penulis); if (NT_SUCCESS(s) && k->lambat) { t_masuk = t_selesai = 0; KeInitializeEvent(&t_ada, SynchronizationEvent, FALSE); (void)ExSetTimerResolution(10000, TRUE); s = utas_baru(k, utas_tiruan, &k->tiruan); } return s;
}
static void tunggu_utas(PKTHREAD *t) { if (*t) { (void)KeWaitForSingleObject(*t, Executive, KernelMode, FALSE, NULL); ObDereferenceObject(*t); *t = NULL; } }
void kirim_selesai(struct kartu *k) { if (!k->utas && !k->penulis) return; k->berhenti = 1; KeSetEvent(&k->ada, 0, FALSE); KeSetEvent(&k->bangun, 0, FALSE); if (k->tiruan) KeSetEvent(&t_ada, 0, FALSE); tunggu_utas(&k->tiruan); tunggu_utas(&k->utas); tunggu_utas(&k->penulis); }

/* ---- yang dipanggil Windows ---- */
#define KARTU(h) (((struct konteks *)(h))->k)
/* Windows menentukan memori yang harus terpasang dari daftar tambalan, bukan dari daftar memori: tanpa ini GPU membaca alamat kosong. Tiap memori disebut sekali, tanpa letak yang perlu ditambal. */
static int sebut(D3DDDI_PATCHLOCATIONLIST **o, UINT sisa, u32 awal, u32 n) { if (sisa < n) return -1; for (u32 i = 0; i < n; i++) { RtlZeroMemory(*o, sizeof **o); (*o)->AllocationIndex = awal + i; ++*o; } return 0; }
static NTSTATUS tolak(u32 di, NTSTATUS s) { static int x; pita(PT_TOLAK, di, (u32)s); if (s != STATUS_GRAPHICS_INSUFFICIENT_DMA_BUFFER && x++ < 40) h_log("kiriman ditolak di %d: %x\n", di, s); return s; }
NTSTATUS DdiRender(IN_CONST_HANDLE h, INOUT_PDXGKARG_RENDER r) {
    sinkron();      /* masih di utas dan prosesor pengirim: tulisan write-combine-nya harus sudah sampai di RAM sebelum GPU membacanya (utas antrean berjalan di prosesor lain) */
    pita(PT_RENDER, r->CommandLength, r->AllocationListSize); struct kartu *k = KARTU(h); u32 n; if (r->CommandLength < sizeof(struct ysl_render) || r->DmaSize < 16) return tolak(1, STATUS_INVALID_PARAMETER); const struct ysl_render *u = r->pCommand; struct k_gpu *g = r->pDmaBufferPrivateData;
    __try {
        if (k->umd_cpu && u->tanda == YSL_TANDA_SALIN) {
            struct buka *s = r->AllocationListSize >= 2 ? r->pAllocationList[0].hDeviceSpecificAllocation : NULL, *t = s ? r->pAllocationList[1].hDeviceSpecificAllocation : NULL; if (!s || !s->a || !t || !t->a) { h_log("salinan: %d memori di daftar, asal %p %p, tujuan %p %p, tambalan %d -> %d, multi %d\n", r->AllocationListSize, s, s ? s->a : NULL, t, t ? t->a : NULL, r->PatchLocationListInSize, r->PatchLocationListOutSize, r->MultipassOffset); return tolak(2, STATUS_INVALID_PARAMETER); }
            struct k_salin *q = r->pDmaBufferPrivateData; u32 b = RATA((u32)FIELD_OFFSET(struct k_salin, r) + 8, 8u); if (r->DmaBufferPrivateDataSize < b) return tolak(3, STATUS_GRAPHICS_INSUFFICIENT_DMA_BUFFER);
            RtlZeroMemory(q, b); q->k.jenis = K_SALIN; q->k.n = 1; q->k.panjang = b; q->k.a = t->a; q->dari = s->a; q->r[0].l = (s16)min(s->a->a.lebar, t->a->a.lebar); q->r[0].t = (s16)min(s->a->a.tinggi, t->a->a.tinggi);
            if (sebut(&r->pPatchLocationListOut, r->PatchLocationListOutSize, 0, 2)) return tolak(4, STATUS_GRAPHICS_INSUFFICIENT_DMA_BUFFER); r->pDmaBufferPrivateData = (u8 *)q + b; RtlZeroMemory(r->pDmaBuffer, 16); r->pDmaBuffer = (u8 *)r->pDmaBuffer + 16; return STATUS_SUCCESS;
        }
        if (u->tanda != YSL_TANDA) return tolak(5, STATUS_ILLEGAL_INSTRUCTION); n = *(volatile const uint32_t *)&u->n; if (!n || n > YSL_IB_MAKS || r->CommandLength < FIELD_OFFSET(struct ysl_render, ib) + 8 * n) return tolak(6, STATUS_INVALID_USER_BUFFER);
        u32 p = RATA((u32)FIELD_OFFSET(struct k_gpu, ib) + 8 * n, 8u); if (r->DmaBufferPrivateDataSize < p || r->PatchLocationListOutSize < r->AllocationListSize) return tolak(7, STATUS_GRAPHICS_INSUFFICIENT_DMA_BUFFER);
        RtlCopyMemory(g->ib, u->ib, 8 * n); g->k.jenis = K_GPU; g->k.n = (u16)n; g->k.panjang = p; g->k.a = NULL; r->pDmaBufferPrivateData = (u8 *)g + p; RtlZeroMemory(r->pDmaBuffer, 16); r->pDmaBuffer = (u8 *)r->pDmaBuffer + 16;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return tolak(8, STATUS_INVALID_USER_BUFFER); }
    for (u32 i = 0; i < n; i++) {      /* tiap perintah harus berada utuh di memori yang disebut, supaya pasti terpasang saat dijalankan */
        u32 a = g->ib[i].gva, l = g->ib[i].kata * 4; int ok = 0; if ((a & 3) || !l || g->ib[i].kata >= 1 << 20) return tolak(9, STATUS_ILLEGAL_INSTRUCTION);
        for (u32 j = 0; j < r->AllocationListSize && !ok; j++) { struct buka *b = r->pAllocationList[j].hDeviceSpecificAllocation; ok = b && b->a && a >= b->a->a.gva && l <= b->a->n && a - b->a->a.gva <= b->a->n - l; }
        if (!ok) { static int x; if (x++ < 10) h_log("perintah di %x tidak ada di daftar memori\n", a); return tolak(10, STATUS_ACCESS_VIOLATION); }
    }
    (void)sebut(&r->pPatchLocationListOut, r->PatchLocationListOutSize, 0, r->AllocationListSize); return STATUS_SUCCESS;
}
NTSTATUS DdiPresent(IN_CONST_HANDLE h, INOUT_PDXGKARG_PRESENT p) {
    sinkron(); struct kartu *k = KARTU(h); (void)k; JEJAK("  tampil sifat %x, %d kotak, data %d\n", p->Flags.Value, p->SubRectCnt, p->DmaBufferPrivateDataSize); if (p->Flags.Flip) return STATUS_SUCCESS;      /* lewat DdiSetVidPnSourceAddress */
    struct buka *s = p->pAllocationList[DXGK_PRESENT_SOURCE_INDEX].hDeviceSpecificAllocation, *d = p->pAllocationList[DXGK_PRESENT_DESTINATION_INDEX].hDeviceSpecificAllocation; if (!d || !d->a || (!p->Flags.ColorFill && (!s || !s->a))) return tolak(11, STATUS_INVALID_PARAMETER);
    u32 dari = p->MultipassOffset, n = p->SubRectCnt; static int x; int l1 = p->SrcRect.right - p->SrcRect.left, t1 = p->SrcRect.bottom - p->SrcRect.top, l2 = p->DstRect.right - p->DstRect.left, t2 = p->DstRect.bottom - p->DstRect.top;
    if (!p->Flags.ColorFill && (l1 != l2 || t1 != t2) && x++ < 10) h_log("salinan berubah ukuran %dx%d -> %dx%d dikerjakan tanpa skala\n", l1, t1, l2, t2);
    while (dari < n) {
        u32 kep = (u32)(p->Flags.ColorFill ? FIELD_OFFSET(struct k_warna, r) : FIELD_OFFSET(struct k_salin, r)), muat = p->DmaBufferPrivateDataSize > kep + 16 ? (p->DmaBufferPrivateDataSize - kep - 8) / 8 : 0, m = n - dari < muat ? n - dari : muat; if (m > 4096) m = 4096; if (!m || p->DmaSize < 16) { p->MultipassOffset = dari; return tolak(12, STATUS_GRAPHICS_INSUFFICIENT_DMA_BUFFER); }
        struct kerja *j = p->pDmaBufferPrivateData; u32 panjang = RATA(kep + 8 * m, 8u); RtlZeroMemory(j, kep); j->jenis = p->Flags.ColorFill ? K_WARNA : K_SALIN; j->n = (u16)m; j->panjang = panjang; j->a = d->a; s16 *r;
        if (p->Flags.ColorFill) { ((struct k_warna *)j)->warna = p->Color; r = &((struct k_warna *)j)->r[0].x; } else { struct k_salin *q = (void *)j; q->dari = s->a; q->geser_x = p->SrcRect.left - p->DstRect.left; q->geser_y = p->SrcRect.top - p->DstRect.top; r = &q->r[0].x; }
        for (u32 i = 0; i < m; i++) { const RECT *c = &p->pDstSubRects[dari + i]; r[4 * i] = (s16)c->left; r[4 * i + 1] = (s16)c->top; r[4 * i + 2] = (s16)(c->right - c->left); r[4 * i + 3] = (s16)(c->bottom - c->top); }
        if (dari == p->MultipassOffset && p->pPatchLocationListOut) (void)sebut(&p->pPatchLocationListOut, p->PatchLocationListOutSize, p->Flags.ColorFill ? DXGK_PRESENT_DESTINATION_INDEX : DXGK_PRESENT_SOURCE_INDEX, p->Flags.ColorFill ? 1 : 2);      /* menurut d3dkmddi.h tidak dipakai lagi sejak Windows 7 */
        dari += m; p->pDmaBufferPrivateData = (u8 *)j + panjang; p->DmaBufferPrivateDataSize -= panjang; RtlZeroMemory(p->pDmaBuffer, 16); p->pDmaBuffer = (u8 *)p->pDmaBuffer + 16; p->DmaSize -= 16;
    }
    p->MultipassOffset = 0; return STATUS_SUCCESS;
}
NTSTATUS DdiPatch(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_PATCH p) { struct kartu *k = K(h); if (p->Flags.Paging) return STATUS_SUCCESS; for (u32 i = 0; i < p->AllocationListSize; i++) { struct buka *b = p->pAllocationList[i].hDeviceSpecificAllocation; if (b && b->a && p->pAllocationList[i].SegmentId == SEG_VR) (void)mem_vr(k, b->a, (u64)p->pAllocationList[i].PhysicalAddress.QuadPart); } return STATUS_SUCCESS; }
static NTSTATUS masuk(struct kartu *k, u8 *isi, u32 n, UINT pagar, int potong, UINT antrean) { if (antrean >= ANTREAN) { h_log("antrean %d tidak ada\n", antrean); return STATUS_INVALID_PARAMETER; } LIST_ENTRY *e = ExInterlockedRemoveHeadList(&k->bebas, &k->kunci); if (!e) { h_log("antrean penuh\n"); k->st.galat++; return STATUS_SUCCESS; } struct kiriman *q = CONTAINING_RECORD(e, struct kiriman, antre); q->isi = isi; q->n = n; q->pagar = pagar; q->potong = potong; q->antrean = (int)antrean; ExInterlockedInsertTailList(&k->antre, e, &k->kunci); k->st.kirim++; KeSetEvent(&k->ada, IO_NO_INCREMENT, FALSE); return STATUS_SUCCESS; }
NTSTATUS DdiSubmitCommand(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_SUBMITCOMMAND s) { pita(PT_MASUK, s->SubmissionFenceId, s->Flags.Value); JEJAK("  kirim pagar %d sifat %x data %d..%d\n", s->SubmissionFenceId, s->Flags.Value, s->DmaBufferPrivateDataSubmissionStartOffset, s->DmaBufferPrivateDataSubmissionEndOffset); return masuk(K(h), (u8 *)s->pDmaBufferPrivateData + s->DmaBufferPrivateDataSubmissionStartOffset, s->pDmaBufferPrivateData ? s->DmaBufferPrivateDataSubmissionEndOffset - s->DmaBufferPrivateDataSubmissionStartOffset : 0, s->SubmissionFenceId, 0, s->NodeOrdinal); }
NTSTATUS DdiPreemptCommand(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_PREEMPTCOMMAND p) { pita(PT_POTONG, p->PreemptionFenceId, 0); JEJAK("  potong %d\n", p->PreemptionFenceId); return masuk(K(h), NULL, 0, p->PreemptionFenceId, 1, p->NodeOrdinal); }
NTSTATUS DdiCancelCommand(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_CANCELCOMMAND c) { (void)h; (void)c; return STATUS_SUCCESS; }
NTSTATUS DdiQueryCurrentFence(IN_CONST_HANDLE h, INOUT_PDXGKARG_QUERYCURRENTFENCE f) { if (f->NodeOrdinal >= ANTREAN) return STATUS_INVALID_PARAMETER; f->CurrentFence = (UINT)K(h)->pagar_selesai[f->NodeOrdinal]; return STATUS_SUCCESS; }
NTSTATUS DdiResetFromTimeout(IN_CONST_HANDLE h) {      /* GPU macet: matikan relnya, nyalakan lagi dari awal */
    struct kartu *k = K(h); LARGE_INTEGER w; w.QuadPart = -100000000; InterlockedExchange(&k->batal, 1); KeSetEvent(&k->sampai, IO_NO_INCREMENT, FALSE); if (KeWaitForSingleObject(&k->kerja, Executive, KernelMode, FALSE, &w) == STATUS_TIMEOUT) h_log("utas antrean tidak mau berhenti\n");      /* sesudah ini tidak ada yang menyentuh GPU */
    pita(PT_RESET, 1, k->g.pagar); k->st.reset++; if (k->gpu) { gpu_lapor(&k->g, "macet"); pita(PT_RESET, 2, 0); if (k->g.alamat_salah) mem_bekas(k->g.alamat_salah); macet_simpan(k); u64 t = h_waktu(); k->macet_n = t - k->macet_waktu < 60000000 ? k->macet_n + 1 : 1; k->macet_waktu = t; if (k->macet_n >= k->batas_macet && !k->umd_cpu) { k->umd_cpu = 1; h_log("GPU macet berulang: program yang dibuka sesudah ini digambar CPU\n"); } } h_log("GPU diatur ulang, %d kiriman belum selesai\n", ekor - kepala); LIST_ENTRY *e; while ((e = ExInterlockedRemoveHeadList(&k->antre, &k->kunci))) ExInterlockedInsertTailList(&k->bebas, e, &k->kunci); kepala = ekor; k->pelan = 0; NTSTATUS s = STATUS_SUCCESS;
    if (k->gpu) { pita(PT_RESET, 3, 0); KAFFINITY u = KeSetSystemAffinityThreadEx(1); gpu_isr_atur(k, 0); gpu_padam(&k->g); pita(PT_RESET, 4, 0); h_tunda(1000); int r = gpu_daya(&k->g, k->mhz_boleh); pita(PT_RESET, 5, (u32)r); if (!r) { gpu_isr_atur(k, 1); r = gpu_mulai(&k->g, &k->fw); } pita(PT_RESET, 6, (u32)r); KeRevertToUserAffinityThreadEx(u); h_log("nyala ulang: %d\n", r); if (r) s = STATUS_UNSUCCESSFUL; } InterlockedExchange(&k->batal, 0); KeSetEvent(&k->kerja, IO_NO_INCREMENT, FALSE); return s;
}
NTSTATUS DdiRestartFromTimeout(IN_CONST_HANDLE h) { (void)h; return STATUS_SUCCESS; }
NTSTATUS DdiCollectDbgInfo(IN_CONST_HANDLE h, IN_CONST_PDXGKARG_COLLECTDBGINFO c) { struct kartu *k = K(h); if (c->pBuffer && c->BufferSize >= sizeof k->st) RtlCopyMemory(c->pBuffer, &k->st, sizeof k->st); return STATUS_SUCCESS; }
