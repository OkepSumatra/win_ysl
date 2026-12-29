/** @file
  USB host bring-up for Xiaomi Redmi S2 (ysl, MSM8953).

  lk2nd leaves the DWC3 controller behind as a USB device (fastboot). This driver turns it into an xHCI host, so
  that the UEFI USB stack and the inbox Windows driver (USBXHCI, ACPI\PNP0D10) can use it:

    1. wait until an OTG adapter grounds the ID pin, which the PMI8940 charger reports,
    2. switch on the 5 V boost of that charger, never while the PC cable is attached,
    3. power domain, clocks, PHY and controller, in the order the phone's Linux kernel uses,
    4. hand the controller to XhciDxe and show what is attached before the operating system starts.

  Register sources: Linux gcc-msm8953.c, msm8953.dtsi, dwc3-qcom.c, phy-qcom-qusb2.c and spmi-pmic-arb.c, the Xiaomi
  qpnp-smbcharger.c, lk2nd platform/msm8953, and the stock device tree of the phone.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/IoLib.h>
#include <Library/NonDiscoverableDeviceRegistrationLib.h>
#include <Library/PrintLib.h>
#include <Library/TimerLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Protocol/GraphicsOutput.h>
#include <Protocol/UsbIo.h>

#include "font8x8.inc"

#ifndef YSL_USB_WAIT
#define YSL_USB_WAIT  60                                  // seconds to swap the PC cable for the OTG adapter
#endif

//
// Global clock controller
//
#define GCC                     0x01800000UL
#define USB30_MASTER_CBCR       (GCC + 0x3F000)
#define USB30_SLEEP_CBCR        (GCC + 0x3F004)
#define USB30_MOCK_UTMI_CBCR    (GCC + 0x3F008)
#define USB30_MASTER_CMD        (GCC + 0x3F00C)
#define USB30_MASTER_CFG        (GCC + 0x3F010)
#define USB30_MOCK_UTMI_CMD     (GCC + 0x3F020)
#define USB30_MOCK_UTMI_CFG     (GCC + 0x3F024)
#define PC_NOC_USB3_AXI_CBCR    (GCC + 0x3F038)
#define USB_30_BCR              (GCC + 0x3F070)
#define USB30_GDSCR             (GCC + 0x3F078)
#define USB_PHY_CFG_AHB_CBCR    (GCC + 0x3F080)
#define QUSB_REF_CLK            (GCC + 0x41030)
#define QUSB2_PHY_BCR           (GCC + 0x4103C)
#define CBCR_ENABLE             BIT0
#define CBCR_OFF                BIT31
#define GDSC_COLLAPSE           BIT0
#define GDSC_POWERED            BIT31
#define RCG_UPDATE              BIT0
#define MASTER_133_MHZ          0x10B                     // GPLL0 (800 MHz) / 6
#define MOCK_UTMI_19_MHZ        0x000                     // crystal, 19.2 MHz: the SOF reference in host mode

//
// USB 2.0 PHY
//
#define AHB2PHY_TOP_CFG         0x0007E010UL
#define QUSB                    0x00079000UL
#define QUSB_PLL_TEST           (QUSB + 0x04)
#define QUSB_PLL_STATUS         (QUSB + 0x38)
#define QUSB_POWERDOWN          (QUSB + 0xB4)
#define QUSB_PLL_LOCKED         BIT5
#define QUSB_CLK_REF_SEL        BIT7

//
// Controller: xHCI registers at the start, DWC3 globals at 0xC100, Qualcomm wrapper at 0xF8800
//
#define DWC3                    0x07000000UL
#define DWC3_SIZE               0x0000C8D0UL
#define DWC3_GCTL               (DWC3 + 0xC110)
#define DWC3_GSNPSID            (DWC3 + 0xC120)
#define DWC3_GUSB2PHYCFG        (DWC3 + 0xC200)
#define DWC3_GUSB3PIPECTL       (DWC3 + 0xC2C0)
#define QSCRATCH_GENERAL_CFG    (DWC3 + 0xF8808)
#define GCTL_DSBLCLKGTNG        BIT0
#define GCTL_DISSCRAMBLE        BIT3
#define GCTL_SCALEDOWN          (BIT4 | BIT5)
#define GCTL_SOFITPSYNC         BIT10
#define GCTL_CORESOFTRESET      BIT11
#define GCTL_PRTCAP_MASK        (BIT12 | BIT13)
#define GCTL_PRTCAP_HOST        BIT12
#define USB2_SUSPHY             BIT6
#define USB2_ENBLSLPM           BIT8
#define PHY_SOFT_RESET          BIT31
#define USB3_SUSPHY             BIT17
#define PIPE_UTMI_CLK_SEL       BIT0
#define PIPE3_PHYSTATUS_SW      BIT3
#define PIPE_UTMI_CLK_DIS       BIT8

#define XHCI_RUN                BIT0
#define XHCI_RESET              BIT1
#define XHCI_HALTED             BIT0
#define XHCI_NOT_READY          BIT11
#define PORT_CONNECTED          BIT0
#define PORT_ENABLED            BIT1
#define PORT_POWER              BIT9
#define PORT_KEEP               (BIT14 | BIT15 | BIT25 | BIT26 | BIT27)

//
// SPMI arbiter v2, execution environment 0; PMI8940 charger, slave 2
//
#define SPMI_CORE               0x0200F000UL
#define SPMI_WRITE              0x02400000UL
#define SPMI_READ               0x02C00000UL
#define SPMI_CHANNELS           256
#define ARB_COMMAND             0x00
#define ARB_STATUS              0x08
#define ARB_WDATA0              0x10
#define ARB_RDATA0              0x18
#define ARB_EXT_WRITEL          0U
#define ARB_EXT_READL           1U
#define PMI_SLAVE               2
#define PMI_OTG_RT_STS          0x1110
#define PMI_OTG_CFG             0x11F1
#define PMI_OTG_TRIM6           0x11F6
#define PMI_CMD_CHG             0x1242
#define PMI_USB_INPUT_STS       0x130D
#define PMI_USB_RT_STS          0x1310
#define PMI_SEC_ACCESS          0xD0
#define PMI_SEC_UNLOCK          0xA5
#define OTG_FAIL                BIT0
#define OTG_OVERCURRENT         BIT1
#define OTG_ID_GROUND           BIT2
#define OTG_HICCUP              BIT6
#define OTG_SKIP_OFF            BIT2
#define OTG_ENABLE              BIT0
#define USBIN_OVERVOLTAGE       BIT1
#define USBIN_DETECTED          BIT2
#define USBIN_RANGE             (BIT3 | BIT4 | BIT5)

//
// Volume up key, GPIO85, low while pressed
//
#define VOLUME_UP_CFG           0x01055000UL
#define VOLUME_UP_IN            0x01055004UL
#define GPIO_INPUT_PULL_UP      0x3

#define RED                     0x901010
#define AMBER                   0x805000
#define GREEN                   0x006020
#define BLUE                    0x103080

//
// Values from qcom,qusb-phy-init-seq in the phone's device tree
//
STATIC CONST UINT8  mPhySequence[][2] = {                 // offset, value
  { 0x80, 0xF8 }, { 0x84, 0xB3 }, { 0x88, 0x83 }, { 0x8C, 0xC0 }, { 0x9C, 0x14 }, { 0x08, 0x30 },
  { 0x0C, 0x79 }, { 0x10, 0x21 }, { 0x90, 0x00 }, { 0x1C, 0x9F }, { 0x18, 0x00 }
};

#define LOG_LINES  24
#define LOG_COLS   90
STATIC CHAR8                         mLog[LOG_LINES][LOG_COLS + 1];
STATIC UINTN                         mLogLines;
STATIC EFI_GRAPHICS_OUTPUT_PROTOCOL  *mGop;
STATIC UINT32                        *mPixels;
STATIC UINTN                         mWidth, mHeight;
STATIC INT32                         mChannel[3] = { -1, -1, -1 };      // OTG, battery interface, USB charge path
STATIC UINTN                         mOperational;                       // xHCI operational registers, 0 = no host
STATIC UINTN                         mPorts;
STATIC BOOLEAN                       mVbus;
STATIC EFI_EVENT                     mReadyToBoot;
STATIC CONST CHAR8                   *mHint;                             // extra line on the waiting screen

STATIC
VOID
EFIAPI
UsbLog (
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
DrawLine (
  IN UINTN        Top,
  IN UINTN        Scale,
  IN CONST CHAR8  *Text
  )
{
  UINTN  Column, X, Y;
  UINT8  Row;

  for (Column = 0; Text[Column] != '\0' && (Column + 1) * 8 * Scale + 8 <= mWidth; Column++) {
    for (Y = 0; Y < 16 * Scale && Top + Y < mHeight; Y++) {
      Row = gFont8x8[Text[Column] & 0x7F][Y / (2 * Scale)];
      for (X = 0; X < 8 * Scale; X++) {
        if (((Row >> (X / Scale)) & 1) != 0) {
          mPixels[(Top + Y) * mWidth + 8 + Column * 8 * Scale + X] = 0xFFFFFF;
        }
      }
    }
  }
}

/**
  Paint the lower half of the screen: title bar, up to three large lines, then the log.
**/
STATIC
VOID
Panel (
  IN CONST CHAR8  *Title,
  IN UINT32       Colour,
  IN CONST CHAR8  *Large1,
  IN CONST CHAR8  *Large2,
  IN CONST CHAR8  *Large3
  )
{
  EFI_PHYSICAL_ADDRESS  Address;
  UINTN                 Index, Line, First, Top;

  if (mGop == NULL) {
    if (EFI_ERROR (gBS->LocateProtocol (&gEfiGraphicsOutputProtocolGuid, NULL, (VOID **)&mGop))) {
      mGop = NULL;
      return;
    }

    mWidth  = mGop->Mode->Info->HorizontalResolution;
    mHeight = mGop->Mode->Info->VerticalResolution / 2;
    if (EFI_ERROR (gBS->AllocatePages (AllocateAnyPages, EfiBootServicesData, EFI_SIZE_TO_PAGES (mWidth * mHeight * 4), &Address))) {
      mGop = NULL;
      return;
    }

    mPixels = (UINT32 *)(UINTN)Address;
  }

  for (Index = 0; Index < mWidth * mHeight; Index++) {
    mPixels[Index] = (Index < mWidth * 48) ? Colour : 0x101014;
  }

  DrawLine (8, 2, Title);
  DrawLine (64, 3, Large1);
  DrawLine (120, 3, Large2);
  DrawLine (176, 3, Large3);
  First = 244;
  if (mHint != NULL) {
    DrawLine (240, 2, mHint);
    First = 288;
  }

  for (Line = 0; Line < mLogLines; Line++) {
    Top = First + Line * 19;
    if (Top + 16 > mHeight) {
      break;
    }

    DrawLine (Top, 1, mLog[Line]);
  }

  mGop->Blt (
          mGop,
          (EFI_GRAPHICS_OUTPUT_BLT_PIXEL *)mPixels,
          EfiBltBufferToVideo,
          0,
          0,
          0,
          mGop->Mode->Info->VerticalResolution - mHeight,
          mWidth,
          mHeight,
          0
          );
}

