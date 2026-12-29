/** @file
  Read-only microSD (SDCC2) BlockIo driver for Xiaomi Redmi S2 (ysl, MSM8953).

  lk2nd may or may not have used the slot before it jumps here, so nothing is
  assumed about the state it left: clocks, pins, controller and card are all set
  up from scratch, in the same order as lk2nd does it.

  Sources: lk2nd 23.1 (target/msm8953/init.c and platform/msm_shared/sdhci.c,
  sdhci_msm.c, mmc_sdhci.c), Linux gcc-msm8953.c, pinctrl-msm8953.c and
  msm8953.dtsi, and the stock device tree of the phone.

  The bus stays at 3 V signalling and at most 50 MHz (SD High Speed). The 1.8 V
  UHS modes need the L12 rail to be switched through the RPM processor, and
  nothing in this firmware talks to it.

  There is no write command in this file.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/CacheMaintenanceLib.h>
#include <Library/IoLib.h>
#include <Library/PrintLib.h>
#include <Library/TimerLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/BlockIo.h>
#include <Protocol/DevicePath.h>
#include <Protocol/GraphicsOutput.h>

#include "font8x8.inc"

//
// SDCC2: Qualcomm "core" registers and the standard SDHCI block behind them
//
#define SD_CORE                0x07864000UL
#define SD_HC                  0x07864900UL
#define CORE_VERSION           (SD_CORE + 0x050)
#define CORE_HC_MODE           (SD_CORE + 0x078)
#define CORE_PWRCTL_STATUS     (SD_CORE + 0x0DC)
#define CORE_PWRCTL_MASK       (SD_CORE + 0x0E0)
#define CORE_PWRCTL_CLEAR      (SD_CORE + 0x0E4)
#define CORE_PWRCTL_CTL        (SD_CORE + 0x0E8)

#define HC_BLOCK_SIZE          (SD_HC + 0x04)
#define HC_BLOCK_COUNT         (SD_HC + 0x06)
#define HC_ARGUMENT            (SD_HC + 0x08)
#define HC_TRANSFER_MODE       (SD_HC + 0x0C)
#define HC_COMMAND             (SD_HC + 0x0E)
#define HC_RESPONSE            (SD_HC + 0x10)
#define HC_BUFFER              (SD_HC + 0x20)
#define HC_PRESENT_STATE       (SD_HC + 0x24)
#define HC_HOST_CONTROL        (SD_HC + 0x28)
#define HC_POWER               (SD_HC + 0x29)
#define HC_CLOCK               (SD_HC + 0x2C)
#define HC_TIMEOUT             (SD_HC + 0x2E)
#define HC_RESET               (SD_HC + 0x2F)
#define HC_STATUS              (SD_HC + 0x30)
#define HC_ERROR               (SD_HC + 0x32)
#define HC_STATUS_ENABLE       (SD_HC + 0x34)
#define HC_ERROR_ENABLE        (SD_HC + 0x36)
#define HC_STATUS_SIGNAL       (SD_HC + 0x38)
#define HC_ERROR_SIGNAL        (SD_HC + 0x3A)
#define HC_HOST_CONTROL2       (SD_HC + 0x3E)
#define HC_CAPS0               (SD_HC + 0x40)
#define HC_CAPS1               (SD_HC + 0x44)
#define HC_ADMA_ADDRESS        (SD_HC + 0x58)
#define HC_VENDOR_FUNC         (SD_HC + 0x10C)
#define HC_VENDOR_CAPS0        (SD_HC + 0x11C)

#define STATUS_CMD_DONE        BIT0
#define STATUS_XFER_DONE       BIT1
#define STATUS_READ_READY      BIT5
#define STATUS_ERROR           BIT15
#define ERROR_CMD_TIMEOUT      BIT0

//
// Clocks (GCC), pins (TLMM) and the power rails of the slot (PM8953 L11, L12)
//
#define GCC_PLL_VOTE           0x01845000UL     // bit 0: GPLL0
#define GCC_SDCC2_CMD_RCGR     0x01843004UL
#define GCC_SDCC2_CFG_RCGR     0x01843008UL
#define GCC_SDCC2_APPS_CBCR    0x01843018UL
#define GCC_SDCC2_AHB_CBCR     0x0184301CUL
#define SDCC2_RCGR_177MHZ      0x108            // GPLL0 (800 MHz) / 4.5, as lk2nd
#define SDCC2_BASE_HZ          177770000

#define TLMM_SDC2_CTL          0x01109000UL
#define SDC2_PIN_MASK          0xDFFF
#define SDC2_PIN_ACTIVE        0x1FE4           // clk 16 mA; cmd, data 10 mA pull-up
#define TLMM_CARD_DETECT       0x01085000UL     // GPIO133

#define SPMI_MAP(Apid)         (0x0200F800UL + 4 * (Apid))
#define SPMI_OBSERVER(Apid)    (0x02C00000UL + 0x8000 * (Apid))
#define PMIC_L11               0x14A            // slave 1, peripheral 0x4A
#define PMIC_L12               0x14B

//
// Test build (buat_port_ysl.py --uji sets this to 1): instead of booting on, put
// the report where lk2nd's `fastboot oem ramoops console` looks for it and restart
// the phone. RAM survives, because the PC selects a warm reset beforehand.
//
#ifndef YSL_SD_REPORT
#define YSL_SD_REPORT          0
#endif
#define LK2ND_RAMOOPS_CONSOLE  0xBFEC0000UL
#define LK2ND_RAMOOPS_MAGIC    0x43474244
#define MPM2_PS_HOLD           0x004AB000UL

#define MAX_BLOCKS             256
#define BOUNCE_SIZE            (MAX_BLOCKS * 512)

typedef enum {
  RespNone,
  RespR1,      // also R6 and R7
  RespR1b,
  RespR2,
  RespR3
} YSL_SD_RESPONSE;

typedef struct {
  UINT8          Index;
  YSL_SD_RESPONSE    Type;
  UINT32         Argument;
  UINT16         BlockSize;     // 0: no data phase
  UINT16         Blocks;
  UINT32         Response[4];
  UINT16         Error;
  CONST CHAR8    *Stage;
} YSL_SD_COMMAND;

typedef struct {
  CONST CHAR8    *Name;
  UINT8          Width;
  BOOLEAN        HighSpeed;
  BOOLEAN        Pio;
  UINT32         MaxHz;
} YSL_SD_PROFILE;

#pragma pack(1)
typedef struct {
  UINT16    Attributes;
  UINT16    Length;
  UINT32    Address;
} ADMA_LINE;

typedef struct {
  VENDOR_DEVICE_PATH          Vendor;
  EFI_DEVICE_PATH_PROTOCOL    End;
} YSL_SD_DEVICE_PATH;
#pragma pack()

STATIC CONST UINT16  mCommandFlags[] = { 0x00, 0x1A, 0x1B, 0x09, 0x02 };

STATIC CONST YSL_SD_PROFILE  mProfiles[] = {
  { "4 bit High Speed", 4, TRUE,  FALSE, 50000000 },
  { "4 bit",            4, FALSE, FALSE, 25000000 },
  { "1 bit PIO",        1, FALSE, TRUE,  12500000 }
};

STATIC UINT8      *mBounce;
STATIC ADMA_LINE  *mAdma;
STATIC BOOLEAN    mPio;
STATIC BOOLEAN    mHighCapacity;
STATIC UINT32     mRca;
STATIC UINT32     mHz;
STATIC UINT64     mSectors;
STATIC UINT32     mReadErrors;

//
// Report, drawn on the lower half of the screen so one photo shows everything
//
#define LOG_LINES  36
#define LOG_COLS   90
STATIC CHAR8  mLog[LOG_LINES][LOG_COLS + 1];
STATIC UINTN  mLogLines;

STATIC
VOID
EFIAPI
SdLog (
  IN CONST CHAR8  *Format,
  ...
  )
{
  VA_LIST  Args;

  if (mLogLines < LOG_LINES) {
    VA_START (Args, Format);
    AsciiVSPrint (mLog[mLogLines++], LOG_COLS + 1, Format, Args);
    VA_END (Args);
  }
}

STATIC
VOID
SdPanel (
  IN CONST CHAR8  *Title,
  IN UINT32       Colour,
  IN UINTN        Seconds
  )
{
  EFI_GRAPHICS_OUTPUT_PROTOCOL  *Gop;
  UINT32                        *Pixels;
  EFI_PHYSICAL_ADDRESS          Address;
  UINTN                         Width, Height, Top, Line, Column, X, Y, Index;
  CONST CHAR8                   *Text;
  CONST UINT8                   *Glyph;

  if (EFI_ERROR (gBS->LocateProtocol (&gEfiGraphicsOutputProtocolGuid, NULL, (VOID **)&Gop))) {
    return;
  }

  Width  = Gop->Mode->Info->HorizontalResolution;
  Height = Gop->Mode->Info->VerticalResolution / 2;
  Top    = Gop->Mode->Info->VerticalResolution - Height;
  if (EFI_ERROR (gBS->AllocatePages (AllocateAnyPages, EfiBootServicesData, EFI_SIZE_TO_PAGES (Width * Height * 4), &Address))) {
    return;
  }

  Pixels = (UINT32 *)(UINTN)Address;
  for (Index = 0; Index < Width * Height; Index++) {
    Pixels[Index] = (Index < Width * 28) ? Colour : 0x101014;
  }

  for (Line = 0; Line <= mLogLines; Line++) {
    Text = (Line == 0) ? Title : mLog[Line - 1];
    Y    = (Line == 0) ? 6 : 16 + Line * 18;
    if (Y + 16 > Height) {
      break;
    }

    for (Column = 0; Text[Column] != '\0' && (Column + 1) * 8 <= Width; Column++) {
      Glyph = gFont8x8[Text[Column] & 0x7F];
      for (Index = 0; Index < 16; Index++) {
        for (X = 0; X < 8; X++) {
          if (((Glyph[Index / 2] >> X) & 1) != 0) {
            Pixels[(Y + Index) * Width + Column * 8 + X] = 0xFFFFFF;
          }
        }
      }
    }
  }

  Gop->Blt (Gop, (EFI_GRAPHICS_OUTPUT_BLT_PIXEL *)Pixels, EfiBltBufferToVideo, 0, 0, 0, Top, Width, Height, 0);
  gBS->FreePages (Address, EFI_SIZE_TO_PAGES (Width * Height * 4));
  while (Seconds-- > 0) {
    gBS->Stall (1000000);
  }
}

#if YSL_SD_REPORT
STATIC
VOID
SdReportAndRestart (
  IN CONST CHAR8  *Title
  )
{
  UINT32       *Record;
  CHAR8        *Text;
  CONST CHAR8  *From;
  UINTN        Length, Line;

  Record = (UINT32 *)LK2ND_RAMOOPS_CONSOLE;             // magic, offset, size, text
  Text   = (CHAR8 *)(Record + 3);
  Length = 0;
  for (Line = 0; Line <= mLogLines; Line++) {
    for (From = (Line == 0) ? Title : mLog[Line - 1]; *From != '\0'; From++) {
      Text[Length++] = *From;
    }

    Text[Length++] = '\n';
  }

  Record[0] = LK2ND_RAMOOPS_MAGIC;
  Record[1] = (UINT32)Length;
  Record[2] = (UINT32)Length;
  WriteBackInvalidateDataCacheRange (Record, 12 + Length);
  MmioWrite32 (MPM2_PS_HOLD, 0);
  CpuDeadLoop ();
}
#endif

STATIC
BOOLEAN
SdWait32 (
  IN UINTN   Register,
  IN UINT32  Mask,
  IN UINT32  Value,
  IN UINT32  TimeoutUs
  )
{
  while ((MmioRead32 (Register) & Mask) != Value) {
    if (TimeoutUs < 10) {
      return FALSE;
    }

    TimeoutUs -= 10;
    gBS->Stall (10);
  }

  return TRUE;
}

/**
  Report whether the two power rails of the slot are on. This only reads, and a
  rail that cannot be read is reported as such; it never stops the driver.
**/
STATIC
VOID
SdLogRail (
  IN CONST CHAR8  *Name,
  IN UINT32       Ppid
  )
{
  STATIC CONST UINT8  Registers[] = { 0x08, 0x40, 0x41, 0x46 };
  UINT32              Value[4];
  UINT32              Status;
  UINTN               Apid, Index;

  for (Apid = 0; Apid < 256; Apid++) {
    if (((MmioRead32 (SPMI_MAP (Apid)) >> 8) & 0xFFF) == Ppid) {
      break;
    }
  }

  if (Apid == 256) {
    SdLog ("%a: no PMIC channel", Name);
    return;
  }

  for (Index = 0; Index < 4; Index++) {
    MmioWrite32 (SPMI_OBSERVER (Apid), (1U << 27) | ((UINT32)Registers[Index] << 4));   // extended read long
    SdWait32 (SPMI_OBSERVER (Apid) + 0x08, BIT0, BIT0, 5000);
    Status = MmioRead32 (SPMI_OBSERVER (Apid) + 0x08);
    if ((Status & 0xF) != BIT0) {
      SdLog ("%a: PMIC read refused (%x)", Name, Status);
      return;
    }

    Value[Index] = MmioRead32 (SPMI_OBSERVER (Apid) + 0x18) & 0xFF;
  }

  SdLog (
    "%a: %a  status=%02x range=%02x set=%02x enable=%02x",
    Name,
    (Value[3] & BIT7) != 0 ? "ON" : "OFF",
    Value[0],
    Value[1],
    Value[2],
    Value[3]
    );
}

