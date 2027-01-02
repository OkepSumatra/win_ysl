# Windows 11 on the Redmi S2 / Redmi Y2 (ysl)

**English** | [Bahasa Indonesia](README.id.md)

Windows 11 ARM64 running from the microSD card of a Xiaomi Redmi S2 (Snapdragon 625, MSM8953), next to the Android ROM you already have. A small menu lets you choose Android or Windows every time the phone starts.

<img src="gambar/menu.png" alt="Start menu on the phone: Android or Windows" width="420">

- Windows lives on the SD card. The only thing changed on the phone is the `boot` partition, and flashing your ROM's own `boot.img` undoes that.
- One app prepares everything: it creates the SD card with all drivers, and adds the menu to the `boot` partition of your ROM. There is one for a rooted phone, which needs no PC at all, and one for Windows.
- No vendor files are shipped. The audio, Wi-Fi and GPU firmware is read from your own phone every time it starts.

> [!WARNING]
> This is an experiment, not a finished product. You flash your phone at your own risk. Keep a copy of your ROM's original `boot.img` before you start.

> [!NOTE]
> **Version 2.3** adds the [GPU driver](#gpu-driver-optional) as an option in both apps, and Remote Desktop works with it. Tried on a Redmi S2 with 4 GB RAM, on a card that already held Windows. Not tried on a phone yet: creating a new card with the GPU option, the 3 GB model, and Windows versions other than 22000.318.
>
> **Coming from the 2.0 preview?** Please update. Its UEFI could crash when a USB keyboard was plugged in while Windows was not starting. In the Android app, tap **Update the menu**; with the PC app, create and flash the `boot.img` again. Your Windows SD card can stay as it is.

## What works

| | Status |
|---|---|
| Touch screen (FocalTech panel), on-screen keyboard | Works |
| Wi-Fi 2.4 GHz, Remote Desktop | Works |
| Speaker | Works. The microphone has a driver but has hardly been tested |
| Battery level | Works |
| Volume buttons, power button (turns the screen on and off) | Works |
| USB through an OTG adapter | Works, tested with a USB network adapter |
| Restart | Works |
| GPU (Adreno 506) | [Optional](#gpu-driver-optional), experimental: the GPU draws the desktop, video, Direct3D and OpenGL, and shows up in Task Manager. New and only lightly tested |
| Bluetooth, mobile network, calls, cameras, sensors, fingerprint reader, headphone jack, brightness slider, sleep | Do not work |

Tested on one phone: 4 GB RAM, FocalTech touch controller. The 3 GB model is supported by design but has only been simulated. Some units have a Goodix touch controller, and touch will not work in Windows on those.

## What you need

- A Redmi S2 / Y2 with an **unlocked bootloader** and any Android ROM
- A microSD card of 32 GB or more. A fast one (A1 or A2) makes a big difference. **Everything on it is erased**

Then one of these:

- **Without a PC:** Android 8 or newer with root (Magisk, KernelSU or APatch) and 4.5 GB of free storage
- **With a PC:** Windows 10 or 11, a card reader, about 20 GB of free space, and `fastboot` from Google's [platform-tools](https://developer.android.com/tools/releases/platform-tools)

## Installation on a rooted phone

<img src="gambar/android-en.png" alt="Android app: menu and SD card" width="300">

Install `WindowsRedmiS2.apk` from [Releases](../../releases), open it and allow root access.

1. **Install the menu.** The app copies the current `boot.img` to `Download/WindowsRedmiS2`, adds the menu to the `boot` partition and reads it back. ROM, kernel and root stay as they are. **Remove the menu** undoes it at any time.
2. **Create the Windows card.** Put the SD card in the phone. The app downloads Windows 11 ARM64 (3.9 GB) straight from Microsoft, tests the card, installs Windows on it with all drivers, and reads the whole card back. This usually takes 15 to 40 minutes after the download. You can close the app meanwhile, but keep the phone charging.
3. **Restart** and choose Windows, see [Start Windows](#start-windows).

After changing the ROM or kernel, install the menu again. If the card already holds Windows, **Replace the drivers only** updates the drivers and leaves everything else alone.

### Using your own Windows file

If you already downloaded Windows yourself, tap **Use your own .esd file** and choose it. The file is read where it is; it is not copied or changed. It has to be:

- Windows 11 **ARM64**. Microsoft's file names usually contain `A64`, for example `…CLIENTCONSUMER_RET_A64FRE_en-us.esd`. A `.wim` file works too.
- Version 21H2, 22H2 or 23H2. Only 22000.318 Pro has been proven on this phone so far; the app warns you about any other version.
- Windows x64 is refused, and so is 24H2 or newer: it uses processor instructions the Snapdragon 625 does not have.
- Stored on the phone itself, not on the SD card that is about to be erased.

## Installation with a PC

Download `WindowsRedmiS2.exe` from [Releases](../../releases). It needs no installation. Windows SmartScreen may warn because the file is not signed.

### 1. Create the SD card

<img src="gambar/kartu-en.png" alt="App: create the SD card" width="560">

Put the card in the PC's card reader, choose it in the first tab and click **Create SD card**. The app downloads Windows 11 ARM64 (3.9 GB) straight from Microsoft, installs it, adds the drivers, writes the card and reads it back. This takes 40 minutes to 1.5 hours. The phone is not needed.

If the card already holds Windows, **Install drivers only** updates the drivers and leaves everything else alone.

### 2. Add the menu to your boot.img

Open the second tab and choose the zip of your ROM, or its `boot.img`. The original is not changed. The app saves a new file and shows the two commands to flash it:

1. Turn the phone off, hold **Volume down + Power** until the fastboot screen appears, and connect it to the PC.
2. Run `fastboot flash boot <the new file>`, then `fastboot reboot`.

Repeat this step whenever you change the ROM or kernel, because that overwrites the menu.

## GPU driver (optional)

Without this driver Windows draws everything with the processor. That works, but it is slower.

1. Tick **Install the GPU driver** when you create the card. For a card that already holds Windows, tick it and choose **Replace the drivers only** (Android app) or **Install drivers only** (PC app).
2. Use the menu of version 2.3 or newer: tap **Update the menu** in the Android app, or create and flash the `boot.img` again with the PC app. The GPU firmware is read from your own phone by the UEFI in there. An older menu leaves the GPU off.
3. Start Windows and leave it on. When the driver is installed, Windows says so and restarts by itself once. Only then does the GPU appear in Task Manager.

It is experimental. If it brings Windows down twice, it stays off and Windows goes back to its own display driver. To remove it, run `C:\ysl\driver-gpu\LEPAS-GPU.cmd` in Windows, or untick the box and replace the drivers with the app, which also works when the screen in Windows stays black. Direct3D goes up to feature level 10.1; there is no Vulkan.

## Start Windows

Put the SD card in the phone and turn it on. In the menu, **Volume** moves and **Power** starts. The first setup takes 15 to 30 minutes and restarts the phone by itself; choose Windows again if the menu appears. After that the menu starts your last choice after 10 seconds.

## Going back

Tap **Remove the menu** in the Android app, or flash your ROM's original `boot.img` with fastboot. The SD card can be formatted like any other card.

## If something goes wrong

- **"Windows tidak jalan" (Windows does not start):** UEFI could not start Windows from the SD card, and the screen says why. Most often the card has not been created yet. The `boot.img` only adds the menu; Windows itself lives on the SD card that this app creates. If the reason is something else, attach a photo of that screen.
- **The screen shows an error or stays black in Windows:** hold Power until the phone restarts and choose Android. Android is not affected.
- **No sound or Wi-Fi:** the logs are `C:\ysl\hasil.txt`, `C:\Windows\Temp\yslsuara.log` and `C:\Windows\Temp\yslwifi.log`. To install the drivers again, run `C:\ysl\pasang.cmd` as administrator.
- **The GPU driver does not start:** the log is `C:\Windows\Temp\yslgpu.log`. Most often the menu is older than version 2.3.
- **"RAM belum didukung":** the phone reports a memory layout this project does not know, so it starts Android instead.
- **The app says the card is fake or damaged:** part of what was written to the card did not come back. Many cheap cards claim 32 GB or more but hold far less. Reformatting does not help; use a genuine card.
- **Creating the card fails:** the PC app shows where its log is. In the Android app, tap **Send the log** under the error message. The log is also in `/data/data/io.github.okepsumatra.winysl/files/status.catatan`.

Please attach the logs when you open an issue. They can contain the name of your Wi-Fi network.

## Good to know

- Windows runs in **test mode**, which it needs to load self-made drivers. The app signs the drivers on your own PC or phone with a key that is created for your card and deleted right away.
- Windows Update is held at the version you installed (21H2 unless you used your own file). Version 24H2 and later cannot start on this processor.
- Windows is not part of this project and needs its own licence.
- Sleep is turned off, because the phone cannot wake from it. The power button only switches the screen.

## How it works

1. The menu is a small program placed in front of the Android kernel inside `boot.img`. For Android it hands the phone over exactly as it found it. For Windows it turns on the supplies for the SD card, touch and USB, raises the CPU clock, and starts UEFI.
2. UEFI is a port of [edk2-msm](https://github.com/ishakumari5/edk2-msm) with its own drivers for the SD card, USB, touch and restart. It gives Windows the ACPI tables, including the battery.
3. Just before Windows starts, UEFI reads the audio, Wi-Fi and GPU firmware from the phone's own partitions and leaves it in memory for the Windows drivers. That code contains no write command.
4. The Windows drivers talk to the audio and Wi-Fi processors directly. The optional GPU driver consists of a kernel driver written for this project and Direct3D and OpenGL from [Mesa](https://www.mesa3d.org/).

The Android app installs Windows with [wimlib](https://wimlib.net) and [ntfs-3g](https://github.com/tuxera/ntfs-3g), which write to the card directly, in the same compact form as Microsoft's own tool. See [BUILDING.md](BUILDING.md) to build it yourself. Comments in the source code are in Indonesian.

## Credits

[ishakumari5/edk2-msm](https://github.com/ishakumari5/edk2-msm) and the [edk2-porting](https://github.com/edk2-porting/edk2-msm) project, [TianoCore EDK II](https://github.com/tianocore/edk2), [SimpleInit](https://github.com/BigfootACA/simple-init), [lk2nd](https://github.com/msm8916-mainline/lk2nd), the Linux [wcn36xx](https://wireless.wiki.kernel.org/en/users/drivers/wcn36xx) driver, [Mesa](https://www.mesa3d.org/) and its freedreno driver, [wimlib](https://wimlib.net), [ntfs-3g](https://github.com/tuxera/ntfs-3g), and the Windows-on-ARM work for the [Mi A1](https://github.com/gbrsaski20/tissot-woa-msm8953) and [Redmi 5A](https://github.com/shuklasubrat/windows-on-riva-msm8917). Licences: [THIRD-PARTY.md](THIRD-PARTY.md).

This project is not affiliated with Xiaomi, Qualcomm or Microsoft.
