/*
 * DSDT for Windows on Xiaomi Redmi S2 (ysl, MSM8953), booting from the microSD card.
 *
 * The eMMC controller (0x07824900, SDCC1) is left out on purpose: Windows gets no
 * device for it, so the phone's own partitions cannot be seen or written.
 *
 * Compile: iasl -p dsdt-ysl dsdt-ysl.asl
 * With battery: iasl -I baterai -D BATERAI -p dsdt-ysl-baterai dsdt-ysl.asl
 */
DefinitionBlock ("", "DSDT", 2, "QCOMM ", "MSM8953", 0x00000002)
{
  Scope (\_SB)
  {
    Device (CPU0)
    {
      Name (_HID, "ACPI0007")
      Name (_UID, 0)
    }

    Device (CPU1)
    {
      Name (_HID, "ACPI0007")
      Name (_UID, 1)
    }

    Device (CPU2)
    {
      Name (_HID, "ACPI0007")
      Name (_UID, 2)
    }

    Device (CPU3)
    {
      Name (_HID, "ACPI0007")
      Name (_UID, 3)
    }

    Device (CPU4)
    {
      Name (_HID, "ACPI0007")
      Name (_UID, 4)
    }

    Device (CPU5)
    {
      Name (_HID, "ACPI0007")
      Name (_UID, 5)
    }

    Device (CPU6)
    {
      Name (_HID, "ACPI0007")
      Name (_UID, 6)
    }

    Device (CPU7)
    {
      Name (_HID, "ACPI0007")
      Name (_UID, 7)
    }

    // microSD slot, SDCC2. QCOM24BF is what the inbox sdbus.inf matches on ARM64.
    Device (SDC2)
    {
      Name (_HID, "QCOM24BF")
      Name (_CID, "PNP0D40")
      Name (_UID, One)
      Name (_CCA, Zero)

      Method (_CRS, 0, NotSerialized)
      {
        Name (RBUF, ResourceTemplate ()
        {
          Memory32Fixed (ReadWrite, 0x07864900, 0x00000500)
          Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, ) { 0x0000009D }   // SPI 125
        })
        Return (RBUF)
      }

      // The card holds the running system: declare it as a fixed, non-removable disk.
      Device (SDMM)
      {
        Method (_ADR, 0, NotSerialized)
        {
          Return (Zero)
        }

        Method (_RMV, 0, NotSerialized)
        {
          Return (Zero)
        }
      }

      Method (_STA, 0, NotSerialized)
      {
        Return (0x0F)
      }
    }

    // micro-USB port, DWC3 as an xHCI host for the inbox USBXHCI driver.
    Device (USB0)
    {
      Name (_HID, "PNP0D10")
      Name (_UID, Zero)
      Name (_CCA, Zero)

      Name (_CRS, ResourceTemplate ()
      {
        Memory32Fixed (ReadWrite, 0x07000000, 0x0000C8D0)
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, ) { 0x000000AC }     // SPI 140
      })

      // Bus clocks of the controller in the clock block (enable = bit 0, stopped = bit 31).
      // An access without them hangs the phone. YslUsbDxe leaves them on only when host mode works.
      OperationRegion (GUSB, SystemMemory, 0x0183F000, 0x3C)
      Field (GUSB, DWordAcc, NoLock, Preserve)
      {
        MSTE, 1,
        , 30,
        MSTO, 1,
        Offset (0x38),
        AXIE, 1,
        , 30,
        AXIO, 1
      }

      Method (_STA, 0, NotSerialized)
      {
        If (LAnd (LAnd (MSTE, LNot (MSTO)), LAnd (AXIE, LNot (AXIO))))
        {
          Return (0x0F)
        }

        Return (Zero)
      }
    }

    // Touch screen: FocalTech chip behind BLSP1 QUP3 (I2C). There is no inbox driver for that controller or for the
    // pins, so the driver for this device (alat/sentuh/paket) gets both register blocks and works with them itself.
    Device (TCH0)
    {
      Name (_HID, "YSLT0001")
      Name (_UID, Zero)
      Name (_CCA, Zero)

      Name (_CRS, ResourceTemplate ()
      {
        Memory32Fixed (ReadWrite, 0x078B7000, 0x00001000)     // I2C controller
        Memory32Fixed (ReadWrite, 0x01040000, 0x00002000)     // GPIO64 (reset) and GPIO65 (interrupt)
      })

      // Clocks of the controller. An access without them hangs the phone. YslTouchDxe switches them on.
      OperationRegion (GVOT, SystemMemory, 0x01845004, 0x04)
      Field (GVOT, DWordAcc, NoLock, Preserve)
      {
        , 10,
        AHBE, 1                                               // vote for the bus clock of BLSP1
      }

      OperationRegion (GI2C, SystemMemory, 0x01804020, 0x04)
      Field (GI2C, DWordAcc, NoLock, Preserve)
      {
        I2CE, 1,
        , 30,
        I2CO, 1                                               // 1 = stopped
      }

      Method (_STA, 0, NotSerialized)
      {
        If (LAnd (AHBE, LAnd (I2CE, LNot (I2CO))))
        {
          Return (0x0F)
        }

        Return (Zero)
      }
    }

#ifdef BATERAI
#define SPMI_TABLE 0x0200F800
#define SPMI_READ  0x02C00000
#include "baterai.asl"
#endif
  }
}
