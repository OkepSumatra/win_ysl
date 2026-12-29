"""Periksa driver kernel sebelum dibungkus: kepala berkas yang diterima Windows 11 ARM64, dan semua impornya memang ada.
Alasan tiap syarat: 22000 menolak driver bertanda TERMINAL_SERVER_AWARE dengan 0xC0000018 (dianggap driver sesi seperti win32k), lld memasang tanda itu sendiri kecuali /tsaware:no."""
import struct, sys
from pathlib import Path
SINI = Path(__file__).resolve().parent; salah = []
def buka(f):
    b = Path(f).read_bytes(); pe = struct.unpack_from("<I", b, 60)[0]; o = pe + 24; ns, = struct.unpack_from("<H", b, pe + 6); so, = struct.unpack_from("<H", b, pe + 20)
    S = [struct.unpack_from("<8sIIIIIIHHI", b, o + so + 40 * i) for i in range(ns)]; off = lambda r: next(r - s[2] + s[4] for s in S if s[2] <= r < s[2] + max(s[1], s[3]))
    return b, pe, o, S, off, [struct.unpack_from("<II", b, o + 112 + 8 * i) for i in range(16)]
def cstr(b, p): return b[p:b.index(0, p)].decode("latin1")
def impor(b, off, D):
    p = off(D[1][0])
    while True:
        t, _, _, n, iat = struct.unpack_from("<5I", b, p)
        if not n: return
        q = off(t or iat)
        while (v := struct.unpack_from("<Q", b, q)[0]): yield cstr(b, off(n)).lower(), cstr(b, off(v & 0x7FFFFFFF) + 2) if not v >> 63 else "#%d" % (v & 0xFFFF); q += 8
        p += 20
def syarat(x, kata):
    if not x: salah.append(kata)
f = sys.argv[1]; b, pe, o, S, off, D = buka(f); sifat, dll = struct.unpack_from("<H", b, pe + 22)[0], struct.unpack_from("<H", b, o + 70)[0]
syarat(struct.unpack_from("<H", b, pe + 4)[0] == 0xAA64, "bukan ARM64"); syarat(struct.unpack_from("<H", b, o + 68)[0] == 1, "bukan subsistem native")
syarat(not dll & 0x8000, "bertanda TERMINAL_SERVER_AWARE: ditolak 0xC0000018"); syarat(dll & 0x140 == 0x140, "tanpa DYNAMIC_BASE atau NX_COMPAT"); syarat(not sifat & 1 and D[5][1], "relokasinya dibuang")
syarat(struct.unpack_from("<II", b, o + 32) == (0x1000, 0x200), "perataan bagian aneh"); syarat(not any(s[9] & 0xA0000000 == 0xA0000000 for s in S), "ada bagian yang bisa ditulis sekaligus dijalankan")
syarat(struct.unpack_from("<I", b, o + 64)[0], "tanpa jumlah cek"); syarat(D[10][0] and struct.unpack_from("<Q", b, off(D[10][0]) + 0x58)[0], "tanpa kuki pengaman")
# jumlah cek dihitung ulang (berkas yang sudah ditandatangani dihitung sesudah tanda tangan; di sini belum)
ada = {}
for baris in (SINI / "ekspor_hp.txt").read_text(encoding="ascii").splitlines(): m, _, n = baris.partition(":"); ada.setdefault(m, set()).update(n.split())
I = list(impor(b, off, D))
for m, n in I: syarat(m in ada, "modul %s tidak dikenal" % m); syarat(m not in ada or n in ada[m], "%s tidak ada di %s" % (n, m))
print("%s: %d impor dari %s, sifat dll %04x -> %s" % (Path(f).name, len(I), ", ".join(sorted({m for m, _ in I})), dll, "LOLOS" if not salah else "GAGAL: " + "; ".join(salah))); sys.exit(bool(salah))
