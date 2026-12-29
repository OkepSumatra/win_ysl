#!/bin/bash
# Uji ysl_sentuh.c di VM: bash uji_sentuh.sh          = semua skenario
#                         bash uji_sentuh.sh sabotase = rusak kodenya satu per satu, tiap kerusakan harus tertangkap
cd "$(dirname "$0")" || exit 1
W="-std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined"
gcc $W -o uji_sentuh uji_sentuh.c ysl_sentuh.c || exit 1
if [ "$1" != sabotase ]; then ./uji_sentuh; exit; fi
./uji_sentuh > /dev/null || { echo "kode aslinya saja sudah gagal"; exit 1; }
uji() {
  local d; d=$(mktemp -d ./sab.XXXX); cp uji_sentuh.c ysl_sentuh.h "$d"
  perl -0pe "$2" ysl_sentuh.c > "$d/ysl_sentuh.c"
  if cmp -s ysl_sentuh.c "$d/ysl_sentuh.c"; then echo "TIDAK BERLAKU  $1"
  elif ! gcc -std=c11 -O1 -w -o "$d/u" "$d/uji_sentuh.c" "$d/ysl_sentuh.c" 2> /dev/null; then echo "TIDAK JADI     $1"
  elif timeout 20 "$d/u" > "$d/out"; then echo "LOLOS          $1"
  else echo "tertangkap     $1 ($(grep -c GAGAL "$d/out") uji)"; fi
  rm -rf ./"$(basename "$d")"
}
{
uji "clock bus tidak dinyalakan"          's/ \| \(1u << 10\)//' &
uji "sumber clock tidak diatur"           's/YSL_I2C_CLOCK_CFG, 1\)/YSL_I2C_CLOCK_CFG, 0)/' &
uji "clock dianggap hidup"                's/YSL_CBCR_OFF\) != 0/0) != 0/' &
uji "pin tetap GPIO biasa"                's/PIN_I2C               0x008u/PIN_I2C               0x000u/' &
uji "level reset sesudah arah"            's/(  Hw->Write \(Hw->Ctx, YSL_GPIO_IO \(YSL_TOUCH_RESET\), 0\);[^\n]*\n)(  Hw->Write[^\n]*\n)/$2$1/' &
uji "reset terlalu singkat"               's/Ctx, 10000\)/Ctx, 1000)/' &
uji "chip tidak ditunggu"                 's/Ctx, 300000\)/Ctx, 100000)/' &
uji "clock I2C sebelum RUN"               's/  if \(Enter \(Hw, STATE_RUN\)\) \{\n(    Put[^\n]*\n)/$1  if (Enter (Hw, STATE_RUN)) {\n/' &
uji "keadaan tidak ditunggu"              's/if \(!StateIs \(Hw, 0, 0\)\)/if (0)/; s/return StateIs \(Hw, 3, State\)/return 1/' &
uji "tulisan tanpa stop"                  's/TAG_STOP : TAG_DATA/TAG_DATA : TAG_DATA/' &
uji "hitungan baca lupa"                  's/QUP_MX_READ_COUNT, InCount/QUP_MX_READ_COUNT, 0/' &
uji "separuh kata terbuang"               's/Word >> 16/Word >> 8/' &
uji "NACK diabaikan"                      's/Status & STATUS_NACK\) != 0/Status \& 0) != 0/' &
uji "alamat baca tanpa bit baca"          's/\(Address << 1\) \| 1u\)/(Address << 1))/' &
uji "jari lepas ikut dihitung"            's/Point\[0\] >> 6\) == 1/Point[0] >> 6) == 9/' &
uji "sisa jari dari register salah"       's/REG_POINTS \+ Have/Have/' &
uji "koordinat tidak dijepit"             's/Now->X >= YSL_TOUCH_WIDTH/0/' &
uji "nomor ganda lolos"                   's/Contact\[Other\]\.Id == Now->Id/0/' &
uji "tanda interupsi tidak dihapus"       's/(  Hw->Write \(Hw->Ctx, YSL_GPIO_INT_STS \(YSL_TOUCH_INT\), 0\);)\n  return 1/  return 1/' &
uji "interupsi dikirim ke CPU"            's/0x09Au/0x09Bu/' &
wait
} | sort | tee sab.txt
echo "HASIL SABOTASE: $(grep -c ^tertangkap sab.txt) dari $(wc -l < sab.txt) tertangkap"
