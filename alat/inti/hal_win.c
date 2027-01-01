/* Yang disediakan driver Windows untuk inti (alat/inti): register, waktu, panggilan dunia aman, catatan. */
#define YSL_WINDOWS
#include "inti.h"
#include <stdarg.h>
#include "hal_win.h"
NTSYSAPI int __cdecl _vsnprintf(char *, size_t, const char *, va_list);

/* ---- catatan: disimpan di memori, bagian yang baru ditulis ke berkas dari utas biasa ---- */
#ifndef CATATAN
#define CATATAN 32768
#endif
static char catatan[CATATAN]; static volatile LONG isi_catatan, jadi_catatan, tertulis, menulis;
static void tambah(const char *b, int n) { LONG p = isi_catatan; do if (p + n > CATATAN) return; while (!__atomic_compare_exchange_n(&isi_catatan, &p, p + n, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)); RtlCopyMemory(catatan + p, b, n); InterlockedAdd(&jadi_catatan, n); }
void h_log(const char *f, ...) {
    static int awal = 1; char b[256]; int n; va_list v;
    if (awal) { ULONG ms = (ULONG)(h_waktu() / 1000); n = sizeof b; b[--n] = ' '; b[--n] = ']'; do b[--n] = (char)('0' + ms % 10); while (ms /= 10); b[--n] = '['; tambah(b + n, sizeof b - n); }
    va_start(v, f); n = _vsnprintf(b, sizeof b, f, v); va_end(v);
    if (n < 0 || n > (int)sizeof b) { n = sizeof b; b[n - 1] = '\n'; }
    tambah(b, n); awal = n && b[n - 1] == '\n';
}
int catatan_baru(void) { return isi_catatan != tertulis; }
int catatan_ruang(void) { return CATATAN - isi_catatan; }
void catatan_simpan(void) {
    OBJECT_ATTRIBUTES o; IO_STATUS_BLOCK s; HANDLE h; LONG n; LARGE_INTEGER di;
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) return;
    for (int i = 0; InterlockedExchange(&menulis, 1); i++) { if (i > 5000) return; h_tunda(2000); }                 /* utas lain sedang menulis */
    n = isi_catatan; for (int i = 0; ReadAcquire(&jadi_catatan) != n && i < 50; i++) { h_tunda(1000); n = isi_catatan; }      /* tunggu baris yang sedang disalin */
    if (n == tertulis) goto selesai;
    InitializeObjectAttributes(&o, &hal_berkas_catatan, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
#ifdef CATATAN_SAMBUNG      /* catatan nyala sebelumnya tidak ditimpa (sampai 1 MB): yang dicari justru catatan terakhir sebelum Windows jatuh */
    static LONGLONG dasar = -1; ULONG cara = FILE_OPEN_IF;
#else
    LONGLONG dasar = 0; ULONG cara = tertulis ? FILE_OPEN_IF : FILE_OVERWRITE_IF;
#endif
    if (!NT_SUCCESS(ZwCreateFile(&h, GENERIC_WRITE | SYNCHRONIZE | FILE_READ_ATTRIBUTES, &o, &s, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE, cara, FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE | FILE_WRITE_THROUGH, NULL, 0))) goto selesai;
#ifdef CATATAN_SAMBUNG
    if (dasar < 0) { FILE_STANDARD_INFORMATION i; if (NT_SUCCESS(ZwQueryInformationFile(h, &s, &i, sizeof i, FileStandardInformation))) dasar = i.EndOfFile.QuadPart; if (dasar < 0) dasar = 0; if (dasar > 1 << 20) { FILE_END_OF_FILE_INFORMATION e; e.EndOfFile.QuadPart = 0; ZwSetInformationFile(h, &s, &e, sizeof e, FileEndOfFileInformation); dasar = 0; } else if (dasar) { static const char g[] = "\n==== nyala berikutnya ====\n"; di.QuadPart = dasar; if (NT_SUCCESS(ZwWriteFile(h, NULL, NULL, NULL, &s, (PVOID)g, sizeof g - 1, &di, NULL))) dasar += sizeof g - 1; } }
#endif
    di.QuadPart = dasar + tertulis; if (NT_SUCCESS(ZwWriteFile(h, NULL, NULL, NULL, &s, catatan + tertulis, (ULONG)(n - tertulis), &di, NULL))) tertulis = n;
    ZwClose(h);
selesai:
    WriteRelease(&menulis, 0);
}

/* ---- waktu ---- */
u64 h_waktu(void) { LARGE_INTEGER f, c = KeQueryPerformanceCounter(&f); return (u64)(c.QuadPart / f.QuadPart) * 1000000 + (u64)(c.QuadPart % f.QuadPart) * 1000000 / f.QuadPart; }
void h_tunda(u32 us) {
    if (us >= 1000 && KeGetCurrentIrql() < DISPATCH_LEVEL) { LARGE_INTEGER t; t.QuadPart = -(LONGLONG)us * 10; KeDelayExecutionThread(KernelMode, FALSE, &t); return; }
    for (; us > 50; us -= 50) KeStallExecutionProcessor(50);
    KeStallExecutionProcessor(us);
}
u64 h_genting(void) { KIRQL i; KeRaiseIrql(HIGH_LEVEL, &i); return i; }
void h_santai(u64 tadi) { KeLowerIrql((KIRQL)tadi); }

