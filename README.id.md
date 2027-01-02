# Windows 11 di Redmi S2 / Redmi Y2 (ysl)

[English](README.md) | **Bahasa Indonesia**

Windows 11 ARM64 yang berjalan dari kartu microSD di Xiaomi Redmi S2 (Snapdragon 625, MSM8953), berdampingan dengan ROM Android yang sudah terpasang. Setiap kali HP menyala, muncul menu kecil untuk memilih Android atau Windows.

<img src="gambar/menu.png" alt="Menu di HP: Android atau Windows" width="420">

- Windows ada di kartu SD. Yang berubah di HP hanya partisi `boot`, dan bisa dikembalikan dengan memasang lagi `boot.img` asli dari ROM.
- Satu aplikasi menyiapkan semuanya: membuat kartu SD lengkap dengan driver, dan menambahkan menu ke partisi `boot` ROM yang dipakai. Ada versi untuk HP yang sudah di-root, tanpa PC sama sekali, dan ada versi untuk Windows.
- Tidak ada berkas pabrikan yang dibagikan. Firmware suara, Wi-Fi, dan GPU dibaca dari HP itu sendiri setiap kali menyala.

> [!WARNING]
> Ini percobaan, bukan produk jadi. Risiko flash ditanggung sendiri. Simpan dulu salinan `boot.img` asli dari ROM sebelum mulai.

