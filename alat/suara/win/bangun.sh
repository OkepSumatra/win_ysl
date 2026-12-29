#!/bin/bash
# Membangun yslsuara.sys (ARM64, KMDF tidak dipakai, PortCls) dengan clang llvm-mingw di PC. Hasil di bangun/.
set -e
cd "$(dirname "$0")"; mkdir -p bangun
AKAR="$(cygpath -m "$PWD/../../..")"; L="$AKAR/kompiler/isi/llvm-mingw-20261215-ucrt-x86_64"; W="$AKAR/wdk/isi/c"; V=10.0.26100.0
S="C:/Program Files (x86)/Windows Kits/10/Include/$V"; M=$(ls -d "/c/Program Files (x86)/Microsoft Visual Studio/"*/BuildTools/VC/Tools/MSVC/* | tail -1); M=$(cygpath -m "$M")
F=(--target=aarch64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.40 -O2 -g -gcodeview -nostdinc -mgeneral-regs-only -mstrict-align -mno-outline-atomics -ffreestanding
  -Wall -Wextra -Werror -Wno-unused-function -Wno-unused-parameter -Wno-missing-field-initializers -Wno-microsoft -Wno-ignored-attributes -Wno-ignored-pragma-intrinsic -Wno-pragma-pack -Wno-unknown-pragmas -Wno-nonportable-include-path -Wno-missing-braces -Wno-extern-c-compat -Wno-switch -Wno-parentheses -Wno-sizeof-array-div
  -D_ARM64_ -DARM64 -D_WIN64 -DSTD_CALL -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A00000B -DDEPRECATE_DDK_FUNCTIONS=1 -DPOOL_NX_OPTIN=1 -DPOOL_ZERO_DOWN_LEVEL_SUPPORT -DUNICODE -D_UNICODE -DKERNEL_MODE
  -isystem "$L/lib/clang/23/include" -isystem "$W/Include/$V/km" -isystem "$W/Include/$V/shared" -isystem "$S/shared" -isystem "$W/Include/$V/um" -isystem "$S/um" -isystem "$S/ucrt" -isystem "$M/include")
C=("$L/bin/clang.exe" "${F[@]}")
[ -d "$L/lib/clang/23/include" ] || { echo "folder clang berubah"; exit 1; }
"${C[@]}" -std=c17 -DYSL_WINDOWS -c ../../inti/inti.c -o bangun/inti.obj & "${C[@]}" -std=c17 -DYSL_WINDOWS -c ../../inti/suara.c -o bangun/suara.obj & "${C[@]}" -std=c17 -c ../../inti/hal_win.c -o bangun/hal_win.obj & "${C[@]}" -std=c17 -c ../../inti/titipan.c -o bangun/titipan.obj &
"${C[@]}" -x c++ -std=c++20 -fno-exceptions -fno-rtti -fno-threadsafe-statics -c yslsuara.cpp -o bangun/yslsuara.obj; wait
K="$W/Lib/$V/km/ARM64"
MSYS2_ARG_CONV_EXCL='*' "$L/bin/ld.lld.exe" -flavor link /nologo /driver /release /machine:arm64 /subsystem:native,10.0 /osversion:10.0 /entry:GsDriverEntry /nodefaultlib /dynamicbase /nxcompat /tsaware:no /opt:ref /opt:icf \
  /merge:.gfids=.rdata /debug /pdb:bangun/yslsuara.pdb /pdbaltpath:yslsuara.pdb /out:bangun/yslsuara.sys bangun/yslsuara.obj bangun/hal_win.obj bangun/titipan.obj bangun/inti.obj bangun/suara.obj \
  "$K/portcls.lib" "$K/ntoskrnl.lib" "$K/hal.lib" "$K/ksguid.lib" "$K/bufferoverflowfastfailk.lib" "$K/libcntpr.lib"
"$L/bin/llvm-readobj.exe" --file-headers --coff-imports bangun/yslsuara.sys | grep -E "Machine:|Subsystem:|CheckSum|EntryPoint|Name:|Symbol:" | tr '\n' ' '; echo; ls -l bangun/yslsuara.sys
python -I ../../periksa_driver.py bangun/yslsuara.sys
