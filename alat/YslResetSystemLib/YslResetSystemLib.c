/** @file
  Restart dan matikan untuk Redmi S2 (ysl, MSM8953), cara yang sama dengan bootloader (LK/lk2nd reboot_device dan
  shutdown_device): beri tahu chip daya apa arti PS_HOLD turun, lalu turunkan PS_HOLD.
  TrustZone chip ini mengabaikan PSCI SYSTEM_RESET. Akibatnya restart dari Windows dulu berakhir di layar biru
  0x7E/80000003: HAL memanggil ResetSystem hangat lalu dingin, keduanya kembali, lalu kernel menjalankan DbgBreakPoint.
  Layanan ini juga dipakai sesudah ExitBootServices, jadi halaman registernya ditandai RUNTIME dan alamatnya ikut diubah.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <PiDxe.h>
#include <Guid/EventGroup.h>
#include <IndustryStandard/ArmStdSmc.h>
#include <Library/ArmSmcLib.h>
#include <Library/BaseLib.h>
#include <Library/DebugLib.h>
#include <Library/DxeServicesTableLib.h>
#include <Library/IoLib.h>
#include <Library/ResetSystemLib.h>
#include <Library/TimerLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeLib.h>

#define PS_HOLD_PAGE           0x004AB000                 // MPM2_MPM_PS_HOLD, restart@4ab000 di device tree ysl
#define SCM_DEASSERT_PS_HOLD   0xC2000902                 // SIP, SCM_SVC_PWR (9), SCM_IO_DEASSERT_PS_HOLD (2)

//
// Pengatur daya SPMI v2, lingkungan EE 0. Blok PON ada di dua chip: PM8953 (slave 0) dan PMI8940 (slave 2).
//
#define SPMI_MAP(n)            (0x0200F800 + 4 * (UINTN)(n))
#define SPMI_WRITE(n)          (0x02400000 + 0x8000 * (UINTN)(n))
#define SPMI_CHANNELS          256
#define SPMI_COMMAND           0x00
#define SPMI_STATUS            0x08
#define SPMI_WDATA0            0x10
#define PON_PM8953             0x008                      // slave << 8 | blok
#define PON_PMI8940            0x208
#define PON_PS_HOLD_RESET_CTL  0x5A
#define PON_PS_HOLD_RESET_CTL2 0x5B
#define PS_HOLD_SHUTDOWN       4
#define PS_HOLD_HARD_RESET     7
#define PS_HOLD_RESET_ENABLE   BIT7

STATIC UINTN      mPsHold = PS_HOLD_PAGE;
STATIC UINTN      mPon[2];                                // saluran tulis PON PM8953 dan PMI8940, 0 = tidak ada
STATIC EFI_EVENT  mVirtualAddressChange;

STATIC
VOID
EFIAPI
PsHoldVirtualAddressChange (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  UINTN  Index;

  if (EFI_ERROR (EfiConvertPointer (0, (VOID **)&mPsHold))) {
    mPsHold = 0;                                          // tidak terpetakan: jangan disentuh dari OS
  }

  for (Index = 0; Index < ARRAY_SIZE (mPon); Index++) {
    if (mPon[Index] != 0 && EFI_ERROR (EfiConvertPointer (0, (VOID **)&mPon[Index]))) {
      mPon[Index] = 0;
    }
  }
}

STATIC
EFI_STATUS
KeepForRuntime (
  IN UINTN  Page
  )
{
  EFI_STATUS  Status;

  gDS->SetMemorySpaceCapabilities (Page, SIZE_4KB, EFI_MEMORY_UC | EFI_MEMORY_RUNTIME | EFI_MEMORY_XP);
  Status = gDS->SetMemorySpaceAttributes (Page, SIZE_4KB, EFI_MEMORY_UC | EFI_MEMORY_RUNTIME | EFI_MEMORY_XP);
  if (EFI_ERROR (Status)) {
    Status = gDS->SetMemorySpaceAttributes (Page, SIZE_4KB, EFI_MEMORY_UC | EFI_MEMORY_RUNTIME);
  }

  return Status;
}

EFI_STATUS
EFIAPI
YslResetSystemLibConstructor (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;
  UINT32      Map, Channel;
  UINTN       Index;

  Status = KeepForRuntime (PS_HOLD_PAGE);
  DEBUG ((EFI_D_WARN, "YslResetSystemLib: PS_HOLD runtime: %r\n", Status));
  for (Channel = 0; Channel < SPMI_CHANNELS; Channel++) {
    Map = MmioRead32 (SPMI_MAP (Channel));
    for (Index = 0; Index < ARRAY_SIZE (mPon); Index++) {
      if (Map != 0 && mPon[Index] == 0 && ((Map >> 8) & 0xFFF) == ((Index == 0) ? PON_PM8953 : PON_PMI8940)) {
        Status = KeepForRuntime (SPMI_WRITE (Channel));
        DEBUG ((EFI_D_WARN, "YslResetSystemLib: PON %d channel %d runtime: %r\n", (UINT32)Index, Channel, Status));
        if (!EFI_ERROR (Status)) {
          mPon[Index] = SPMI_WRITE (Channel);
        }
      }
    }
  }

  return gBS->CreateEventEx (
                EVT_NOTIFY_SIGNAL,
                TPL_NOTIFY,
                PsHoldVirtualAddressChange,
                NULL,
                &gEfiEventVirtualAddressChangeGuid,
                &mVirtualAddressChange
                );
}

STATIC
BOOLEAN
PonWrite (
  IN UINTN   Channel,
  IN UINT32  Register,
  IN UINT32  Value
  )
{
  UINT32  Status, Us;

  MmioWrite32 (Channel + SPMI_WDATA0, Value);
  MmioWrite32 (Channel + SPMI_COMMAND, Register << 4);    // operasi 0 = tulis panjang, satu byte
  for (Us = 0; Us < 5000; Us += 5) {
    MicroSecondDelay (5);
    Status = MmioRead32 (Channel + SPMI_STATUS);
    if ((Status & BIT0) != 0) {
      return (Status & (BIT1 | BIT2 | BIT3)) == 0;
    }
  }

  return FALSE;
}

/**
  Urutan pm8994_reset_configure di LK: matikan dulu, tunggu, pilih jenisnya di kedua chip, hidupkan lagi di PM8953.
  Kalau chip dayanya tidak bisa diatur, setelan terakhir dari bootloader berlaku: restart. Untuk mematikan, itu salah,
  jadi PS_HOLD dibiarkan dan pemanggil memakai cara cadangan.
**/
STATIC
VOID
ReleasePsHold (
  IN UINT32  Type
  )
{
  BOOLEAN  Known;

  if (mPsHold == 0) {
    return;
  }

  Known = FALSE;
  if (mPon[0] != 0 && PonWrite (mPon[0], PON_PS_HOLD_RESET_CTL2, 0)) {
    MicroSecondDelay (300);
    Known = PonWrite (mPon[0], PON_PS_HOLD_RESET_CTL, Type);
    if (mPon[1] != 0) {
      PonWrite (mPon[1], PON_PS_HOLD_RESET_CTL, Type);
    }

    PonWrite (mPon[0], PON_PS_HOLD_RESET_CTL2, PS_HOLD_RESET_ENABLE);
    MicroSecondDelay (300);
  }

  if (!Known && Type == PS_HOLD_SHUTDOWN) {
    return;
  }

  MmioWrite32 (mPsHold, 0);
  MicroSecondDelay (3000000);                             // PMIC memutus daya dalam hitungan milidetik
}