STATIC
BOOLEAN
WaitFor (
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
    MicroSecondDelay (10);
  }

  return TRUE;
}

// ------------------------------------------------------------------ PMI8940 charger

STATIC
INT32
PmicFindChannel (
  IN UINT32  Peripheral
  )
{
  UINT32  Map;
  INT32   Channel;

  for (Channel = 0; Channel < SPMI_CHANNELS; Channel++) {
    Map = MmioRead32 (SPMI_CORE + 0x800 + 4 * (UINTN)Channel);
    if (Map != 0 && ((Map >> 8) & 0xFFF) == Peripheral) {
      return Channel;
    }
  }

  return -1;
}

STATIC
BOOLEAN
PmicTransfer (
  IN     UINT16   Address,
  IN     BOOLEAN  Write,
  IN OUT UINT8    *Value
  )
{
  INT32   Channel;
  UINTN   Base;
  UINT32  Status, Us;

  Channel = mChannel[(Address >> 8) - 0x11];
  if (Channel < 0) {
    return FALSE;
  }

  Base = (Write ? SPMI_WRITE : SPMI_READ) + 0x8000 * (UINTN)Channel;
  if (Write) {
    MmioWrite32 (Base + ARB_WDATA0, *Value);
  }

  MmioWrite32 (Base + ARB_COMMAND, ((Write ? ARB_EXT_WRITEL : ARB_EXT_READL) << 27) | ((UINT32)(Address & 0xFF) << 4));
  for (Us = 0; Us < 5000; Us += 5) {
    MicroSecondDelay (5);
    Status = MmioRead32 (Base + ARB_STATUS);
    if ((Status & BIT0) != 0) {
      if ((Status & (BIT1 | BIT2 | BIT3)) != 0) {
        return FALSE;
      }

      if (!Write) {
        *Value = (UINT8)MmioRead32 (Base + ARB_RDATA0);
      }

      return TRUE;
    }
  }

  return FALSE;
}

