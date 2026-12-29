/** @file
  Touch screen of the Xiaomi Redmi S2 (ysl, MSM8953) before the operating system starts.

    1. switch on the I2C controller and start the FocalTech chip (ysl_sentuh.c, shared with the Windows driver),
    2. let the user try the glass: coloured dots follow the fingers,
    3. publish the first finger as EFI_ABSOLUTE_POINTER_PROTOCOL for the boot menu.

  Clocks, pins and the interrupt latch are left as they are: the Windows driver (ACPI device TCH0) relies on them.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/IoLib.h>
#include <Library/PrintLib.h>
#include <Library/TimerLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/AbsolutePointer.h>
#include <Protocol/GraphicsOutput.h>

#include "font8x8.inc"
#include "ysl_sentuh.h"

#define VOLUME_UP_CFG       0x01055000UL                  // GPIO85, low while pressed
#define VOLUME_UP_IN        0x01055004UL
#define GPIO_INPUT_PULL_UP  0x3

#define BACKGROUND          0x101014
#define RED                 0x901010
#define GREEN               0x006020
#define BLUE                0x103080

#define TICK_US             8000
#define TICKS(Seconds)      ((UINTN)(Seconds) * 1000000 / TICK_US)
#define WAIT_FIRST          10                            // seconds without any finger
#define WAIT_NEXT           4                             // seconds after the last finger
#define WAIT_TOTAL          25
#define SHOW_FAILURE        15
#define SAFETY_TICKS        12                            // without an interrupt, look about every 100 ms
#define POINTER_100NS       200000                        // 20 ms

STATIC EFI_GRAPHICS_OUTPUT_PROTOCOL  *mGop;
STATIC UINTN                         mWidth, mHeight;
STATIC UINT32                        mStrip[1080 * 48];   // one line of text
STATIC EFI_EVENT                     mPointerTimer;
STATIC EFI_ABSOLUTE_POINTER_STATE    mState;
STATIC EFI_ABSOLUTE_POINTER_MODE     mMode = { 0, 0, 0, YSL_TOUCH_WIDTH, YSL_TOUCH_HEIGHT, 0, 0 };
STATIC BOOLEAN                       mChanged;

STATIC CONST UINT32  mColour[YSL_MAX_CONTACTS] = {
  0xFF4040, 0x40FF40, 0x5080FF, 0xFFC000, 0xFF40FF, 0x00E0E0, 0xFF8040, 0x90FF90, 0xC090FF, 0xFFFFFF
};

// ------------------------------------------------------------------ registers for ysl_sentuh.c

STATIC
YSL_U32
HwRead (
  void     *Ctx,
  YSL_U32  Address
  )
{
  return MmioRead32 (Address);
}

STATIC
void
HwWrite (
  void     *Ctx,
  YSL_U32  Address,
  YSL_U32  Value
  )
{
  MmioWrite32 (Address, Value);
}

STATIC
void
HwDelay (
  void     *Ctx,
  YSL_U32  Microseconds
  )
{
  MicroSecondDelay (Microseconds);
}

STATIC CONST YSL_HW  mHw = { NULL, HwRead, HwWrite, HwDelay };

// ------------------------------------------------------------------ screen

STATIC
VOID
Fill (
  IN INTN    X,
  IN INTN    Y,
  IN INTN    Width,
  IN INTN    Height,
  IN UINT32  Colour
  )
{
  if (X < 0) {
    Width += X;
    X      = 0;
  }

  if (Y < 0) {
    Height += Y;
    Y       = 0;
  }

  if (X + Width > (INTN)mWidth) {
    Width = (INTN)mWidth - X;
  }

  if (Y + Height > (INTN)mHeight) {
    Height = (INTN)mHeight - Y;
  }

  if (Width > 0 && Height > 0) {
    mGop->Blt (mGop, (EFI_GRAPHICS_OUTPUT_BLT_PIXEL *)&Colour, EfiBltVideoFill, 0, 0, (UINTN)X, (UINTN)Y, (UINTN)Width, (UINTN)Height, 0);
  }
}

STATIC
VOID
EFIAPI
Line (
  IN UINTN        Top,
  IN UINTN        Scale,
  IN UINT32       Colour,
  IN CONST CHAR8  *Format,
  ...
  )
{
  VA_LIST  Args;
  CHAR8    Text[91];
  UINTN    Column, X, Y, Index;

  VA_START (Args, Format);
  AsciiVSPrint (Text, sizeof (Text), Format, Args);
  VA_END (Args);
  for (Index = 0; Index < mWidth * 16 * Scale; Index++) {
    mStrip[Index] = Colour;
  }

  for (Column = 0; Text[Column] != '\0' && (Column + 1) * 8 * Scale + 8 <= mWidth; Column++) {
    for (Y = 0; Y < 16 * Scale; Y++) {
      for (X = 0; X < 8 * Scale; X++) {
        if (((gFont8x8[Text[Column] & 0x7F][Y / (2 * Scale)] >> (X / Scale)) & 1) != 0) {
          mStrip[Y * mWidth + 8 + Column * 8 * Scale + X] = 0xFFFFFF;
        }
      }
    }
  }

  mGop->Blt (mGop, (EFI_GRAPHICS_OUTPUT_BLT_PIXEL *)mStrip, EfiBltBufferToVideo, 0, 0, 0, Top, mWidth, 16 * Scale, 0);
}

STATIC
BOOLEAN
OpenScreen (
  VOID
  )
{
  if (EFI_ERROR (gBS->LocateProtocol (&gEfiGraphicsOutputProtocolGuid, NULL, (VOID **)&mGop))) {
    return FALSE;
  }

  mWidth  = mGop->Mode->Info->HorizontalResolution;
  mHeight = mGop->Mode->Info->VerticalResolution;
  return mWidth <= 1080 && mHeight >= 400;
}

STATIC
VOID
ShowFailure (
  IN int  Status
  )
{
  UINTN  Tick;

  Fill (0, 0, mWidth, mHeight, BACKGROUND);
  Fill (0, 0, mWidth, 48, RED);
  Line (8, 2, RED, "LAYAR SENTUH TIDAK MENJAWAB");
  Line (64, 3, BACKGROUND, "Foto layar ini");
  Line (128, 2, BACKGROUND, "Galat %d", Status);
  Line (168, 1, BACKGROUND, "SDA %x SCL %x reset %x interupsi %x (bit 0 = tegangan pin)", MmioRead32 (YSL_GPIO_IO (YSL_SDA)), MmioRead32 (YSL_GPIO_IO (YSL_SCL)), MmioRead32 (YSL_GPIO_IO (YSL_TOUCH_RESET)), MmioRead32 (YSL_GPIO_IO (YSL_TOUCH_INT)));
  Line (188, 1, BACKGROUND, "pin %x %x %x %x", MmioRead32 (YSL_GPIO (YSL_SDA)), MmioRead32 (YSL_GPIO (YSL_SCL)), MmioRead32 (YSL_GPIO (YSL_TOUCH_RESET)), MmioRead32 (YSL_GPIO (YSL_TOUCH_INT)));
  Line (208, 1, BACKGROUND, "clock: suara %x sumber %x %x cabang %x", MmioRead32 (YSL_CLOCK_VOTE), MmioRead32 (YSL_I2C_CLOCK_CMD), MmioRead32 (YSL_I2C_CLOCK_CFG), MmioRead32 (YSL_I2C_CLOCK_CBCR));
  Line (248, 1, BACKGROUND, "Windows tetap jalan, hanya tanpa layar sentuh.");
  Line (268, 1, BACKGROUND, "Lanjut sendiri dalam %d detik. Volume Atas = lewati.", SHOW_FAILURE);
  for (Tick = 0; Tick < TICKS (SHOW_FAILURE) && (MmioRead32 (VOLUME_UP_IN) & BIT0) != 0; Tick++) {
    MicroSecondDelay (TICK_US);
  }
}

/**
  Coloured dots follow the fingers until nobody touches the glass any more.
**/
STATIC
VOID
TryGlass (
  IN UINT32  Chip,
  IN UINT32  Firmware
  )
{
  YSL_CONTACT  Contact[YSL_MAX_CONTACTS];
  UINTN        Tick, Quiet, Idle, Limit, Remaining, Shown;
  UINT32       Frames, Errors, Events, Most;
  int          Count, Fingers, Index, LastError;

  Fill (0, 0, mWidth, mHeight, BACKGROUND);
  Fill (0, 0, mWidth, 48, BLUE);
  Line (8, 2, BLUE, "UEFI v10: UJI LAYAR SENTUH");
  Line (64, 3, BACKGROUND, "Geser jari di layar");
  Line (120, 1, BACKGROUND, "Chip %04x, firmware %02x. Titik warna harus tepat di bawah jari. Volume Atas = lewati.", Chip, Firmware);
  Fingers = LastError = 0;
  Frames  = Errors = Events = Most = 0;
  Quiet   = 0;
  Idle    = 0;
  Shown   = MAX_UINTN;
  YslTouchEvent (&mHw);                                   // forget what happened before
  for (Tick = 0; Tick < TICKS (WAIT_TOTAL); Tick++) {
    if ((MmioRead32 (VOLUME_UP_IN) & BIT0) == 0) {
      break;
    }

    MicroSecondDelay (TICK_US);
    Idle++;
    if (YslTouchEvent (&mHw)) {
      Events++;
    } else if (Fingers == 0 && Idle < SAFETY_TICKS) {
      goto Clock;
    }

    Idle  = 0;
    Count = YslTouchContacts (&mHw, Contact);
    if (Count < 0) {
      Errors++;
      LastError = Count;
      goto Clock;
    }

    Fingers = Count;
    if (Count > 0) {
      Frames++;
      Quiet = 0;
      Most  = MAX (Most, (UINT32)Count);
      for (Index = 0; Index < Count; Index++) {
        //
        // The chip reports 720 x 1440; the picture is the same on this phone, but do not rely on it.
        //
        Fill (
          (INTN)(Contact[Index].X * mWidth / YSL_TOUCH_WIDTH) - 5,
          (INTN)(Contact[Index].Y * mHeight / YSL_TOUCH_HEIGHT) - 5,
          11,
          11,
          mColour[Contact[Index].Id]
          );
      }

      Line (
        144,
        1,
        BACKGROUND,
        "%d jari, jari %d di %4d,%4d; bingkai %d, interupsi %d, galat %d (%d)",
        Count,
        Contact[0].Id,
        Contact[0].X,
        Contact[0].Y,
        Frames,
        Events,
        Errors,
        LastError
        );
    }

Clock:
    Quiet++;
    Limit = TICKS ((Frames == 0) ? WAIT_FIRST : WAIT_NEXT);
    if (Quiet >= Limit) {
      break;
    }

    Remaining = (Limit - Quiet) * TICK_US / 1000000 + 1;
    if (Remaining != Shown) {
      Shown = Remaining;
      Line (168, 1, BACKGROUND, "Lanjut sendiri %d detik sesudah jari diangkat", (UINT32)Remaining);
    }
  }

  Fill (0, 0, mWidth, 48, (Frames != 0) ? GREEN : BLUE);
  Line (8, 2, (Frames != 0) ? GREEN : BLUE, (Frames != 0) ? "LAYAR SENTUH JALAN" : "TIDAK ADA SENTUHAN");
  Line (64, 3, BACKGROUND, "Paling banyak %d jari", Most);
  Line (144, 1, BACKGROUND, "bingkai %d, interupsi %d, galat %d (%d)", Frames, Events, Errors, LastError);
  MicroSecondDelay (1500000);
  Fill (0, 0, mWidth, mHeight, BACKGROUND);
}

