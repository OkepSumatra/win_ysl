"""Bangun port ysl di atas tree edk2-msm (onclite) + driver eMMC/tombol dari tissot.
Pakai: python buat_port_ysl.py <edk2-msm> <folder sumber tissot> [--uji]
--uji: driver SD menulis laporan ke RAM lalu me-restart HP (dibaca dengan lk2nd), bukan lanjut boot.
Setiap penggantian wajib cocok tepat; kalau tidak, skrip berhenti."""
import os, re, sys, shutil
from pathlib import Path

root, src = Path(sys.argv[1]), Path(sys.argv[2])
X = root / "Platform/Xiaomi/msm8953"


def rd(p):
    return Path(p).read_bytes().decode("utf-8").replace("\r\n", "\n")


def wr(p, t):
    p = Path(p)
    p.parent.mkdir(parents=True, exist_ok=True)
    if not p.exists() or p.read_bytes() != t.encode("utf-8"):   # isi sama: tanggal tetap, tidak dibuild ulang
        p.write_bytes(t.encode("utf-8"))


def sub(t, a, b, n=1):
    if a not in t and b in t:  # sudah diterapkan
        return t
    assert t.count(a) == n, (t.count(a), a[:90])
    return t.replace(a, b)


def cut(t, start, end):
    i = t.index(start)
    j = t.index(end, i)
    assert t.count(start) == 1, start
    return t[:i] + t[j:]


# ---------------------------------------------------------------- eMMC, read-only
t = rd(src / "TissotEmmcDxe.c")
i = t.index("/* Safety fence for writes.")
j = t.index("#define WRITE_FLOOR_LBA")
j = t.index("\n", j) + 1
t = t[:i] + "/* ysl: this driver is READ-ONLY. No eMMC write command exists in it. */\n" + t[j:]
t = cut(t, "static EFI_STATUS EmmcWrite(", "static EFI_STATUS EmmcBringUp(void)")
i = t.index("static EFI_STATUS EFIAPI BlkWrite(")
j = t.index("static EFI_STATUS EFIAPI BlkFlush(")
t = t[:i] + (
    "static EFI_STATUS EFIAPI BlkWrite(EFI_BLOCK_IO_PROTOCOL *t, UINT32 id, EFI_LBA lba, UINTN size, VOID *buf)\n"
    "{\n  return EFI_WRITE_PROTECTED;\n}\n") + t[j:]
t = re.sub(r"gMedia\.ReadOnly = FALSE;[^\n]*", "gMedia.ReadOnly = TRUE;", t, count=1)
t = sub(t, 'Logf("publish BlockIo (write from LBA %d): %x", (UINT32)WRITE_FLOOR_LBA, (UINT32)s);',
        'Logf("publish BlockIo (READ-ONLY): %x", (UINT32)s);')
t = sub(t, "if (gExt[179] & 7) Switch(179, gExt[179] & ~7u);            /* make sure user area is selected */",
        'if (gExt[179] & 7) { Logf("  user area not selected"); return EFI_DEVICE_ERROR; }')
i = t.index(" *\n * v3: reads are proven")
j = t.index(" * A diagnostic panel is drawn")
t = t[:i] + " *\n * ysl: derived from tissot-woa-msm8953 v4; all write support removed.\n" + t[j:]
t = t.replace("Xiaomi Mi A1 (tissot, MSM8953)", "Xiaomi Redmi S2 (ysl, MSM8953)")
t = t.replace("TISSOT EMMC ", "YSL EMMC ").replace("TissotEmmcDxe", "YslEmmcDxe")
t = sub(t, "secs = E.Ok ? 20 : 20", "secs = E.Ok ? 1 : 10")
t = sub(t, "secs = E.Ok ? 20 : 25", "secs = E.Ok ? 1 : 10")
if "--uji" in sys.argv:
    t = t.replace("secs = E.Ok ? 1 : 10", "secs = 1")
# local names: UefiDriverEntryPoint and AutoGen define the originals
t = sub(t, "EFI_STATUS EFIAPI EfiMain(", "EFI_STATUS EFIAPI YslEmmcEntryPoint(")
for g in ("BlockIo", "DevicePath", "GraphicsOutput"):
    t = re.sub(r"(?m)^EFI_GUID gEfi%sProtocolGuid" % g, "static EFI_GUID gYsl%sGuid" % g, t)
    t = t.replace("gEfi%sProtocolGuid" % g, "gYsl%sGuid" % g)
