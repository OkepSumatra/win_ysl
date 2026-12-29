"""Berkas milik sendiri yang dipakai uji. Salin menjadi lokal.py (tidak ikut git) dan isi jalurnya.
Files of your own that the tests use. Copy to lokal.py (ignored by git) and fill in the paths."""
BOOT = {      # boot.img Redmi S2 dari ROM yang berbeda; yang pertama harus "utama"      / boot.img files from different ROMs; the first must be "utama"
    "utama": "D:/uji/boot-rom1.img",
    "kedua": "D:/uji/boot-rom2.img",
    "ketiga": "D:/uji/boot-rom3.img",
}
LK2ND = "D:/uji/lk2nd-msm8953.img"      # lk2nd-msm8953.img, untuk memastikan berkas yang salah ditolak      / to check that wrong files are refused
PMOS = "D:/uji/pmos.img"      # image postmarketOS dengan partisi boot dan root ext4, untuk menguji pembaca ext4      / any postmarketOS image, to test the ext4 reader
