# Building

Everything except the full UEFI build runs on a Windows PC. Comments and messages in the sources are in Indonesian.

## Tools

| Tool | Where |
|---|---|
| Python 3.10 or newer, Git for Windows (Git Bash) | on `PATH` |
| [llvm-mingw 20261215](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261215), `ucrt-x86_64` | unpacked to `kompiler/isi/llvm-mingw-20261215-ucrt-x86_64` |
| NuGet package `Microsoft.Windows.WDK.ARM64` 10.0.26100 | unpacked to `wdk/isi` |
| Windows SDK 10.0.26100 and the Visual Studio Build Tools (headers and libraries) | default folders |

The PC app is compiled with the C# compiler that is part of Windows.

The Android app also needs a JDK 17 and the Android SDK with build-tools 34 or newer, `platforms;android-35` and `ndk;27.2.12479018`. Set `JAVA_HOME` and `ANDROID_HOME`, or fill them in in `alat/lokal.py`. Gradle is not used.

## Steps

```bash
bash alat/suara/win/bangun.sh        # audio driver
bash alat/tombol/bangun.sh           # button driver
bash alat/wifi/win/bangun.sh         # Wi-Fi driver
python alat/aplikasi/bangun.py       # WindowsRedmiS2.exe: compiles the start menu, packs drivers, UEFI and menu
python alat/android/bangun.py        # WindowsRedmiS2.apk: fetches wimlib and ntfs-3g, uses the menu and drivers packed by the line above
```

`alat/sentuh/paket/ysltouch.dll` (touch driver) is included as a binary. Its source is next to it; `alat/sentuh/bangun_driver.sh` builds it on Linux.

## UEFI

`boot-ysl-v16.img` holds the UEFI. It was built from [ishakumari5/edk2-msm](https://github.com/ishakumari5/edk2-msm) at commit `4bb91153` with the port in `alat/`:

1. `alat/ambil_source.sh` fetches the sources on Linux.
2. `alat/buat_port_ysl.py <edk2-msm> <folder>` adds the Redmi S2 port. The second folder holds `TissotEmmcDxe.c` and `TissotKeyDxe.*` from [tissot-woa-msm8953](https://github.com/gbrsaski20/tissot-woa-msm8953). The eMMC driver from there is only used while building and is removed from the finished image.
3. `alat/build_ysl.sh` builds it.
4. Later versions were made by changing the finished image instead of rebuilding it: `alat/tempel_image.py` (ACPI tables, memory map) `alat/firmware/sisipkan.py` (firmware loader, `alat/firmware/bangun.sh`) and `alat/pesan/pasang.py` (the screen that explains why Windows did not start, in place of the UEFI Shell, `alat/pesan/bangun.sh`; it also stops SimpleInit from leaving callbacks behind that crashed UEFI when a USB keyboard was plugged in later). `sisipkan.py` can also replace the loader in `boot-ysl-v16.img`.

## Tests

The tests run on the PC and do not need a phone. Copy `alat/lokal.contoh.py` to `alat/lokal.py` and fill in the paths of your own test files.

| Command | What it checks |
|---|---|
| `python alat/bare/uji_dualboot.py <patched> <original> boot-ysl-v16.img` | The menu's real machine code in a small ARM64 interpreter with strict fake hardware |
| `python alat/aplikasi/uji_aplikasi.py` | Patched `boot.img` files, unusual layouts and damaged input |
| `alat/aplikasi/uji_kartu.ps1` (administrator) | The whole SD card process, written to a virtual disk |
| `python alat/firmware/uji_baca.py`, `uji_dxe.py` | The firmware reader, including damaged file systems and failing hardware |
| `python alat/pesan/uji_pesan.py` | The "Windows does not start" screen for every state of the card, as PC code and as the real ARM64 code |
| `python alat/android/uji_esd.py` | Which Windows files the Android app accepts, and the setup answers for other versions and languages |
| `python alat/android/uji_mesin.py` | The Android engine's registry editor, boot menu, partition table and FAT32 writer, read back by Windows' own registry library and compared with a card made by the PC app |
| `python alat/android/uji_citra.py` | The same `boot.img` tests as above, for the Android code |
| `python alat/android/uji_unduh.py` | The Windows download with a server that drops connections or sends wrong data |
| `python alat/android/uji_padat.py`, `uji_perangkat.py` | Compact files and the layer that writes the card; both run on a connected phone without root |
| `alat/android/periksa_kartu.ps1`, `cocokkan_windows.ps1` (administrator) | A card made on the phone, copied to the PC with `ambil_kartu.py`: `chkdsk`, `bcdedit`, `dism`, and every file compared with Microsoft's own list (`uji/daftar_wim.c`): SHA-1, permissions, times, short names, hard links |
| `uji_tiruan.sh` in each driver folder | The Windows drivers against a fake kernel, radio and router |

Some of them need the firmware of your own phone in `firmware-hp/` and the files `alat/bare/kemas_fw.py` makes from it. Those files belong to the vendor, so they are not in this repository. Please do not upload them.
