    // --------------------------------------------------------------------------------------------------------------
    // Battery and charger inside the PMI8940 power chip (slave 2 on the SPMI bus). Windows has no driver for that bus,
    // so the registers are read here, through the observer channels of the bus arbiter, which cannot write anything.
    // A reading in doubt never becomes a percentage: a wrong low one would make Windows switch the phone off. One bad
    // reading keeps the last good value; after BLIM of them in a row the battery is reported as gone (Windows would show
    // "100 percent" for a battery whose charge is unknown).
    //
    // The including file defines SPMI_TABLE (which channel serves which block) and SPMI_READ (first observer channel).
    // Percentage: the same formula as get_prop_capacity () of Android's qpnp-fg driver.

    Mutex (SPMX, 0)
    Name (SPOK, Zero)                                         // the table has been searched
    Name (CHFG, Ones)                                         // channel of 0x4000, fuel gauge
    Name (CHCG, Ones)                                         // channel of 0x1000, charger
    Name (CHBI, Ones)                                         // channel of 0x1200, battery interface
    Name (CHUS, Ones)                                         // channel of 0x1300, USB power path
    Name (BPCT, Zero)                                         // 1 to 100 percent, 0 = not known
    Name (BPWR, Zero)                                         // 1 = power from outside
    Name (BCHG, Zero)                                         // 1 = charging
    Name (BPLN, Zero)                                         // what Windows was last told about outside power
    Name (BSHN, Zero)                                         // 1 = Windows was last told that there is a battery
    Name (BBAD, Zero)                                         // bad gauge readings in a row
    Name (BLIM, 4)

    Method (SPTB, 1, Serialized)                              // slave and block that channel Arg0 serves
    {
      OperationRegion (SPTR, SystemMemory, SPMI_TABLE + (Arg0 << 2), 0x04)
      Field (SPTR, DWordAcc, NoLock, Preserve) { SPTV, 32 }
      Return ((SPTV >> 8) & 0x0FFF)
    }

    Method (SPRB, 2, Serialized)                              // register Arg1 through channel Arg0, 0x100 = failed
    {
      OperationRegion (SPCH, SystemMemory, SPMI_READ + (Arg0 << 15), 0x20)
      Field (SPCH, DWordAcc, NoLock, Preserve)
      {
        SPCM, 32,
        Offset (0x08),
        SPST, 32,
        Offset (0x18),
        SPRD, 32
      }

      SPCM = 0x08000000 | (Arg1 << 4)                         // extended long read of one byte
      Local0 = 100
      While (Local0 > 0)
      {
        Stall (20)
        Local1 = SPST
        If (Local1 & 0x01)
        {
          If (Local1 & 0x0E) { Return (0x0100) }              // failed, denied or dropped
          Return (SPRD & 0xFF)
        }

        Local0--
      }

      Return (0x0100)
    }

    Method (BTUP, 0, Serialized)                              // read everything again
    {
      If (Acquire (SPMX, 1000)) { Return }

      If (!SPOK)
      {
        Local0 = 0
        While (Local0 < 0x0100)
        {
          Local1 = SPTB (Local0)
          If (Local1 == 0x0240) { If (CHFG == Ones) { CHFG = Local0 } }
          If (Local1 == 0x0210) { If (CHCG == Ones) { CHCG = Local0 } }
          If (Local1 == 0x0212) { If (CHBI == Ones) { CHBI = Local0 } }
          If (Local1 == 0x0213) { If (CHUS == Ones) { CHUS = Local0 } }
          Local0++
        }

        SPOK = One
      }

      Local7 = Zero
      If (CHFG != Ones)
      {
        Local0 = 3
        If (!BPCT) { Local0 = 10 }                            // Windows asks an absent battery only once, so try longer
        While (Local0 > 0)
        {
          Local1 = SPRB (CHFG, 0x09)                          // the gauge keeps its result twice
          Local2 = SPRB (CHFG, 0x0A)
          If ((Local1 == Local2) && (Local1 > 0) && (Local1 < 0x0100))
          {
            Local7 = ((Local1 - 1) * 98 + 126) / 253 + 1
            If (Local1 == 0xFF) { Local7 = 100 }
            Break
          }

          Sleep (2)
          Local0--
        }
      }

      If (Local7)
      {
        BPCT = Local7
        BBAD = Zero
      }
      Else
      {
        If (BBAD < BLIM) { BBAD++ }
        If (BBAD >= BLIM) { BPCT = Zero }
      }

      If ((CHUS != Ones) && (CHBI != Ones))
      {
        Local1 = SPRB (CHUS, 0x10)                            // bit 2 = source found, 1 = too high, 0 = too low
        Local2 = SPRB (CHBI, 0x42)                            // bit 0 = the phone itself feeds the port (OTG)
        If ((Local1 | Local2) < 0x0100)
        {
          Local3 = Zero
          If (((Local1 & 0x07) == 0x04) && ((Local2 & 0x01) == 0)) { Local3 = One }
          BPWR = Local3
        }
      }

      If (CHCG != Ones)
      {
        Local1 = SPRB (CHCG, 0x0E)                            // bits 2 and 1 = charging phase, 0 = none
        If (Local1 < 0x0100)
        {
          Local3 = Zero
          If (Local1 & 0x06) { Local3 = One }
          BCHG = Local3
        }
      }

      If (!BPWR) { BCHG = Zero }
      Release (SPMX)
    }

    Device (ADP1)
    {
      Name (_HID, "ACPI0003")
      Name (_UID, Zero)
      Name (_PCL, Package () { \_SB })

      Method (_STA, 0, Serialized)
      {
        BTUP ()
        If (CHFG == Ones) { Return (Zero) }
        Return (0x0F)
      }

      Method (_PSR, 0, Serialized)
      {
        BTUP ()
        BPLN = BPWR
        Return (BPWR)
      }
    }

    Device (BAT1)
    {
      Name (_HID, EisaId ("PNP0C0A"))
      Name (_UID, One)
      Name (_PCL, Package () { \_SB })

      Method (_STA, 0, Serialized)
      {
        BTUP ()
        If (CHFG == Ones) { Return (Zero) }
        If (BPCT)
        {
          BSHN = One
          Return (0x1F)
        }

        BSHN = Zero
        Return (0x0F)                                         // the slot is there, the battery is not
      }

      Method (_BIF, 0, Serialized)
      {
        Return (Package ()
        {
          Zero,                                               // mW and mWh
          11858,                                              // 3080 mAh at 3.85 V
          11858,
          One,                                                // rechargeable
          3850,
          1186,                                               // warning, 10 percent
          593,                                                // low, 5 percent
          119,                                                // steps of 1 percent
          119,
          "ysl",
          "1",
          "LiP",
          "Xiaomi"
        })
      }

      Method (_BST, 0, Serialized)
      {
        Name (BSTP, Package () { Zero, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF })
        BTUP ()
        If (BPWR != BPLN)                                     // nothing else tells Windows about the cable
        {
          BPLN = BPWR
          Notify (ADP1, 0x80)
        }

        If (BSHN && !BPCT)                                    // let Windows ask _STA again and take the battery away
        {
          BSHN = Zero
          Notify (BAT1, 0x81)
        }

        If (BPCT)
        {
          BSTP [2] = (BPCT * 11858 + 99) / 100                // rounded up: Windows cuts 58.99 down to 58
          If (BCHG) { BSTP [0] = 2 }
          ElseIf (!BPWR) { BSTP [0] = One }
        }

        Return (BSTP)
      }
    }
