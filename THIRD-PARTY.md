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

SimpleInit is part of the UEFI image. You can rebuild the image with your own version of it: [BUILDING.md](BUILDING.md) names the exact sources and scripts.

Register sequences and message formats were learned from the open sources of LK, lk2nd and Linux.

Not included and not covered by any licence here: Windows (downloaded from Microsoft by the user) and the audio, Wi-Fi and calibration firmware (read from the user's own phone).
