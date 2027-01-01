#!/bin/bash
# Menandatangani yslgpu.sys dan membuat katalognya. Hasil: gpu-bahan/hp/paket-gpu. Kuncinya sama dengan driver lain (alat/sentuh/sertifikat/ysl.pfx).
set -e
cd "$(dirname "$0")"; A="$PWD/../../.."; O="$A/gpu-bahan/hp/paket-gpu"; T="/c/Program Files (x86)/Windows Kits/10/bin/10.0.26100.0/x64/signtool.exe"; K="$(cygpath -w "$A/alat/sentuh/sertifikat/ysl.pfx")"
export MSYS2_ARG_CONV_EXCL='*'; rm -rf "$O"; mkdir -p "$O"; cp paket/yslgpu.inf bangun/yslgpu.sys "$O/"; U="$A/gpu-bahan/umd"      # driver aplikasi ARM64 hasil Mesa, kalau ada
aktif() { python -I -c "import sys; p=sys.argv[1]; b=open(p,'rb').read().replace(sys.argv[2].encode(),b''); open(p,'wb').write(b)" "$(cygpath -w "$O/yslgpu.inf")" "$1"; }
if [ -z "$TANPA_UMD" ] && [ -e "$U/yslumd.dll" ] && [ -e "$U/yslgl.dll" ]; then cp "$U/yslumd.dll" "$U/yslgl.dll" "$O/"; aktif ';UMD;'
  [ -e "$U/yslumd64.dll" ] && cp "$U/yslumd64.dll" "$O/" && aktif ';X64;'; [ -e "$U/yslumd32.dll" ] && cp "$U/yslumd32.dll" "$O/" && aktif ';X86;'; fi
[ -n "$JEJAK" ] && python -I -c "import sys; p=sys.argv[1]; b=open(p,'rb').read(); a=b'[YslGpu_HwReg]\r\n' if b'[YslGpu_HwReg]\r\n' in b else b'[YslGpu_HwReg]\n'; assert b.count(a)==1; open(p,'wb').write(b.replace(a,a+b'HKR,,Jejak,0x00010001,'+sys.argv[2].encode()+b'\r\n'))" "$(cygpath -w "$O/yslgpu.inf")" "$JEJAK"      # hanya paket uji
for f in "$O"/*.sys "$O"/*.dll; do [ -e "$f" ] && "$T" sign /q /fd SHA256 /f "$K" "$(cygpath -w "$f")" >/dev/null; done
"$A/wdk/isi/c/bin/10.0.26100.0/x86/Inf2Cat.exe" "/driver:$(cygpath -w "$O")" /os:10_CO_ARM64 /uselocaltime 2>&1 | grep -iE "error|fail|warning|22\." || true
"$T" sign /q /fd SHA256 /f "$K" "$(cygpath -w "$O/yslgpu.cat")" >/dev/null; ls -l "$O"
