"""Susun paket driver tanpa tanda tangan untuk aplikasi: .inf, .sys/.dll, dan katalog dari Inf2Cat (juga tanpa tanda tangan). Tanda tangannya dibuat aplikasi di PC pemakai dengan kunci sekali pakai.
Pakai: paket_driver.py [folder hasil]        (bawaan: kompiler/hasil/driver)"""
import hashlib, shutil, struct, subprocess, sys
from pathlib import Path
SINI = Path(__file__).resolve().parent; ALAT = SINI.parent; AKAR = ALAT.parent; INF2CAT = AKAR / "wdk/isi/c/bin/10.0.26100.0/x86/Inf2Cat.exe"
PAKET = {"sentuh": ("sentuh/paket", "ysltouch", "dll", None), "suara": ("suara/win/paket", "yslsuara", "sys", "suara/win/bangun"), "tombol": ("tombol/paket", "ysltombol", "sys", "tombol/bangun"), "wifi": ("wifi/win/paket", "yslwifi", "sys", "wifi/win/bangun")}


def tanpa_tanda_tangan(b):
    """Buang tanda tangan yang menempel di ujung berkas PE, dan nolkan rujukannya."""
    b = bytearray(b); e = struct.unpack_from("<I", b, 60)[0]; d = e + 24 + 112 + 4 * 8; a, n = struct.unpack_from("<2I", b, d)
    if a: assert a + n == len(b), "tanda tangan bukan di ujung"; struct.pack_into("<2I", b, d, 0, 0); del b[a:]
    return bytes(b)


def susun(ke):
    shutil.rmtree(ke, ignore_errors=True); hasil = {}
    for p, (inf, n, j, bangun) in PAKET.items():
        d = ke / p; d.mkdir(parents=True); shutil.copy(ALAT / inf / f"{n}.inf", d); biner = (ALAT / bangun if bangun else ALAT / inf) / f"{n}.{j}"; (d / f"{n}.{j}").write_bytes(tanpa_tanda_tangan(biner.read_bytes()))
        r = subprocess.run([str(INF2CAT), f"/driver:{d}", "/os:10_CO_ARM64", "/uselocaltime"], capture_output=True, text=True); assert r.returncode == 0 and (d / f"{n}.cat").exists(), r.stdout[-1500:]; isi = sorted(x.name for x in d.iterdir()); assert isi == sorted([f"{n}.inf", f"{n}.{j}", f"{n}.cat"]), isi
        t = (d / f"{n}.inf").read_text(encoding="utf-8", errors="replace"); assert ".bin" not in t.replace("; ", ""), "INF masih memuat berkas firmware"; hasil[p] = t.split("DriverVer")[1].split("=")[1].split("\n")[0].strip(), sum(x.stat().st_size for x in d.iterdir())
    return hasil


if __name__ == "__main__": k = Path(sys.argv[1]) if len(sys.argv) > 1 else AKAR / "kompiler/hasil/driver"; [print(f"{n}: DriverVer {v}, {b} byte") for n, (v, b) in susun(k).items()]
