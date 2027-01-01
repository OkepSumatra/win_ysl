#!/bin/bash
# Membangun driver aplikasi ARM64 (Direct3D dan OpenGL), menaruhnya di gpu-bahan/umd, lalu membuat paket driver bertanda tangan (gpu-bahan/hp/paket-gpu).
cd "$(dirname "$0")"; A="$PWD/../../.."; bash bangun.sh "" src/gallium/targets/ysl_d3d/yslumd.dll src/gallium/targets/wgl/libgallium_wgl.dll src/gallium/targets/libgl-gdi/opengl32.dll || exit 1
T="$A/gpu-bahan/bangun-arm64/src/gallium/targets"; mkdir -p "$A/gpu-bahan/umd"; S="$A/kompiler/isi/llvm-mingw-20261215-ucrt-x86_64/bin/llvm-strip.exe"; cp "$T/ysl_d3d/yslumd.dll" "$A/gpu-bahan/umd/yslumd.dll"; cp "$T/wgl/libgallium_wgl.dll" "$A/gpu-bahan/umd/yslgl.dll"; "$S" "$(cygpath -m "$A/gpu-bahan/umd/yslumd.dll")"; "$S" "$(cygpath -m "$A/gpu-bahan/umd/yslgl.dll")"
[ "$SAJA" = arm64 ] && exit 0      # untuk uji cepat: uji.py umd
X="$A/gpu-bahan/bangun-x64/src/gallium/targets/ysl_d3d/yslumd.dll"; [ -e "$X" ] && bash bangun.sh "$A/gpu-bahan/bangun-x64" src/gallium/targets/ysl_d3d/yslumd.dll && cp "$X" "$A/gpu-bahan/umd/yslumd64.dll" && "$S" "$(cygpath -m "$A/gpu-bahan/umd/yslumd64.dll")"      # untuk aplikasi x64 yang diemulasi
X="$A/gpu-bahan/bangun-x86/src/gallium/targets/ysl_d3d/yslumd.dll"; [ -e "$X" ] && bash bangun.sh "$A/gpu-bahan/bangun-x86" src/gallium/targets/ysl_d3d/yslumd.dll && cp "$X" "$A/gpu-bahan/umd/yslumd32.dll" && "$S" "$(cygpath -m "$A/gpu-bahan/umd/yslumd32.dll")"      # untuk aplikasi 32-bit
bash ../win/bangun.sh 2>&1 | tail -2; bash ../win/bungkus.sh
