#!/bin/bash
# Membangun ujigpu.sys dan coba.exe (ARM64) dengan clang llvm-mingw di PC. Hasil di bangun/.
set -e
cd "$(dirname "$0")"; mkdir -p bangun
AKAR="$(cygpath -m "$PWD/../../..")"; L="$AKAR/kompiler/isi/llvm-mingw-20261215-ucrt-x86_64"; W="$AKAR/wdk/isi/c"; V=10.0.26100.0
S="C:/Program Files (x86)/Windows Kits/10/Include/$V"; M=$(ls -d "/c/Program Files (x86)/Microsoft Visual Studio/"*/BuildTools/VC/Tools/MSVC/* | tail -1); M=$(cygpath -m "$M")
F=(--target=aarch64-pc-windows-msvc -std=c17 -fms-extensions -fms-compatibility -fms-compatibility-version=19.40 -O2 -g -gcodeview -nostdinc -mgeneral-regs-only -mstrict-align -mno-outline-atomics -ffreestanding
  -Wall -Wextra -Werror -Wno-unused-function -Wno-unused-parameter -Wno-missing-field-initializers -Wno-microsoft -Wno-ignored-attributes -Wno-ignored-pragma-intrinsic -Wno-pragma-pack -Wno-unknown-pragmas -Wno-nonportable-include-path -Wno-missing-braces -Wno-extern-c-compat -Wno-switch -Wno-parentheses -Wno-sizeof-array-div -Wno-multichar -Wno-four-char-constants
  -D_ARM64_ -DARM64 -D_WIN64 -DSTD_CALL -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A00000B -DDEPRECATE_DDK_FUNCTIONS=1 -DPOOL_NX_OPTIN=1 -DUNICODE -D_UNICODE -DKERNEL_MODE -D_KERNEL_MODE=1 "-DBAHAN=\"$AKAR/gpu-bahan\""
  -isystem "$L/lib/clang/23/include" -isystem "$W/Include/$V/km" -isystem "$W/Include/$V/shared" -isystem "$S/shared" -isystem "$W/Include/$V/um" -isystem "$S/um" -isystem "$S/ucrt" -isystem "$M/include")
C=("$L/bin/clang.exe" "${F[@]}"); P=()
"${C[@]}" -DYSL_WINDOWS -c ../../inti/inti.c -o bangun/inti.obj & P+=($!); "${C[@]}" -c ../../inti/hal_win.c -o bangun/hal_win.obj & P+=($!); "${C[@]}" -DYSL_WINDOWS -c ../a506.c -o bangun/a506.obj & P+=($!); "${C[@]}" -c ujigpu.c -o bangun/ujigpu.obj & P+=($!)
"$L/bin/aarch64-w64-mingw32-clang.exe" -std=c17 -O2 -Wall -Wextra -s coba.c -o bangun/coba.exe & P+=($!)
for p in "${P[@]}"; do wait $p; done
K="$W/Lib/$V/km/ARM64"
MSYS2_ARG_CONV_EXCL='*' "$L/bin/ld.lld.exe" -flavor link /nologo /driver /release /machine:arm64 /subsystem:native,10.0 /osversion:10.0 /entry:GsDriverEntry /nodefaultlib /dynamicbase /nxcompat /tsaware:no /opt:ref /opt:icf \
  /merge:.gfids=.rdata /debug /pdb:bangun/ujigpu.pdb /pdbaltpath:ujigpu.pdb /out:bangun/ujigpu.sys bangun/ujigpu.obj bangun/a506.obj bangun/hal_win.obj bangun/inti.obj "$K/ntoskrnl.lib" "$K/hal.lib" "$K/bufferoverflowfastfailk.lib" "$K/libcntpr.lib" "$K/wdmsec.lib"
python -I ../../periksa_driver.py bangun/ujigpu.sys; ls -l bangun/ujigpu.sys bangun/coba.exe
