#!/bin/bash
# Membangun YslPesan.efi di PC. Pakai: bash bangun.sh [folder hasil]
set -e
cd "$(dirname "$0")"; L=../../kompiler/isi/llvm-mingw-20261215-ucrt-x86_64/bin; H=${1:-../../kompiler/hasil}; mkdir -p "$H/o"
F="--target=aarch64-unknown-windows-msvc -mcpu=cortex-a53 -O2 -ffreestanding -fno-builtin -fno-stack-protector -mgeneral-regs-only -mstrict-align -Wall -Wextra -Werror -Wno-missing-field-initializers"
$L/clang $F -c YslPesan.c -o "$H/o/YslPesan.obj"
MSYS2_ARG_CONV_EXCL='*' $L/ld.lld -flavor link -nologo -subsystem:efi_application -entry:efi_main -nodefaultlib -machine:arm64 -align:4096 -filealign:4096 -timestamp:0 -dynamicbase "-map:$H/YslPesan.map" "-out:$H/YslPesan.efi" "$H/o/YslPesan.obj"
