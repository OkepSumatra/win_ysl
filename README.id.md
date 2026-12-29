# Windows 11 di Redmi S2 / Redmi Y2 (ysl)

[English](README.md) | **Bahasa Indonesia**

Windows 11 ARM64 yang berjalan dari kartu microSD di Xiaomi Redmi S2 (Snapdragon 625, MSM8953), berdampingan dengan ROM Android yang sudah terpasang. Setiap kali HP menyala, muncul menu kecil untuk memilih Android atau Windows.

<img src="gambar/menu.png" alt="Menu di HP: Android atau Windows" width="420">

- Windows ada di kartu SD. Yang berubah di HP hanya partisi `boot`, dan bisa dikembalikan dengan memasang lagi `boot.img` asli dari ROM.
- Satu aplikasi Windows menyiapkan semuanya di PC: membuat kartu SD lengkap dengan driver, dan menambahkan menu ke `boot.img` ROM yang dipakai.
- Tidak ada berkas pabrikan yang dibagikan. Firmware suara dan Wi-Fi dibaca dari HP itu sendiri setiap kali menyala.

> [!WARNING]
> Ini percobaan, bukan produk jadi. Risiko flash ditanggung sendiri. Simpan dulu salinan `boot.img` asli dari ROM sebelum mulai.

> [!NOTE]
> **Versi 2.0 masih pratinjau.** Kemampuan di tabel di bawah sudah terbukti di HP sungguhan dengan versi sebelumnya. Bagian yang baru sejauh ini hanya diuji di PC: kartu SD buatan aplikasi, firmware yang dibaca dari HP, dan varian 3 GB. Rilis pertama terbit setelah semuanya dicoba di HP.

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
| GPU (Adreno 506) | Tidak ada driver. Tampilan digambar CPU, jadi video dan game lambat |
| Bluetooth, jaringan seluler, telepon, kamera, sensor, sidik jari, colokan headphone, pengatur kecerahan, mode tidur | Belum bisa |

Dicoba di satu HP: RAM 4 GB, chip sentuh FocalTech. Varian 3 GB sudah didukung tetapi baru disimulasikan. Sebagian unit memakai chip sentuh Goodix, dan di sana layar sentuhnya tidak jalan di Windows.

## Yang dibutuhkan

- Redmi S2 / Y2 dengan **bootloader terbuka** dan ROM Android apa pun
- Kartu microSD 32 GB atau lebih. Kartu cepat (A1 atau A2) sangat terasa bedanya. **Semua isinya dihapus**
- PC Windows 10 atau 11 dengan pembaca kartu, ruang kosong sekitar 20 GB
- `fastboot` dari [platform-tools](https://developer.android.com/tools/releases/platform-tools) Google

## Cara memasang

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

### 3. Jalankan Windows

Pasang kartu SD ke HP lalu nyalakan. Di menu, **Volume** untuk pindah dan **Power** untuk mulai. Penyiapan pertama butuh 15 sampai 30 menit dan HP restart sendiri; pilih Windows lagi kalau menunya muncul. Sesudah itu, menu menjalankan pilihan terakhir setelah 10 detik.

## Kembali seperti semula

Pasang `boot.img` asli dari ROM dengan cara yang sama. Kartu SD bisa diformat seperti kartu biasa.

## Kalau ada masalah

- **Muncul layar galat atau layar hitam di Windows:** tahan Power sampai HP restart, lalu pilih Android. Android tidak terpengaruh.
- **Tidak ada suara atau Wi-Fi:** catatannya ada di `C:\ysl\hasil.txt`, `C:\Windows\Temp\yslsuara.log`, dan `C:\Windows\Temp\yslwifi.log`. Untuk memasang ulang driver, jalankan `C:\ysl\pasang.cmd` sebagai administrator.
- **"RAM belum didukung":** HP melaporkan susunan memori yang belum dikenal proyek ini, jadi Android yang dijalankan.
- **Pembuatan kartu gagal:** aplikasi menunjukkan letak catatannya.

Sertakan catatan itu saat membuat issue. Isinya bisa memuat nama jaringan Wi-Fi.

## Perlu diketahui

- Windows berjalan dalam **mode uji**, karena itu syarat untuk memuat driver buatan sendiri. Aplikasi menandatangani driver di PC pemakai dengan kunci yang dibuat khusus untuk kartu itu dan langsung dihapus.
- Windows Update ditahan di versi 21H2. Versi yang lebih baru (24H2 ke atas) tidak bisa menyala di prosesor ini.
- Windows bukan bagian dari proyek ini dan butuh lisensinya sendiri.
- Mode tidur dimatikan, karena HP tidak bisa bangun darinya. Tombol power hanya mematikan dan menyalakan layar.

## Cara kerjanya

1. Menunya program kecil yang ditaruh di depan kernel Android di dalam `boot.img`. Untuk Android, HP diserahkan persis seperti semula. Untuk Windows, menu menyalakan daya kartu SD, layar sentuh dan USB, menaikkan kecepatan CPU, lalu menjalankan UEFI.
2. UEFI-nya port dari [edk2-msm](https://github.com/ishakumari5/edk2-msm) dengan driver sendiri untuk kartu SD, USB, layar sentuh, dan restart. UEFI memberi Windows tabel ACPI, termasuk baterai.
3. Tepat sebelum Windows mulai, UEFI membaca firmware suara dan Wi-Fi dari partisi HP itu sendiri dan menitipkannya di memori untuk driver Windows. Kode itu tidak memuat satu pun perintah tulis.
4. Driver Windows berbicara langsung dengan prosesor suara dan Wi-Fi.

Untuk membangun sendiri, lihat [BUILDING.md](BUILDING.md).

## Terima kasih

[ishakumari5/edk2-msm](https://github.com/ishakumari5/edk2-msm) dan proyek [edk2-porting](https://github.com/edk2-porting/edk2-msm), [TianoCore EDK II](https://github.com/tianocore/edk2), [SimpleInit](https://github.com/BigfootACA/simple-init), [lk2nd](https://github.com/msm8916-mainline/lk2nd), driver Linux [wcn36xx](https://wireless.wiki.kernel.org/en/users/drivers/wcn36xx), serta karya Windows-on-ARM untuk [Mi A1](https://github.com/gbrsaski20/tissot-woa-msm8953) dan [Redmi 5A](https://github.com/shuklasubrat/windows-on-riva-msm8917). Lisensi: [THIRD-PARTY.md](THIRD-PARTY.md).

Proyek ini tidak berhubungan dengan Xiaomi, Qualcomm, maupun Microsoft.
