"""Menggabungkan firmware prosesor bantu (.mdt + .bXX) dari HP menjadi satu berkas untuk inti.c.
Pakai: python kemas_fw.py <nama> <nomor PAS> <alamat tujuan hex> <keluaran>"""
import struct, sys
from pathlib import Path
nama, pas, dasar, keluar = sys.argv[1], int(sys.argv[2]), int(sys.argv[3], 16), Path(sys.argv[4])
D = Path(__file__).resolve().parents[2] / "firmware-hp" / "modem" / "image"
m = (D / f"{nama}.mdt").read_bytes(); phoff, phn = struct.unpack_from("<I", m, 28)[0], struct.unpack_from("<H", m, 44)[0]
ph = [struct.unpack_from("<8I", m, phoff + 32 * i) for i in range(phn)]
muat = [(i, p) for i, p in enumerate(ph) if p[0] == 1 and p[6] >> 24 & 7 != 2 and p[5]]
awal = min(p[3] for _, p in muat); akhir = (max(p[3] + p[5] for _, p in muat) + 4095) & ~4095
isi, daftar = bytearray(4096), []
letak_meta = len(isi); isi += m; isi += bytes(-len(isi) % 16)
for i, p in muat:
    f = D / f"{nama}.b{i:02d}"; d = f.read_bytes() if p[4] else b""; assert len(d) == p[4], (f, len(d), p[4])
    daftar.append((p[3] - awal, len(isi), p[4], p[5])); isi += d; isi += bytes(-len(isi) % 16)
assert len(daftar) <= 16
struct.pack_into("<8I", isi, 0, 0x464C5359, pas, dasar, akhir - awal, len(daftar), letak_meta, len(m), 0)
for k, x in enumerate(daftar): struct.pack_into("<4I", isi, 32 + 16 * k, *x)
keluar.write_bytes(isi); print(f"{keluar.name}: {len(isi)} byte, {len(daftar)} bagian, {awal:#x} -> {dasar:#x}, {akhir - awal:#x} byte")