/**
  Clocks and pins. The controller must not be touched before its interface clock
  runs, because its registers do not answer without it.
**/
STATIC
EFI_STATUS
SdClocksAndPins (
  VOID
  )
{
  SdLog (
    "before: ahb=%08x apps=%08x cfg=%08x pins=%04x cd=%x/%x",
    MmioRead32 (GCC_SDCC2_AHB_CBCR),
    MmioRead32 (GCC_SDCC2_APPS_CBCR),
    MmioRead32 (GCC_SDCC2_CFG_RCGR),
    MmioRead32 (TLMM_SDC2_CTL) & 0xFFFF,
    MmioRead32 (TLMM_CARD_DETECT) & 0x3FF,
    MmioRead32 (TLMM_CARD_DETECT + 4) & 3
    );

  MmioAndThenOr32 (TLMM_SDC2_CTL, (UINT32) ~SDC2_PIN_MASK, SDC2_PIN_ACTIVE);

  MmioOr32 (GCC_SDCC2_AHB_CBCR, BIT0);
  if (!SdWait32 (GCC_SDCC2_AHB_CBCR, BIT31, 0, 10000)) {
    SdLog ("interface clock does not start");
    return EFI_TIMEOUT;
  }

  MmioOr32 (GCC_PLL_VOTE, BIT0);
  MmioWrite32 (GCC_SDCC2_CFG_RCGR, SDCC2_RCGR_177MHZ);
  MmioOr32 (GCC_SDCC2_CMD_RCGR, BIT0);
  if (!SdWait32 (GCC_SDCC2_CMD_RCGR, BIT0, 0, 10000)) {
    SdLog ("clock source does not switch");
    return EFI_TIMEOUT;
  }

  MmioOr32 (GCC_SDCC2_APPS_CBCR, BIT0);
  if (!SdWait32 (GCC_SDCC2_APPS_CBCR, BIT31, 0, 10000)) {
    SdLog ("card clock does not start");
    return EFI_TIMEOUT;
  }

  return EFI_SUCCESS;
}

