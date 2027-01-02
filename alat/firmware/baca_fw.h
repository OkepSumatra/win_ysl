/* Firmware prosesor audio, Wi-Fi, dan GPU diambil dari partisi HP itu sendiri setiap kali UEFI menyala, lalu dititipkan di RAM untuk driver Windows.
   Jadi tidak ada berkas pabrikan yang perlu disalin atau dibagikan. Partisi HP hanya dibaca. */
#ifndef YSL_BACA_FW_H
#define YSL_BACA_FW_H
#ifdef YSL_INTI_H                              /* dipakai driver Windows: tipe datanya sudah ada di inti.h */
#else
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64; typedef int s32;
#endif

/* titipan di RAM: kepala 4096 byte, lalu isi. UEFI menyisihkan wilayah ini, Windows tidak memakainya. Ada di HP 3 GB maupun 4 GB */
#define FW_RAM    0x9A000000u
#define FW_RAM_N  0x01400000u
#define FW_TITIP  0x504C5359u                  /* "YSLP" */
#define FW_BATAS  0x01200000u                  /* titipan berhenti di sini: ekor wilayahnya dipakai GPU waktu Windows jalan (gpu/a506.h) */
enum { FW_ADSP, FW_WCNSS, FW_WLAN, FW_GPU, FW_GPU_PM4 = FW_GPU, FW_GPU_PFP, FW_GPU_MDT, FW_GPU_B02, FW_BANYAK };      /* UEFI v15 dan v16 belum menitipkan yang GPU: panjangnya nol */
struct fw_titipan { u32 tanda, versi, total; s32 hasil; struct { char nama[8]; u32 letak, panjang; u64 jumlah; s32 hasil; u32 sisa; } b[FW_BANYAK]; };
static inline u64 fw_jumlah(const u8 *p, u32 n) { u64 j = 0; for (u32 i = 0; i + 8 <= n; i += 8) j = (j << 1 | j >> 63) + *(const u64 *)(p + i); for (u32 i = n & ~7u; i < n; i++) j = (j << 1 | j >> 63) + p[i]; return j; }

struct fw_disk { int (*baca)(void *k, u64 blok, u32 n, void *isi); void *k; u64 jumlah; u8 *bantu; };      /* blok 512 byte; bantu = penampung FW_BANTU byte, rata 4096. baca() mengembalikan 0 kalau berhasil */
#define FW_BANTU  0x24000u
struct fw_bagian { struct fw_disk *d; u64 awal, jumlah; };
int fw_partisi(struct fw_disk *d, const char *nama, struct fw_bagian *b);                      /* cari di GPT */
int fw_fat(struct fw_bagian *b, const char *jalur, u8 *t, u32 maks);                           /* nama 8.3 huruf besar, mis. "IMAGE/ADSP.B02". Mengembalikan panjangnya, negatif = galat */
int fw_ext4(struct fw_bagian *b, const char *jalur, u8 *t, u32 maks);                          /* mis. "WCNSS_qcom_wlan_nv.bin" atau "wifi/nv.bin" */
int fw_kemas(struct fw_bagian *modem, const char *nama, u32 pas, u32 dasar, u32 ruang, u8 *t, u32 maks);      /* .mdt + .bXX menjadi satu berkas untuk inti.c, sama dengan alat/bare/kemas_fw.py */
int fw_titipkan(struct fw_disk *d, u8 *t, u32 maks);                                           /* isi seluruh wilayah titipan; 0 = suara dan Wi-Fi lengkap. Yang GPU boleh tidak ada, hasilnya dicatat di barisnya sendiri */
#endif
