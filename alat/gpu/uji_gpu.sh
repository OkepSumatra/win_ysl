#!/bin/bash
# Menjalankan a506.c di PC melawan GPU tiruan. Pakai: bash uji_gpu.sh [bicara]
set -e
cd "$(dirname "$0")"; mkdir -p bangun; AKAR="$(cygpath -m "$PWD/../..")"; L="$AKAR/kompiler/isi/llvm-mingw-20261215-ucrt-x86_64"; B="$AKAR/gpu-bahan"
"$L/bin/x86_64-w64-mingw32-clang.exe" -std=c17 -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -DYSL_REG_TIRUAN uji_gpu.c a506.c ../inti/inti.c -o bangun/uji_gpu.exe
./bangun/uji_gpu.exe "$B/a530_pm4.fw" "$B/a530_pfp.fw" "$B/zap.bin" "$@"
