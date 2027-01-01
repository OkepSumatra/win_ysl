/* Inti yang tidak bergantung sistem: menyalakan prosesor bantu MSM8953 (audio, Wi-Fi) dan mengobrol dengannya.
   Berkas yang sama dipakai program uji tanpa OS (alat/bare) dan driver Windows. */
#ifndef YSL_INTI_H
#define YSL_INTI_H
#ifdef YSL_WINDOWS
#include <ntddk.h>
#else
#define NULL ((void *)0)
void *memcpy(void *, const void *, __SIZE_TYPE__); void *memset(void *, int, __SIZE_TYPE__); int memcmp(const void *, const void *, __SIZE_TYPE__);
#endif
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64; typedef int s32; typedef short s16;

/* disediakan tiap sistem */
void  h_log(const char *f, ...);              /* %d %u %x %08x %s %p saja */
void  h_tunda(u32 us);
u64   h_waktu(void);                          /* mikrodetik */
void *h_peta(u64 fisik, u32 ukuran);          /* register atau memori bersama, tanpa cache; NULL bila gagal */
void *h_ram(u64 fisik, u32 ukuran);           /* memori khusus prosesor bantu, untuk diisi sekali lalu dilepas dengan h_lepas */
void  h_lepas(void *p, u32 ukuran);
void  h_smc(u64 r[8]);                        /* x0..x7 masuk, x0..x3 keluar */
u64   h_genting(void);                        /* tahan interupsi untuk denyut beberapa mikrodetik */
void  h_santai(u64 tadi);
void  h_dunia(int masuk);                      /* satu pintu ke dunia aman, bersama untuk semua driver ysl: 1 = masuk, 0 = keluar */

#ifdef __aarch64__
#define PAGAR(jenis) __asm__ volatile(jenis ::: "memory")
#else                                         /* uji logika di PC */
#define PAGAR(jenis) __asm__ volatile("" ::: "memory")
#endif
#define sinkron() PAGAR("dsb sy")
#ifdef YSL_REG_TIRUAN                         /* uji di PC yang mencegat tiap akses register */
u32 rd(const volatile void *p); void wr(volatile void *p, u32 v);
#else
static inline u32 rd(const volatile void *p) { u32 v = *(const volatile u32 *)p; PAGAR("dmb osh"); return v; }
static inline void wr(volatile void *p, u32 v) { PAGAR("dmb osh"); *(volatile u32 *)p = v; }
#endif

/* memori bersama antar prosesor (SMEM) */
int   smem_siap(void);
void *smem_cari(u32 host, u32 benda, u32 *ukuran);
void *smem_buat(u32 host, u32 benda, u32 ukuran);

/* saluran pesan (SMD) */
struct smd { u8 *tinfo, *rinfo, *tx, *rx; u32 n, bit; int kata; };
int  smd_buka(struct smd *k, u32 host, u32 sisi, const char *nama, u32 bit, u32 ms);
int  smd_sambung(struct smd *k);               /* dipakai smd_buka; langsung hanya untuk saluran yang letaknya sudah diketahui (prosesor daya) */
int  smd_kirim(struct smd *k, const void *a, u32 na, const void *b, u32 nb);
int  smd_terima(struct smd *k, void *isi, u32 maks);           /* panjang paket, 0 = belum ada */
void smd_tutup(struct smd *k);
void smd_lepas(struct smd *k);
void smd_bersih(u32 host);                     /* panggil sebelum pas_nyalakan */
void smd_daftar(u32 host);
void ipc_ketuk(u32 bit);

/* firmware prosesor bantu, lewat dunia aman (PAS) */
struct fw_kepala { u32 tanda, pas, dasar, ukuran, n, meta, nmeta, sisa; struct { u32 tujuan, letak, isi, memori; } b[16]; };
#define FW_TANDA 0x464C5359u                  /* "YSLF", dibuat alat/bare/kemas_fw.py */
s32  scm(u32 svc, u32 cmd, u32 jenis, u64 a, u64 b, u64 c, u64 *hasil);
int  pas_nyalakan(const struct fw_kepala *f, u64 fisik_meta);   /* fisik_meta = alamat fisik salinan kepala firmware (f->meta, f->nmeta), berurutan dan sudah sampai RAM */
int  pas_matikan(u32 pas);

/* chip daya lewat SPMI, dan pin */
int  spmi_siap(u32 sid, u32 blok);                             /* nomor saluran, negatif = tidak ada */
int  spmi_baca(int sal, u32 reg);
int  spmi_tulis(int sal, u32 reg, u8 v);
void pin_atur(u32 pin, u32 cfg);
void pin_nilai(u32 pin, int v);
#endif