STATIC
UINT8
PmicRead (
  IN UINT16  Address
  )
{
  UINT8  Value;

  Value = 0;
  return PmicTransfer (Address, FALSE, &Value) ? Value : 0;
}

STATIC
BOOLEAN
PmicUpdate (
  IN UINT16   Address,
  IN UINT8    Mask,
  IN UINT8    Bits,
  IN BOOLEAN  Secure
  )
{
  UINT8  Value, Unlock;

  if (!PmicTransfer (Address, FALSE, &Value)) {
    return FALSE;
  }

  Value = (UINT8)((Value & ~Mask) | Bits);
  if (Secure) {
    Unlock = PMI_SEC_UNLOCK;                              // opens the block for the next write only
    if (!PmicTransfer ((UINT16)((Address & 0xFF00) | PMI_SEC_ACCESS), TRUE, &Unlock)) {
      return FALSE;
    }
  }

  return PmicTransfer (Address, TRUE, &Value);
}

STATIC
BOOLEAN
AdapterPresent (
  VOID
  )
{
  return (PmicRead (PMI_OTG_RT_STS) & OTG_ID_GROUND) != 0;
}

STATIC
BOOLEAN
CablePresent (
  VOID
  )
{
  UINT8  Status;

  Status = PmicRead (PMI_USB_RT_STS);
  return (Status & USBIN_DETECTED) != 0 && (Status & USBIN_OVERVOLTAGE) == 0 && (PmicRead (PMI_USB_INPUT_STS) & USBIN_RANGE) != 0;
}