> [!NOTE]
> **Versi 2.3** menambahkan [driver GPU](#driver-gpu-pilihan) sebagai pilihan di kedua aplikasi, dan Remote Desktop jalan dengannya. Sudah dicoba di Redmi S2 dengan RAM 4 GB, di kartu yang sudah berisi Windows. Yang belum pernah dicoba di HP: membuat kartu baru dengan pilihan GPU, varian 3 GB, dan Windows selain 22000.318.
>
> **Masih memakai pratinjau 2.0?** Sebaiknya perbarui. UEFI-nya bisa crash kalau keyboard USB dicolok saat Windows tidak mau jalan. Di aplikasi Android, ketuk **Perbarui menu**; dengan aplikasi PC, buat lagi `boot.img`-nya lalu pasang. Kartu SD Windows-nya tidak perlu dibuat ulang.

## Yang sudah bisa

| | Status |
|---|---|
| Layar sentuh (panel FocalTech), keyboard layar | Bisa |
| Wi-Fi 2,4 GHz, Remote Desktop | Bisa |
| Speaker | Bisa. Mikrofon sudah punya driver tetapi hampir belum diuji |
| Persen baterai | Bisa |
| Tombol volume, tombol power (mematikan dan menyalakan layar) | Bisa |
| USB lewat adaptor OTG | Bisa, sudah dicoba dengan adaptor jaringan USB |
| Restart | Bisa |
| GPU (Adreno 506) | [Pilihan](#driver-gpu-pilihan), percobaan: tampilan, video, Direct3D, dan OpenGL dikerjakan GPU, dan tampil di Task Manager. Masih baru dan baru sedikit diuji |
| Bluetooth, jaringan seluler, telepon, kamera, sensor, sidik jari, colokan headphone, pengatur kecerahan, mode tidur | Belum bisa |

Dicoba di satu HP: RAM 4 GB, chip sentuh FocalTech. Varian 3 GB sudah didukung tetapi baru disimulasikan. Sebagian unit memakai chip sentuh Goodix, dan di sana layar sentuhnya tidak jalan di Windows.

## Yang dibutuhkan

- Redmi S2 / Y2 dengan **bootloader terbuka** dan ROM Android apa pun
- Kartu microSD 32 GB atau lebih. Kartu cepat (A1 atau A2) sangat terasa bedanya. **Semua isinya dihapus**

Lalu salah satu dari ini:

- **Tanpa PC:** Android 8 atau lebih baru yang sudah di-root (Magisk, KernelSU, atau APatch) dan ruang kosong 4,5 GB di HP
- **Dengan PC:** Windows 10 atau 11, pembaca kartu, ruang kosong sekitar 20 GB, dan `fastboot` dari [platform-tools](https://developer.android.com/tools/releases/platform-tools) Google

## Cara memasang di HP yang sudah di-root

<img src="gambar/android-id.png" alt="Aplikasi Android: menu dan kartu SD" width="300">

Pasang `WindowsRedmiS2.apk` dari [Releases](../../releases), buka, lalu izinkan akses root.

1. **Pasang menu.** Aplikasi menyimpan salinan `boot.img` yang sekarang ke `Download/WindowsRedmiS2`, menambahkan menu ke partisi `boot`, lalu membacanya ulang. ROM, kernel, dan root tetap sama. **Lepas menu** mengembalikannya kapan saja.
2. **Buat kartu Windows.** Pasang kartu SD ke HP. Aplikasi mengunduh Windows 11 ARM64 (3,9 GB) langsung dari Microsoft, menguji kartunya, memasang Windows lengkap dengan driver, lalu membaca ulang seluruh kartu. Biasanya 15 sampai 40 menit sesudah unduhan selesai. Aplikasinya boleh ditutup, tetapi HP sebaiknya tetap dicas.
3. **Restart**, lalu pilih Windows. Lihat [Menjalankan Windows](#menjalankan-windows).

Sesudah ganti ROM atau kernel, pasang menunya lagi. Kalau kartunya sudah berisi Windows, **Ganti driver saja** hanya memperbarui driver dan tidak menyentuh yang lain.

### Memakai berkas Windows sendiri

Kalau Windows-nya sudah diunduh sendiri, ketuk **Pakai berkas .esd sendiri** lalu pilih berkasnya. Berkasnya dibaca di tempat, tidak disalin dan tidak diubah. Syaratnya:

- Windows 11 **ARM64**. Nama berkas dari Microsoft biasanya memuat `A64`, misalnya `…CLIENTCONSUMER_RET_A64FRE_en-us.esd`. Berkas `.wim` juga bisa.
- Versi 21H2, 22H2, atau 23H2. Yang sudah terbukti di HP ini baru 22000.318 Pro; untuk versi lain aplikasinya memberi peringatan.
- Windows x64 ditolak, begitu juga 24H2 ke atas: Windows itu memakai instruksi prosesor yang tidak ada di Snapdragon 625.
- Berkasnya disimpan di memori HP, bukan di kartu SD yang akan dihapus.

## Cara memasang dengan PC

Unduh `WindowsRedmiS2.exe` dari [Releases](../../releases). Tidak perlu dipasang. Windows SmartScreen mungkin memberi peringatan karena berkasnya tidak ditandatangani.

### 1. Buat kartu SD

<img src="gambar/kartu-id.png" alt="Aplikasi: buat kartu SD" width="560">

Pasang kartu ke pembaca kartu di PC, pilih kartunya di tab pertama, lalu klik **Buat kartu SD**. Aplikasi mengunduh Windows 11 ARM64 (3,9 GB) langsung dari Microsoft, memasangnya, menambahkan driver, menulis kartu, lalu membacanya ulang. Butuh 40 menit sampai 1,5 jam. HP tidak perlu disambungkan.

Kalau kartunya sudah berisi Windows, **Pasang driver saja** hanya memperbarui driver dan tidak menyentuh yang lain.

### 2. Tambahkan menu ke boot.img

Buka tab kedua, lalu pilih zip ROM atau `boot.img`-nya. Berkas aslinya tidak diubah. Aplikasi menyimpan berkas baru dan menampilkan dua perintah untuk memasangnya:

1. Matikan HP, tahan **Volume bawah + Power** sampai muncul layar fastboot, lalu sambungkan ke PC.
2. Jalankan `fastboot flash boot <berkas baru>`, lalu `fastboot reboot`.

Ulangi langkah ini setiap ganti ROM atau kernel, karena menunya ikut tertimpa.

## Driver GPU (pilihan)

Tanpa driver ini semua gambar di Windows dikerjakan prosesor. Itu tetap jalan, hanya lebih lambat.

1. Centang **Pasang driver GPU** waktu membuat kartu. Untuk kartu yang sudah berisi Windows, centang lalu pilih **Ganti driver saja** (aplikasi Android) atau **Pasang driver saja** (aplikasi PC).
2. Pakai menu dari versi 2.3 atau yang lebih baru: ketuk **Perbarui menu** di aplikasi Android, atau buat lagi `boot.img`-nya dengan aplikasi PC lalu pasang. Firmware GPU dibaca dari HP itu sendiri oleh UEFI di dalamnya. Dengan menu lama, GPU-nya tetap mati.
3. Nyalakan Windows dan biarkan menyala. Sesudah drivernya terpasang, Windows memberi tahu lalu restart sendiri sekali. Baru sesudah itu GPU tampil di Task Manager.

Ini masih percobaan. Kalau dua kali menjatuhkan Windows, drivernya berhenti sendiri dan Windows kembali ke driver layar bawaannya. Untuk melepasnya, jalankan `C:\ysl\driver-gpu\LEPAS-GPU.cmd` di Windows, atau hilangkan centangnya lalu ganti driver lewat aplikasi; cara kedua juga bisa dipakai kalau layar di Windows tetap hitam. Direct3D-nya sampai feature level 10.1, tanpa Vulkan.

## Menjalankan Windows

Pasang kartu SD ke HP lalu nyalakan. Di menu, **Volume** untuk pindah dan **Power** untuk mulai. Penyiapan pertama butuh 15 sampai 30 menit dan HP restart sendiri; pilih Windows lagi kalau menunya muncul. Sesudah itu, menu menjalankan pilihan terakhir setelah 10 detik.

## Kembali seperti semula

Ketuk **Lepas menu** di aplikasi Android, atau pasang `boot.img` asli dari ROM lewat fastboot. Kartu SD bisa diformat seperti kartu biasa.

## Kalau ada masalah

- **"Windows tidak jalan":** UEFI tidak bisa memulai Windows dari kartu SD, dan layarnya menulis sebabnya. Yang paling sering, kartunya belum dibuat. `boot.img` hanya menambahkan menu; Windows-nya ada di kartu SD yang dibuat aplikasi ini. Kalau sebabnya lain, sertakan foto layar itu.
- **Muncul layar galat atau layar hitam di Windows:** tahan Power sampai HP restart, lalu pilih Android. Android tidak terpengaruh.
- **Tidak ada suara atau Wi-Fi:** catatannya ada di `C:\ysl\hasil.txt`, `C:\Windows\Temp\yslsuara.log`, dan `C:\Windows\Temp\yslwifi.log`. Untuk memasang ulang driver, jalankan `C:\ysl\pasang.cmd` sebagai administrator.
- **Driver GPU tidak mau jalan:** catatannya di `C:\Windows\Temp\yslgpu.log`. Yang paling sering, menunya lebih lama dari versi 2.3.
- **"RAM belum didukung":** HP melaporkan susunan memori yang belum dikenal proyek ini, jadi Android yang dijalankan.
- **Aplikasi bilang kartunya palsu atau rusak:** sebagian data yang ditulis tidak kembali saat dibaca. Banyak kartu murah mengaku 32 GB atau lebih padahal isinya jauh lebih kecil. Memformat ulang tidak menolong; pakai kartu asli.
- **Pembuatan kartu gagal:** aplikasi PC menunjukkan letak catatannya. Di aplikasi Android, ketuk **Kirim catatan** di bawah pesan galatnya. Catatannya juga ada di `/data/data/io.github.okepsumatra.winysl/files/status.catatan`.

Sertakan catatan itu saat membuat issue. Isinya bisa memuat nama jaringan Wi-Fi.

## Perlu diketahui

- Windows berjalan dalam **mode uji**, karena itu syarat untuk memuat driver buatan sendiri. Aplikasi menandatangani driver di PC atau HP pemakai sendiri dengan kunci yang dibuat khusus untuk kartu itu dan langsung dihapus.
- Windows Update ditahan di versi yang dipasang (21H2, kecuali memakai berkas sendiri). Versi 24H2 ke atas tidak bisa menyala di prosesor ini.
- Windows bukan bagian dari proyek ini dan butuh lisensinya sendiri.
- Mode tidur dimatikan, karena HP tidak bisa bangun darinya. Tombol power hanya mematikan dan menyalakan layar.

## Cara kerjanya

1. Menunya program kecil yang ditaruh di depan kernel Android di dalam `boot.img`. Untuk Android, HP diserahkan persis seperti semula. Untuk Windows, menu menyalakan daya kartu SD, layar sentuh dan USB, menaikkan kecepatan CPU, lalu menjalankan UEFI.
2. UEFI-nya port dari [edk2-msm](https://github.com/ishakumari5/edk2-msm) dengan driver sendiri untuk kartu SD, USB, layar sentuh, dan restart. UEFI memberi Windows tabel ACPI, termasuk baterai.
3. Tepat sebelum Windows mulai, UEFI membaca firmware suara, Wi-Fi, dan GPU dari partisi HP itu sendiri dan menitipkannya di memori untuk driver Windows. Kode itu tidak memuat satu pun perintah tulis.
4. Driver Windows berbicara langsung dengan prosesor suara dan Wi-Fi. Driver GPU yang opsional terdiri dari driver kernel buatan proyek ini, ditambah Direct3D dan OpenGL dari [Mesa](https://www.mesa3d.org/).

Aplikasi Android memasang Windows dengan [wimlib](https://wimlib.net) dan [ntfs-3g](https://github.com/tuxera/ntfs-3g), yang menulis langsung ke kartu dalam bentuk padat, sama seperti alat Microsoft sendiri. Untuk membangun sendiri, lihat [BUILDING.md](BUILDING.md).

## Terima kasih

[ishakumari5/edk2-msm](https://github.com/ishakumari5/edk2-msm) dan proyek [edk2-porting](https://github.com/edk2-porting/edk2-msm), [TianoCore EDK II](https://github.com/tianocore/edk2), [SimpleInit](https://github.com/BigfootACA/simple-init), [lk2nd](https://github.com/msm8916-mainline/lk2nd), driver Linux [wcn36xx](https://wireless.wiki.kernel.org/en/users/drivers/wcn36xx), [Mesa](https://www.mesa3d.org/) dan driver freedreno-nya, [wimlib](https://wimlib.net), [ntfs-3g](https://github.com/tuxera/ntfs-3g), serta karya Windows-on-ARM untuk [Mi A1](https://github.com/gbrsaski20/tissot-woa-msm8953) dan [Redmi 5A](https://github.com/shuklasubrat/windows-on-riva-msm8917). Lisensi: [THIRD-PARTY.md](THIRD-PARTY.md).

Proyek ini tidak berhubungan dengan Xiaomi, Qualcomm, maupun Microsoft.
