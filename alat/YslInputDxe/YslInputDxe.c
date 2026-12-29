/** @file
  Keys of the Xiaomi Redmi S2 (ysl), derived from TissotKeyDxe.c of tissot-woa-msm8953 (same chip, same pins).
  The touch screen has its own driver, YslTouchDxe.

    VOL_UP  (TLMM GPIO85)       -> SCAN_VOLUME_UP   (previous item)
    VOL_DOWN(PM8953 RESIN)      -> SCAN_VOLUME_DOWN (next item)
    POWER   (PM8953 KPDPWR)     -> CHAR_CARRIAGE_RETURN (Enter)

  PMIC keys are read over SPMI from the PON peripheral (sid 0, periph 0x08),
  RT_STS register 0x10: BIT0 = KPDPWR, BIT1 = RESIN (both active high).
  MSM8953 SPMI arbiter (msm8953.dtsi): core 0x0200f000, chnls 0x02400000,
  obsrvr 0x02c00000, cnfg 0x0200a000, EE 0, v2/v3 register layout.

  Mainline msm8953-xiaomi-tissot.dts describes:
    key-volume-up { gpios = <&tlmm 85 GPIO_ACTIVE_LOW>; linux,code = KEY_VOLUMEUP; };

  MSM8953 TLMM (verified against msm8953-mainline/linux pinctrl-msm8953.c):
    GPIO_CFG(n)     = TLMM_BASE + 0x1000 * n          (mux_bit 2, pull_bit 0, oe_bit 9)
    GPIO_IN_OUT(n)  = TLMM_BASE + 0x4 + 0x1000 * n    (in_bit 0)

  SimpleInit's uefi_keyboard.c consumes EFI_SIMPLE_TEXT_INPUT_PROTOCOL and
  translates SCAN_VOLUME_UP/DOWN to LV_KEY_PREV/NEXT, and CHAR_CARRIAGE_RETURN
  to LV_KEY_ENTER, so the LVGL boot menu is fully usable without USB.
**/

#include <Uefi.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/IoLib.h>
#include <Library/DebugLib.h>
#include <Protocol/SimpleTextIn.h>
#include <Protocol/SimpleTextInEx.h>
#include <Guid/ConsoleInDevice.h>

#define TLMM_BASE             0x01000000UL
#define VOL_UP_GPIO           85
#define GPIO_CFG_ADDR         (TLMM_BASE + 0x1000 * VOL_UP_GPIO)      // 0x01055000
#define GPIO_IN_OUT_ADDR      (GPIO_CFG_ADDR + 0x4)                   // 0x01055004

// TLMM_CFG: mux_bit=2, pull_bit=0, oe_bit=9 (pinctrl-msm8953.c).
// function 0 = GPIO, pull 11b = pull-up, OE=0 => 0x3 (NOT 0x1 = pull-down).
#define GPIO_CFG_GPIO_PULLUP  0x00000003U
#define POLL_PERIOD_100NS     200000ULL   // 20 ms

// SPMI PMIC arbiter (v2/v3 layout, EE=0)
#define SPMI_CORE_BASE        0x0200F000UL
#define SPMI_OBSRVR_BASE      0x02C00000UL
#define SPMI_CNFG_BASE        0x0200A000UL
#define SPMI_MAP_REG(n)       (SPMI_CORE_BASE + 0x800 + 4 * (n))
#define SPMI_OWNER_REG(n)     (SPMI_CNFG_BASE + 0x700 + 4 * (n))
#define PON_PERIPH            0x08
#define PON_RT_STS            0x10
#define PON_KPDPWR_BIT        BIT0
#define PON_RESIN_BIT         BIT1
#define PMIC_ARB_OP_READ      1
#define PMIC_ARB_CMD(Op,Addr,Bc) \
  (((UINT32)(Op) << 27) | (((UINT32)(Addr) & 0xFF) << 4) | ((UINT32)(Bc) & 0x7))
#define PMIC_ARB_CMD_OFFSET   0x00
#define PMIC_ARB_STATUS       0x08
#define PMIC_ARB_RDATA0       0x18
#define PMIC_ARB_DONE         BIT0