/**
  Show the instructions until the adapter is in. Returns FALSE after YSL_USB_WAIT seconds.
  While something feeds 5 V into the port, the ID pin alone is not trusted. Holding volume up overrules one of the two
  signals, never both: a PC cable without an adapter does not get past this.
**/
STATIC
BOOLEAN
WaitForAdapter (
  VOID
  )
{
  UINTN    Tick, Stable, Held;
  CHAR8    Text[40];
  BOOLEAN  Cable, Id;

  MmioWrite32 (VOLUME_UP_CFG, GPIO_INPUT_PULL_UP);
  mHint = "Tetap menunggu? Tahan Volume Atas";
  Id    = FALSE;
  for (Tick = 0, Stable = 0, Held = 0; Tick < YSL_USB_WAIT * 5; Tick++) {
    Cable  = CablePresent ();
    Id     = AdapterPresent ();
    Stable = (Id && !Cable) ? Stable + 1 : 0;
    Held   = ((Id || !Cable) && (MmioRead32 (VOLUME_UP_IN) & BIT0) == 0) ? Held + 1 : 0;
    if (Stable >= 3 || Held >= 5) {
      UsbLog ("adaptor OTG: %a, %d detik", (Stable >= 3) ? "terbaca di pin ID" : "dipaksa lewat Volume Atas", (UINT32)(Tick / 5));
      return TRUE;
    }

    if (Tick % 5 == 0) {
      AsciiSPrint (Text, sizeof (Text), "Menunggu %d detik", (UINT32)(YSL_USB_WAIT - Tick / 5));
      Panel (
        "UEFI v10: USB untuk Windows",
        BLUE,
        Cable ? "1. Cabut kabel USB dari PC" : "1. Kabel PC sudah dicabut",
        "2. Pasang OTG + mouse",
        Text
        );
    }

    MicroSecondDelay (200000);
  }

  UsbLog ("adaptor OTG: %a", !Id ? "tidak dipasang" : "terpasang, tetapi port sudah diberi 5V dari luar");
  return FALSE;
}

