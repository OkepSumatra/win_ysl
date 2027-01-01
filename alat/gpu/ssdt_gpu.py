#!/usr/bin/env python3
"""Tabel ACPI tambahan (SSDT) berisi satu perangkat: GPU0, ACPI\\YSLG0001, register GPU 0x01C00000 dan dua interupsi (GPU, layar). Dirakit langsung sebagai AML.
Windows dengan testsigning bisa memuat SSDT tambahan dari C:\\Windows\\System32\\ACPITABL.dat, jadi UEFI di HP tidak perlu dipasang ulang.
Pakai: ssdt_gpu.py <berkas keluaran> [-e]      -e: untuk Windows tiruan (YSLG0002 = tanpa GPU; nomor interupsi yang tidak dipakai mesin QEMU)

  Scope (\\_SB) { Device (GPU0) { Name (_HID, "YSLG0001") Name (_UID, Zero) Name (_CCA, Zero) Name (_CRS, ResourceTemplate () {
      Memory32Fixed (ReadWrite, 0x01C00000, 0x00040000) Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) {65} Interrupt (...) {104} }) } }"""
import struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1])); from dsdt_v13 import memori, panjang, perangkat, pkg, sela, telusuri
def rakit(emu):
    crs = (b'' if emu else memori(0x01C00000, 0x40000)) + (sela(220) + sela(221) if emu else sela(65) + sela(104)); isi = b'\x10' + pkg(b'\\_SB_' + perangkat('GPU0', 'YSLG0002' if emu else 'YSLG0001', crs))
    t = bytearray(b'SSDT' + struct.pack('<IBB6s8sI4sI', 36 + len(isi), 2, 0, b'YSLUFI', b'YSLGPU  ', 1, b'YSL ', 1) + isi); t[9] = -sum(t) & 255; return bytes(t)
if __name__ == '__main__':
    b = rakit('-e' in sys.argv); assert sum(b) & 255 == 0 and struct.unpack_from('<I', b, 4)[0] == len(b); print([x[:3] for x in telusuri(b, 36, len(b))]); Path(sys.argv[1]).write_bytes(b); print(sys.argv[1], len(b), 'byte')
