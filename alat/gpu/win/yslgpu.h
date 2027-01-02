/* yslgpu.sys: driver layar WDDM 1.2 untuk GPU Adreno 506 Redmi S2 (Windows 11 ARM64).
   Memori: tiap memori mendapat alamat GPU tetap; halamannya dipasang ke unit memori GPU saat Windows memasukkannya ke segmen "aperture". Gambar yang ditampilkan tinggal di segmen kedua, RAM berurutan.
   Perintah: Windows mengantre, satu utas menjalankan urutannya: perintah GPU masuk ke cincin, pekerjaan halaman dikerjakan CPU sesudah GPU selesai.
   Mode palsu (nilai registry Palsu) untuk Windows tiruan tanpa GPU: 1 = Direct3D digambar CPU, 2 = jalur GPU penuh tetapi perintahnya dilewati; salinan gambar dikerjakan CPU.
   Tahap (nilai registry Tahap, baku 3) untuk HP: bit 0 = GPU dinyalakan (salinan gambar oleh GPU), bit 1 = Direct3D dan OpenGL memakai GPU. 0 = hanya layarnya, semua digambar CPU.
   Clock: mulai dari 133 MHz; naik ke MHz sesudah tegangan CX terlihat cukup (driver Wi-Fi yang memintanya ke prosesor daya).
   SPDX-License-Identifier: GPL-2.0-only. Susunan bagian layar mengikuti contoh driver Microsoft (graphics-driver-samples, MIT). */
#ifndef YSLGPU_H
#define YSLGPU_H
#define YSL_WINDOWS
#include "../a506.h"
#include "../../inti/hal_win.h"
#undef NTDDI_VERSION
#ifndef YSL_NTDDI
#define YSL_NTDDI 0x06020000                 /* WDDM 1.2; 0x0A000000 = WDDM 2.0 (supaya Task Manager menampilkan GPU-nya) */
#endif
#define NTDDI_VERSION YSL_NTDDI
#include <dispmprt.h>
#include "bersama.h"
#define TAG 'gGsY'
#define SEG_AP   1u                            /* aperture: RAM biasa lewat unit memori GPU */
#define SEG_VR   2u                            /* RAM berurutan untuk gambar yang ditampilkan */
/* Pita rekaman yang tahan restart: 1 MiB RAM modem yang tidak dipakai, ditulis tanpa cache. Kalau Windows membeku total dan penjaga menyalakan ulang HP, kejadian terakhirnya disimpan saat nyala berikutnya; selain itu saat driver berhenti. Hanya kalau registry Pita = 1 */
#define PITA_FISIK 0x8C000000ull
/* GPU-nya hanya punya satu antrean, tetapi driver WDDM 2.0 harus melaporkan dua. Windows (dxgmms2 22000) menambah antrean buatannya sendiri; kalau driver melaporkan satu, pemilih antreannya memakai jalan pintas yang
   selalu kembali ke antrean 0. Begitu antrean 0 penuh sementara antrean tambahan itu punya kerjaan, ia berputar selamanya sambil memegang kunci penjadwal: HP beku, 0x133. Dengan dua antrean jalan pintas itu tidak dipakai. */
#if DXGKDDI_INTERFACE_VERSION >= 0x5023
#define ANTREAN 2u
#else
#define ANTREAN 1u
#endif
enum { PT_KERJA = 1, PT_KIRIM, PT_SELA, PT_DPC, PT_CLOCK, PT_CLOCK_Z, PT_HAL, PT_HAL_Z, PT_RESET, PT_POTONG, PT_LAYAR, PT_DETAK, PT_RENDER, PT_TAMPIL, PT_PMIC, PT_PMIC_Z, PT_KELUH, PT_MASUK, PT_DIAM, PT_DIAM_Z, PT_TOLAK, PT_BUAT, PT_PERANGKAT, PT_VSYNC, PT_LAPOR };
void pita(u32 kode, u32 a, u32 b);
#define RAM_MODEM 0x87000000ull
#define AP_N     0x60000000ull                 /* paling banyak 1,5 GiB terpasang bersamaan */

extern LONG jejak_sisa;      /* registry Jejak (baku 0; mode palsu 1500): banyak baris rinci yang masih boleh dicatat */
#define JEJAK(...) do { if (jejak_sisa > 0 && catatan_ruang() > 49152 /* sisanya untuk pesan penting */) { InterlockedDecrement(&jejak_sisa); h_log(__VA_ARGS__); } } while (0)

void pemanggil(const char *n);      /* catat siapa yang memanggil driver: modul + letak */

