"""Susun paket driver tanpa tanda tangan untuk aplikasi: .inf, .sys/.dll, dan katalog dari Inf2Cat (juga tanpa tanda tangan). Tanda tangannya dibuat aplikasi di PC pemakai dengan kunci sekali pakai.
Driver GPU dipaket terpisah (susun_gpu), karena hanya dipasang kalau pemakai memilihnya. Firmware pabrik tidak pernah ikut: itu diambil UEFI dari HP masing-masing.
Pakai: paket_driver.py [folder hasil] [folder hasil GPU]        (bawaan: kompiler/hasil/driver dan kompiler/hasil/driver-gpu)"""
import hashlib, re, shutil, struct, subprocess, sys
from pathlib import Path
SINI = Path(__file__).resolve().parent; ALAT = SINI.parent; AKAR = ALAT.parent; INF2CAT = AKAR / "wdk/isi/c/bin/10.0.26100.0/x86/Inf2Cat.exe"
PAKET = {"sentuh": ("sentuh/paket", "ysltouch", "dll", None), "suara": ("suara/win/paket", "yslsuara", "sys", "suara/win/bangun"), "tombol": ("tombol/paket", "ysltombol", "sys", "tombol/bangun"), "wifi": ("wifi/win/paket", "yslwifi", "sys", "wifi/win/bangun")}


def tanpa_tanda_tangan(b):
    """Buang tanda tangan yang menempel di ujung berkas PE, dan nolkan rujukannya."""
    b = bytearray(b); e = struct.unpack_from("<I", b, 60)[0]; d = e + 24 + {0x10B: 96, 0x20B: 112}[struct.unpack_from("<H", b, e + 24)[0]] + 4 * 8; a, n = struct.unpack_from("<2I", b, d)
    if a: assert a + n == len(b), "tanda tangan bukan di ujung"; struct.pack_into("<2I", b, d, 0, 0); del b[a:]
    return bytes(b)


def susun(ke):
    shutil.rmtree(ke, ignore_errors=True); hasil = {}
    for p, (inf, n, j, bangun) in PAKET.items():
        d = ke / p; d.mkdir(parents=True); shutil.copy(ALAT / inf / f"{n}.inf", d); biner = (ALAT / bangun if bangun else ALAT / inf) / f"{n}.{j}"; (d / f"{n}.{j}").write_bytes(tanpa_tanda_tangan(biner.read_bytes()))
        katalog(d, n); isi = sorted(x.name for x in d.iterdir()); assert isi == sorted([f"{n}.inf", f"{n}.{j}", f"{n}.cat"]), isi
        t = (d / f"{n}.inf").read_text(encoding="utf-8", errors="replace"); assert ".bin" not in t.replace("; ", ""), "INF masih memuat berkas firmware"; hasil[p] = t.split("DriverVer")[1].split("=")[1].split("\n")[0].strip(), sum(x.stat().st_size for x in d.iterdir())
    return hasil



def katalog(d, n):
    r = subprocess.run([str(INF2CAT), f"/driver:{d}", "/os:10_CO_ARM64", "/uselocaltime"], capture_output=True, text=True); assert r.returncode == 0 and (d / f"{n}.cat").exists(), r.stdout[-1500:]


MESA = ("yslumd.dll", "yslgl.dll", "yslumd64.dll", "yslumd32.dll"); TAMBAHAN_GPU = ("PASANG-GPU.cmd", "LEPAS-GPU.cmd"); POLA_FIRMWARE = ("a530_pm4.fw", "a530_pfp.fw", "a506_zap.mdt", "a506_zap.b02", "zap.bin")
def susun_gpu(ke):
    """yslgpu.sys dan driver Mesa tanpa tanda tangan, katalog, tabel ACPI, skrip pasang dan lepas."""
    shutil.rmtree(ke, ignore_errors=True); ke.mkdir(parents=True); t = re.sub(r"(?m)^;(UMD|X64|X86);", "", (ALAT / "gpu/win/paket/yslgpu.inf").read_text(encoding="utf-8")); (ke / "yslgpu.inf").write_text(t, encoding="utf-8", newline="\r\n"); assert all(t.count(n) >= 3 for n in MESA)
    for n, s in (("yslgpu.sys", ALAT / "gpu/win/bangun/yslgpu.sys"), *((n, AKAR / "gpu-bahan/umd" / n) for n in MESA)): (ke / n).write_bytes(tanpa_tanda_tangan(s.read_bytes()))
    katalog(ke, "yslgpu"); sys.path.insert(0, str(ALAT / "gpu")); import ssdt_gpu; (ke / "ssdt-gpu.aml").write_bytes(ssdt_gpu.rakit(False)); [shutil.copy(ALAT / "gpu/pasang" / n, ke) for n in TAMBAHAN_GPU]; shutil.copy(ALAT / "gpu/mesa/LISENSI-MESA.txt", ke)
    isi = {x.name: x.read_bytes() for x in ke.iterdir()}; assert sorted(isi) == sorted(["yslgpu.inf", "yslgpu.sys", "yslgpu.cat", "ssdt-gpu.aml", "LISENSI-MESA.txt", *MESA, *TAMBAHAN_GPU]), sorted(isi)
    for n in POLA_FIRMWARE:      # firmware pabrik tidak boleh terbawa; dicocokkan per 32 byte kalau salinannya ada di PC ini
        f = AKAR / "gpu-bahan" / n
        if f.exists(): b = f.read_bytes(); p = {b[i:i + 32] for i in range(0, len(b) - 32, 32) if len(set(b[i:i + 32])) > 6}; assert not any(q in d for q in p for d in (isi["yslgpu.sys"], isi["yslgpu.inf"], isi["ssdt-gpu.aml"])), f"{n} ada di dalam paket"
    return {"gpu": (t.split("DriverVer")[1].split("=")[1].split("\n")[0].strip(), sum(map(len, isi.values())))}


if __name__ == "__main__": k = [Path(x) for x in sys.argv[1:3]] + [AKAR / "kompiler/hasil/driver", AKAR / "kompiler/hasil/driver-gpu"][len(sys.argv[1:3]):]; [print(f"{n}: DriverVer {v}, {b} byte") for n, (v, b) in {**susun(k[0]), **susun_gpu(k[1])}.items()]