VOID
EFIAPI
ResetCold (
  VOID
  )
{
  ARM_SMC_ARGS  Args;

  ReleasePsHold (PS_HOLD_HARD_RESET);
  Args.Arg0 = SCM_DEASSERT_PS_HOLD;                       // cadangan: minta TrustZone yang menurunkannya
  Args.Arg1 = 1;                                          // satu argumen
  Args.Arg2 = 0;
  Args.Arg3 = 0;
  Args.Arg4 = 0;
  Args.Arg5 = 0;
  Args.Arg6 = 0;
  Args.Arg7 = 0;
  ArmCallSmc (&Args);
  MicroSecondDelay (1000000);
  ArmCallSmc0 (ARM_SMC_ID_PSCI_SYSTEM_RESET, NULL, NULL, NULL);
}

VOID
EFIAPI
ResetWarm (
  VOID
  )
{
  ResetCold ();
}

VOID
EFIAPI
ResetShutdown (
  VOID
  )
{
  ReleasePsHold (PS_HOLD_SHUTDOWN);
  ArmCallSmc0 (ARM_SMC_ID_PSCI_SYSTEM_OFF, NULL, NULL, NULL);
}

VOID
EFIAPI
ResetPlatformSpecific (
  IN UINTN  DataSize,
  IN VOID   *ResetData
  )
{
  ResetCold ();
}

VOID
EFIAPI
ResetSystem (
  IN EFI_RESET_TYPE  ResetType,
  IN EFI_STATUS      ResetStatus,
  IN UINTN           DataSize,
  IN VOID            *ResetData OPTIONAL
  )
{
  if (ResetType == EfiResetShutdown) {
    ResetShutdown ();
  } else {
    ResetCold ();
  }
}
