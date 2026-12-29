#!/bin/bash
# Menjalankan logika yslsuara.cpp di PC (x64) dengan kernel, portcls, dan ADSP palsu. Pakai: bash uji_tiruan.sh
set -e
cd "$(dirname "$0")"; mkdir -p bangun
AKAR="$(cygpath -m "$PWD/../../..")"; L="$AKAR/kompiler/isi/llvm-mingw-20261215-ucrt-x86_64"; W="$AKAR/wdk/isi/c"; V=10.0.26100.0
S="C:/Program Files (x86)/Windows Kits/10/Include/$V"; M=$(ls -d "/c/Program Files (x86)/Microsoft Visual Studio/"*/BuildTools/VC/Tools/MSVC/* | tail -1); M=$(cygpath -m "$M")
"$L/bin/clang.exe" --target=x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.40 -O1 -g -gcodeview -nostdinc -w -fno-sanitize=all \
  -D_AMD64_ -DAMD64 -D_WIN64 -DSTD_CALL -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A00000B -DUNICODE -D_UNICODE -DKERNEL_MODE -DUJI_PC \
  -isystem "$L/lib/clang/23/include" -isystem "$W/Include/$V/km" -isystem "$W/Include/$V/shared" -isystem "$S/shared" -isystem "$W/Include/$V/um" -isystem "$S/um" -isystem "$S/ucrt" -isystem "$M/include" \
  -x c++ -std=c++20 -fno-exceptions -fno-rtti -fno-threadsafe-statics -c uji_tiruan.cpp -o bangun/uji_tiruan.obj
X="C:/Program Files (x86)/Windows Kits/10/Lib/$V"
MSYS2_ARG_CONV_EXCL='*' "$L/bin/ld.lld.exe" -flavor link /nologo /subsystem:console /machine:x64 /debug /out:bangun/uji_tiruan.exe bangun/uji_tiruan.obj "/libpath:$M/lib/x64" "/libpath:$X/ucrt/x64" "/libpath:$X/um/x64" \
  /defaultlib:msvcrt.lib /defaultlib:ucrt.lib /defaultlib:vcruntime.lib /defaultlib:kernel32.lib /defaultlib:legacy_stdio_definitions.lib
for t in 0 1 2; do ./bangun/uji_tiruan.exe "$AKAR/kompiler/hasil/fw-adsp.bin" $t | tail -1; done      # firmware dari berkas, dari titipan UEFI, dan titipan rusak
