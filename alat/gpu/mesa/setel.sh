#!/bin/bash
# Menyetel bangunan Mesa untuk Windows ARM64. Pakai: bash setel.sh [folder bangun] [pilihan meson tambahan]
set -e
cd "$(dirname "$0")"; SINI="$PWD"; B="$SINI/../../../gpu-bahan"; T="${1:-$B/bangun-arm64}"; shift || true
export PATH="$B/winflex:/d/android-toolchain/ninja:$B/py/Scripts:$PATH"
"$B/py/Scripts/python.exe" "$B/py/Scripts/meson.exe" --version >/dev/null 2>&1 || true
cd "$B/mesa"; "$B/py/Scripts/meson.exe" setup "$(cygpath -m "$T")" --cross-file "$(cygpath -m "$SINI/${SILANG:-silang.txt}")" --native-file "$(cygpath -m "$SINI/asli.txt")" --buildtype=release -Db_ndebug=true --wrap-mode=nofallback \
  -Dplatforms=windows -Dgallium-drivers=freedreno,softpipe -Dgallium-d3d10umd=true -Dysl-wdk="$(cygpath -m "$SINI/../../../wdk/isi/c/Include/10.0.26100.0")" -Dvulkan-drivers= -Dopengl=true -Dgles1=disabled -Dgles2=disabled -Degl=disabled -Dglx=disabled -Dgbm=disabled -Dllvm=disabled -Dshader-cache=disabled -Dzstd=disabled -Dzlib=disabled \
  -Dvalgrind=disabled -Dlibunwind=disabled -Dgallium-va=disabled -Dgallium-vdpau=disabled -Dgallium-xa=disabled -Dbuild-tests=false -Dtools= -Dshared-glapi=enabled "$@"