for bad in ("WRITE_FLOOR", "EmmcWrite", "Idx = n > 1 ? 25", "Switch(179", "ReadOnly = FALSE"):
    assert bad not in t, bad
wr(X / "YslEmmcDxe/YslEmmcDxe.c", t)
wr(X / "YslEmmcDxe/font8x8.inc", rd(src / "font8x8.inc"))
wr(X / "YslEmmcDxe/YslEmmcDxe.inf", """## @file
#  Read-only eMMC (SDCC1) BlockIo driver for Xiaomi Redmi S2 (ysl).
#
#  SPDX-License-Identifier: BSD-2-Clause-Patent
##

[Defines]
  INF_VERSION                    = 0x00010019
  BASE_NAME                      = YslEmmcDxe
  FILE_GUID                      = 3c0d8c56-6a0f-4b0e-9b53-7f2f0f6f5a11
  MODULE_TYPE                    = UEFI_DRIVER
  VERSION_STRING                 = 1.0
  ENTRY_POINT                    = YslEmmcEntryPoint

[Sources]
  YslEmmcDxe.c
  font8x8.inc

[Packages]
  MdePkg/MdePkg.dec

[LibraryClasses]
  UefiDriverEntryPoint

[BuildOptions]
  *_*_AARCH64_CC_FLAGS = -Wno-unused-function -Wno-unused-variable -Wno-unknown-pragmas -Wno-unused-but-set-variable -Wno-builtin-requires-header
""")

# ---------------------------------------------------------------- microSD, read-only (sumber sendiri)
alat = Path(__file__).resolve().parent
def versi (t):                                                    # judul di layar mengikuti nama image: YSL_VERSI=v11
    return t.replace("UEFI v10", "UEFI " + os.environ.get("YSL_VERSI", "v10"))
for n in ("YslSdDxe.c", "YslSdDxe.inf", "font8x8.inc"):
    wr(X / "YslSdDxe" / n, rd(alat / "YslSdDxe" / n))
for n in ("YslUsbDxe.c", "YslUsbDxe.inf", "font8x8.inc"):       # USB host (sumber sendiri)
    wr(X / "YslUsbDxe" / n, versi (rd(alat / "YslUsbDxe" / n)))
for f in sorted((alat / "YslPciDxe").iterdir()):                  # jembatan xHCI <-> XhciDxe, memori antrean tanpa cache
    wr(X / "YslPciDxe" / f.name, rd(f))
if "--uji" in sys.argv:
    t = sub(rd(X / "YslSdDxe/YslSdDxe.c"), "#define YSL_SD_REPORT          0", "#define YSL_SD_REPORT          1")
    wr(X / "YslSdDxe/YslSdDxe.c", t)

# ---------------------------------------------------------------- tombol, layar sentuh, restart dan matikan (sumber sendiri)
for d in ("YslInputDxe", "YslTouchDxe", "YslResetSystemLib"):
    for f in sorted((alat / d).iterdir()):
        if not f.name.startswith("ysl_sentuh"):                   # salinan lama dari uji di VM jangan ikut
            wr(X / d / f.name, versi (rd(f)))
for n in ("ysl_sentuh.c", "ysl_sentuh.h"):                        # satu sumber dengan driver Windows
    wr(X / "YslTouchDxe" / n, rd(alat / "sentuh" / n))

# ---------------------------------------------------------------- platform ysl
d = rd(X / "ysl.dsc")
d = sub(d, "msm8953/onclite.fdf.inc", "msm8953/ysl.fdf.inc")
if "[Components.common]" not in d:
    d = d.rstrip("\n") + """

[Components.common]
  Platform/Xiaomi/msm8953/YslInputDxe/YslInputDxe.inf
  Platform/Xiaomi/msm8953/YslEmmcDxe/YslEmmcDxe.inf
"""
emmc = "  Platform/Xiaomi/msm8953/YslEmmcDxe/YslEmmcDxe.inf\n"
if "YslSdDxe.inf" not in d:
    d = sub(d, emmc, emmc + "  Platform/Xiaomi/msm8953/YslSdDxe/YslSdDxe.inf\n")
