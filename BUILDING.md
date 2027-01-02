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
python alat/aplikasi/bangun.py       # WindowsRedmiS2.exe: compiles the start menu, packs drivers, UEFI and menu. Build the GPU driver first, see below
python alat/android/bangun.py        # WindowsRedmiS2.apk: fetches wimlib and ntfs-3g, uses the menu and drivers packed by the line above
```

`alat/sentuh/paket/ysltouch.dll` (touch driver) is included as a binary. Its source is next to it; `alat/sentuh/bangun_driver.sh` builds it on Linux.

## UEFI

`boot-ysl-v17.img` holds the UEFI. It was built from [ishakumari5/edk2-msm](https://github.com/ishakumari5/edk2-msm) at commit `4bb91153` with the port in `alat/`:

1. `alat/ambil_source.sh` fetches the sources on Linux.
2. `alat/buat_port_ysl.py <edk2-msm> <folder>` adds the Redmi S2 port. The second folder holds `TissotEmmcDxe.c` and `TissotKeyDxe.*` from [tissot-woa-msm8953](https://github.com/gbrsaski20/tissot-woa-msm8953). The eMMC driver from there is only used while building and is removed from the finished image.
3. `alat/build_ysl.sh` builds it.
4. Later versions were made by changing the finished image instead of rebuilding it: `alat/tempel_image.py` (ACPI tables, memory map) `alat/firmware/sisipkan.py` (firmware loader, `alat/firmware/bangun.sh`) and `alat/pesan/pasang.py` (the screen that explains why Windows did not start, in place of the UEFI Shell, `alat/pesan/bangun.sh`; it also stops SimpleInit from leaving callbacks behind that crashed UEFI when a USB keyboard was plugged in later). `sisipkan.py` can also replace the loader in `boot-ysl-v17.img`. Version 17 differs from 16 only in that loader: it also reads the GPU firmware from the `vendor` partition.

## GPU (experimental)

The Adreno 506 driver has two parts: a WDDM 2.0 kernel display driver in `alat/gpu/win/` (built to `yslgpu.sys`), and a user-mode Direct3D and OpenGL driver built from Mesa's freedreno (a5xx) driver.

1. Download the **Mesa 25.0.7** source and unpack it to `gpu-bahan/mesa`.
2. `python alat/gpu/mesa/pasang.py gpu-bahan/mesa` applies the changes in `alat/gpu/mesa/` to that tree: the join-marker fix for the A506 GPU hang, Direct3D feature level 10.1 with MSAA, the WDDM 2.0 paging and two-queue handling, the texture-LOD fix and the rest.
3. Build the user-mode driver with meson and the llvm-mingw toolchain: `bash alat/gpu/mesa/setel.sh` then `bash alat/gpu/mesa/kemas.sh`. They expect meson cross files for `aarch64-w64-mingw32` (and x86/x64 for emulated apps), in the same spirit as the other drivers' build scripts.
4. `bash alat/gpu/win/bangun.sh` builds `yslgpu.sys` (WDDM 2.0 by default, `WDDM=12` for 1.2).
5. `python alat/aplikasi/bangun.py` packs all of it into the app, together with the extra ACPI table that tells Windows where the GPU is (`alat/gpu/ssdt_gpu.py`). The app signs the files when they are placed on a card.

To try the driver without the app, `bash alat/gpu/win/bungkus.sh` signs it with your own certificate and `bash alat/gpu/pasang/susun.sh` collects everything into an installer; `PASANG-GPU.cmd` and `LEPAS-GPU.cmd` install and remove it on the phone.

The driver contains no firmware. UEFI v17 and later hand over `a530_pm4.fw`, `a530_pfp.fw`, `a506_zap.mdt` and `a506_zap.b02` from the phone's own `vendor` partition. If that is not possible, the driver looks for the same four files in `C:\Windows\System32\yslgpu`; the Android app puts them there from `/vendor/firmware`. `alat/firmware/uji_hp.c` is a test driver that runs the same reader inside Windows, so a phone can be checked without flashing anything.

This driver is new and has only been tested briefly. It draws the desktop, runs Direct3D and OpenGL and shows up in Task Manager, but expect rough edges. Test mode must be on, as for the other drivers.

## Tests

The tests run on the PC and do not need a phone. Copy `alat/lokal.contoh.py` to `alat/lokal.py` and fill in the paths of your own test files.

| Command | What it checks |
|---|---|
| `python alat/bare/uji_dualboot.py <patched> <original> boot-ysl-v17.img` | The menu's real machine code in a small ARM64 interpreter with strict fake hardware |
| `python alat/aplikasi/uji_aplikasi.py` | Patched `boot.img` files, unusual layouts and damaged input |
| `alat/aplikasi/uji_kartu.ps1` (administrator) | The whole SD card process, written to a virtual disk |
| `python alat/firmware/uji_baca.py`, `uji_dxe.py` | The firmware reader, including damaged file systems and failing hardware |
| `python alat/pesan/uji_pesan.py` | The "Windows does not start" screen for every state of the card, as PC code and as the real ARM64 code |
| `python alat/android/uji_esd.py` | Which Windows files the Android app accepts, and the setup answers for other versions and languages |
| `python alat/android/uji_mesin.py` | The Android engine's registry editor, boot menu, partition table and FAT32 writer, read back by Windows' own registry library and compared with a card made by the PC app |
| `python alat/android/uji_citra.py` | The same `boot.img` tests as above, for the Android code |
| `python alat/android/uji_unduh.py` | The Windows download with a server that drops connections or sends wrong data |
| `python alat/android/uji_palsu.py` | The layer that writes the card, on the PC: simulated good, fake and damaged cards, and random reads and writes |
| `python alat/android/uji_lzma.py` | The unpacker for the GPU package in both apps, against Python's own, with the real package, random data and damaged files |
| `python alat/android/uji_padat.py`, `uji_perangkat.py` | Compact files and the layer that writes the card; both run on a connected phone without root |
| `alat/android/periksa_kartu.ps1`, `cocokkan_windows.ps1` (administrator) | A card made on the phone, copied to the PC with `ambil_kartu.py`: `chkdsk`, `bcdedit`, `dism`, and every file compared with Microsoft's own list (`uji/daftar_wim.c`): SHA-1, permissions, times, short names, hard links |
| `uji_tiruan.sh` in each driver folder | The Windows drivers against a fake kernel, radio and router |

Some of them need the firmware of your own phone in `firmware-hp/` and the files `alat/bare/kemas_fw.py` makes from it. Those files belong to the vendor, so they are not in this repository. Please do not upload them.
