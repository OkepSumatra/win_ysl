#!/bin/bash
# Uji titipan.c di PC (x64). Pakai: bash uji_titipan.sh
set -e
cd "$(dirname "$0")"; AKAR="$(cygpath -m "$PWD/../..")"; L="$AKAR/kompiler/isi/llvm-mingw-20261215-ucrt-x86_64"; W="$AKAR/wdk/isi/c"; V=10.0.26100.0; H="$AKAR/kompiler/hasil/o"
S="C:/Program Files (x86)/Windows Kits/10/Include/$V"; X="C:/Program Files (x86)/Windows Kits/10/Lib/$V"; M=$(cygpath -m "$(ls -d "/c/Program Files (x86)/Microsoft Visual Studio/"*/BuildTools/VC/Tools/MSVC/* | tail -1)")
"$L/bin/clang.exe" --target=x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.40 -O1 -g -gcodeview -nostdinc -w -D_AMD64_ -DAMD64 -D_WIN64 -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A00000B -DKERNEL_MODE \
  -isystem "$L/lib/clang/23/include" -isystem "$W/Include/$V/km" -isystem "$W/Include/$V/shared" -isystem "$S/shared" -isystem "$W/Include/$V/um" -isystem "$S/um" -isystem "$S/ucrt" -isystem "$M/include" -std=c17 -c uji_titipan.c -o "$H/uji_titipan.obj"
MSYS2_ARG_CONV_EXCL='*' "$L/bin/ld.lld.exe" -flavor link /nologo /subsystem:console /machine:x64 "/out:$H/uji_titipan.exe" "$H/uji_titipan.obj" "/libpath:$M/lib/x64" "/libpath:$X/ucrt/x64" "/libpath:$X/um/x64" /defaultlib:msvcrt.lib /defaultlib:ucrt.lib /defaultlib:vcruntime.lib /defaultlib:kernel32.lib /defaultlib:legacy_stdio_definitions.lib
"$H/uji_titipan.exe"