d = d.replace("  MdeModulePkg/Bus/Pci/NonDiscoverablePciDeviceDxe/NonDiscoverablePciDeviceDxe.inf\n", "  Platform/Xiaomi/msm8953/YslPciDxe/YslPciDxe.inf\n")
if "YslUsbDxe.inf" not in d:
    sd = "  Platform/Xiaomi/msm8953/YslSdDxe/YslSdDxe.inf\n"
    d = sub(d, sd, sd + """  Platform/Xiaomi/msm8953/YslTouchDxe/YslTouchDxe.inf
  Platform/Xiaomi/msm8953/YslUsbDxe/YslUsbDxe.inf
  Platform/Xiaomi/msm8953/YslPciDxe/YslPciDxe.inf
  MdeModulePkg/Bus/Pci/XhciDxe/XhciDxe.inf
""")
if "YslTouchDxe.inf" not in d:                                    # tree yang sudah pernah dibuat (v9)
    usb = "  Platform/Xiaomi/msm8953/YslUsbDxe/YslUsbDxe.inf\n"
    d = sub(d, usb, "  Platform/Xiaomi/msm8953/YslTouchDxe/YslTouchDxe.inf\n" + usb)
if "YslResetSystemLib" not in d:
    d = d.rstrip("\n") + """

[LibraryClasses.common.DXE_RUNTIME_DRIVER]
  ResetSystemLib|Platform/Xiaomi/msm8953/YslResetSystemLib/YslResetSystemLib.inf
"""
wr(X / "ysl.dsc", d)
f = rd(X / "onclite.fdf.inc")
f = sub(f, "// per-device BSP DXEs\n", """// per-device BSP DXEs
INF Platform/Xiaomi/msm8953/YslInputDxe/YslInputDxe.inf
INF Platform/Xiaomi/msm8953/YslEmmcDxe/YslEmmcDxe.inf
INF Platform/Xiaomi/msm8953/YslSdDxe/YslSdDxe.inf
INF Platform/Xiaomi/msm8953/YslTouchDxe/YslTouchDxe.inf
INF Platform/Xiaomi/msm8953/YslUsbDxe/YslUsbDxe.inf
INF Platform/Xiaomi/msm8953/YslPciDxe/YslPciDxe.inf
INF MdeModulePkg/Bus/Pci/XhciDxe/XhciDxe.inf
INF MdeModulePkg/Bus/Usb/UsbKbDxe/UsbKbDxe.inf
""")
f = sub(f, "Silicon/Qualcomm/msm8953/AcpiTables/DSDT/DSDT.aml", "Platform/Xiaomi/msm8953/AcpiTables/ysl/DSDT.aml")
# GTDT bawaan menunjuk timer memori MSM8916 (0x0B020000, 288/289); di MSM8953 ia ada di 0x0B120000 (39/40).
# Kernel Windows membaca register itu saat awal boot, padahal timer tiap inti sudah cukup: blok itu dibuang.
# MCFG bawaan menunjuk PCIe di 0xF8800000: MSM8953 tidak punya PCIe dan alamat itu RAM.
f = sub(f, "Silicon/Qualcomm/msm8953/AcpiTables/BuiltIn/GTDT.aml", "Platform/Xiaomi/msm8953/AcpiTables/ysl/GTDT.aml")
f = sub(f, "  SECTION RAW = Silicon/Qualcomm/msm8953/AcpiTables/BuiltIn/MCFG.aml\n", "")
wr(X / "ysl.fdf.inc", f)
(X / "AcpiTables/ysl").mkdir(parents=True, exist_ok=True)
shutil.copyfile(src / os.environ.get("YSL_DSDT", "dsdt-ysl.aml"), X / "AcpiTables/ysl/DSDT.aml")
g = bytearray((root / "Silicon/Qualcomm/msm8953/AcpiTables/BuiltIn/GTDT.aml").read_bytes()[:96])
assert g[:4] == b"GTDT" and [int.from_bytes(g[i:i + 4], "little") for i in (48, 56, 64, 72)] == [18, 19, 20, 17]
g[4:8] = (96).to_bytes(4, "little")                              # panjang tanpa blok timer
g[88:96] = bytes(8)                                              # jumlah dan letak timer platform = 0
g[9] = 0
g[9] = -sum(g) & 255
(X / "AcpiTables/ysl/GTDT.aml").write_bytes(g)

