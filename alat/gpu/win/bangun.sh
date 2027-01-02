#!/bin/bash
# Membangun yslgpu.sys (ARM64) dengan clang llvm-mingw di PC. Hasil di bangun/. Baku WDDM 2.0 (syarat grafik GPU di Task Manager); WDDM=12 = versi lama 1.2.
set -e
cd "$(dirname "$0")"; mkdir -p bangun
AKAR="$(cygpath -m "$PWD/../../..")"; L="$AKAR/kompiler/isi/llvm-mingw-20261215-ucrt-x86_64"; W="$AKAR/wdk/isi/c"; V=10.0.26100.0
S="C:/Program Files (x86)/Windows Kits/10/Include/$V"; M=$(ls -d "/c/Program Files (x86)/Microsoft Visual Studio/"*/BuildTools/VC/Tools/MSVC/* | tail -1); M=$(cygpath -m "$M")
if [ "${WDDM:-20}" = 20 ]; then VW=(-DDXGKDDI_INTERFACE_VERSION=0x5023 -DYSL_NTDDI=0x0A000000); else VW=(-DDXGKDDI_INTERFACE_VERSION=0x300E); fi
F=(--target=aarch64-pc-windows-msvc -std=c17 -fms-extensions -fms-compatibility -fms-compatibility-version=19.40 -O2 -g -gcodeview -nostdinc -mgeneral-regs-only -mstrict-align -mno-outline-atomics -ffreestanding
  -Wall -Wextra -Werror -Wno-unused-function -Wno-unused-parameter -Wno-missing-field-initializers -Wno-microsoft -Wno-ignored-attributes -Wno-ignored-pragma-intrinsic -Wno-pragma-pack -Wno-unknown-pragmas -Wno-nonportable-include-path -Wno-missing-braces -Wno-extern-c-compat -Wno-switch -Wno-parentheses -Wno-sizeof-array-div -Wno-multichar -Wno-four-char-constants -Wno-misleading-indentation -Wno-macro-redefined -Wno-strict-prototypes -Wno-sign-compare
  -D_ARM64_ -DARM64 -D_WIN64 -DSTD_CALL -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A00000B -DDEPRECATE_DDK_FUNCTIONS=1 -DPOOL_NX_OPTIN=1 -DUNICODE -D_UNICODE -DKERNEL_MODE -D_KERNEL_MODE=1 "${VW[@]}"
  -isystem "$L/lib/clang/23/include" -isystem "$W/Include/$V/km" -isystem "$W/Include/$V/shared" -isystem "$S/shared" -isystem "$W/Include/$V/um" -isystem "$S/um" -isystem "$S/ucrt" -isystem "$M/include")
C=("$L/bin/clang.exe" "${F[@]}"); P=()
"${C[@]}" -DYSL_WINDOWS -c ../../inti/inti.c -o bangun/inti.obj & P+=($!); "${C[@]}" -DCATATAN=131072 -DCATATAN_SAMBUNG -c ../../inti/hal_win.c -o bangun/hal_win.obj & P+=($!); "${C[@]}" -DYSL_WINDOWS -c ../a506.c -o bangun/a506.obj & P+=($!); "${C[@]}" -c ../../inti/titipan.c -o bangun/titipan.obj & P+=($!)
for f in yslgpu memori kirim layar firmware; do "${C[@]}" -c $f.c -o bangun/$f.obj & P+=($!); done
g=0; for p in "${P[@]}"; do wait $p || g=1; done; [ $g = 0 ]
K="$W/Lib/$V/km/ARM64"
MSYS2_ARG_CONV_EXCL='*' "$L/bin/ld.lld.exe" -flavor link /nologo /driver /release /machine:arm64 /subsystem:native,10.0 /osversion:10.0 /entry:GsDriverEntry /nodefaultlib /dynamicbase /nxcompat /tsaware:no /opt:ref /opt:icf \
  /merge:.gfids=.rdata /debug /pdb:bangun/yslgpu.pdb /pdbaltpath:yslgpu.pdb /out:bangun/yslgpu.sys bangun/yslgpu.obj bangun/memori.obj bangun/kirim.obj bangun/layar.obj bangun/firmware.obj bangun/titipan.obj bangun/a506.obj bangun/hal_win.obj bangun/inti.obj "$K/displib.lib" "$K/ntoskrnl.lib" "$K/hal.lib" "$K/bufferoverflowfastfailk.lib" "$K/libcntpr.lib"
python -I ../../periksa_driver.py bangun/yslgpu.sys; ls -l bangun/yslgpu.sys
