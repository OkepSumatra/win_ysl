#!/bin/bash
# Dijalankan di VM. Pakai: build_ysl.sh [RELEASE|DEBUG] [CLANG38|GCC5]
set -e
exec 9>~/.build_ysl.lock; flock -n 9 || { echo "build lain masih jalan di VM"; exit 9; }
MODE=${1:-RELEASE}; TC=${2:-CLANG38}
cd ~/edk2-msm
# Hanya berkas yang isinya berubah yang disalin, dengan jam baru. `tar xf` langsung membawa jam lama dari PC, sehingga make
# melewatkan FdtParserLib.h yang sudah berubah dan UEFI v4 sampai v11 memakai tabel RAM 2 GB.
rm -rf ~/port-baru; mkdir ~/port-baru; tar xf ~/port.tar -C ~/port-baru
(cd ~/port-baru && find . \( -type f -o -type l \) -print0) | while IFS= read -r -d '' f; do
  cmp -s ~/port-baru/"$f" "$f" || { mkdir -p "$(dirname "$f")"; cp -P ~/port-baru/"$f" "$f"; echo "berubah: $f"; }
done
find Build -type d \( -name MemoryInitPeiLib -o -name FdtParserLib \) -prune -exec rm -rf {} + 2>/dev/null || true
P=Platform/Xiaomi/msm8953
dtc -q -I dts -O dtb -o $P/FdtBlob_compat/ysl.dtb $P/FdtBlob_compat/ysl.dts
export PYTHON_COMMAND=python3
rm -f boot-ysl.img
bash ./build.sh --device ysl --release "$MODE" --toolchain "$TC" > ~/build-$MODE-$TC.log 2>&1 && rc=0 || rc=$?
echo "rc=$rc"
grep -nE 'error( [0-9A-F]+)?:|error:|Error [0-9]|undefined|No such file|not found|FAILED|Traceback' ~/build-$MODE-$TC.log | head -25
tail -12 ~/build-$MODE-$TC.log | cut -c1-300
if [ -f boot-ysl.img ]; then cp boot-ysl.img ~/boot-ysl-$MODE.img; ls -l ~/boot-ysl-$MODE.img; sha256sum ~/boot-ysl-$MODE.img; fi
exit $rc
