#!/bin/bash
# Menyusun folder pemasang GPU untuk HP: gpu-bahan/hp/pasang-gpu (atau versi emulator: susun.sh emu -> gpu-bahan/emu/pasang-gpu). Paket drivernya dari win/bungkus.sh.
set -e; cd "$(dirname "$0")/../../.."; B=gpu-bahan; O=$B/hp/pasang-gpu; S=$B/hp/ssdt-gpu.aml; [ "$1" = emu ] && O=$B/emu/pasang-gpu && S=$B/emu/ssdt-emu.aml
rm -rf "$O"; mkdir -p "$O"; cp $B/hp/paket-gpu/* "$O/"; cp "$S" "$O/ssdt-gpu.aml"; cp alat/sentuh/sertifikat/ysl.cer alat/gpu/pasang/PASANG-GPU.cmd alat/gpu/pasang/LEPAS-GPU.cmd "$O/"; ls -l "$O" | sed 's/.*197121//'