struct alok { struct ysl_alokasi a; u32 n; LONG_PTR ap_awal; int ap_ada; u64 vr; };      /* ap_awal: halaman pertama di aperture; vr: alamat fisik terpasang kalau di SEG_VR (0 = tidak) */
struct buka { struct alok *a; D3DKMT_HANDLE h; };
struct konteks { struct kartu *k; };

/* catatan kerja di data pribadi DMA buffer, berurutan, rata 8 byte */
enum { K_GPU = 1, K_SALIN, K_ISI, K_PASANG, K_LEPAS, K_PINDAH, K_WARNA };
struct kerja { u16 jenis, n; u32 panjang; struct alok *a; };
struct k_gpu { struct kerja k; struct { u32 gva, kata; } ib[1]; };
struct k_salin { struct kerja k; struct alok *dari; s32 geser_x, geser_y; struct { s16 x, y, l, t; } r[1]; };      /* kotak di tujuan (k.a); asal = tujuan + geser */
struct k_warna { struct kerja k; u32 warna; u32 sisa; struct { s16 x, y, l, t; } r[1]; };
struct k_pasang { struct kerja k; LONG_PTR ap; u32 hal, sisa; u32 pfn[1]; };      /* hal = halaman pertama di dalam memori itu */
struct k_lepas { struct kerja k; LONG_PTR ap; u32 banyak, sisa; };
struct k_isi { struct kerja k; u64 vr; u32 n, pola; };
struct k_pindah { struct kerja k; u64 vr; PMDL mdl; u32 mdl_hal, geser, n; int keluar; };

