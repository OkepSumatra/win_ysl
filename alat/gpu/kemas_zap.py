#!/usr/bin/env python3
"""Menggabungkan a506_zap.mdt + a506_zap.b02 dari HP menjadi satu berkas untuk inti.c (bentuknya sama dengan alat/bare/kemas_fw.py).
Pakai: python -I kemas_zap.py <folder berisi a506_zap.*> <keluaran>"""
import struct, sys
from pathlib import Path
D, keluar = Path(sys.argv[1]), Path(sys.argv[2]); ZAP = 0x9B300000                      # a506.h: ZAP_FISIK
m = (D / 'a506_zap.mdt').read_bytes(); po, pn = struct.unpack_from('<I', m, 28)[0], struct.unpack_from('<H', m, 44)[0]
ph = [struct.unpack_from('<8I', m, po + 32 * i) for i in range(pn)]
muat = [(i, p) for i, p in enumerate(ph) if p[0] == 1 and p[6] >> 24 & 7 != 2 and p[5]]
assert m[:4] == b'\x7fELF' and len(muat) == 1 and muat[0][1][6] & 1 << 27 and ph[0][4] + ph[1][4] == len(m), 'bentuk a506_zap tidak dikenal'
i, p = muat[0]; d = (D / ('a506_zap.b%02d' % i)).read_bytes(); assert len(d) == p[4]
isi = bytearray(4096) + m; isi += bytes(-len(isi) % 16); letak = len(isi); isi += d; isi += bytes(-len(isi) % 16)
struct.pack_into('<8I', isi, 0, 0x464C5359, 13, ZAP, (p[5] + 4095) & ~4095, 1, 4096, len(m), 0); struct.pack_into('<4I', isi, 32, 0, letak, p[4], p[5])
keluar.write_bytes(isi); print(keluar.name, len(isi), 'byte')
