#!/bin/bash
# Uji permintaan tegangan ke prosesor daya di PC, dengan pengawas memori. INTI=<inti.c lain> untuk membandingkan dengan versi lama.
set -e; cd "$(dirname "$0")"; mkdir -p bangun; L=../../kompiler/isi/llvm-mingw-20261215-ucrt-x86_64; export PATH="$PWD/$L/bin:$PWD/$L/x86_64-w64-mingw32/bin:$PATH"; I=${INTI:-../inti/inti.c}
clang --target=x86_64-w64-mingw32 -O1 -g -Wall -Wextra -Werror -Wno-missing-field-initializers -DUJI_PC -I../inti -fsanitize=address,undefined -o bangun/uji_daya.exe uji_daya.c "$I" && ./bangun/uji_daya.exe "$@"
