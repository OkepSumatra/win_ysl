#!/bin/bash
# Uji wdi.c, jalur.c dan sta.c di PC dengan pengawas memori (ASan, UBSan), lalu cocokkan kabarnya dengan model WDK.
set -e; cd "$(dirname "$0")"; mkdir -p bangun; L=../../kompiler/isi/llvm-mingw-20261215-ucrt-x86_64; export PATH="$PWD/$L/bin:$PWD/$L/x86_64-w64-mingw32/bin:$PATH"
clang --target=x86_64-w64-mingw32 -O1 -g -Wall -Wextra -Werror -Wno-missing-field-initializers -Wno-misleading-indentation -DUJI_PC -fsanitize=address,undefined -o bangun/uji_wdi.exe uji_wdi.c wdi.c jalur.c sta.c && ./bangun/uji_wdi.exe && python -I periksa_wdi.py