STATIC
BOOLEAN
VbusOn (
  VOID
  )
{
  UINT8    Command, Status;
  BOOLEAN  Ok;

  Ok = PmicUpdate (PMI_OTG_CFG, OTG_HICCUP, OTG_HICCUP, TRUE);
  Ok = PmicUpdate (PMI_OTG_TRIM6, OTG_SKIP_OFF, OTG_SKIP_OFF, TRUE) && Ok;
  MicroSecondDelay (20000);
  Ok = PmicUpdate (PMI_CMD_CHG, OTG_ENABLE, OTG_ENABLE, FALSE) && Ok;
  MicroSecondDelay (200000);
  Command = PmicRead (PMI_CMD_CHG);
  Status  = PmicRead (PMI_OTG_RT_STS);
  UsbLog (
    "5V: tulis %a, CMD_CHG %02x, OTG status %02x, OTG_CFG %02x, TRIM6 %02x",
    Ok ? "ok" : "GAGAL",
    Command,
    Status,
    PmicRead (PMI_OTG_CFG),
    PmicRead (PMI_OTG_TRIM6)
    );
  return Ok && (Command & OTG_ENABLE) != 0 && (Status & (OTG_FAIL | OTG_OVERCURRENT)) == 0;
}

// ------------------------------------------------------------------ clocks, PHY, controller

STATIC
BOOLEAN
ClockOn (
  IN UINTN  Branch
  )
{
  MmioOr32 (Branch, CBCR_ENABLE);
  return WaitFor (Branch, CBCR_OFF, 0, 2000);
}

STATIC
BOOLEAN
ClockSource (
  IN UINTN   Command,
  IN UINT32  Configuration
  )
{
  MmioWrite32 (Command + 4, Configuration);
  MmioOr32 (Command, RCG_UPDATE);
  return WaitFor (Command, RCG_UPDATE, 0, 2000);
}

STATIC
BOOLEAN
PowerAndClocks (
  VOID
  )
{
  BOOLEAN  Power, Source, Axi, Master, Sleep, Utmi, Phy;

  MmioAnd32 (USB30_GDSCR, ~(UINT32)GDSC_COLLAPSE);
  Power  = WaitFor (USB30_GDSCR, GDSC_POWERED, GDSC_POWERED, 5000);
  Source = ClockSource (USB30_MASTER_CMD, MASTER_133_MHZ);
  Source = ClockSource (USB30_MOCK_UTMI_CMD, MOCK_UTMI_19_MHZ) && Source;
  Axi    = ClockOn (PC_NOC_USB3_AXI_CBCR);
  Master = ClockOn (USB30_MASTER_CBCR);
  Sleep  = ClockOn (USB30_SLEEP_CBCR);
  Utmi   = ClockOn (USB30_MOCK_UTMI_CBCR);
  Phy    = ClockOn (USB_PHY_CFG_AHB_CBCR);
  UsbLog (
    "daya %d, sumber %d, clock axi %d master %d sleep %d utmi %d phy %d, GDSC %08x",
    Power,
    Source,
    Axi,
    Master,
    Sleep,
    Utmi,
    Phy,
    MmioRead32 (USB30_GDSCR)
    );
  return Power && Axi && Master && Phy;                   // a register access without these hangs the bus
}

/**
  Reset and tune the PHY, then start its PLL. The PLL takes its 19.2 MHz either from a differential pair or from a
  single-ended line. lk2nd's fastboot was running a moment ago, so the one it selected goes first.
**/
STATIC
BOOLEAN
PhyOn (
  VOID
  )
{
  UINTN    Index, Try;
  BOOLEAN  Single, Locked;

  MmioWrite32 (AHB2PHY_TOP_CFG, 0x11);
  Single = (MmioRead32 (QUSB_PLL_TEST) & QUSB_CLK_REF_SEL) != 0;
  Locked = FALSE;
  for (Try = 0; Try < 2 && !Locked; Try++) {
    MmioAnd32 (QUSB_REF_CLK, ~(UINT32)BIT0);              // the PLL only locks when its clock starts afterwards
    MmioOr32 (QUSB2_PHY_BCR, BIT0);
    MicroSecondDelay (150);
    MmioAnd32 (QUSB2_PHY_BCR, ~(UINT32)BIT0);
    MicroSecondDelay (150);

    MmioWrite32 (QUSB_POWERDOWN, 0x23);
    for (Index = 0; Index < ARRAY_SIZE (mPhySequence); Index++) {
      MmioWrite32 (QUSB + mPhySequence[Index][0], mPhySequence[Index][1]);
    }

    MmioWrite32 (QUSB_POWERDOWN, 0x22);
    MicroSecondDelay (160);
    if (Single) {
      MmioOr32 (QUSB_PLL_TEST, QUSB_CLK_REF_SEL);
    } else {
      MmioOr32 (QUSB_REF_CLK, BIT0);
    }

    MicroSecondDelay (110);
    Locked = WaitFor (QUSB_PLL_STATUS, QUSB_PLL_LOCKED, QUSB_PLL_LOCKED, 2000);
    UsbLog (
      "PHY: PLL %a, status %02x, clock %a",
      Locked ? "terkunci" : "TIDAK terkunci",
      MmioRead32 (QUSB_PLL_STATUS),
      Single ? "tunggal" : "diferensial"
      );
    Single = !Single;
  }

  return Locked;
}