#define YSL_KEY_PRIVATE_SIGNATURE  SIGNATURE_32 ('T', 'K', 'P', 'D')

typedef struct {
  UINTN                       Signature;
  EFI_SIMPLE_TEXT_INPUT_PROTOCOL SimpleIn;
  EFI_EVENT                   WaitForKey;
  EFI_EVENT                   PollTimer;
  EFI_INPUT_KEY               Key;
  BOOLEAN                     HasKey;
  BOOLEAN                     WasDown;
  UINT32                      PressTicks;
  BOOLEAN                     WasPwrDown;
  BOOLEAN                     WasVolDownDown;
  INT32                       PonApid;
} YSL_KEY_PRIVATE;

#define YSL_KEY_FROM_TEXT_IN(This)  \
  CR ((This), YSL_KEY_PRIVATE, SimpleIn, YSL_KEY_PRIVATE_SIGNATURE)
STATIC
INT32
YslFindPonApid (
  VOID
  )
{
  UINT32  Reg;
  UINTN   Apid;

  // cnfg OWNERSHIP must mark this APID as owned by EE0 before use.
  for (Apid = 0; Apid < 512; Apid++) {
    Reg = MmioRead32 (SPMI_MAP_REG (Apid));
    if (Reg == 0) {
      continue;
    }
    if (((Reg >> 8) & 0xFFF) == PON_PERIPH) {
      if ((MmioRead32 (SPMI_OWNER_REG (Apid)) & 0x7) == 0) {
        return (INT32) Apid;
      }
    }
  }
  return -1;
}

STATIC
EFI_STATUS
YslSpmiRead8 (
  IN  INT32   Apid,
  IN  UINT8   Reg,
  OUT UINT8  *Value
  )
{
  UINTN   Base;
  UINTN   Timeout;

  if (Apid < 0) {
    return EFI_DEVICE_ERROR;
  }
  Base = SPMI_OBSRVR_BASE + 0x8000 * (UINTN) Apid;
  MmioWrite32 (Base + PMIC_ARB_CMD_OFFSET,
               PMIC_ARB_CMD (PMIC_ARB_OP_READ, Reg, 0));
  for (Timeout = 0; Timeout < 1000; Timeout++) {
    if ((MmioRead32 (Base + PMIC_ARB_STATUS) & PMIC_ARB_DONE) != 0) {
      *Value = (UINT8) MmioRead32 (Base + PMIC_ARB_RDATA0);
      return EFI_SUCCESS;
    }
    gBS->Stall (10);
  }
  return EFI_TIMEOUT;
}

STATIC
VOID
EFIAPI
YslKeyPoll (
  IN EFI_EVENT        Event,
  IN VOID            *Context
  )
{
  YSL_KEY_PRIVATE  *Priv = Context;
  BOOLEAN              Down;
  UINT8                PonStatus = 0;
  BOOLEAN              PwrDown, VolDownDown;
  EFI_STATUS           Status;

  // ---- TLMM GPIO85: volume up (active low) ----
  Down = ((MmioRead32 (GPIO_IN_OUT_ADDR) & 0x1) == 0);
  if (Down && !Priv->WasDown) {
    Priv->Key.UnicodeChar = 0;
    Priv->Key.ScanCode    = SCAN_VOLUME_UP;
    Priv->HasKey = TRUE;
    gBS->SignalEvent (Priv->WaitForKey);
  }
  Priv->WasDown = Down;

  // ---- PMIC PON: power (Enter) and volume down (next) ----
  Status = YslSpmiRead8 (Priv->PonApid, PON_RT_STS, &PonStatus);
  if (!EFI_ERROR (Status)) {
    PwrDown     = (PonStatus & PON_KPDPWR_BIT) != 0;
    VolDownDown = (PonStatus & PON_RESIN_BIT) != 0;

    if (PwrDown && !Priv->WasPwrDown) {
      Priv->Key.UnicodeChar = CHAR_CARRIAGE_RETURN;
      Priv->Key.ScanCode    = 0;
      Priv->HasKey = TRUE;
      gBS->SignalEvent (Priv->WaitForKey);
    }
    Priv->WasPwrDown = PwrDown;

    if (VolDownDown && !Priv->WasVolDownDown) {
      Priv->Key.UnicodeChar = 0;
      Priv->Key.ScanCode    = SCAN_VOLUME_DOWN;
      Priv->HasKey = TRUE;
      gBS->SignalEvent (Priv->WaitForKey);
    }
    Priv->WasVolDownDown = VolDownDown;
  }
}