struct kiriman { LIST_ENTRY antre; u8 *isi; u32 n; UINT pagar; int potong, antrean; u32 g_pagar; };      /* potong: permintaan berhenti (preempt) */
#define KIRIMAN_N 256
struct kartu {
    DXGKRNL_INTERFACE dx; PDEVICE_OBJECT pdo; int palsu, jalan, ada_sela;      /* ada_sela: Windows memberi interupsi; tanpa itu semuanya dipantau pewaktu */
    struct gpu g; struct gpu_fw fw; u32 mhz, mhz_boleh, hemat, sdb, tahap; int gpu, umd_cpu; u64 macet_waktu; int macet_n, batas_macet; volatile LONG gpu_isr;      /* gpu_isr: penangan interupsi boleh membaca register GPU (relnya menyala). gpu: GPU menyala dan dipakai; umd_cpu: driver aplikasi disuruh menggambar dengan CPU */ u64 sejak; int aman;      /* sejak: waktu mulai; aman: penjaga jatuh sudah dikembalikan ke nol */
    struct { u8 *va; u64 fisik; u32 pakai; } gudang[40]; int n_gudang;      /* halaman untuk tabel halaman */
    ULONG *peta_bit; RTL_BITMAP peta; FAST_MUTEX kunci_gva;
    int vr_io; u8 *vr; u64 vr_fisik; u32 vr_n, vr_gva; struct gpu_ram ib2d;
    /* antrean */
    struct kiriman kr[KIRIMAN_N]; LIST_ENTRY bebas, antre, terbang; KSPIN_LOCK kunci; KEVENT ada, sampai, kerja, bangun; PKTHREAD utas, penulis, tiruan; u32 lambat /* hanya Palsu=2: GPU tiruan berjeda, mikrodetik */; int berhenti; volatile LONG batal; int pelan; u64 terakhir;      /* kerja: dipegang selama satu kiriman dikerjakan; batal: GPU sedang diatur ulang; pelan: clock diturunkan karena diam */
    volatile LONG pagar_selesai[2] /* tiap antrean */; DXGKARGCB_NOTIFY_INTERRUPT_DATA kabar; struct kiriman *lapor;
    /* layar */
    DXGK_DISPLAY_INFORMATION pos; u32 lebar, tinggi, pitch; u8 *pos_va; u8 *pipa, *ctl, *mdp, *mdss, *dsi; u32 bit_pipa; volatile LONG64 tampil; volatile LONG vsync_nyala; int visibel; u32 sela_n; u64 sela_sejak; volatile LONG sela_mati;      /* sela_mati: interupsi membanjir, semua dibungkam dan dipantau pewaktu */
    KTIMER detak; KDPC detak_dpc; int detak_jalan; struct alok *tampil_alok; FAST_MUTEX kunci_tampil; volatile LONG tampilkan;
    struct ysl_keadaan st;
};
/* memori.c */
NTSTATUS mem_mulai(struct kartu *k); void mem_selesai(struct kartu *k); void *mem_halaman(void *k, u64 *f); int mem_berurutan(struct kartu *k, struct gpu_ram *m, u32 n, int sifat);
DXGKDDI_CREATEALLOCATION DdiCreateAllocation; DXGKDDI_DESTROYALLOCATION DdiDestroyAllocation; DXGKDDI_DESCRIBEALLOCATION DdiDescribeAllocation; DXGKDDI_GETSTANDARDALLOCATIONDRIVERDATA DdiGetStandardAllocationDriverData;
DXGKDDI_OPENALLOCATIONINFO DdiOpenAllocation; DXGKDDI_CLOSEALLOCATION DdiCloseAllocation; DXGKDDI_BUILDPAGINGBUFFER DdiBuildPagingBuffer;
void mem_kerjakan(struct kartu *k, const struct kerja *j); int mem_vr(struct kartu *k, struct alok *a, u64 fisik); void *mem_cpu(struct kartu *k, struct alok *a, PMDL *m); void mem_cpu_lepas(void *va, PMDL m); void mem_intip(struct kartu *k, u32 gva, u32 kata, const char *n); u32 mem_baca(struct kartu *k, u32 gva, u32 *ke, u32 kata);
/* yslgpu.c */
int milik_windows(u64 awal, u64 akhir); void penjaga_aman(struct kartu *k); void jaga_tepuk(void); void mem_bekas(u64 alamat); void tegangan_pantau(struct kartu *k); void gpu_isr_atur(struct kartu *k, int boleh);
/* firmware.c */
int fw_siap(struct kartu *k); void fw_lepas(struct kartu *k);
/* kirim.c */
NTSTATUS kirim_mulai(struct kartu *k); void kirim_selesai(struct kartu *k); void kirim_sela(struct kartu *k); int kirim_diam(struct kartu *k, u32 ms);
DXGKDDI_RENDER DdiRender; DXGKDDI_PRESENT DdiPresent; DXGKDDI_PATCH DdiPatch; DXGKDDI_SUBMITCOMMAND DdiSubmitCommand; DXGKDDI_PREEMPTCOMMAND DdiPreemptCommand; DXGKDDI_CANCELCOMMAND DdiCancelCommand; DXGKDDI_QUERYCURRENTFENCE DdiQueryCurrentFence;
DXGKDDI_RESETFROMTIMEOUT DdiResetFromTimeout; DXGKDDI_RESTARTFROMTIMEOUT DdiRestartFromTimeout; DXGKDDI_COLLECTDBGINFO DdiCollectDbgInfo;
/* layar.c */
void layar_detak(struct kartu *k, int nyala); void layar_bungkam(struct kartu *k); void layar_peta(struct kartu *k); NTSTATUS layar_mulai(struct kartu *k); void layar_palsu(struct kartu *k); void layar_selesai(struct kartu *k); int layar_sela(struct kartu *k); void layar_alamat(struct kartu *k, u64 fisik);
DXGKDDI_QUERY_CHILD_RELATIONS DdiQueryChildRelations; DXGKDDI_QUERY_CHILD_STATUS DdiQueryChildStatus; DXGKDDI_QUERY_DEVICE_DESCRIPTOR DdiQueryDeviceDescriptor; DXGKDDI_ISSUPPORTEDVIDPN DdiIsSupportedVidPn; DXGKDDI_RECOMMENDFUNCTIONALVIDPN DdiRecommendFunctionalVidPn;
DXGKDDI_ENUMVIDPNCOFUNCMODALITY DdiEnumVidPnCofuncModality; DXGKDDI_SETVIDPNSOURCEADDRESS DdiSetVidPnSourceAddress; DXGKDDI_SETVIDPNSOURCEVISIBILITY DdiSetVidPnSourceVisibility; DXGKDDI_COMMITVIDPN DdiCommitVidPn; DXGKDDI_UPDATEACTIVEVIDPNPRESENTPATH DdiUpdateActiveVidPnPresentPath;
DXGKDDI_RECOMMENDMONITORMODES DdiRecommendMonitorModes; DXGKDDI_GETSCANLINE DdiGetScanLine; DXGKDDI_CONTROLINTERRUPT DdiControlInterrupt; DXGKDDI_QUERYVIDPNHWCAPABILITY DdiQueryVidPnHWCapability; DXGKDDI_SYSTEM_DISPLAY_ENABLE DdiSystemDisplayEnable; DXGKDDI_SYSTEM_DISPLAY_WRITE DdiSystemDisplayWrite;
DXGKDDI_STOP_DEVICE_AND_RELEASE_POST_DISPLAY_OWNERSHIP DdiStopDeviceAndReleasePostDisplayOwnership;
#endif