/**
  Reset the controller block with its branches off, as dwc3-msm does it. This also clears the device mode of lk2nd.
**/
STATIC
BOOLEAN
CoreReset (
  VOID
  )
{
  MmioAnd32 (USB30_MOCK_UTMI_CBCR, ~(UINT32)CBCR_ENABLE);
  MmioAnd32 (USB30_SLEEP_CBCR, ~(UINT32)CBCR_ENABLE);
  MmioAnd32 (USB30_MASTER_CBCR, ~(UINT32)CBCR_ENABLE);
  MmioAnd32 (PC_NOC_USB3_AXI_CBCR, ~(UINT32)CBCR_ENABLE);
  MmioOr32 (USB_30_BCR, BIT0);
  MicroSecondDelay (1200);
  MmioAnd32 (USB_30_BCR, ~(UINT32)BIT0);
  MicroSecondDelay (10);
  if (!ClockOn (PC_NOC_USB3_AXI_CBCR) || !ClockOn (USB30_MASTER_CBCR) || !ClockOn (USB30_SLEEP_CBCR) || !ClockOn (USB30_MOCK_UTMI_CBCR)) {
    UsbLog ("clock tidak hidup lagi sesudah reset");
    return FALSE;
  }

  MicroSecondDelay (10000);
  return TRUE;
}

