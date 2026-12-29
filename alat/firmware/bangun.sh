#!/bin/bash
# Membangun YslFirmwareDxe.efi di PC. Pakai: bash bangun.sh [folder hasil]
set -e
cd "$(dirname "$0")"; L=../../kompiler/isi/llvm-mingw-20261215-ucrt-x86_64/bin; H=${1:-../../kompiler/hasil}; mkdir -p "$H/o"
F="--target=aarch64-unknown-windows-msvc -mcpu=cortex-a53 -O2 -ffreestanding -fno-builtin -fno-stack-protector -mgeneral-regs-only -mstrict-align -Wall -Wextra -Werror -Wno-bitwise-op-parentheses -Wno-shift-op-parentheses"
for f in YslFirmwareDxe baca_fw emmc; do $L/clang $F -c $f.c -o "$H/o/$f.obj"; done
MSYS2_ARG_CONV_EXCL='*' $L/ld.lld -flavor link -nologo -subsystem:efi_boot_service_driver -entry:efi_main -nodefaultlib -machine:arm64 -driver -align:4096 -filealign:4096 -timestamp:0 -dynamicbase "-map:$H/YslFirmwareDxe.map" "-out:$H/YslFirmwareDxe.efi" "$H/o/YslFirmwareDxe.obj" "$H/o/baca_fw.obj" "$H/o/emmc.obj"
