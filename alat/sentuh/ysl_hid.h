/** @file
  The touch screen as Windows sees it: HID report descriptor and input report for ten fingers.
  Shared by the Windows driver and its tests.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#ifndef YSL_HID_H_
#define YSL_HID_H_

#include "ysl_sentuh.h"

#define YSL_REPORT_TOUCH      1u
#define YSL_REPORT_MAXIMUM    2u                          // feature: how many fingers
#define YSL_REPORT_SIZE       64u                         // id, 10 x 6 bytes, scan time, contact count

typedef struct {
  int            Count;
  YSL_CONTACT    Contact[YSL_MAX_CONTACTS];
} YSL_FRAME;

extern const YSL_U8   YslReportDescriptor[];
extern const YSL_U16  YslReportDescriptorSize;

/**
  Build the report that leads from the frame Windows got last to the frame of now. A finger that is gone is reported
  once more at its last place with the tip switch off. Returns 0 when there is nothing to tell. The caller makes Now
  the new Sent only after the report was really delivered; otherwise a lifted finger could stay down for ever.
**/
int
YslReport (
  const YSL_FRAME  *Sent,
  const YSL_FRAME  *Now,
  YSL_U16          ScanTime,
  YSL_U8           Report[YSL_REPORT_SIZE]
  );

#endif