/**
  The controller raises a "power request" after every power change and waits
  until somebody answers it (lk2nd: sdhci_int_handler).
**/
STATIC
UINT32
SdAnswerPowerRequest (
  IN UINTN  TimeoutUs
  )
{
  UINT32  Request;
  UINTN   Retry;

  while ((Request = MmioRead32 (CORE_PWRCTL_STATUS) & 0xF) == 0) {
    if (TimeoutUs < 100) {
      return 0;
    }

    TimeoutUs -= 100;
    gBS->Stall (100);
  }

  for (Retry = 0; Retry < 10; Retry++) {
    MmioWrite32 (CORE_PWRCTL_CLEAR, Request);
    if ((MmioRead32 (CORE_PWRCTL_STATUS) & Request) == 0) {
      break;
    }

    gBS->Stall (10);
  }

  MmioWrite32 (
    CORE_PWRCTL_CTL,
    ((Request & 0x3) != 0 ? BIT0 : 0) | ((Request & 0xC) != 0 ? BIT2 : 0)
    );
  return Request;
}

STATIC
BOOLEAN
SdReset (
  IN UINT8  Bits
  )
{
  UINTN  Retry;

  MmioWrite8 (HC_RESET, Bits);
  for (Retry = 0; Retry < 1000; Retry++) {
    if ((MmioRead8 (HC_RESET) & Bits) == 0) {
      return TRUE;
    }

    gBS->Stall (100);
  }

  return FALSE;
}

