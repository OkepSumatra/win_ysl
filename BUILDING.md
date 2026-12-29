# Building

Everything except the full UEFI build runs on a Windows PC. Comments and messages in the sources are in Indonesian.

## Tools

| Tool | Where |
|---|---|
| Python 3.10 or newer, Git for Windows (Git Bash) | on `PATH` |
| [llvm-mingw 20261215](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261215), `ucrt-x86_64` | unpacked to `kompiler/isi/llvm-mingw-20261215-ucrt-x86_64` |
| NuGet package `Microsoft.Windows.WDK.ARM64` 10.0.26100 | unpacked to `wdk/isi` |
| Windows SDK 10.0.26100 and the Visual Studio Build Tools (headers and libraries) | default folders |

The app itself is compiled with the C# compiler that is part of Windows.

## Steps

```bash
bash alat/suara/win/bangun.sh        # audio driver
bash alat/tombol/bangun.sh           # button driver
bash alat/wifi/win/bangun.sh         # Wi-Fi driver
python alat/aplikasi/bangun.py       # WindowsRedmiS2.exe: compiles the start menu, packs drivers, UEFI and menu
```

`alat/sentuh/paket/ysltouch.dll` (touch driver) is included as a binary. Its source is next to it; `alat/sentuh/bangun_driver.sh` builds it on Linux.

## UEFI

`boot-ysl-v15.img` holds the UEFI. It was built from [ishakumari5/edk2-msm](https://github.com/ishakumari5/edk2-msm) at commit `4bb91153` with the port in `alat/`:

1. `alat/ambil_source.sh` fetches the sources on Linux.
2. `alat/buat_port_ysl.py <edk2-msm> <folder>` adds the Redmi S2 port. The second folder holds `TissotEmmcDxe.c` and `TissotKeyDxe.*` from [tissot-woa-msm8953](https://github.com/gbrsaski20/tissot-woa-msm8953). The eMMC driver from there is only used while building and is removed from the finished image.
3. `alat/build_ysl.sh` builds it.
4. Later versions were made by changing the finished image instead of rebuilding it: `alat/tempel_image.py` (ACPI tables, memory map) and `alat/firmware/sisipkan.py` (firmware loader, `alat/firmware/bangun.sh`). `sisipkan.py` can also replace the loader in `boot-ysl-v15.img`.

## Tests

The tests run on the PC and do not need a phone. Copy `alat/lokal.contoh.py` to `alat/lokal.py` and fill in the paths of your own test files.

| Command | What it checks |
|---|---|
| `python alat/bare/uji_dualboot.py <patched> <original> boot-ysl-v15.img` | The menu's real machine code in a small ARM64 interpreter with strict fake hardware |
| `python alat/aplikasi/uji_aplikasi.py` | Patched `boot.img` files, unusual layouts and damaged input |
| `alat/aplikasi/uji_kartu.ps1` (administrator) | The whole SD card process, written to a virtual disk |
| `python alat/firmware/uji_baca.py`, `uji_dxe.py` | The firmware reader, including damaged file systems and failing hardware |
| `uji_tiruan.sh` in each driver folder | The Windows drivers against a fake kernel, radio and router |

Some of them need the firmware of your own phone in `firmware-hp/` and the files `alat/bare/kemas_fw.py` makes from it. Those files belong to the vendor, so they are not in this repository. Please do not upload them.