STATIC
BOOLEAN
HostOn (
  VOID
  )
{
  UINT32  Id, Control, Capability;
  UINTN   Port, Register;

  //
  // There is no SuperSpeed PHY clock here: let the UTMI clock drive that side of the core.
  //
  MmioOr32 (QSCRATCH_GENERAL_CFG, PIPE_UTMI_CLK_DIS);
  MicroSecondDelay (100);
  MmioOr32 (QSCRATCH_GENERAL_CFG, PIPE_UTMI_CLK_SEL | PIPE3_PHYSTATUS_SW);
  MicroSecondDelay (100);
  MmioAnd32 (QSCRATCH_GENERAL_CFG, ~(UINT32)PIPE_UTMI_CLK_DIS);
  MicroSecondDelay (100);

  Id = MmioRead32 (DWC3_GSNPSID);
  if ((Id >> 16) != 0x5533) {
    UsbLog ("pengendali tidak dikenal: %08x", Id);
    return FALSE;
  }

  MmioAnd32 (DWC3_GUSB2PHYCFG, ~(UINT32)(PHY_SOFT_RESET | USB2_SUSPHY | USB2_ENBLSLPM));
  MmioAnd32 (DWC3_GUSB3PIPECTL, ~(UINT32)(PHY_SOFT_RESET | USB3_SUSPHY));
  Control  = MmioRead32 (DWC3_GCTL);
  Control &= ~(UINT32)(GCTL_PRTCAP_MASK | GCTL_CORESOFTRESET | GCTL_SCALEDOWN | GCTL_DISSCRAMBLE);
  Control |= GCTL_PRTCAP_HOST | GCTL_DSBLCLKGTNG;
  if ((Id & 0xFFFF) >= 0x210A && (Id & 0xFFFF) <= 0x250A) {
    Control |= GCTL_SOFITPSYNC;                           // STAR 9000588375, same condition as Linux
  }

  MmioWrite32 (DWC3_GCTL, Control);
  MicroSecondDelay (20000);

  Capability = MmioRead32 (DWC3);
  mPorts     = MmioRead32 (DWC3 + 4) >> 24;
  UsbLog (
    "DWC3 %08x GCTL %08x GUSB2 %08x, xHCI %x, %d port",
    Id,
    MmioRead32 (DWC3_GCTL),
    MmioRead32 (DWC3_GUSB2PHYCFG),
    Capability >> 16,
    (UINT32)mPorts
    );
  if ((Capability & 0xFF) < 0x20 || (Capability & 0xFF) > 0xA0 || mPorts == 0 || mPorts > 15) {
    return FALSE;
  }

  Register = DWC3 + (Capability & 0xFF);
  MmioAnd32 (Register, ~(UINT32)XHCI_RUN);
  if (!WaitFor (Register + 4, XHCI_HALTED, XHCI_HALTED, 100000)) {
    UsbLog ("xHCI tidak mau berhenti, USBSTS %08x", MmioRead32 (Register + 4));
    return FALSE;
  }

  MmioOr32 (Register, XHCI_RESET);
  MicroSecondDelay (1000);
  if (!WaitFor (Register, XHCI_RESET, 0, 1000000) || !WaitFor (Register + 4, XHCI_NOT_READY, 0, 1000000)) {
    UsbLog ("reset xHCI macet, USBCMD %08x USBSTS %08x", MmioRead32 (Register), MmioRead32 (Register + 4));
    return FALSE;
  }

  MmioOr32 (DWC3_GUSB3PIPECTL, USB3_SUSPHY);              // the unused SuperSpeed side may sleep from here on
  for (Port = 0; Port < mPorts; Port++) {
    MmioWrite32 (Register + 0x400 + 0x10 * Port, (MmioRead32 (Register + 0x400 + 0x10 * Port) & PORT_KEEP) | PORT_POWER);
  }

  mOperational = Register;
  return TRUE;
}

STATIC
UINTN
ConnectedPort (
  VOID
  )
{
  UINTN  Port;

  for (Port = 0; mOperational != 0 && Port < mPorts; Port++) {
    if ((MmioRead32 (mOperational + 0x400 + 0x10 * Port) & PORT_CONNECTED) != 0) {
      return Port + 1;
    }
  }

  return 0;
}

// ------------------------------------------------------------------ report before the operating system starts

STATIC
VOID
EFIAPI
YslUsbReadyToBoot (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  EFI_USB_INTERFACE_DESCRIPTOR  Interface;
  EFI_USB_IO_PROTOCOL           *UsbIo;
  EFI_HANDLE                    *Handles;
  UINTN                         Count, Index, Keyboards, Mice, Others, Port;
  UINT32                        Status;
  CHAR8                         Text[40];

  Keyboards = 0;
  Mice      = 0;
  Others    = 0;
  Count     = 0;
  Handles   = NULL;
  if (!EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiUsbIoProtocolGuid, NULL, &Count, &Handles))) {
    for (Index = 0; Index < Count; Index++) {
      if (EFI_ERROR (gBS->HandleProtocol (Handles[Index], &gEfiUsbIoProtocolGuid, (VOID **)&UsbIo)) ||
          EFI_ERROR (UsbIo->UsbGetInterfaceDescriptor (UsbIo, &Interface)))
      {
        continue;
      }

      if (Interface.InterfaceClass == 3 && Interface.InterfaceProtocol == 1) {
        Keyboards++;
      } else if (Interface.InterfaceClass == 3 && Interface.InterfaceProtocol == 2) {
        Mice++;
      } else {
        Others++;
      }
    }

    gBS->FreePool (Handles);
  }

  Port   = ConnectedPort ();
  Status = (mOperational != 0) ? MmioRead32 (mOperational + 0x400 + 0x10 * ((Port != 0) ? Port - 1 : 0)) : 0;
  UsbLog (
    "sebelum boot: port %d PORTSC %08x, USBSTS %08x, OTG status %02x",
    (UINT32)Port,
    Status,
    (mOperational != 0) ? MmioRead32 (mOperational + 4) : 0,
    PmicRead (PMI_OTG_RT_STS)
    );
  AsciiSPrint (Text, sizeof (Text), "Keyboard %d, mouse %d, lain %d", (UINT32)Keyboards, (UINT32)Mice, (UINT32)Others);
  if (Keyboards + Mice + Others != 0) {
    Panel ("USB SIAP", GREEN, "USB terbaca di UEFI:", Text, "Lanjut ke Windows");
  } else if (Port != 0) {
    Panel ("USB: ALAT ADA, BELUM TERBACA", AMBER, "Alat terpasang di port,", "tetapi belum terbaca.", "Foto layar ini");
  } else {
    Panel ((mOperational != 0) ? "USB: TIDAK ADA ALAT" : "USB GAGAL", (mOperational != 0) ? AMBER : RED, "Tidak ada alat USB.", mVbus ? "5V menyala" : "5V mati", "Foto layar ini");
  }

  MicroSecondDelay ((Keyboards + Mice != 0) ? 3000000 : 6000000);
}

