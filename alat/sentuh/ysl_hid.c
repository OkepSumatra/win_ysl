/** @file
  See ysl_hid.h.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "ysl_hid.h"

//
// One finger: tip switch, contact identifier, X and Y. The glass is 6.80 cm x 13.60 cm (5.99 inch, 1:2).
//
#define FINGER \
  0x05, 0x0D,                     /* Usage Page (Digitizers)          */ \
  0x09, 0x22,                     /* Usage (Finger)                   */ \
  0xA1, 0x02,                     /* Collection (Logical)             */ \
  0x09, 0x42,                     /*   Usage (Tip Switch)             */ \
  0x15, 0x00,                     /*   Logical Minimum (0)            */ \
  0x25, 0x01,                     /*   Logical Maximum (1)            */ \
  0x75, 0x01,                     /*   Report Size (1)                */ \
  0x95, 0x01,                     /*   Report Count (1)               */ \
  0x81, 0x02,                     /*   Input (Data, Variable)         */ \
  0x95, 0x07,                     /*   Report Count (7)               */ \
  0x81, 0x03,                     /*   Input (Constant)               */ \
  0x09, 0x51,                     /*   Usage (Contact Identifier)     */ \
  0x25, 0x09,                     /*   Logical Maximum (9)            */ \
  0x75, 0x08,                     /*   Report Size (8)                */ \
  0x95, 0x01,                     /*   Report Count (1)               */ \
  0x81, 0x02,                     /*   Input (Data, Variable)         */ \
  0x05, 0x01,                     /*   Usage Page (Generic Desktop)   */ \
  0x75, 0x10,                     /*   Report Size (16)               */ \
  0x55, 0x0E,                     /*   Unit Exponent (-2)             */ \
  0x65, 0x11,                     /*   Unit (centimetre)              */ \
  0x35, 0x00,                     /*   Physical Minimum (0)           */ \
  0x26, 0xCF, 0x02,               /*   Logical Maximum (719)          */ \
  0x46, 0xA8, 0x02,               /*   Physical Maximum (680)         */ \
  0x09, 0x30,                     /*   Usage (X)                      */ \
  0x81, 0x02,                     /*   Input (Data, Variable)         */ \
  0x26, 0x9F, 0x05,               /*   Logical Maximum (1439)         */ \
  0x46, 0x50, 0x05,               /*   Physical Maximum (1360)        */ \
  0x09, 0x31,                     /*   Usage (Y)                      */ \
  0x81, 0x02,                     /*   Input (Data, Variable)         */ \
  0x45, 0x00,                     /*   Physical Maximum (0)           */ \
  0x65, 0x00,                     /*   Unit (none)                    */ \
  0x55, 0x00,                     /*   Unit Exponent (0)              */ \
  0xC0                            /* End Collection                   */

const YSL_U8  YslReportDescriptor[] = {
  0x05, 0x0D,                     // Usage Page (Digitizers)
  0x09, 0x04,                     // Usage (Touch Screen)
  0xA1, 0x01,                     // Collection (Application)
  0x85, YSL_REPORT_TOUCH,         //   Report ID (1)
  FINGER, FINGER, FINGER, FINGER, FINGER, FINGER, FINGER, FINGER, FINGER, FINGER,
  0x05, 0x0D,                     //   Usage Page (Digitizers)
  0x55, 0x0C,                     //   Unit Exponent (-4)
  0x66, 0x01, 0x10,               //   Unit (second)
  0x47, 0xFF, 0xFF, 0x00, 0x00,   //   Physical Maximum (65535)
  0x27, 0xFF, 0xFF, 0x00, 0x00,   //   Logical Maximum (65535)
  0x75, 0x10,                     //   Report Size (16)
  0x95, 0x01,                     //   Report Count (1)
  0x09, 0x56,                     //   Usage (Scan Time)
  0x81, 0x02,                     //   Input (Data, Variable)
  0x45, 0x00,                     //   Physical Maximum (0)
  0x65, 0x00,                     //   Unit (none)
  0x55, 0x00,                     //   Unit Exponent (0)
  0x25, 0x0A,                     //   Logical Maximum (10)
  0x75, 0x08,                     //   Report Size (8)
  0x09, 0x54,                     //   Usage (Contact Count)
  0x81, 0x02,                     //   Input (Data, Variable)
  0x85, YSL_REPORT_MAXIMUM,       //   Report ID (2)
  0x09, 0x55,                     //   Usage (Contact Count Maximum)
  0xB1, 0x02,                     //   Feature (Data, Variable)
  0xC0                            // End Collection
};

const YSL_U16  YslReportDescriptorSize = sizeof (YslReportDescriptor);

static YSL_U8 *
PutFinger (
  YSL_U8             *Out,
  const YSL_CONTACT  *Contact,
  int                Down
  )
{
  *Out++ = (YSL_U8)Down;
  *Out++ = Contact->Id;
  *Out++ = (YSL_U8)Contact->X;
  *Out++ = (YSL_U8)(Contact->X >> 8);
  *Out++ = (YSL_U8)Contact->Y;
  *Out++ = (YSL_U8)(Contact->Y >> 8);
  return Out;
}

int
YslReport (
  const YSL_FRAME  *Sent,
  const YSL_FRAME  *Now,
  YSL_U16          ScanTime,
  YSL_U8           Report[YSL_REPORT_SIZE]
  )
{
  YSL_U8  *Out;
  int     Index, Other, Count;

  if (Sent->Count == 0 && Now->Count == 0) {
    return 0;
  }

  for (Index = 0; Index < (int)YSL_REPORT_SIZE; Index++) {
    Report[Index] = 0;
  }

  Report[0] = YSL_REPORT_TOUCH;
  Out       = Report + 1;
  Count     = 0;
  for (Index = 0; Index < Now->Count; Index++, Count++) {
    Out = PutFinger (Out, &Now->Contact[Index], 1);
  }

  for (Index = 0; Index < Sent->Count && Count < (int)YSL_MAX_CONTACTS; Index++) {
    for (Other = 0; Other < Now->Count && Now->Contact[Other].Id != Sent->Contact[Index].Id; Other++) {
    }

    if (Other == Now->Count) {
      Out = PutFinger (Out, &Sent->Contact[Index], 0);
      Count++;
    }
  }

  Report[61] = (YSL_U8)ScanTime;
  Report[62] = (YSL_U8)(ScanTime >> 8);
  Report[63] = (YSL_U8)Count;
  return 1;
}
