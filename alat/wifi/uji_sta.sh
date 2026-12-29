#!/bin/bash
# Uji sta.c di PC, dengan pengawas memori (ASan) dan perilaku tak tentu (UBSan).
set -e; cd "$(dirname "$0")"; mkdir -p bangun; L=../../kompiler/isi/llvm-mingw-20261215-ucrt-x86_64; export PATH="$PWD/$L/bin:$PWD/$L/x86_64-w64-mingw32/bin:$PATH"
clang --target=x86_64-w64-mingw32 -O1 -g -Wall -Wextra -Werror -Wno-missing-field-initializers -DUJI_PC -fsanitize=address,undefined -o bangun/uji_sta.exe uji_sta.c sta.c && ./bangun/uji_sta.exe
