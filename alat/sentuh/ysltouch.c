/** @file
  Windows driver for the touch screen of the Redmi S2 (ysl): a HID minidriver in user mode (UMDF 2).

  Windows has no driver for the I2C controller and the pins of the MSM8953, so this one talks to their registers itself;
  the UEFI (v10 and later) has already switched on the clock, chosen the pins and started the touch chip. A thread looks
  every 8 ms whether the interrupt pin of the chip fell, and reads the fingers over I2C when it did.

  Health is written to the driver's own key below "Device Parameters" of the device: ChipId, Firmware, StartStatus,
  Reports, Errors, LastError, Resets.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <windows.h>
#include <wdf.h>
#include <hidport.h>
#include "ysl_hid.h"

#ifndef REGISTER_READ                                     // the test puts a simulated phone here
#define REGISTER_READ(Register)          (*(Register))
#define REGISTER_WRITE(Register, Value)  (*(Register) = (Value))
#endif

#define POLL_100NS            (-80000LL)                  // 8 ms
#define SAFETY_POLLS          12                          // without an interrupt, look at the chip about every 100 ms
#define RELEASE_ERRORS        6                           // so many failed reads in a row lift all fingers
#define RESET_ERRORS          20                          // and so many restart the chip
#define HEALTH_POLLS          1250                        // at most one registry update in 10 s

typedef struct {
  YSL_U32           Physical;
  YSL_U32           Length;
  volatile UCHAR    *Mapped;
  PVOID             Handle;
} REGISTERS;

typedef struct {
  WDFDEVICE    Device;
  WDFQUEUE     Reads;                                     // IOCTL_HID_READ_REPORT requests that wait for a finger
  YSL_HW       Hw;
  REGISTERS    Registers[2];
  HANDLE       Stop;
  HANDLE       Timer;
  HANDLE       Thread;
  LONGLONG     Frequency;                                 // of the performance counter
  YSL_FRAME    Sent;
  ULONG        Idle;
  ULONG        ErrorRow;
  ULONG        ResetRow;                                  // resets that did not help, one after the other
  ULONG        HealthAge;
  BOOLEAN      HealthChanged;
  ULONG        ChipId, Firmware, Reports, Errors, Resets;
  LONG         StartStatus, LastError;
} TOUCH;

WDF_DECLARE_CONTEXT_TYPE_WITH_NAME (TOUCH, TouchOf)

DRIVER_INITIALIZE                   DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD           TouchDeviceAdd;
EVT_WDF_DEVICE_PREPARE_HARDWARE     TouchPrepareHardware;
EVT_WDF_DEVICE_RELEASE_HARDWARE     TouchReleaseHardware;
EVT_WDF_DEVICE_D0_ENTRY             TouchD0Entry;
EVT_WDF_DEVICE_D0_EXIT              TouchD0Exit;
EVT_WDF_IO_QUEUE_IO_DEVICE_CONTROL  TouchControl;

// ------------------------------------------------------------------ registers and time for ysl_sentuh.c

static volatile ULONG *
RegisterAt (
  TOUCH    *Touch,
  YSL_U32  Address
  )
{
  ULONG  Index;

  for (Index = 0; Index < ARRAYSIZE (Touch->Registers); Index++) {
    REGISTERS  *Range = &Touch->Registers[Index];

    if (Range->Mapped != NULL && Address >= Range->Physical && Address - Range->Physical <= Range->Length - 4) {
      return (volatile ULONG *)(Range->Mapped + (Address - Range->Physical));
    }
  }

  return NULL;
}

static YSL_U32
HwRead (
  void     *Ctx,
  YSL_U32  Address
  )
{
  volatile ULONG  *Register = RegisterAt (Ctx, Address);
  ULONG           Value     = 0;

  if (Register != NULL) {
    Value = REGISTER_READ (Register);
    MemoryBarrier ();
  }

  return Value;
}

static void
HwWrite (
  void     *Ctx,
  YSL_U32  Address,
  YSL_U32  Value
  )
{
  volatile ULONG  *Register = RegisterAt (Ctx, Address);

  if (Register != NULL) {
    MemoryBarrier ();
    REGISTER_WRITE (Register, Value);
  }
}

static void
HwDelay (
  void     *Ctx,
  YSL_U32  Microseconds
  )
{
  TOUCH          *Touch = Ctx;
  LARGE_INTEGER  Start, Now;

  if (Microseconds >= 1000) {
    Sleep ((Microseconds + 999) / 1000);
    return;
  }

  QueryPerformanceCounter (&Start);
  do {
    YieldProcessor ();
    QueryPerformanceCounter (&Now);
  } while ((Now.QuadPart - Start.QuadPart) * 1000000 < (LONGLONG)Microseconds * Touch->Frequency);
}

// ------------------------------------------------------------------ health report in the registry

static void
PutValue (
  WDFKEY  Key,
  PCWSTR  Name,
  ULONG   Value
  )
{
  UNICODE_STRING  Text;

  RtlInitUnicodeString (&Text, Name);
  WdfRegistryAssignULong (Key, &Text, Value);
}

static void
WriteHealth (
  TOUCH  *Touch
  )
{
  WDFKEY  Key;

  Touch->HealthAge     = 0;
  Touch->HealthChanged = FALSE;
  if (!NT_SUCCESS (WdfDeviceOpenRegistryKey (Touch->Device, PLUGPLAY_REGKEY_DEVICE | WDF_REGKEY_DEVICE_SUBKEY, KEY_READ | KEY_SET_VALUE, WDF_NO_OBJECT_ATTRIBUTES, &Key))) {
    return;
  }

  PutValue (Key, L"ChipId", Touch->ChipId);
  PutValue (Key, L"Firmware", Touch->Firmware);
  PutValue (Key, L"StartStatus", (ULONG)Touch->StartStatus);
  PutValue (Key, L"Reports", Touch->Reports);
  PutValue (Key, L"Errors", Touch->Errors);
  PutValue (Key, L"LastError", (ULONG)Touch->LastError);
  PutValue (Key, L"Resets", Touch->Resets);
  WdfRegistryClose (Key);
}

// ------------------------------------------------------------------ fingers

static BOOLEAN
Deliver (
  TOUCH         *Touch,
  const YSL_U8  *Report
  )
{
  WDFREQUEST  Request;
  PVOID       Buffer;
  NTSTATUS    Status;

  if (!NT_SUCCESS (WdfIoQueueRetrieveNextRequest (Touch->Reads, &Request))) {
    return FALSE;
  }

  Status = WdfRequestRetrieveOutputBuffer (Request, YSL_REPORT_SIZE, &Buffer, NULL);
  if (NT_SUCCESS (Status)) {
    memcpy (Buffer, Report, YSL_REPORT_SIZE);
    WdfRequestSetInformation (Request, YSL_REPORT_SIZE);
  }

  WdfRequestComplete (Request, Status);
  return NT_SUCCESS (Status);
}

static void
StartChip (
  TOUCH  *Touch
  )
{
  YSL_U8  High = 0, Low = 0, Firmware = 0;

  Touch->StartStatus = YslTouchRegister (&Touch->Hw, 0xA3, &High);
  if (Touch->StartStatus != YSL_OK) {
    YslTouchReset (&Touch->Hw);
    Touch->Resets++;
    Touch->StartStatus = YslTouchRegister (&Touch->Hw, 0xA3, &High);
  }

  if (Touch->StartStatus == YSL_OK) {
    YslTouchRegister (&Touch->Hw, 0x9F, &Low);
    YslTouchRegister (&Touch->Hw, 0xA6, &Firmware);
  }

  Touch->ChipId   = (ULONG)High << 8 | Low;
  Touch->Firmware = Firmware;
  Touch->ErrorRow = 0;
  Touch->ResetRow = (Touch->StartStatus == YSL_OK) ? 0 : min (Touch->ResetRow + 1, 6);
}

static void
Tell (
  TOUCH            *Touch,
  const YSL_FRAME  *Now
  )
{
  YSL_U8         Report[YSL_REPORT_SIZE];
  LARGE_INTEGER  Time;

  QueryPerformanceCounter (&Time);
  if (YslReport (&Touch->Sent, Now, (YSL_U16)(Time.QuadPart * 10000 / Touch->Frequency), Report) && Deliver (Touch, Report)) {
    Touch->Sent = *Now;
    if (Touch->Reports++ == 0) {
      Touch->HealthAge = HEALTH_POLLS;                    // the first touch is worth a quick note
    }

    Touch->HealthChanged = TRUE;
  }
}

static void
Poll (
  TOUCH  *Touch
  )
{
  YSL_FRAME  Now;
  int        Status;

  if (++Touch->HealthAge >= HEALTH_POLLS && Touch->HealthChanged) {
    WriteHealth (Touch);
  }

  Touch->Idle++;
  if (!YslTouchEvent (&Touch->Hw) && Touch->Sent.Count == 0 && Touch->Idle < SAFETY_POLLS) {
    return;
  }

  Touch->Idle = 0;
  Now.Count   = 0;
  Status      = YslTouchContacts (&Touch->Hw, Now.Contact);
  if (Status >= 0) {
    Now.Count       = Status;
    Touch->ErrorRow = 0;
    if (Touch->StartStatus != YSL_OK) {
      StartChip (Touch);                                  // it came back by itself
      Touch->HealthChanged = TRUE;
    }
  } else {
    Touch->Errors++;
    Touch->LastError     = Status;
    Touch->HealthChanged = TRUE;
    if (++Touch->ErrorRow < RELEASE_ERRORS) {
      return;                                             // one bad read must not lift a finger
    }

    if (Touch->ErrorRow >= (ULONG)RESET_ERRORS << Touch->ResetRow) {        // 2 s, 4 s ... 2 minutes
      StartChip (Touch);
    }
  }

  Tell (Touch, &Now);
}

static DWORD WINAPI
TouchThread (
  PVOID  Context
  )
{
  TOUCH          *Touch = Context;
  HANDLE         Wait[2];
  LARGE_INTEGER  Due;
  YSL_FRAME      Nobody;

  SetThreadPriority (GetCurrentThread (), THREAD_PRIORITY_HIGHEST);
  StartChip (Touch);
  WriteHealth (Touch);
  Wait[0]      = Touch->Stop;
  Wait[1]      = Touch->Timer;
  Due.QuadPart = POLL_100NS;
  while (SetWaitableTimer (Touch->Timer, &Due, 0, NULL, NULL, FALSE) &&
         WaitForMultipleObjects (ARRAYSIZE (Wait), Wait, FALSE, INFINITE) == WAIT_OBJECT_0 + 1)
  {
    Poll (Touch);
  }

  Nobody.Count = 0;                                       // no finger stays down while nobody looks
  Tell (Touch, &Nobody);
  WriteHealth (Touch);
  return 0;
}

// ------------------------------------------------------------------ device

static void
StopThread (
  TOUCH  *Touch
  )
{
  if (Touch->Thread != NULL) {
    SetEvent (Touch->Stop);
    WaitForSingleObject (Touch->Thread, INFINITE);
    CloseHandle (Touch->Thread);
    Touch->Thread = NULL;
  }

  if (Touch->Timer != NULL) {
    CloseHandle (Touch->Timer);
    Touch->Timer = NULL;
  }

  if (Touch->Stop != NULL) {
    CloseHandle (Touch->Stop);
    Touch->Stop = NULL;
  }
}

NTSTATUS
TouchD0Entry (
  WDFDEVICE               Device,
  WDF_POWER_DEVICE_STATE  PreviousState
  )
{
  TOUCH  *Touch = TouchOf (Device);

  UNREFERENCED_PARAMETER (PreviousState);
  Touch->Sent.Count = 0;
  Touch->Idle       = 0;
  Touch->Stop       = CreateEventW (NULL, TRUE, FALSE, NULL);
  Touch->Timer      = CreateWaitableTimerExW (NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
  if (Touch->Timer == NULL) {
    Touch->Timer = CreateWaitableTimerExW (NULL, NULL, 0, TIMER_ALL_ACCESS);
  }

  if (Touch->Stop != NULL && Touch->Timer != NULL) {
    Touch->Thread = CreateThread (NULL, 0, TouchThread, Touch, 0, NULL);
  }

  if (Touch->Thread == NULL) {
    StopThread (Touch);
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  return STATUS_SUCCESS;
}

NTSTATUS
TouchD0Exit (
  WDFDEVICE               Device,
  WDF_POWER_DEVICE_STATE  TargetState
  )
{
  UNREFERENCED_PARAMETER (TargetState);
  StopThread (TouchOf (Device));
  return STATUS_SUCCESS;
}

NTSTATUS
TouchReleaseHardware (
  WDFDEVICE     Device,
  WDFCMRESLIST  ResourcesTranslated
  )
{
  TOUCH  *Touch = TouchOf (Device);
  ULONG  Index;

  UNREFERENCED_PARAMETER (ResourcesTranslated);
  for (Index = 0; Index < ARRAYSIZE (Touch->Registers); Index++) {
    if (Touch->Registers[Index].Handle != NULL) {
      WdfDeviceUnmapIoSpace (Device, Touch->Registers[Index].Handle, Touch->Registers[Index].Length);
    }
  }

  ZeroMemory (Touch->Registers, sizeof (Touch->Registers));
  return STATUS_SUCCESS;
}

NTSTATUS
TouchPrepareHardware (
  WDFDEVICE     Device,
  WDFCMRESLIST  ResourcesRaw,
  WDFCMRESLIST  ResourcesTranslated
  )
{
  TOUCH          *Touch = TouchOf (Device);
  LARGE_INTEGER  Frequency;
  ULONG          Index, Count;
  NTSTATUS       Status;

  UNREFERENCED_PARAMETER (ResourcesRaw);
  Count = 0;
  for (Index = 0; Index < WdfCmResourceListGetCount (ResourcesTranslated); Index++) {
    PCM_PARTIAL_RESOURCE_DESCRIPTOR  Resource = WdfCmResourceListGetDescriptor (ResourcesTranslated, Index);
    REGISTERS                        *Range;

    if (Resource == NULL || Resource->Type != CmResourceTypeMemory || Count == ARRAYSIZE (Touch->Registers)) {
      continue;
    }

    Range  = &Touch->Registers[Count];
    Status = WdfDeviceMapIoSpace (Device, Resource->u.Memory.Start, Resource->u.Memory.Length, MmNonCached, &Range->Handle);
    if (!NT_SUCCESS (Status)) {
      return Status;                                      // what is mapped already goes in TouchReleaseHardware
    }

    Range->Physical = (YSL_U32)Resource->u.Memory.Start.QuadPart;
    Range->Length   = Resource->u.Memory.Length;
    Range->Mapped   = (volatile UCHAR *)WdfDeviceGetHardwareRegisterMappedAddress (Device, Range->Handle);
    Count++;
  }

  if (RegisterAt (Touch, YSL_QUP) == NULL || RegisterAt (Touch, YSL_GPIO (YSL_TOUCH_RESET)) == NULL || RegisterAt (Touch, YSL_GPIO_INT_STS (YSL_TOUCH_INT)) == NULL) {
    return STATUS_DEVICE_CONFIGURATION_ERROR;
  }

  QueryPerformanceFrequency (&Frequency);
  Touch->Frequency = Frequency.QuadPart;
  Touch->Hw.Ctx    = Touch;
  Touch->Hw.Read   = HwRead;
  Touch->Hw.Write  = HwWrite;
  Touch->Hw.Delay  = HwDelay;
  return STATUS_SUCCESS;
}

// ------------------------------------------------------------------ requests of the HID class driver

static NTSTATUS
Answer (
  WDFREQUEST  Request,
  const void  *Data,
  size_t      Size
  )
{
  WDFMEMORY  Memory;
  size_t     Space;
  NTSTATUS   Status;

  Status = WdfRequestRetrieveOutputMemory (Request, &Memory);
  if (!NT_SUCCESS (Status)) {
    return Status;
  }

  WdfMemoryGetBuffer (Memory, &Space);
  if (Space < Size) {
    return STATUS_INVALID_BUFFER_SIZE;
  }

  Status = WdfMemoryCopyFromBuffer (Memory, 0, (PVOID)Data, Size);
  if (NT_SUCCESS (Status)) {
    WdfRequestSetInformation (Request, Size);
  }

  return Status;
}

static NTSTATUS
AnswerString (
  WDFREQUEST  Request
  )
{
  WDFMEMORY  Memory;
  size_t     Size;
  ULONG      Wanted;
  NTSTATUS   Status;

  Status = WdfRequestRetrieveInputMemory (Request, &Memory);
  if (!NT_SUCCESS (Status)) {
    return Status;
  }

  WdfMemoryGetBuffer (Memory, &Size);
  if (Size < sizeof (Wanted)) {
    return STATUS_INVALID_BUFFER_SIZE;
  }

  Status = WdfMemoryCopyToBuffer (Memory, 0, &Wanted, sizeof (Wanted));
  if (!NT_SUCCESS (Status)) {
    return Status;
  }

  switch (Wanted & 0xFFFF) {                              // the high word is the language
    case HID_STRING_ID_IMANUFACTURER:
      return Answer (Request, L"ysl-uefi", sizeof (L"ysl-uefi"));
    case HID_STRING_ID_IPRODUCT:
      return Answer (Request, L"Redmi S2 touch screen", sizeof (L"Redmi S2 touch screen"));
    case HID_STRING_ID_ISERIALNUMBER:
      return Answer (Request, L"1", sizeof (L"1"));
    default:
      return STATUS_INVALID_PARAMETER;
  }
}

static NTSTATUS
AnswerFeature (
  WDFREQUEST  Request
  )
{
  static const UCHAR  Maximum[2] = { YSL_REPORT_MAXIMUM, YSL_MAX_CONTACTS };
  WDFMEMORY           Memory;
  size_t              Size;
  UCHAR               Id;
  NTSTATUS            Status;

  //
  // mshidumdf.sys passes the report number as the input buffer.
  //
  Status = WdfRequestRetrieveInputMemory (Request, &Memory);
  if (!NT_SUCCESS (Status)) {
    return Status;
  }

  WdfMemoryGetBuffer (Memory, &Size);
  if (Size < sizeof (Id)) {
    return STATUS_INVALID_BUFFER_SIZE;
  }

  Status = WdfMemoryCopyToBuffer (Memory, 0, &Id, sizeof (Id));
  if (!NT_SUCCESS (Status)) {
    return Status;
  }

  return (Id == YSL_REPORT_MAXIMUM) ? Answer (Request, Maximum, sizeof (Maximum)) : STATUS_INVALID_PARAMETER;
}

VOID
TouchControl (
  WDFQUEUE    Queue,
  WDFREQUEST  Request,
  size_t      OutputBufferLength,
  size_t      InputBufferLength,
  ULONG       IoControlCode
  )
{
  TOUCH                  *Touch = TouchOf (WdfIoQueueGetDevice (Queue));
  HID_DESCRIPTOR         Descriptor;
  HID_DEVICE_ATTRIBUTES  Attributes;
  NTSTATUS               Status;

  UNREFERENCED_PARAMETER (OutputBufferLength);
  UNREFERENCED_PARAMETER (InputBufferLength);
  switch (IoControlCode) {
    case IOCTL_HID_GET_DEVICE_DESCRIPTOR:
      ZeroMemory (&Descriptor, sizeof (Descriptor));
      Descriptor.bLength                         = sizeof (Descriptor);
      Descriptor.bDescriptorType                 = HID_HID_DESCRIPTOR_TYPE;
      Descriptor.bcdHID                          = HID_REVISION;
      Descriptor.bNumDescriptors                 = 1;
      Descriptor.DescriptorList[0].bReportType   = HID_REPORT_DESCRIPTOR_TYPE;
      Descriptor.DescriptorList[0].wReportLength = YslReportDescriptorSize;
      Status                                     = Answer (Request, &Descriptor, sizeof (Descriptor));
      break;

    case IOCTL_HID_GET_DEVICE_ATTRIBUTES:
      ZeroMemory (&Attributes, sizeof (Attributes));
      Attributes.Size          = sizeof (Attributes);
      Attributes.VendorID      = 0x2808;                  // FocalTech
      Attributes.ProductID     = 0x5435;
      Attributes.VersionNumber = 0x0100;
      Status                   = Answer (Request, &Attributes, sizeof (Attributes));
      break;

    case IOCTL_HID_GET_REPORT_DESCRIPTOR:
      Status = Answer (Request, YslReportDescriptor, YslReportDescriptorSize);
      break;

    case IOCTL_HID_READ_REPORT:
      Status = WdfRequestForwardToIoQueue (Request, Touch->Reads);
      if (NT_SUCCESS (Status)) {
        return;                                           // completed by Deliver
      }

      break;

    case IOCTL_UMDF_HID_GET_FEATURE:
      Status = AnswerFeature (Request);
      break;

    case IOCTL_HID_GET_STRING:
      Status = AnswerString (Request);
      break;

    default:
      Status = STATUS_NOT_IMPLEMENTED;
      break;
  }

  WdfRequestComplete (Request, Status);
}

NTSTATUS
TouchDeviceAdd (
  WDFDRIVER        Driver,
  PWDFDEVICE_INIT  DeviceInit
  )
{
  WDF_PNPPOWER_EVENT_CALLBACKS  Power;
  WDF_OBJECT_ATTRIBUTES         Attributes;
  WDF_IO_QUEUE_CONFIG           Config;
  WDFDEVICE                     Device;
  TOUCH                         *Touch;
  NTSTATUS                      Status;

  UNREFERENCED_PARAMETER (Driver);
  WdfFdoInitSetFilter (DeviceInit);                       // mshidumdf.sys above is the function driver

  WDF_PNPPOWER_EVENT_CALLBACKS_INIT (&Power);
  Power.EvtDevicePrepareHardware = TouchPrepareHardware;
  Power.EvtDeviceReleaseHardware = TouchReleaseHardware;
  Power.EvtDeviceD0Entry         = TouchD0Entry;
  Power.EvtDeviceD0Exit          = TouchD0Exit;
  WdfDeviceInitSetPnpPowerEventCallbacks (DeviceInit, &Power);

  WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE (&Attributes, TOUCH);
  Status = WdfDeviceCreate (&DeviceInit, &Attributes, &Device);
  if (!NT_SUCCESS (Status)) {
    return Status;
  }

  Touch         = TouchOf (Device);
  Touch->Device = Device;

  WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE (&Config, WdfIoQueueDispatchParallel);
  Config.EvtIoDeviceControl = TouchControl;
  Status                    = WdfIoQueueCreate (Device, &Config, WDF_NO_OBJECT_ATTRIBUTES, NULL);
  if (!NT_SUCCESS (Status)) {
    return Status;
  }

  WDF_IO_QUEUE_CONFIG_INIT (&Config, WdfIoQueueDispatchManual);
  return WdfIoQueueCreate (Device, &Config, WDF_NO_OBJECT_ATTRIBUTES, &Touch->Reads);
}

NTSTATUS
DriverEntry (
  PDRIVER_OBJECT   DriverObject,
  PUNICODE_STRING  RegistryPath
  )
{
  WDF_DRIVER_CONFIG  Config;

  WDF_DRIVER_CONFIG_INIT (&Config, TouchDeviceAdd);
  return WdfDriverCreate (DriverObject, RegistryPath, WDF_NO_OBJECT_ATTRIBUTES, &Config, WDF_NO_HANDLE);
}