EFI_STATUS
EFIAPI
YslUsbEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;
  UINTN       Tick;
  BOOLEAN     Adapter, Pmic, Host;

  for (Tick = 0; Tick < ARRAY_SIZE (mChannel); Tick++) {
    mChannel[Tick] = PmicFindChannel ((PMI_SLAVE << 8) | (0x11 + (UINT32)Tick));
  }

  Pmic = mChannel[0] >= 0 && mChannel[1] >= 0 && mChannel[2] >= 0;
  UsbLog (
    "SPMI versi %08x, kanal %d %d %d, OTG status %02x, USB status %02x masukan %02x",
    MmioRead32 (SPMI_CORE),
    mChannel[0],
    mChannel[1],
    mChannel[2],
    PmicRead (PMI_OTG_RT_STS),
    PmicRead (PMI_USB_RT_STS),
    PmicRead (PMI_USB_INPUT_STS)
    );

  Adapter = FALSE;
  if (Pmic) {
    PmicUpdate (PMI_CMD_CHG, OTG_ENABLE, 0, FALSE);       // start without own 5 V: it would look like a PC cable
    Adapter = WaitForAdapter ();
    mHint   = NULL;
  } else {
    UsbLog ("chip daya tidak terbaca");
  }

  Panel ("UEFI v10: USB untuk Windows", BLUE, "Menyalakan USB...", "", "");
  if (Adapter) {
    mVbus = VbusOn ();
  }

  Host = PowerAndClocks () && CoreReset ();
  if (Host) {
    PhyOn ();                                             // without its clock the reset inside HostOn times out
    Host = HostOn ();
  }

  for (Tick = 0; Host && Adapter && Tick < 30 && ConnectedPort () == 0; Tick++) {
    MicroSecondDelay (100000);
  }

  UsbLog ("host %a, alat di port %d", Host ? "hidup" : "GAGAL", (UINT32)ConnectedPort ());
  if (!Host) {
    //
    // An access without bus clocks hangs the phone. The DSDT looks at these two clocks and hides the controller from
    // Windows when they are off.
    //
    MmioAnd32 (USB30_MASTER_CBCR, ~(UINT32)CBCR_ENABLE);
    MmioAnd32 (PC_NOC_USB3_AXI_CBCR, ~(UINT32)CBCR_ENABLE);
  }

  if (Host) {
    Status = RegisterNonDiscoverableMmioDevice (
               NonDiscoverableDeviceTypeXhci,
               NonDiscoverableDeviceDmaTypeNonCoherent,
               NULL,
               NULL,
               1,
               DWC3,
               DWC3_SIZE
               );
    if (EFI_ERROR (Status)) {
      UsbLog ("mendaftarkan xHCI: %r", Status);
    }
  }

  Panel (
    Host ? "USB HOST HIDUP" : "USB GAGAL",
    Host ? GREEN : RED,
    Host ? "Pengendali USB hidup" : "Pengendali USB gagal",
    !Adapter ? "OTG tidak dipasang" : mVbus ? "5V menyala" : "5V gagal",
    (ConnectedPort () != 0) ? "Alat terdeteksi" : "Belum ada alat"
    );
  MicroSecondDelay (Host ? 2000000 : 10000000);
  return EfiCreateEventReadyToBootEx (TPL_CALLBACK, YslUsbReadyToBoot, NULL, &mReadyToBoot);
}
