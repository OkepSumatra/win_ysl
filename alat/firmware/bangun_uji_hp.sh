#!/bin/bash
# Membangun ujifw.sys (uji_hp.c) dengan cara yang sama seperti driver uji GPU, lalu menandatanganinya. Hasil: kompiler/hasil/ujifw.sys
set -e
cd "$(dirname "$0")"; H="$(cygpath -m "$PWD/../../kompiler/hasil")"; cd ../gpu/uji; sed -n '/^AKAR=/,/^C=(/p' bangun.sh > /tmp/ujifw_atur.$$; . /tmp/ujifw_atur.$$; rm -f /tmp/ujifw_atur.$$; cd ../../firmware; C=("$L/bin/clang.exe" "${F[@]}" -Wno-bitwise-op-parentheses -Wno-shift-op-parentheses); K="$W/Lib/$V/km/ARM64"
"${C[@]}" -DYSL_WINDOWS -c ../inti/inti.c -o "$H/o/uf_inti.obj"; "${C[@]}" -c ../inti/hal_win.c -o "$H/o/uf_hal.obj"; "${C[@]}" -c uji_hp.c -o "$H/o/uf_uji.obj"; "${C[@]}" -fno-builtin -c baca_fw.c -o "$H/o/uf_baca.obj"
MSYS2_ARG_CONV_EXCL='*' "$L/bin/ld.lld.exe" -flavor link /nologo /driver /release /machine:arm64 /subsystem:native,10.0 /osversion:10.0 /entry:GsDriverEntry /nodefaultlib /dynamicbase /nxcompat /tsaware:no /opt:ref /opt:icf /merge:.gfids=.rdata "/out:$H/ujifw.sys" "$H/o/uf_uji.obj" "$H/o/uf_baca.obj" "$H/o/uf_hal.obj" "$H/o/uf_inti.obj" "$K/ntoskrnl.lib" "$K/hal.lib" "$K/bufferoverflowfastfailk.lib" "$K/libcntpr.lib" "$K/wdmsec.lib"
python -I ../periksa_driver.py "$H/ujifw.sys"
MSYS2_ARG_CONV_EXCL='*' "/c/Program Files (x86)/Windows Kits/10/bin/10.0.26100.0/x64/signtool.exe" sign /q /fd SHA256 /f "$(cygpath -w "$PWD/../sentuh/sertifikat/ysl.pfx")" "$(cygpath -w "$H/ujifw.sys")"; ls -l "$H/ujifw.sys"