/* ---- register dan memori bersama: tiap wilayah dipetakan sekali, dipakai terus ---- */
#define PETA 96
static struct { u64 fisik; u32 ukuran; u8 *va; } peta[PETA]; static int n_peta;
static u8 *petakan(u64 awal, u32 n, ULONG sifat) { PHYSICAL_ADDRESS a; a.QuadPart = (LONGLONG)awal; return MmMapIoSpaceEx(a, n, PAGE_READWRITE | sifat); }
void *h_peta(u64 fisik, u32 ukuran) {
    for (int i = 0; i < n_peta; i++) if (fisik >= peta[i].fisik && fisik + ukuran <= peta[i].fisik + peta[i].ukuran) return peta[i].va + (fisik - peta[i].fisik);
    if (n_peta == PETA || KeGetCurrentIrql() > APC_LEVEL) return NULL;
    u64 awal = fisik & ~0xFFFull; u32 n = (u32)((fisik + ukuran + 0xFFF & ~0xFFFull) - awal); u8 *v = petakan(awal, n, PAGE_NOCACHE);
    if (!v) { h_log("tidak bisa memetakan %x\n", (u32)fisik); return NULL; }
    peta[n_peta].fisik = awal; peta[n_peta].ukuran = n; peta[n_peta].va = v; n_peta++;
    return v + (fisik - awal);
}
void *h_ram(u64 fisik, u32 ukuran) { return petakan(fisik, ukuran, PAGE_WRITECOMBINE); }
void h_lepas(void *p, u32 ukuran) { MmUnmapIoSpace(p, ukuran); }
static void tutup_pintu(void);
void hal_bubar(void) { tutup_pintu(); while (n_peta) { n_peta--; MmUnmapIoSpace(peta[n_peta].va, peta[n_peta].ukuran); } }
void hal_nol(void *p, ULONG n) { for (ULONG i = 0; i < (n + 7) / 8; i++) ((volatile u64 *)p)[i] = 0; sinkron(); }
void hal_salin(void *t, const void *s, ULONG n) { for (ULONG i = 0; i < n; i++) ((volatile u8 *)t)[i] = ((const u8 *)s)[i]; sinkron(); }
void *hal_ram_bersama(ULONG ukuran, u64 *fisik) {
    PHYSICAL_ADDRESS a, b, c; a.QuadPart = 0; b.QuadPart = 0xFFFFFFFF; c.QuadPart = 0;
    void *v = MmAllocateContiguousNodeMemory(ukuran, a, b, c, PAGE_READWRITE | PAGE_WRITECOMBINE, MM_ANY_NODE_OK);      /* PAGE_NOCACHE di ARM64 = memori perangkat: RtlZeroMemory dan RtlCopyMemory bisa menjatuhkan Windows di sana */
    if (v) { hal_nol(v, ukuran); *fisik = (u64)MmGetPhysicalAddress(v).QuadPart; }
    return v;
}

/* ---- dunia aman: yang memanggil harus menahan utasnya di satu prosesor ---- */
static PKEVENT pintu; static HANDLE kunci_pintu;      /* bernama, jadi satu untuk semua driver ysl: audio dan Wi-Fi yang menyala bersamaan bisa saling mematikan clock kripto */
void h_dunia(int masuk) {
    if (!masuk) { if (pintu) KeSetEvent(pintu, IO_NO_INCREMENT, FALSE); return; }
    if (!pintu) {
        UNICODE_STRING a = RTL_CONSTANT_STRING(L"\\KernelObjects\\YslDuniaAman"), b = RTL_CONSTANT_STRING(L"\\BaseNamedObjects\\YslDuniaAman");
        pintu = IoCreateSynchronizationEvent(&a, &kunci_pintu); if (!pintu) pintu = IoCreateSynchronizationEvent(&b, &kunci_pintu); if (!pintu) { h_log("pintu dunia aman tidak bisa dibuat\n"); return; } }
    LARGE_INTEGER t; t.QuadPart = -200000000; if (KeWaitForSingleObject(pintu, Executive, KernelMode, FALSE, &t) == STATUS_TIMEOUT) h_log("pintu dunia aman: 20 detik tidak dilepas\n");
}
void h_smc(u64 r[8]) {
    register u64 a __asm__("x0") = r[0], b __asm__("x1") = r[1], c __asm__("x2") = r[2], d __asm__("x3") = r[3], e __asm__("x4") = r[4], f __asm__("x5") = r[5], g __asm__("x6") = r[6], h __asm__("x7") = r[7];
    __asm__ volatile("dsb sy\n smc #0" : "+r"(a), "+r"(b), "+r"(c), "+r"(d), "+r"(e), "+r"(f), "+r"(g), "+r"(h) :: "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
    r[0] = a; r[1] = b; r[2] = c; r[3] = d; r[4] = e; r[5] = f; r[6] = g; r[7] = h;
}
static void tutup_pintu(void) { if (pintu) ZwClose(kunci_pintu); pintu = NULL; }
