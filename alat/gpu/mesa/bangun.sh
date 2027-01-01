#!/bin/bash
# Membangun Mesa yang sudah disetel. Pakai: bash bangun.sh [folder bangun] [sasaran ninja ...]
cd "$(dirname "$0")"; B="$PWD/../../../gpu-bahan"; T="${1:-$B/bangun-arm64}"; T="$(cd "$T" && pwd)"; shift || true
export PATH="$B/winflex:$B/py/Scripts:/d/android-toolchain/ninja:$PATH"; cd "$T" && nice -n 15 ninja -j6 -k 0 "$@" > "$T.log" 2>&1; r=$?
grep -E "error:|undefined symbol|FAILED" "$T.log" | sed 's/^.*src[\\/]/src\//' | sort | uniq -c | sort -rn | cut -c1-230 | head -${BARIS:-40}; tail -1 "$T.log" | cut -c1-200; exit $r