STATIC
VOID
EFIAPI
YslKeyWaitForKey (
  IN EFI_EVENT        Event,
  IN VOID            *Context
  )
{
  YSL_KEY_PRIVATE  *Priv = Context;

  if (Priv->HasKey) {
    gBS->SignalEvent (Event);
  }
}

STATIC
EFI_STATUS
EFIAPI
YslKeyReset (
  IN EFI_SIMPLE_TEXT_INPUT_PROTOCOL  *This,
  IN BOOLEAN                      ExtendedVerification
  )
{
  YSL_KEY_PRIVATE  *Priv = YSL_KEY_FROM_TEXT_IN (This);

  Priv->HasKey         = FALSE;
  Priv->WasDown        = FALSE;
  Priv->WasPwrDown     = FALSE;
  Priv->WasVolDownDown = FALSE;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
YslKeyRead (
  IN EFI_SIMPLE_TEXT_INPUT_PROTOCOL  *This,
  OUT EFI_INPUT_KEY                  *Key
  )
{
  YSL_KEY_PRIVATE  *Priv = YSL_KEY_FROM_TEXT_IN (This);

  if (!Priv->HasKey) {
    return EFI_NOT_READY;
  }
  *Key         = Priv->Key;
  Priv->HasKey = FALSE;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
YslInputDxeEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS           Status;
  YSL_KEY_PRIVATE  *Priv;

  Priv = AllocateZeroPool (sizeof (*Priv));
  if (Priv == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }
  Priv->Signature = YSL_KEY_PRIVATE_SIGNATURE;

  Priv->SimpleIn.Reset        = YslKeyReset;
  Priv->SimpleIn.ReadKeyStroke = YslKeyRead;

  Status = gBS->CreateEvent (EVT_NOTIFY_WAIT, TPL_NOTIFY,
                             YslKeyWaitForKey, Priv, &Priv->WaitForKey);
  if (EFI_ERROR (Status)) {
    goto Fail;
  }
  Priv->SimpleIn.WaitForKey = Priv->WaitForKey;

  Status = gBS->CreateEvent (EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_CALLBACK,
                             YslKeyPoll, Priv, &Priv->PollTimer);
  if (EFI_ERROR (Status)) {
    goto Fail;
  }

  // Configure TLMM GPIO 85 as an input with pull-up. LK leaves it untouched.
  MmioWrite32 (GPIO_CFG_ADDR, GPIO_CFG_GPIO_PULLUP);

  // Locate the PMIC PON peripheral in the SPMI arbiter mapping table.
  Priv->PonApid = YslFindPonApid ();

  Status = gBS->SetTimer (Priv->PollTimer, TimerPeriodic, POLL_PERIOD_100NS);
  if (EFI_ERROR (Status)) {
    goto Fail;
  }

  Status = gBS->InstallProtocolInterface (&ImageHandle,
                                          &gEfiSimpleTextInProtocolGuid,
                                          EFI_NATIVE_INTERFACE,
                                          &Priv->SimpleIn);
  if (EFI_ERROR (Status)) {
    goto Fail;
  }

  Status = gBS->InstallProtocolInterface (&ImageHandle,
                                          &gEfiConsoleInDeviceGuid,
                                          EFI_NATIVE_INTERFACE,
                                          NULL);
  if (EFI_ERROR (Status)) {
    DEBUG ((EFI_D_WARN, "YslInputDxe: ConsoleInDevice tag: %r\n", Status));
  }

  DEBUG ((EFI_D_INFO, "YslInputDxe: PON apid=%d, keys installed\n", Priv->PonApid));
  return EFI_SUCCESS;

Fail:
  if (Priv->PollTimer != NULL) {
    gBS->CloseEvent (Priv->PollTimer);
  }
  if (Priv->WaitForKey != NULL) {
    gBS->CloseEvent (Priv->WaitForKey);
  }
  FreePool (Priv);
  return Status;
}
