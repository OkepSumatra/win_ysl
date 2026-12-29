/** @file
  Touch screen of the Redmi S2 (ysl, MSM8953): FocalTech chip at 0x38 behind BLSP1 QUP3.

  The same two files are compiled into the UEFI input driver, the Windows driver, the PC-side probe that talks to the
  phone through lk2nd, and the simulator. They use no library: every register access goes through YSL_HW, always with
  the physical address.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#ifndef YSL_SENTUH_H_
#define YSL_SENTUH_H_

typedef unsigned int    YSL_U32;
typedef unsigned short  YSL_U16;
typedef unsigned char   YSL_U8;

typedef struct {
  void       *Ctx;
  YSL_U32    (*Read)(void *Ctx, YSL_U32 Address);
  void       (*Write)(void *Ctx, YSL_U32 Address, YSL_U32 Value);
  void       (*Delay)(void *Ctx, YSL_U32 Microseconds);
} YSL_HW;

//
// Where things are (ysl device tree, gcc-msm8953.c, pinctrl-msm8953.c)
//
#define YSL_QUP               0x078B7000u                 // i2c@78b7000
#define YSL_GPIO(n)           (0x01000000u + 0x1000u * (n))
#define YSL_GPIO_IO(n)        (YSL_GPIO (n) + 0x4u)       // bit 0 = level, bit 1 = output
#define YSL_GPIO_INT_CFG(n)   (YSL_GPIO (n) + 0x8u)
#define YSL_GPIO_INT_STS(n)   (YSL_GPIO (n) + 0xCu)
#define YSL_SDA               10u
#define YSL_SCL               11u
#define YSL_TOUCH_RESET       64u                         // low = reset
#define YSL_TOUCH_INT         65u                         // falling edge = new data
#define YSL_CLOCK_VOTE        0x01845004u                 // bit 10 = gcc_blsp1_ahb_clk
#define YSL_I2C_CLOCK_CMD     0x01804000u                 // blsp1_qup3_i2c_apps_clk_src
#define YSL_I2C_CLOCK_CFG     0x01804004u
#define YSL_I2C_CLOCK_CBCR    0x01804020u                 // gcc_blsp1_qup3_i2c_apps_clk
#define YSL_CBCR_OFF          0x80000000u

#define YSL_TOUCH_ADDRESS     0x38u
#define YSL_TOUCH_WIDTH       720u
#define YSL_TOUCH_HEIGHT      1440u
#define YSL_MAX_CONTACTS      10u
#define YSL_I2C_MAX           32u                         // one FIFO, two bytes per word

enum {
  YSL_OK          = 0,
  YSL_E_CONTROLLER = -1,                                  // the I2C controller does not follow
  YSL_E_NO_ANSWER  = -2,                                  // nobody acknowledges the address
  YSL_E_BUS        = -3,                                  // bus error or lost arbitration
  YSL_E_TIMEOUT    = -4,
  YSL_E_LENGTH     = -5,
  YSL_E_CLOCK      = -6,
  YSL_E_DATA       = -7                                   // the chip answered with an impossible frame
};

typedef struct {
  YSL_U8     Id;
  YSL_U16    X;
  YSL_U16    Y;
} YSL_CONTACT;

/** Clocks, pins and the falling-edge latch of the interrupt pin. Not for use by the Windows driver. **/
int
YslTouchPrepare (
  const YSL_HW  *Hw
  );

/** Pulse the reset pin and wait until the firmware of the chip runs. **/
void
YslTouchReset (
  const YSL_HW  *Hw
  );

/** Write OutCount bytes, then read InCount bytes after a repeated start (0 = write only). **/
int
YslI2c (
  const YSL_HW  *Hw,
  YSL_U8        Address,
  const YSL_U8  *Out,
  YSL_U32       OutCount,
  YSL_U8        *In,
  YSL_U32       InCount
  );

int
YslTouchRegister (
  const YSL_HW  *Hw,
  YSL_U8        Register,
  YSL_U8        *Value
  );

/** Fingers that are on the glass now. Returns their number, or a negative YSL_E_ code. **/
int
YslTouchContacts (
  const YSL_HW  *Hw,
  YSL_CONTACT   Contact[YSL_MAX_CONTACTS]
  );

/** True when the interrupt pin fell since the last call. **/
int
YslTouchEvent (
  const YSL_HW  *Hw
  );

#endif