# ---------------------------------------------------------------- kode bersama
p = root / "Silicon/Qualcomm/msm8953/Library/PlatformMemoryMapLib/PlatformMemoryMapLib.c"
m = rd(p)
m = sub(m, '{"PMIC ARB SPMI",     0x02000000, 0x00A00000,', '{"PMIC ARB SPMI",     0x02000000, 0x01400000,')
# PHY USB 2.0 (0x79000) dan jembatan busnya (0x7E000), lalu pengendali USB.
periph = '    {"PERIPH_SS",         0x07800000,'
if "USB30" not in m:
    m = sub(m, periph, '''    {"USB PHY",           0x00070000, 0x00010000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
    {"USB30",             0x07000000, 0x00100000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
''' + periph)
# Memori TrustZone/modem: jangan dipetakan sama sekali (setara no-map di Linux).
# Dipetakan sebagai memori biasa, CPU bisa menyentuhnya secara spekulatif dan TZ me-reset HP.
m = sub(m, '0x84000000, 0x0B600000, AddMem,', '0x84000000, 0x0B600000, HobOnlyNoCacheSetting,')
# 224 MiB teratas: di kernel HP ini "System RAM" biasa (/proc/iomem: 8ef00000-ffffffff), jadi diserahkan ke Windows.
m = re.sub(r'\{"TZ & Sec Subsys",   0xF2000000, 0x0E000000, \w+, *MEM_RES, SYS_MEM_CAP, Reserv, UNCACHED_UNBUFFERED_XN\}', '{"RAM Partition 1B",  0xF2000000, 0x0E000000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN}', m)
assert '"RAM Partition 1B",  0xF2000000' in m
# RAM bawah S2 4 GB (node memory dari lk2nd: 0x10000000+0x70000000, 0x80000000+0x80000000).
# lk2nd menaruh device tree di 0x13400000; driver DXE membacanya, jadi harus selalu dipetakan.
awal = '    {"RAM Partition 0A",  0x40000000,'
if "Low RAM 4G A" not in m:
    m = sub(m, awal, '''    {"Low RAM 4G A",      0x10000000, 0x03400000, Mem4G,  SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},
    {"lk2nd Tags & DTB",  0x13400000, 0x00400000, Mem4G,  MEM_RES, SYS_MEM_CAP, Reserv, WRITE_BACK_XN},
    {"Low RAM 4G B",      0x13800000, 0x2C800000, Mem4G,  SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},
''' + awal)
wr(p, m)

p = root / "Platform/RenegadePkg/Library/PlatformBootManagerLib/PlatformBm.c"
b = rd(p)
b = sub(b, """  gBS->LocateHandleBuffer(
      ByProtocol, &gEfiSimpleTextInputExProtocolGuid, NULL, &NoHandles,
      &handles);
  devicehandle = DevicePathFromHandle(handles[1]);
  EfiBootManagerUpdateConsoleVariable(
      ConIn, devicehandle, NULL);""", """  handles   = NULL;
  NoHandles = 0;
  gBS->LocateHandleBuffer(
      ByProtocol, &gEfiSimpleTextInputExProtocolGuid, NULL, &NoHandles,
      &handles);
  // Devices without a keypad driver expose fewer than two handles.
  devicehandle = (NoHandles > 1) ? DevicePathFromHandle(handles[1]) : NULL;
  if (devicehandle != NULL)
    EfiBootManagerUpdateConsoleVariable(
      ConIn, devicehandle, NULL);""")
wr(p, b)
# lk2nd menaruh device tree S2 di 0x13400000. Batas bawah lama (0x40000000) menolaknya,
# sehingga UEFI memakai FDT cadangan "2 GiB" dan RAM bawah tidak terpakai.
p = root / "Silicon/Qualcomm/QcomPkg/Include/Library/FdtParserLib.h"
h = rd(p)
h = sub(h, "FdtAddress >= 0x40000000 && FdtAddress < 0xC0000000", "FdtAddress >= 0x10000000 && FdtAddress < 0xC0000000")
wr(p, h)

# Teks log di layar dipertahankan, jedanya dibuang. DxeCore mencetak 3 baris "DISPATCH" per driver
# (juga di RELEASE) dan tiap baris ditahan 0,85 detik, sehingga boot makan waktu 3 menit.
p = root / "Silicon/Qualcomm/QcomPkg/Library/FrameBufferSerialPortLib/FrameBufferSerialPortLib.c"
h = rd(p)
h = sub(h, """    PetAndDisableWatchdog();
    MicroSecondDelay(50000);
""", """    PetAndDisableWatchdog();   // ysl: no wait, the text stays readable without it
""")
wr(p, h)

# Linux mini ini membuka eMMC ke PC lewat USB (bisa ditulis), jadi tidak boleh ada di image ysl.
p = root / "Platform/Qualcomm/msm8953/msm8953.fdf"
h = rd(p)
h = sub(h, "  INF Platform/EFI_Binaries/Applications/LinuxSimpleMassStorage/LinuxSimpleMassStorage.inf\n",
        "  # ysl: LinuxSimpleMassStorage sengaja tidak dimasukkan\n")
wr(p, h)
print("port ysl selesai")
