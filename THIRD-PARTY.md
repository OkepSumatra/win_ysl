# Third-party components

The code written for this project is under the [BSD-2-Clause-Patent licence](LICENSE). It builds on the following work.

| Component | Used in | Licence |
|---|---|---|
| [TianoCore EDK II](https://github.com/tianocore/edk2) and edk2-platforms | UEFI image; `alat/YslPciDxe` is derived from `NonDiscoverablePciDeviceDxe` | BSD-2-Clause-Patent |
| [ishakumari5/edk2-msm](https://github.com/ishakumari5/edk2-msm), [edk2-porting/edk2-msm](https://github.com/edk2-porting/edk2-msm) | UEFI image | BSD-2-Clause |
| KernelErrataPatcher (part of edk2-msm) | UEFI image | MIT |
| [SimpleInit](https://github.com/BigfootACA/simple-init) at commit `29e06280` | UEFI image, unmodified | LGPL-3.0 |
| `TissotKeyDxe` from [tissot-woa-msm8953](https://github.com/gbrsaski20/tissot-woa-msm8953) | UEFI image; `alat/YslInputDxe` is derived from it | BSD-2-Clause-Patent |
| `hal.h` of the Linux wcn36xx driver, copyright (c) 2013 Eugene Krasnikov | `alat/wifi/hal_wcn36xx.h`, Wi-Fi driver | ISC |
| [font8x8](https://github.com/dhepper/font8x8) | start menu, UEFI drivers | public domain |
| [Mesa](https://www.mesa3d.org/) 25.0.7, its freedreno driver for Adreno (a5xx) | the user-mode Direct3D and OpenGL GPU driver; `alat/gpu/mesa/` patches a copy of this tree | MIT and compatible; all notices are in [`alat/gpu/mesa/LISENSI-MESA.txt`](alat/gpu/mesa/LISENSI-MESA.txt), which is also placed on the card |

The optional GPU kernel driver, `yslgpu.sys`, is a separate program under the **GPL-2.0-only**: its register sequences follow the Linux `msm` driver. Its complete source is `alat/gpu/a506.c`, `a506.h`, `a5xx_reg.h` and `alat/gpu/win/`, together with `alat/inti/` and `alat/firmware/baca_fw.h`, in the repository at the tag of the release. Both apps only carry it as a file to copy to the SD card.

The Android app also contains a separate program, `libmesin.so`, that runs as root and writes the SD card. It is built from:

| Component | Licence |
|---|---|
| [wimlib 1.14.5](https://wimlib.net/downloads/wimlib-1.14.5.tar.gz), copyright (c) Eric Biggers, with the changes in `alat/android/mesin/tambalan.py` | LGPL-3.0-or-later |
| [libntfs-3g 2026.12.17](https://tuxera.com/opensource/ntfs-3g_ntfsprogs-2026.12.17.tgz), copyright (c) Tuxera Inc. and others | LGPL-2.0-or-later |
| `mkntfs` from the same package | GPL-2.0-or-later |
| the files in `alat/android/mesin/` | BSD-2-Clause-Patent |

As a whole, `libmesin.so` is therefore distributed under the **GPL-3.0-or-later**. Its complete source is the two archives linked above, unmodified, plus `alat/android/mesin/` and the build script `alat/android/bangun_mesin.py`, which checks the archives by SHA-256. A copy of all of it is attached to every release that contains the app.

SimpleInit is part of the UEFI image. You can rebuild the image with your own version of it: [BUILDING.md](BUILDING.md) names the exact sources and scripts.

Register sequences and message formats were learned from the open sources of LK, lk2nd, Linux and Mesa's freedreno driver.

Not included and not covered by any licence here: Windows (downloaded from Microsoft by the user) and the audio, Wi-Fi, GPU and calibration firmware (read from the user's own phone).
