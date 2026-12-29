#!/bin/bash
# Kompilasi ysltouch.dll (ARM64, UMDF 2.31) di VM dengan clang; header dan pustaka Windows ada di ~/wdk
cd "$(dirname "$0")" || exit 1
K=~/wdk/kit; S=~/wdk/sdk; M=~/wdk/msvc; mkdir -p bangun
F="--target=aarch64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.30 -O2 -g -gcodeview -std=c17 -nostdinc
  -Wall -Wextra -Werror -Wno-unused-function -Wno-unused-parameter -fno-builtin -mno-outline-atomics
  -D_ARM64_ -DARM64 -D_WIN64 -DUNICODE -D_UNICODE -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A00000A
  -DUMDF_DRIVER -DUMDF_VERSION_MAJOR=2 -DUMDF_VERSION_MINOR=31 -DDEPRECATE_DDK_FUNCTIONS=1
  -isystem $(clang -print-resource-dir)/include -isystem $K/Include/wdf/umdf/2.31 -isystem $K/Include/10.0.26100.0/um -isystem $K/Include/10.0.26100.0/shared
  -isystem $S/Include/10.0.26100.0/um -isystem $S/Include/10.0.26100.0/shared -isystem $S/Include/10.0.26100.0/ucrt -isystem $M/include -isystem $K/Include/10.0.26100.0/km"
for f in ysltouch ysl_hid ysl_sentuh ysl_crt tiruan_win pelacak jalan lihat_baterai; do clang $F -c $f.c -o bangun/$f.obj || exit 1; done
L=$S/Lib/10.0.26100.0/um/arm64
sambung() { # nama keluaran, objek utama
  lld-link /nologo /dll /noentry /machine:arm64 /subsystem:windows,10.0 /osversion:10.0 /nodefaultlib /debug /pdb:bangun/$1.pdb /pdbaltpath:$1.pdb \
    /dynamicbase /nxcompat /highentropyva /opt:ref /export:FxDriverEntryUm /out:bangun/$1.dll bangun/$2.obj bangun/ysl_hid.obj bangun/ysl_sentuh.obj bangun/ysl_crt.obj \
    $K/Lib/wdf/umdf/ARM64/2.31/WdfDriverStubUm.lib $L/ntdll.lib $L/mincore.lib
}
sambung ysltouch ysltouch && sambung yslsim tiruan_win || exit 1
for f in pelacak jalan lihat_baterai; do lld-link /nologo /entry:Mulai /machine:arm64 /subsystem:windows,10.0 /nodefaultlib /dynamicbase /nxcompat /out:bangun/$f.exe bangun/$f.obj bangun/ysl_crt.obj $L/kernel32.lib $L/user32.lib $L/gdi32.lib $L/shell32.lib $L/ntdll.lib || exit 1; done
# pembanding untuk emulator: tanpa load config, versi subsistem 10.0 (ditolak Windows) dan 6.02 (seperti alat Microsoft)
clang $F -DTANPA_LOAD_CONFIG -c ysl_crt.c -o bangun/crt_polos.obj || exit 1
for v in 10.0 6.02; do lld-link /nologo /entry:Mulai /machine:arm64 /subsystem:windows,$v /nodefaultlib /dynamicbase /nxcompat /out:bangun/polos-$v.exe bangun/pelacak.obj bangun/crt_polos.obj $L/kernel32.lib $L/user32.lib $L/gdi32.lib $L/shell32.lib || exit 1; done
for f in bangun/ysltouch.dll bangun/yslsim.dll bangun/pelacak.exe bangun/lihat_baterai.exe; do llvm-readobj --coff-load-config $f | grep -q "SecurityCookie: 0x18\|SecurityCookie: 0x14" || { echo "$f tanpa load config: Windows akan menolaknya"; exit 1; }; done
ls -la bangun/*.dll bangun/*.exe
llvm-readobj --file-headers --coff-imports --coff-exports bangun/ysltouch.dll | grep -E "Machine|Magic|Subsystem|Name:|Symbol:|MajorOperating|MajorSub" | tr '\n' ' '; echo
