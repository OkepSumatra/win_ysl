"""Memeriksa berkas .inf dengan pemeriksa resmi WDK (infverif.dll; bentuk pemanggilannya dibaca dari alat build WDK sendiri). Pakai: python -I periksa_inf.py a.inf [b.inf ...]
Tiap berkas diperiksa dua kali: aturan umum, lalu aturan mode tanda tangan desktop yang dipakai proyek driver biasa. Keluar 1 bila ada galat."""
import ctypes as c, sys
from pathlib import Path
DLL = Path(__file__).resolve().parents[1] / "wdk/isi/c/build/10.0.26100.0/bin/x64/infverif.dll"
class Versi(c.Structure): _fields_ = [("arsitektur", c.c_uint16), ("mayor", c.c_uint32), ("minor", c.c_uint32), ("build", c.c_uint32), ("produk", c.c_uint8), ("rangkaian", c.c_uint16)]
class Galat(c.Structure): _fields_ = [("tingkat", c.c_uint32), ("kode", c.c_uint32), ("baris", c.c_uint32), ("target", c.c_wchar_p), ("berkas", c.c_wchar_p), ("pesan", c.c_wchar_p)]
PANGGIL = c.WINFUNCTYPE(c.c_uint32, c.c_uint32, c.c_uint32, c.c_void_p, c.c_void_p)
class Pilihan(c.Structure): _fields_ = [("ukuran", c.c_uint32), ("produk", c.c_wchar_p), ("kecuali", c.c_wchar_p), ("bendera", c.c_uint32), ("tingkat", c.c_uint32), ("os", Versi), ("kabar", PANGGIL), ("isi", c.c_void_p), ("n_aturan", c.c_uint32), ("aturan", c.c_void_p)]
def periksa(inf, bendera):
    temuan = []; jenis = []
    def kabar(t, f, data, _):
        jenis.append(t)
        if data and t in GALAT:
            g = c.cast(data, c.POINTER(Galat))[0]; temuan.append((g.tingkat, g.kode, g.baris, g.target, g.pesan))
        return 0
    d = c.WinDLL(str(DLL)); p = Pilihan(); p.ukuran = c.sizeof(p); p.bendera = bendera; p.tingkat = 4; p.kabar = PANGGIL(kabar)
    r = d.RunInfVerif(c.byref(p), (c.c_wchar_p * 1)(str(Path(inf).resolve())), 1); return r, jenis, temuan
GALAT = {4}                                             # jenis kabar yang membawa temuan (dilihat dari inf yang sengaja dirusak)
if __name__ == "__main__":
    salah = 0
    for f in sys.argv[1:]:
        for nama, b in (("umum", 0), ("desktop", 0x80)):
            r, j, t = periksa(f, b); print(f"{Path(f).name} [{nama}]: hasil {r:#x}, kabar {sorted(set(j))}, {len(t)} temuan")
            for x in t: print("   ", *x); salah += x[0] <= 1
    sys.exit(bool(salah))