// ------------------------------------------------------------------ pointer for the boot menu

STATIC
EFI_STATUS
EFIAPI
PointerReset (
  IN EFI_ABSOLUTE_POINTER_PROTOCOL  *This,
  IN BOOLEAN                        ExtendedVerification
  )
{
  mState.CurrentX      = 0;
  mState.CurrentY      = 0;
  mState.ActiveButtons = 0;
  mChanged             = FALSE;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
PointerGetState (
  IN  EFI_ABSOLUTE_POINTER_PROTOCOL  *This,
  OUT EFI_ABSOLUTE_POINTER_STATE     *State
  )
{
  if (State == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  *State = mState;
  if (!mChanged) {
    return EFI_NOT_READY;
  }

  mChanged = FALSE;
  return EFI_SUCCESS;
}

STATIC EFI_ABSOLUTE_POINTER_PROTOCOL  mPointer = { PointerReset, PointerGetState, NULL, &mMode };

STATIC
VOID
EFIAPI
PointerWait (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  if (mChanged) {
    gBS->SignalEvent (Event);
  }
}

STATIC
VOID
EFIAPI
PointerPoll (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  YSL_CONTACT  Contact[YSL_MAX_CONTACTS];
  int          Count;

  if (!YslTouchEvent (&mHw) && mState.ActiveButtons == 0) {
    return;
  }

  Count = YslTouchContacts (&mHw, Contact);
  if (Count < 0) {
    return;
  }

  if (Count == 0) {
    mChanged            |= (mState.ActiveButtons != 0);
    mState.ActiveButtons = 0;                             // the last place stays, so that a tap ends where it was
    return;
  }

  if (mState.ActiveButtons == 0 || mState.CurrentX != Contact[0].X || mState.CurrentY != Contact[0].Y) {
    mState.CurrentX      = Contact[0].X;
    mState.CurrentY      = Contact[0].Y;
    mState.ActiveButtons = EFI_ABSP_TouchActive;
    mChanged             = TRUE;
  }
}

EFI_STATUS
EFIAPI
YslTouchEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;
  UINT8       High, Low, Firmware;
  BOOLEAN     Screen;
  int         Result;

  High   = Low = Firmware = 0;
  Screen = OpenScreen ();
  MmioWrite32 (VOLUME_UP_CFG, GPIO_INPUT_PULL_UP);
  Result = YslTouchPrepare (&mHw);
  if (Result == YSL_OK) {
    YslTouchReset (&mHw);
    Result = YslTouchRegister (&mHw, 0xA3, &High);
  }

  if (Result != YSL_OK) {
    if (Screen) {
      ShowFailure (Result);
      Fill (0, 0, mWidth, mHeight, BACKGROUND);
    }

    if (Result == YSL_E_CLOCK) {
      MmioAnd32 (YSL_I2C_CLOCK_CBCR, ~(UINT32)BIT0);      // off = the DSDT hides the device from Windows
    }

    return EFI_SUCCESS;                                   // a silent chip may still wake up: Windows gets its device
  }

  YslTouchRegister (&mHw, 0x9F, &Low);
  YslTouchRegister (&mHw, 0xA6, &Firmware);
  if (Screen) {
    TryGlass ((UINT32)High << 8 | Low, Firmware);
  }

  Status = gBS->CreateEvent (EVT_NOTIFY_WAIT, TPL_NOTIFY, PointerWait, NULL, &mPointer.WaitForInput);
  if (!EFI_ERROR (Status)) {
    Status = gBS->CreateEvent (EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_CALLBACK, PointerPoll, NULL, &mPointerTimer);
  }

  if (!EFI_ERROR (Status)) {
    Status = gBS->SetTimer (mPointerTimer, TimerPeriodic, POINTER_100NS);
  }

  if (!EFI_ERROR (Status)) {
    gBS->InstallProtocolInterface (&ImageHandle, &gEfiAbsolutePointerProtocolGuid, EFI_NATIVE_INTERFACE, &mPointer);
  }

  return EFI_SUCCESS;                                     // the chip runs either way, which is what Windows needs
}
