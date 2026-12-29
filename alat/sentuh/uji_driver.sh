#!/bin/bash
# Uji ysltouch.c di VM: bash uji_driver.sh          = semua skenario
#                       bash uji_driver.sh sabotase = rusak kodenya satu per satu, tiap kerusakan harus tertangkap
cd "$(dirname "$0")" || exit 1
W="-std=gnu11 -O1 -g -Wall -Wextra -Wno-unused-function -Wno-unused-variable -Werror -fsanitize=address,undefined -Itiruan"
gcc $W -o uji_driver uji_driver.c ysl_hid.c ysl_sentuh.c || exit 1
if [ "$1" != sabotase ]; then ./uji_driver; exit; fi
./uji_driver > /dev/null || { echo "kode aslinya saja sudah gagal"; exit 1; }
uji() { # nama, berkas, perubahan perl
  local d; d=$(mktemp -d ./sad.XXXX); cp -r uji_driver.c uji_sentuh.c ysltouch.c ysl_hid.c ysl_hid.h ysl_sentuh.c ysl_sentuh.h tiruan "$d"
  perl -0pe "$3" "$2" > "$d/$2"
  if cmp -s "$2" "$d/$2"; then echo "TIDAK BERLAKU  $1"
  elif ! gcc -std=gnu11 -O1 -w -fsanitize=address,undefined -I"$d/tiruan" -o "$d/u" "$d/uji_driver.c" "$d/ysl_hid.c" "$d/ysl_sentuh.c" 2> "$d/err"; then echo "TIDAK JADI     $1"
  elif timeout 60 "$d/u" > "$d/out" 2>&1; then echo "LOLOS          $1"
  else echo "tertangkap     $1 ($(grep -c GAGAL "$d/out") uji)"; fi
  rm -rf ./"$(basename "$d")"
}
satu() {
uji "jari lepas tidak dilaporkan"           ysl_hid.c  's/Out = PutFinger \(Out, &Sent->Contact\[Index\], 0\);\n      Count\+\+;/;/' &
uji "jari lepas dilaporkan masih menempel"  ysl_hid.c  's/&Sent->Contact\[Index\], 0\)/&Sent->Contact[Index], 1)/' &
uji "laporan melebihi sepuluh jari"         ysl_hid.c  's/ && Count < \(int\)YSL_MAX_CONTACTS//' &
uji "X dan Y tertukar"                      ysl_hid.c  's/0x09, 0x30, /0x09, 0x31, /' &
wait
uji "satuan layar salah"                    ysl_hid.c  's/0x46, 0x50, 0x05/0x46, 0x50, 0x06/' &
uji "batas nomor jari kurang"               ysl_hid.c  's/\(Contact Identifier\)     \*\/ \\\n  0x25, 0x09/(Contact Identifier)     *\/ \\\n  0x25, 0x08/' &
uji "scan time dalam milidetik"             ysltouch.c 's/QuadPart \* 10000/QuadPart * 1000/' &
uji "jumlah jari tidak ditulis"             ysl_hid.c  's/Report\[63\] = \(YSL_U8\)Count/Report[63] = 0/' &
wait
uji "laporan dianggap sampai tanpa pembaca" ysltouch.c 's/ && Deliver \(Touch, Report\)\)/ \&\& (Deliver (Touch, Report), 1))/' &
uji "satu kegagalan langsung melepas jari"  ysltouch.c 's/RELEASE_ERRORS        6/RELEASE_ERRORS        1/' &
uji "jari tidak pernah dilepas saat putus"  ysltouch.c 's/RELEASE_ERRORS        6/RELEASE_ERRORS        99999999/' &
uji "chip tidak pernah direset"             ysltouch.c 's/Touch->ErrorRow >= \(ULONG\)RESET_ERRORS << Touch->ResetRow/0/' &
wait
uji "reset tidak makin jarang"              ysltouch.c 's/min \(Touch->ResetRow \+ 1, 6\)/0/' &
uji "bacaan pengaman tidak ada"             ysltouch.c 's/Touch->Idle < SAFETY_POLLS/1/' &
uji "jari tertinggal saat driver berhenti"  ysltouch.c 's/  Tell \(Touch, &Nobody\);\n//' &
uji "register dipetakan dengan cache"       ysltouch.c 's/MmNonCached/MmNonCached + 1/' &
wait
uji "pemetaan tidak dilepas"                ysltouch.c 's/      WdfDeviceUnmapIoSpace[^\n]*\n/      ;\n/' &
uji "daftar register tidak diperiksa"       ysltouch.c 's/return STATUS_DEVICE_CONFIGURATION_ERROR/;/' &
uji "timer hanya dipasang sekali"           ysltouch.c 's/while \(SetWaitableTimer \(Touch->Timer, &Due, 0, NULL, NULL, FALSE\) &&/SetWaitableTimer (Touch->Timer, &Due, 0, NULL, NULL, FALSE); while (/' &
uji "fitur mengaku lima jari"               ysltouch.c 's/YSL_REPORT_MAXIMUM, YSL_MAX_CONTACTS \}/YSL_REPORT_MAXIMUM, 5 }/' &
wait
uji "bukan driver penyaring"                ysltouch.c 's/  WdfFdoInitSetFilter \(DeviceInit\);[^\n]*\n//' &
uji "sisa sentuhan lama sesudah bangun"     ysltouch.c 's/      CloseHandle \(Touch->Timer\)|  Touch->Timer = NULL;//g; s/    CloseHandle \(Touch->Timer\);\n//' &
uji "registry ditulis terus-menerus"        ysltouch.c 's/HEALTH_POLLS          1250/HEALTH_POLLS          1/' &
uji "kunci registry dibuka penuh"           ysltouch.c 's/KEY_READ \| KEY_SET_VALUE/15/' &
wait
}
satu | sort | tee sad.txt
echo "HASIL SABOTASE DRIVER: $(grep -c ^tertangkap sad.txt) dari $(wc -l < sad.txt) tertangkap"
