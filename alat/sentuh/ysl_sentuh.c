/** @file
  See ysl_sentuh.h. The controller sequence follows the FIFO mode ("tag version 1") of the open QUP I2C drivers of LK
  and Linux: 16-bit entries, a tag in the high byte and the data in the low byte, two entries per FIFO word.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "ysl_sentuh.h"

#define QUP_CONFIG            0x000u
#define QUP_STATE             0x004u
#define QUP_IO_MODE           0x008u
#define QUP_SW_RESET          0x00Cu
#define QUP_OPERATIONAL       0x018u
#define QUP_ERROR_FLAGS       0x01Cu
#define QUP_ERROR_FLAGS_EN    0x020u
#define QUP_OUT_FIFO          0x110u
#define QUP_MX_READ_COUNT     0x208u
#define QUP_IN_FIFO           0x218u
#define QUP_I2C_CLOCK         0x400u
#define QUP_I2C_STATUS        0x404u

#define STATE_RESET           0u
#define STATE_RUN             1u
#define STATE_PAUSE           3u
#define STATE_VALID           0x04u
#define STATE_I2C_MASTER      0x10u                       // the block has an I2C core

#define CONFIG_I2C            0x20Fu                      // I2C mini core, 16 bits per entry
#define IO_PACK               0xC000u                     // two entries per word in both directions, FIFO mode
#define OP_OUT_NOT_EMPTY      0x010u
#define OP_IN_NOT_EMPTY       0x020u
#define OP_IN_SERVICE         0x200u
#define OP_IN_DONE            0x800u
#define OP_CLEAR              0xFF0u
#define ERROR_FLAGS           0x07Cu
#define STATUS_CLEAR          0xFFFFFCu
#define STATUS_NACK           0x008u
#define STATUS_ERRORS         0x38000FCu
#define STATUS_BUS_ACTIVE     0x100u
#define CLOCK_400_KHZ         0x315u                      // 19.2 MHz / 400 kHz / 2 - 3, high-speed divider 3

#define TAG_START             0x100u
#define TAG_DATA              0x200u
#define TAG_STOP              0x300u                      // data byte, then stop
#define TAG_RECEIVE           0x400u                      // number of bytes; the core ends with NACK and stop

#define PIN_I2C               0x008u                      // function 2 = blsp_i2c3, no pull (the board has its own)
#define PIN_INPUT             0x0C3u                      // GPIO, pull-up
#define PIN_OUTPUT            0x2C3u                      // GPIO, pull-up, output
#define INT_FALLING_LATCH     0x09Au                      // falling edge is latched, nothing is sent to the CPU

#define REG_POINTS            0x02u
#define POINT_SIZE            6u

static YSL_U32
Get (
  const YSL_HW  *Hw,
  YSL_U32       Offset
  )
{
  return Hw->Read (Hw->Ctx, YSL_QUP + Offset);
}

static void
Put (
  const YSL_HW  *Hw,
  YSL_U32       Offset,
  YSL_U32       Value
  )
{
  Hw->Write (Hw->Ctx, YSL_QUP + Offset, Value);
}

static int
StateIs (
  const YSL_HW  *Hw,
  YSL_U32       Mask,
  YSL_U32       Want
  )
{
  YSL_U32  Try;

  for (Try = 0; Try < 1000; Try++) {
    if ((Get (Hw, QUP_STATE) & (Mask | STATE_VALID)) == (Want | STATE_VALID)) {
      return 1;
    }

    Hw->Delay (Hw->Ctx, 2);
  }

  return 0;
}

static int
Enter (
  const YSL_HW  *Hw,
  YSL_U32       State
  )
{
  if (!StateIs (Hw, 0, 0)) {
    return 0;
  }

  Put (Hw, QUP_STATE, State);
  return StateIs (Hw, 3, State);
}

static int
Failure (
  const YSL_HW  *Hw
  )
{
  YSL_U32  Status;

  Status = Get (Hw, QUP_I2C_STATUS);
  if ((Status & STATUS_NACK) != 0) {
    return YSL_E_NO_ANSWER;
  }

  if ((Status & STATUS_ERRORS) != 0 || (Get (Hw, QUP_ERROR_FLAGS) & ERROR_FLAGS) != 0) {
    return YSL_E_BUS;
  }

  return YSL_OK;
}

static int
Finish (
  const YSL_HW  *Hw,
  YSL_U8        *In,
  YSL_U32       InCount
  )
{
  YSL_U32  Got, Try, Flags, Word;
  int      Status;

  //
  // Wait for the last byte: everything fits into the FIFO, so nothing has to be drained on the way.
  //
  for (Try = 0; ; Try++) {
    Status = Failure (Hw);
    if (Status != YSL_OK) {
      return Status;
    }

    Flags = Get (Hw, QUP_OPERATIONAL);
    if ((InCount != 0) ? (Flags & (OP_IN_SERVICE | OP_IN_DONE)) != 0 : (Flags & OP_OUT_NOT_EMPTY) == 0) {
      break;
    }

    if (Try == 2000) {
      return YSL_E_TIMEOUT;
    }

    Hw->Delay (Hw->Ctx, 20);
  }

  for (Got = 0; Got < InCount; ) {
    for (Try = 0; (Get (Hw, QUP_OPERATIONAL) & OP_IN_NOT_EMPTY) == 0; Try++) {
      if (Try == 100) {
        return YSL_E_TIMEOUT;
      }

      Hw->Delay (Hw->Ctx, 20);
    }

    Word      = Get (Hw, QUP_IN_FIFO);
    In[Got++] = (YSL_U8)Word;
    if (Got < InCount) {
      In[Got++] = (YSL_U8)(Word >> 16);
    }
  }

  Hw->Delay (Hw->Ctx, 30);                                // the byte in the shifter may still be on its way out
  for (Try = 0; (Get (Hw, QUP_I2C_STATUS) & STATUS_BUS_ACTIVE) != 0; Try++) {
    if (Try == 1000) {
      return YSL_E_TIMEOUT;
    }

    Hw->Delay (Hw->Ctx, 5);
  }

  return Failure (Hw);
}

int
YslI2c (
  const YSL_HW  *Hw,
  YSL_U8        Address,
  const YSL_U8  *Out,
  YSL_U32       OutCount,
  YSL_U8        *In,
  YSL_U32       InCount
  )
{
  YSL_U16  Entry[YSL_I2C_MAX];
  YSL_U32  Count, Index;
  int      Status;

  if (OutCount == 0 || OutCount + 3 > YSL_I2C_MAX || InCount > YSL_I2C_MAX) {
    return YSL_E_LENGTH;
  }

  Count          = 0;
  Entry[Count++] = (YSL_U16)(TAG_START | (Address << 1));
  for (Index = 0; Index < OutCount; Index++) {
    Entry[Count++] = (YSL_U16)(((InCount == 0 && Index + 1 == OutCount) ? TAG_STOP : TAG_DATA) | Out[Index]);
  }

  if (InCount != 0) {
    Entry[Count++] = (YSL_U16)(TAG_START | (Address << 1) | 1u);
    Entry[Count++] = (YSL_U16)(TAG_RECEIVE | InCount);
  }

  Put (Hw, QUP_SW_RESET, 1);
  if (!StateIs (Hw, 3, STATE_RESET)) {
    return YSL_E_CONTROLLER;
  }

  Put (Hw, QUP_CONFIG, 0);
  Put (Hw, QUP_OPERATIONAL, OP_CLEAR);
  Put (Hw, QUP_ERROR_FLAGS, ERROR_FLAGS);
  Put (Hw, QUP_ERROR_FLAGS_EN, ERROR_FLAGS);
  Put (Hw, QUP_CONFIG, CONFIG_I2C);
  Put (Hw, QUP_I2C_CLOCK, 0);
  Put (Hw, QUP_I2C_STATUS, STATUS_CLEAR);
  if (!StateIs (Hw, STATE_I2C_MASTER, STATE_I2C_MASTER)) {
    return YSL_E_CONTROLLER;
  }

  Put (Hw, QUP_IO_MODE, IO_PACK);
  Put (Hw, QUP_MX_READ_COUNT, InCount);

  Status = YSL_E_CONTROLLER;
  if (Enter (Hw, STATE_RUN)) {
    Put (Hw, QUP_I2C_CLOCK, CLOCK_400_KHZ);
    if (Enter (Hw, STATE_PAUSE)) {
      for (Index = 0; Index < Count; Index += 2) {
        Put (Hw, QUP_OUT_FIFO, Entry[Index] | ((Index + 1 < Count) ? (YSL_U32)Entry[Index + 1] << 16 : 0));
      }

      if (Enter (Hw, STATE_RUN)) {
        Status = Finish (Hw, In, InCount);
      }
    }
  }

  if (Status != YSL_OK) {
    Put (Hw, QUP_SW_RESET, 1);
    StateIs (Hw, 3, STATE_RESET);
    return Status;
  }

  return Enter (Hw, STATE_RESET) ? YSL_OK : YSL_E_CONTROLLER;
}

int
YslTouchPrepare (
  const YSL_HW  *Hw
  )
{
  YSL_U32  Try;

  Hw->Write (Hw->Ctx, YSL_CLOCK_VOTE, Hw->Read (Hw->Ctx, YSL_CLOCK_VOTE) | (1u << 10));
  Hw->Write (Hw->Ctx, YSL_I2C_CLOCK_CFG, 1);              // 19.2 MHz crystal, not divided
  Hw->Write (Hw->Ctx, YSL_I2C_CLOCK_CMD, Hw->Read (Hw->Ctx, YSL_I2C_CLOCK_CMD) | 1u);
  for (Try = 0; (Hw->Read (Hw->Ctx, YSL_I2C_CLOCK_CMD) & 1u) != 0; Try++) {
    if (Try == 500) {
      return YSL_E_CLOCK;
    }

    Hw->Delay (Hw->Ctx, 1);
  }

  Hw->Write (Hw->Ctx, YSL_I2C_CLOCK_CBCR, Hw->Read (Hw->Ctx, YSL_I2C_CLOCK_CBCR) | 1u);
  for (Try = 0; (Hw->Read (Hw->Ctx, YSL_I2C_CLOCK_CBCR) & YSL_CBCR_OFF) != 0; Try++) {
    if (Try == 500) {
      return YSL_E_CLOCK;
    }

    Hw->Delay (Hw->Ctx, 1);
  }

  Hw->Write (Hw->Ctx, YSL_GPIO (YSL_SDA), PIN_I2C);
  Hw->Write (Hw->Ctx, YSL_GPIO (YSL_SCL), PIN_I2C);
  Hw->Write (Hw->Ctx, YSL_GPIO (YSL_TOUCH_INT), PIN_INPUT);
  Hw->Write (Hw->Ctx, YSL_GPIO_INT_CFG (YSL_TOUCH_INT), INT_FALLING_LATCH);
  Hw->Write (Hw->Ctx, YSL_GPIO_INT_STS (YSL_TOUCH_INT), 0);
  return YSL_OK;
}

void
YslTouchReset (
  const YSL_HW  *Hw
  )
{
  Hw->Write (Hw->Ctx, YSL_GPIO_IO (YSL_TOUCH_RESET), 0);  // level first, then the direction: no glitch
  Hw->Write (Hw->Ctx, YSL_GPIO (YSL_TOUCH_RESET), PIN_OUTPUT);
  Hw->Delay (Hw->Ctx, 10000);
  Hw->Write (Hw->Ctx, YSL_GPIO_IO (YSL_TOUCH_RESET), 2);
  Hw->Delay (Hw->Ctx, 300000);
}

int
YslTouchRegister (
  const YSL_HW  *Hw,
  YSL_U8        Register,
  YSL_U8        *Value
  )
{
  return YslI2c (Hw, YSL_TOUCH_ADDRESS, &Register, 1, Value, 1);
}

int
YslTouchContacts (
  const YSL_HW  *Hw,
  YSL_CONTACT   Contact[YSL_MAX_CONTACTS]
  )
{
  YSL_U8   Raw[1 + POINT_SIZE * YSL_MAX_CONTACTS];
  YSL_U8   Register, Other;
  YSL_U32  Points, Have, Need, Part, Index, Found;
  int      Status;

  Register = REG_POINTS;
  Have     = 1 + POINT_SIZE;                              // the counter and the first finger
  Status   = YslI2c (Hw, YSL_TOUCH_ADDRESS, &Register, 1, Raw, Have);
  if (Status != YSL_OK) {
    return Status;
  }

  Points = Raw[0] & 0x0Fu;
  if (Points > YSL_MAX_CONTACTS) {
    return YSL_E_DATA;
  }

  for (Need = 1 + POINT_SIZE * Points; Have < Need; Have += Part) {
    Part     = (Need - Have > POINT_SIZE * 5) ? POINT_SIZE * 5 : Need - Have;
    Register = (YSL_U8)(REG_POINTS + Have);
    Status   = YslI2c (Hw, YSL_TOUCH_ADDRESS, &Register, 1, Raw + Have, Part);
    if (Status != YSL_OK) {
      return Status;
    }
  }

  Found = 0;
  for (Index = 0; Index < Points; Index++) {
    const YSL_U8  *Point = Raw + 1 + POINT_SIZE * Index;
    YSL_CONTACT   *Now   = &Contact[Found];

    if ((Point[0] >> 6) == 1) {                           // 0 = down, 1 = up, 2 = still down
      continue;
    }

    Now->Id = Point[2] >> 4;
    Now->X  = (YSL_U16)(((Point[0] & 0x0Fu) << 8) | Point[1]);
    Now->Y  = (YSL_U16)(((Point[2] & 0x0Fu) << 8) | Point[3]);
    if (Now->Id >= YSL_MAX_CONTACTS) {
      return YSL_E_DATA;
    }

    for (Other = 0; Other < Found; Other++) {
      if (Contact[Other].Id == Now->Id) {
        return YSL_E_DATA;
      }
    }

    if (Now->X >= YSL_TOUCH_WIDTH) {
      Now->X = YSL_TOUCH_WIDTH - 1;
    }

    if (Now->Y >= YSL_TOUCH_HEIGHT) {
      Now->Y = YSL_TOUCH_HEIGHT - 1;
    }

    Found++;
  }

  return (int)Found;
}

int
YslTouchEvent (
  const YSL_HW  *Hw
  )
{
  if ((Hw->Read (Hw->Ctx, YSL_GPIO_INT_STS (YSL_TOUCH_INT)) & 1u) == 0) {
    return 0;
  }

  Hw->Write (Hw->Ctx, YSL_GPIO_INT_STS (YSL_TOUCH_INT), 0);
  return 1;
}
