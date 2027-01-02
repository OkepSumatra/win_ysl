/** @file
  Redmi S2 (ysl): saat Windows akan dijalankan, firmware prosesor audio, Wi-Fi, dan GPU dibaca dari partisi HP ini sendiri (modem, persist, vendor) lewat pembaca eMMC yang tidak punya perintah tulis (emmc.c),
  lalu dititipkan di RAM yang disisihkan (baca_fw.h). Driver Windows mengambilnya dari sana. Kalau gagal, Windows tetap jalan, hanya tanpa suara, Wi-Fi, atau GPU.

  Berdiri sendiri: tidak butuh pohon sumber EDK2, dibangun di PC dengan clang (bangun.sh) dan disisipkan ke image oleh ../tempel_image.py.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "baca_fw.h"
#include "emmc.h"
typedef u64 UINTN, EFI_STATUS; typedef void *EFI_HANDLE, *EFI_EVENT;
typedef struct { u32 a; u16 b, c; u8 d[8]; } EFI_GUID;
typedef struct {
    u8 Hdr[24]; void *RaiseTPL, *RestoreTPL;
    EFI_STATUS (*AllocatePages)(u32 jenis, u32 memori, UINTN halaman, u64 *alamat); EFI_STATUS (*FreePages)(u64, UINTN); void *GetMemoryMap;
    EFI_STATUS (*AllocatePool)(u32 memori, UINTN ukuran, void **isi); EFI_STATUS (*FreePool)(void *); void *CreateEvent, *SetTimer, *WaitForEvent, *SignalEvent; EFI_STATUS (*CloseEvent)(EFI_EVENT); void *CheckEvent;
    void *InstallProtocolInterface, *ReinstallProtocolInterface, *UninstallProtocolInterface, *HandleProtocol, *Reserved, *RegisterProtocolNotify, *LocateHandle, *LocateDevicePath, *InstallConfigurationTable;
    void *LoadImage, *StartImage, *Exit, *UnloadImage, *ExitBootServices, *GetNextMonotonicCount, *Stall, *SetWatchdogTimer, *ConnectController, *DisconnectController, *OpenProtocol, *CloseProtocol, *OpenProtocolInformation, *ProtocolsPerHandle;
    void *LocateHandleBuffer, *LocateProtocol, *InstallMultiple, *UninstallMultiple, *CalculateCrc32, *CopyMem, *SetMem;
    EFI_STATUS (*CreateEventEx)(u32 jenis, UINTN tpl, void (*f)(EFI_EVENT, void *), const void *konteks, const EFI_GUID *grup, EFI_EVENT *);
} EFI_BOOT_SERVICES;
typedef struct { u8 Hdr[24]; void *FirmwareVendor; u32 FirmwareRevision; void *ConsoleInHandle, *ConIn, *ConsoleOutHandle, *ConOut, *StandardErrorHandle, *StdErr, *RuntimeServices; EFI_BOOT_SERVICES *BootServices; } EFI_SYSTEM_TABLE;
_Static_assert(__builtin_offsetof(EFI_BOOT_SERVICES, AllocatePool) == 64 && __builtin_offsetof(EFI_BOOT_SERVICES, CreateEventEx) == 368 && __builtin_offsetof(EFI_SYSTEM_TABLE, BootServices) == 96, "susunan tabel UEFI");

static const EFI_GUID gReadyToBoot = {0x7CE88FB3, 0x4BD7, 0x4679, {0x87, 0xA8, 0xA8, 0xD8, 0xDE, 0xE5, 0x0D, 0x2B}};
static EFI_BOOT_SERVICES *BS; static u64 wilayah;

void *memcpy(void *t, const void *s, __SIZE_TYPE__ n) { u8 *a = t; const u8 *b = s; if (!(((u64)a | (u64)b) & 7)) for (; n >= 8; n -= 8, a += 8, b += 8) *(volatile u64 *)a = *(const u64 *)b; while (n--) *(volatile u8 *)a++ = *b++; return t; }
void *memset(void *t, int v, __SIZE_TYPE__ n) { volatile u8 *a = t; while (n--) *a++ = (u8)v; return t; }
int memcmp(const void *x, const void *y, __SIZE_TYPE__ n) { const u8 *a = x, *b = y; for (; n--; a++, b++) if (*a != *b) return *a - *b; return 0; }

static void siap_boot(EFI_EVENT e, void *konteks) {      /* tepat sebelum bootmgr dimuat */
    (void)konteks; BS->CloseEvent(e); if (!wilayah) return;
    void *bantu; u64 w = wilayah; wilayah = 0; struct fw_disk d = {emmc_baca, 0, 0, 0}; if (BS->AllocatePool(4, FW_BANTU + 4096, &bantu)) return;      /* EfiBootServicesData */
    d.bantu = (u8 *)(((u64)bantu + 4095) & ~4095ull); if (!emmc_siap(&d.jumlah)) { (void)fw_titipkan(&d, (u8 *)w, FW_RAM_N); emmc_tidur(); }
    else { struct fw_titipan *h = (void *)w; for (int i = 0; i < FW_BANYAK; i++) h->b[i].hasil = -10; h->hasil = -10; h->versi = 1; h->total = 4096; h->tanda = FW_TITIP; }      /* driver Windows mencatat sebabnya */
    BS->FreePool(bantu);
    for (u64 a = w; a < w + FW_RAM_N; a += 64) __asm__ volatile("dc cvac, %0" :: "r"(a));      /* Windows memetakannya tanpa cache */
    __asm__ volatile("dsb sy" ::: "memory");
}

EFI_STATUS efi_main(EFI_HANDLE citra, EFI_SYSTEM_TABLE *st) {
    (void)citra; EFI_EVENT e; BS = st->BootServices; u64 a = FW_RAM;
    EFI_STATUS r = BS->AllocatePages(2, 0, FW_RAM_N / 4096, &a); if (r) return r;      /* AllocateAddress, EfiReservedMemoryType: Windows tidak memakai wilayah ini */
    memset((void *)a, 0, 4096); wilayah = a;
    return BS->CreateEventEx(0x200, 8, siap_boot, 0, &gReadyToBoot, &e);      /* EVT_NOTIFY_SIGNAL, TPL_CALLBACK */
}
