#!/bin/bash
# Menjalankan yslwifi.cpp di PC (x64) dengan Windows, radio, dan router palsu. Pakai: bash uji_tiruan.sh [bicara]
set -e
cd "$(dirname "$0")"; mkdir -p bangun/pc
AKAR="$(cygpath -m "$PWD/../../..")"; L="$AKAR/kompiler/isi/llvm-mingw-20261215-ucrt-x86_64"; W="$AKAR/wdk/isi/c"; V=10.0.26100.0
S="C:/Program Files (x86)/Windows Kits/10/Include/$V"; M=$(ls -d "/c/Program Files (x86)/Microsoft Visual Studio/"*/BuildTools/VC/Tools/MSVC/* | tail -1); M=$(cygpath -m "$M")
C=("$L/bin/clang.exe" --target=x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.40 -O1 -g -gcodeview -nostdinc -w
  -D_AMD64_ -DAMD64 -D_WIN64 -DSTD_CALL -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A00000B -DUNICODE -D_UNICODE -DKERNEL_MODE -D_KERNEL_MODE=1 -DUJI_PC
  -DKMDF_VERSION_MAJOR=1 -DKMDF_VERSION_MINOR=31 -DNETADAPTER_VERSION_MAJOR=2 -DNETADAPTER_VERSION_MINOR=2 -DWIFICX_VERSION_MAJOR=1 -DWIFICX_VERSION_MINOR=0
  -isystem "$L/lib/clang/23/include" -isystem "$W/Include/wdf/kmdf/1.31" -isystem "$W/Include/$V/km/netcx/kmdf/adapter/2.2" -isystem "$W/Include/$V/km/wificx/1.0" -isystem "$S/shared/netcx/shared/1.0"
  -isystem "$W/Include/$V/km" -isystem "$W/Include/$V/shared" -isystem "$S/shared" -isystem "$W/Include/$V/um" -isystem "$S/um" -isystem "$S/ucrt" -isystem "$M/include"); P=()
for f in sta jalur wdi; do "${C[@]}" -std=c17 -DYSL_WINDOWS -c ../$f.c -o bangun/pc/$f.obj & P+=($!); done
"${C[@]}" -x c++ -std=c++20 -fno-exceptions -fno-rtti -fno-threadsafe-statics -c uji_tiruan.cpp -o bangun/pc/uji.obj & P+=($!)
for p in "${P[@]}"; do wait $p; done
X="C:/Program Files (x86)/Windows Kits/10/Lib/$V"
MSYS2_ARG_CONV_EXCL='*' "$L/bin/ld.lld.exe" -flavor link /nologo /subsystem:console /machine:x64 /debug /out:bangun/uji_tiruan.exe bangun/pc/uji.obj bangun/pc/sta.obj bangun/pc/jalur.obj bangun/pc/wdi.obj "/libpath:$M/lib/x64" "/libpath:$X/ucrt/x64" "/libpath:$X/um/x64" \
  /defaultlib:msvcrt.lib /defaultlib:ucrt.lib /defaultlib:vcruntime.lib /defaultlib:kernel32.lib /defaultlib:legacy_stdio_definitions.lib
./bangun/uji_tiruan.exe "$AKAR/kompiler/hasil/fw-wcnss.bin" "$AKAR/firmware-hp/persist/WCNSS_qcom_wlan_nv.bin" "$@"