STATIC
EFI_STATUS
SdSetClock (
  IN UINT32  MaxHz
  )
{
  UINT32  Divider, Retry;
  UINT16  Value;

  for (Divider = 1; Divider < 1023 && SDCC2_BASE_HZ / (2 * Divider) > MaxHz; Divider++) {
  }

  Value = (UINT16)(((Divider & 0xFF) << 8) | ((Divider >> 8) << 6) | BIT0);
  MmioWrite16 (HC_CLOCK, 0);
  MmioWrite16 (HC_CLOCK, Value);
  for (Retry = 0; (MmioRead16 (HC_CLOCK) & BIT1) == 0; Retry++) {
    if (Retry == 5000) {
      return EFI_TIMEOUT;
    }

    gBS->Stall (10);
  }

  MmioWrite16 (HC_CLOCK, Value | BIT2);
  mHz = SDCC2_BASE_HZ / (2 * Divider);
  gBS->Stall (1000);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
SdHostInit (
  VOID
  )
{
  UINT32  Version;

  MmioWrite32 (HC_VENDOR_FUNC, 0xA1C);          // also selects 3 V pads
  MmioOr32 (CORE_HC_MODE, BIT0);                // SDHCI register set on
  MmioOr32 (CORE_HC_MODE, BIT13);               // FF_CLK_SW_RST_DIS
  gBS->Stall (200);
  if (!SdReset (0x01)) {
    SdLog ("controller reset does not finish");
    return EFI_TIMEOUT;
  }

  SdAnswerPowerRequest (1000);
  MmioWrite32 (CORE_PWRCTL_MASK, 0xF);

  Version = MmioRead32 (CORE_VERSION);
  if ((Version >> 28) >= 1 && (Version & 0xFF) != 0x11 && (Version & 0xFF) != 0x12) {
    MmioWrite32 (HC_VENDOR_CAPS0, MmioRead32 (HC_CAPS0) | BIT25);   // 3.0 V
  }

  MmioWrite8 (HC_POWER, 0x0C);
  MmioWrite8 (HC_POWER, 0x0D);                  // 3.0 V, bus power on
  SdAnswerPowerRequest (100000);

  MmioWrite8 (HC_HOST_CONTROL, 0x10);           // 1 bit, 32-bit ADMA2
  MmioWrite16 (HC_HOST_CONTROL2, 0);
  MmioWrite16 (HC_STATUS_ENABLE, 0x00FF);       // polled: status bits only
  MmioWrite16 (HC_ERROR_ENABLE, 0x03FF);
  MmioWrite16 (HC_STATUS_SIGNAL, 0);
  MmioWrite16 (HC_ERROR_SIGNAL, 0);
  MmioWrite8 (HC_TIMEOUT, 0x0E);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
SdWaitStatus (
  IN OUT YSL_SD_COMMAND   *Cmd,
  IN     UINT16       Bit,
  IN     UINT32       TimeoutUs,
  IN     CONST CHAR8  *Stage
  )
{
  UINT16  Status;

  for ( ; ; TimeoutUs -= 10) {
    Status = MmioRead16 (HC_STATUS);
    if ((Status & STATUS_ERROR) != 0 || TimeoutUs < 10) {
      Cmd->Stage = Stage;
      Cmd->Error = MmioRead16 (HC_ERROR);
      SdReset (0x06);
      return (Status & STATUS_ERROR) != 0 ? EFI_DEVICE_ERROR : EFI_TIMEOUT;
    }

    if ((Status & Bit) != 0) {
      MmioWrite16 (HC_STATUS, Bit);
      return EFI_SUCCESS;
    }

    gBS->Stall (10);
  }
}

/**
  Run one command. Data, if any, always flows from the card into mBounce.
**/
STATIC
EFI_STATUS
SdCommand (
  IN OUT YSL_SD_COMMAND  *Cmd
  )
{
  EFI_STATUS  Status;
  UINT32      Bytes, Offset, Line, Index;
  UINT16      Flags, Mode;

  Cmd->Error = 0;
  Cmd->Stage = "";
  Bytes      = (UINT32)Cmd->BlockSize * Cmd->Blocks;
  Flags      = mCommandFlags[Cmd->Type];
  Mode       = 0;

  if (!SdWait32 (HC_PRESENT_STATE, BIT0 | BIT1, 0, 200000)) {
    Cmd->Stage = "line busy";
    SdReset (0x06);
    return EFI_TIMEOUT;
  }

  MmioWrite32 (HC_STATUS, 0xFFFFFFFF);
  if (Bytes != 0) {
    Flags |= BIT5;
    Mode   = BIT4;                                        // read
    if (Cmd->Blocks > 1) {
      Mode |= BIT5 | BIT1 | BIT2;                         // multi, counted, auto CMD12
    }

    if (!mPio) {
      Mode |= BIT0;
      for (Offset = 0, Line = 0; Offset < Bytes; Offset += SIZE_32KB, Line++) {
        mAdma[Line].Attributes = 0x21;                    // transfer, valid
        mAdma[Line].Length     = (UINT16)MIN (Bytes - Offset, SIZE_32KB);
        mAdma[Line].Address    = (UINT32)(UINTN)mBounce + Offset;
      }

      mAdma[Line - 1].Attributes |= BIT1;                 // end
      WriteBackInvalidateDataCacheRange (mAdma, Line * sizeof (ADMA_LINE));
      WriteBackInvalidateDataCacheRange (mBounce, Bytes);
      MmioWrite32 (HC_ADMA_ADDRESS, (UINT32)(UINTN)mAdma);
    }

    MmioWrite16 (HC_BLOCK_SIZE, Cmd->BlockSize);
    MmioWrite16 (HC_BLOCK_COUNT, Cmd->Blocks);
  }

  MmioWrite32 (HC_ARGUMENT, Cmd->Argument);
  MmioWrite16 (HC_TRANSFER_MODE, Mode);
  MmioWrite16 (HC_COMMAND, (UINT16)((Cmd->Index << 8) | Flags));

  Status = SdWaitStatus (Cmd, STATUS_CMD_DONE, 300000, "command");
  if (EFI_ERROR (Status)) {
    return Status;
  }

  for (Index = 0; Index < 4; Index++) {
    Cmd->Response[Index] = MmioRead32 (HC_RESPONSE + 4 * Index);
  }

  if (Bytes != 0 && mPio) {
    for (Offset = 0; Offset < Bytes; Offset += 4) {
      if (Offset % Cmd->BlockSize == 0) {
        Status = SdWaitStatus (Cmd, STATUS_READ_READY, 1000000, "data");
        if (EFI_ERROR (Status)) {
          return Status;
        }
      }

      *(UINT32 *)(mBounce + Offset) = MmioRead32 (HC_BUFFER);
    }
  }

  if (Bytes != 0 || Cmd->Type == RespR1b) {
    Status = SdWaitStatus (Cmd, STATUS_XFER_DONE, 2000000, "transfer");
    if (EFI_ERROR (Status)) {
      return Status;
    }
  }

  if (Bytes != 0 && !mPio) {
    WriteBackInvalidateDataCacheRange (mBounce, Bytes);
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
SdSend (
  OUT YSL_SD_COMMAND   *Cmd,
  IN  UINT8        Index,
  IN  UINT32       Argument,
  IN  YSL_SD_RESPONSE  Type,
  IN  UINT16       DataBytes
  )
{
  ZeroMem (Cmd, sizeof (*Cmd));
  Cmd->Index     = Index;
  Cmd->Argument  = Argument;
  Cmd->Type      = Type;
  Cmd->BlockSize = DataBytes;
  Cmd->Blocks    = (DataBytes != 0) ? 1 : 0;
  return SdCommand (Cmd);
}

STATIC
EFI_STATUS
SdSendApp (
  OUT YSL_SD_COMMAND   *Cmd,
  IN  UINT8        Index,
  IN  UINT32       Argument,
  IN  YSL_SD_RESPONSE  Type,
  IN  UINT16       DataBytes
  )
{
  EFI_STATUS  Status;

  Status = SdSend (Cmd, 55, mRca << 16, RespR1, 0);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  return SdSend (Cmd, Index, Argument, Type, DataBytes);
}

STATIC
EFI_STATUS
SdFail (
  IN CONST YSL_SD_COMMAND  *Cmd,
  IN EFI_STATUS        Status
  )
{
  SdLog ("  CMD%d failed at %a, error=%04x", Cmd->Index, Cmd->Stage, Cmd->Error);
  return Status;
}

/**
  Bits High..Low of a CID or CSD. The controller strips the lowest 8 bits (CRC),
  so bit n of the register is bit n - 8 of the response.
**/
STATIC
UINT32
SdBits (
  IN CONST UINT32  *Response,
  IN UINTN         High,
  IN UINTN         Low
  )
{
  UINT32  Value;
  UINTN   Bit;

  Value = 0;
  for (Bit = High - 8 + 1; Bit > Low - 8; Bit--) {
    Value = (Value << 1) | ((Response[(Bit - 1) / 32] >> ((Bit - 1) % 32)) & 1);
  }

  return Value;
}

STATIC
EFI_STATUS
SdCardInit (
  IN CONST YSL_SD_PROFILE  *Profile
  )
{
  EFI_STATUS  Status;
  YSL_SD_COMMAND  Cmd;
  BOOLEAN     Version2;
  UINTN       Retry;
  UINT32      Shift;

  mRca = 0;
  mPio = Profile->Pio;
  if (EFI_ERROR (SdSetClock (400000))) {
    SdLog ("  no internal clock");
    return EFI_TIMEOUT;
  }

  gBS->Stall (2000);                                      // at least 74 card clocks
  Status = SdSend (&Cmd, 0, 0, RespNone, 0);
  if (EFI_ERROR (Status)) {
    return SdFail (&Cmd, Status);
  }

  gBS->Stall (2000);
  Status   = SdSend (&Cmd, 8, 0x1AA, RespR1, 0);
  Version2 = (BOOLEAN)(!EFI_ERROR (Status) && (Cmd.Response[0] & 0xFFF) == 0x1AA);
  if (!Version2) {
    SdSend (&Cmd, 0, 0, RespNone, 0);                     // SD 1.x ignores CMD8
    gBS->Stall (2000);
  }

  for (Retry = 0; ; Retry++) {
    Status = SdSendApp (&Cmd, 41, 0x00FF8000 | (Version2 ? BIT30 : 0), RespR3, 0);
    if (EFI_ERROR (Status)) {
      if (Retry == 0 && !Version2 && (Cmd.Error & ERROR_CMD_TIMEOUT) != 0) {
        return EFI_NO_MEDIA;                              // nothing answers at all
      }

      return SdFail (&Cmd, Status);
    }

    if ((Cmd.Response[0] & BIT31) != 0) {
      break;
    }

    if (Retry == 100) {
      SdLog ("  card stays busy, ocr=%08x", Cmd.Response[0]);
      return EFI_TIMEOUT;
    }

    gBS->Stall (20000);
  }

  mHighCapacity = (BOOLEAN)((Cmd.Response[0] & BIT30) != 0);
  SdLog ("  ocr=%08x %a", Cmd.Response[0], mHighCapacity ? "SDHC/SDXC" : "SDSC");

  Status = SdSend (&Cmd, 2, 0, RespR2, 0);
  if (EFI_ERROR (Status)) {
    return SdFail (&Cmd, Status);
  }

  SdLog (
    "  card \"%c%c%c%c%c\" maker=%02x serial=%08x made=%d-%02d",
    SdBits (Cmd.Response, 103, 96),
    SdBits (Cmd.Response, 95, 88),
    SdBits (Cmd.Response, 87, 80),
    SdBits (Cmd.Response, 79, 72),
    SdBits (Cmd.Response, 71, 64),
    SdBits (Cmd.Response, 127, 120),
    SdBits (Cmd.Response, 55, 24),
    2000 + SdBits (Cmd.Response, 19, 12),
    SdBits (Cmd.Response, 11, 8)
    );

  Status = SdSend (&Cmd, 3, 0, RespR1, 0);
  if (EFI_ERROR (Status)) {
    return SdFail (&Cmd, Status);
  }

  mRca   = Cmd.Response[0] >> 16;
  Status = SdSend (&Cmd, 9, mRca << 16, RespR2, 0);
  if (EFI_ERROR (Status)) {
    return SdFail (&Cmd, Status);
  }

  if (SdBits (Cmd.Response, 127, 126) == 1) {
    mSectors = ((UINT64)SdBits (Cmd.Response, 69, 48) + 1) * 1024;
  } else {
    Shift    = SdBits (Cmd.Response, 49, 47) + 2 + SdBits (Cmd.Response, 83, 80) - 9;
    mSectors = LShiftU64 (SdBits (Cmd.Response, 73, 62) + 1, Shift);
  }

  Status = SdSend (&Cmd, 7, mRca << 16, RespR1b, 0);
  if (!EFI_ERROR (Status) && !mHighCapacity) {
    Status = SdSend (&Cmd, 16, 512, RespR1, 0);
  }

  if (EFI_ERROR (Status)) {
    return SdFail (&Cmd, Status);
  }

  //
  // The card is selected and answers at 25 MHz in any mode from here on.
  //
  SdSetClock (MIN (Profile->MaxHz, 25000000));
  if (Profile->Width == 4) {
    Status = SdSendApp (&Cmd, 6, 2, RespR1, 0);
    if (EFI_ERROR (Status)) {
      return SdFail (&Cmd, Status);
    }

    MmioWrite8 (HC_HOST_CONTROL, 0x10 | BIT1);
  }

  Status = SdSendApp (&Cmd, 51, 0, RespR1, 8);
  if (EFI_ERROR (Status)) {
    return SdFail (&Cmd, Status);
  }

  SdLog ("  scr=%02x%02x%02x%02x", mBounce[0], mBounce[1], mBounce[2], mBounce[3]);

  if (Profile->HighSpeed) {
    Status = SdSend (&Cmd, 6, 0x80FFFFF1, RespR1, 64);
    if (EFI_ERROR (Status)) {
      return SdFail (&Cmd, Status);
    }

    if ((mBounce[16] & 0xF) != 1) {
      SdLog ("  card refuses High Speed (%02x)", mBounce[16]);
      return EFI_UNSUPPORTED;
    }

    MmioWrite16 (HC_CLOCK, 0);
    MmioWrite16 (HC_HOST_CONTROL2, 1);                    // SDR25, as lk2nd does
    if (EFI_ERROR (SdSetClock (Profile->MaxHz))) {
      return EFI_TIMEOUT;
    }
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
SdRead (
  IN  UINT64  Lba,
  IN  UINTN   Count,
  OUT UINT8   *Buffer
  )
{
  EFI_STATUS  Status;
  YSL_SD_COMMAND  Cmd;
  UINTN       Retry;

  while (Count > 0) {
    for (Retry = 0; ; Retry++) {
      ZeroMem (&Cmd, sizeof (Cmd));
      Cmd.Blocks    = (UINT16)MIN (Count, MAX_BLOCKS);
      Cmd.BlockSize = 512;
      Cmd.Index     = (Cmd.Blocks > 1) ? 18 : 17;
      Cmd.Argument  = (UINT32)(mHighCapacity ? Lba : Lba * 512);
      Cmd.Type      = RespR1;
      Status        = SdCommand (&Cmd);
      if (!EFI_ERROR (Status) && (Cmd.Response[0] & 0xC0380000) == 0) {
        break;
      }

      mReadErrors++;
      if (mReadErrors <= 4) {
        SdLog (
          "read lba %ld x%d: %a error=%04x card=%08x",
          Lba,
          Cmd.Blocks,
          EFI_ERROR (Status) ? Cmd.Stage : "card status",
          Cmd.Error,
          Cmd.Response[0]
          );
      }

      if (Retry == 4) {
        return EFI_DEVICE_ERROR;
      }

      SdSend (&Cmd, 12, 0, RespR1b, 0);                   // back to transfer state
      SdSend (&Cmd, 13, mRca << 16, RespR1, 0);
      if (Retry == 1 && mHz > 25000000) {
        SdSetClock (25000000);                            // marginal bus: slow down
        SdLog ("slowed down to %d kHz", mHz / 1000);
      }
    }

    CopyMem (Buffer, mBounce, Cmd.Blocks * 512);
    Buffer += Cmd.Blocks * 512;
    Lba    += Cmd.Blocks;
    Count  -= Cmd.Blocks;
  }

  return EFI_SUCCESS;
}

/**
  Read some data twice, spread over the card, and compare. Shows whether the bus
  and the addressing are right, and how fast it is.
**/
STATIC
EFI_STATUS
SdReadTest (
  IN UINT8  *Scratch
  )
{
  UINT64  Lba, Start, Ticks, Ns;
  UINT32  First[4], Second;
  UINTN   Index;

  for (Index = 0; Index < 4; Index++) {
    Lba = MultU64x32 (DivU64x32 (mSectors - MAX_BLOCKS, 3), (UINT32)Index);
    if (EFI_ERROR (SdRead (Lba, MAX_BLOCKS, Scratch))) {
      return EFI_DEVICE_ERROR;
    }

    gBS->CalculateCrc32 (Scratch, BOUNCE_SIZE, &First[Index]);
    if (EFI_ERROR (SdRead (Lba, MAX_BLOCKS, Scratch))) {
      return EFI_DEVICE_ERROR;
    }

    gBS->CalculateCrc32 (Scratch, BOUNCE_SIZE, &Second);
    if (First[Index] != Second) {
      SdLog ("lba %ld reads differently every time", Lba);
      return EFI_CRC_ERROR;
    }
  }

  SdLog ("crc32 at 0, 1/3, 2/3, end: %08x %08x %08x %08x", First[0], First[1], First[2], First[3]);
  Start = GetPerformanceCounter ();
  for (Index = 0; Index < 64; Index++) {
    if (EFI_ERROR (SdRead (Index * MAX_BLOCKS, MAX_BLOCKS, Scratch))) {
      return EFI_DEVICE_ERROR;
    }
  }

  Ticks = GetPerformanceCounter () - Start;
  Ns    = GetTimeInNanoSecond (Ticks);
  SdLog (
    "read test: 4 spots x2 identical, 8 MiB at %d KiB/s, %d errors",
    (UINT32)DivU64x32 (MultU64x32 (8192, 1000000), (UINT32)MAX (DivU64x32 (Ns, 1000), 1)),
    mReadErrors
    );
  return EFI_SUCCESS;
}

STATIC
VOID
SdPartitions (
  IN UINT8  *Scratch
  )
{
  UINT8   *Entry;
  UINT32  Number, Size, Index, Char, Shown;
  UINT64  First, Last;
  CHAR8   Name[17];

  if (EFI_ERROR (SdRead (0, 64, Scratch)) || Scratch[510] != 0x55 || Scratch[511] != 0xAA) {
    SdLog ("no partition table in sector 0");
    return;
  }

  if (CompareMem (Scratch + 512, "EFI PART", 8) != 0) {
    for (Index = 0; Index < 4; Index++) {
      Entry = Scratch + 446 + 16 * Index;
      if (Entry[4] != 0) {
        SdLog (
          "MBR #%d type=%02x start=%d size=%d MiB",
          Index + 1,
          Entry[4],
          ReadUnaligned32 ((UINT32 *)(Entry + 8)),
          ReadUnaligned32 ((UINT32 *)(Entry + 12)) / 2048
          );
      }
    }

    return;
  }

  First  = ReadUnaligned64 ((UINT64 *)(Scratch + 512 + 72));
  Number = ReadUnaligned32 ((UINT32 *)(Scratch + 512 + 80));
  Size   = ReadUnaligned32 ((UINT32 *)(Scratch + 512 + 84));
  if (Size != 128 || Number > 128 || First + 32 > 64) {
    SdLog ("unusual GPT: entries at %ld, %d x %d", First, Number, Size);
    return;
  }

  Shown = 0;
  for (Index = 0; Index < Number && Shown < 8; Index++) {
    Entry = Scratch + (UINTN)First * 512 + Index * 128;
    Last  = ReadUnaligned64 ((UINT64 *)(Entry + 40));
    if (Last == 0) {
      continue;
    }

    for (Char = 0; Char < 16; Char++) {
      Name[Char] = (CHAR8)Entry[56 + 2 * Char];
    }

    Name[16] = '\0';
    Shown++;
    SdLog (
      "GPT #%d \"%a\" start=%ld size=%ld MiB",
      Index + 1,
      Name,
      ReadUnaligned64 ((UINT64 *)(Entry + 32)),
      (Last + 1 - ReadUnaligned64 ((UINT64 *)(Entry + 32))) / 2048
      );
  }
}

STATIC EFI_BLOCK_IO_MEDIA  mMedia;

STATIC YSL_SD_DEVICE_PATH  mDevicePath = {
  {
    { HARDWARE_DEVICE_PATH, HW_VENDOR_DP, { sizeof (VENDOR_DEVICE_PATH), 0 } },
    { 0xd2a7e6b1, 0x58c3, 0x4e0f, { 0xa4, 0x6d, 0x93, 0x1c, 0x5b, 0x7e, 0x20, 0x64 } }
  },
  { END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE, { sizeof (EFI_DEVICE_PATH_PROTOCOL), 0 } }
};

STATIC
EFI_STATUS
EFIAPI
SdBlockReset (
  IN EFI_BLOCK_IO_PROTOCOL  *This,
  IN BOOLEAN                Extended
  )
{
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
SdBlockRead (
  IN  EFI_BLOCK_IO_PROTOCOL  *This,
  IN  UINT32                 MediaId,
  IN  EFI_LBA                Lba,
  IN  UINTN                  BufferSize,
  OUT VOID                   *Buffer
  )
{
  EFI_STATUS  Status;
  EFI_TPL     Tpl;

  if (MediaId != mMedia.MediaId) {
    return EFI_MEDIA_CHANGED;
  }

  if (BufferSize == 0) {
    return EFI_SUCCESS;
  }

  if (Buffer == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (BufferSize % 512 != 0) {
    return EFI_BAD_BUFFER_SIZE;
  }

  if (Lba >= mSectors || BufferSize / 512 > mSectors - Lba) {
    return EFI_INVALID_PARAMETER;
  }

  Tpl    = gBS->RaiseTPL (TPL_CALLBACK);                  // one transfer at a time
  Status = SdRead (Lba, BufferSize / 512, Buffer);
  gBS->RestoreTPL (Tpl);
  return Status;
}

STATIC
EFI_STATUS
EFIAPI
SdBlockWrite (
  IN EFI_BLOCK_IO_PROTOCOL  *This,
  IN UINT32                 MediaId,
  IN EFI_LBA                Lba,
  IN UINTN                  BufferSize,
  IN VOID                   *Buffer
  )
{
  return EFI_WRITE_PROTECTED;
}

STATIC
EFI_STATUS
EFIAPI
SdBlockFlush (
  IN EFI_BLOCK_IO_PROTOCOL  *This
  )
{
  return EFI_SUCCESS;
}

STATIC EFI_BLOCK_IO_PROTOCOL  mBlockIo = {
  EFI_BLOCK_IO_PROTOCOL_REVISION,
  &mMedia,
  SdBlockReset,
  SdBlockRead,
  SdBlockWrite,
  SdBlockFlush
};

STATIC
EFI_STATUS
SdBringUp (
  IN UINT8  *Scratch
  )
{
  EFI_STATUS  Status;
  UINTN       Index;

  SdLogRail ("L11 (card)", PMIC_L11);
  SdLogRail ("L12 (bus) ", PMIC_L12);
  Status = SdClocksAndPins ();
  if (EFI_ERROR (Status)) {
    return Status;
  }

  for (Index = 0; Index < ARRAY_SIZE (mProfiles); Index++) {
    Status = SdHostInit ();
    if (EFI_ERROR (Status)) {
      return Status;
    }

    if (Index == 0) {
      SdLog (
        "host: version=%08x caps=%08x %08x mode=%08x state=%08x",
        MmioRead32 (CORE_VERSION),
        MmioRead32 (HC_CAPS0),
        MmioRead32 (HC_CAPS1),
        MmioRead32 (CORE_HC_MODE),
        MmioRead32 (HC_PRESENT_STATE)
        );
    }

    SdLog ("try %a", mProfiles[Index].Name);
    Status = SdCardInit (&mProfiles[Index]);
    if (Status == EFI_NO_MEDIA) {
      SdLog ("  no answer from the slot");
      return Status;
    }

    if (!EFI_ERROR (Status)) {
      Status = SdReadTest (Scratch);
    }

    if (!EFI_ERROR (Status)) {
      SdLog ("size: %ld sectors = %ld MiB, bus %d kHz", mSectors, mSectors / 2048, mHz / 1000);
      return EFI_SUCCESS;
    }
  }

  return Status;
}

EFI_STATUS
EFIAPI
YslSdEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS            Status;
  EFI_PHYSICAL_ADDRESS  Address;
  EFI_HANDLE            Handle;
  UINT8                 *Scratch;
  CONST CHAR8           *Title;

  //
  // Bounce buffer, scratch buffer for the self test, one page of descriptors.
  // ADMA2 addresses are 32 bits wide.
  //
  Address = 0xFFFFFFFF;
  Status  = gBS->AllocatePages (AllocateMaxAddress, EfiBootServicesData, EFI_SIZE_TO_PAGES (2 * BOUNCE_SIZE) + 1, &Address);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  mBounce = (UINT8 *)(UINTN)Address;
  Scratch = mBounce + BOUNCE_SIZE;
  mAdma   = (ADMA_LINE *)(Scratch + BOUNCE_SIZE);

  Status = SdBringUp (Scratch);
  if (!EFI_ERROR (Status)) {
    SdPartitions (Scratch);
    mMedia.MediaId      = 1;
    mMedia.MediaPresent = TRUE;
    mMedia.ReadOnly     = TRUE;
    mMedia.BlockSize    = 512;
    mMedia.IoAlign      = 1;
    mMedia.LastBlock    = mSectors - 1;

    Handle = NULL;
    Status = gBS->InstallMultipleProtocolInterfaces (
                    &Handle,
                    &gEfiDevicePathProtocolGuid,
                    &mDevicePath,
                    &gEfiBlockIoProtocolGuid,
                    &mBlockIo,
                    NULL
                    );
    SdLog ("published read-only: %r", Status);
  }

  Title = !EFI_ERROR (Status) ? "YSL SD v1 :: OK" :
          (Status == EFI_NO_MEDIA) ? "YSL SD v1 :: NO CARD" : "YSL SD v1 :: FAILED";
  SdPanel (
    Title,
    EFI_ERROR (Status) ? 0x901010 : 0x006020,
    (YSL_SD_REPORT || !EFI_ERROR (Status)) ? 1 : (Status == EFI_NO_MEDIA) ? 3 : 12
    );
#if YSL_SD_REPORT
  SdReportAndRestart (Title);
#endif

  if (EFI_ERROR (Status)) {
    gBS->FreePages (Address, EFI_SIZE_TO_PAGES (2 * BOUNCE_SIZE) + 1);
  }

  return Status;
}
