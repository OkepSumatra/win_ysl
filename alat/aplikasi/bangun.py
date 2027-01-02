"""Bangun WindowsRedmiS2.exe: menu, UEFI, device tree dan paket driver dibekukan ke dalamnya, lalu dikompilasi dengan csc bawaan Windows.
Pakai: bangun.py [image UEFI] [device tree] [hasil.exe]        (bawaan: boot-ysl-v17.img, dtb/uefi-ysl.dtb, WindowsRedmiS2.exe)"""
import hashlib, io, lzma, struct, subprocess, sys, zipfile, zlib
from pathlib import Path
SINI = Path(__file__).resolve().parent; AKAR = SINI.parent.parent; sys.path.insert(0, str(SINI.parent)); import buat_dualboot as D
CSC = "C:/Windows/Microsoft.NET/Framework64/v4.0.30319/csc.exe"


def ikon(jalur):
    """Dua kotak seperti menunya: atas terang (terpilih), bawah gelap."""
    def png(n):
        r = max(1, n // 6); baris = []
        for y in range(n):
            b = bytearray(b"\0")
            for x in range(n):
                dx, dy = max(r - x - 0.5, x + 0.5 - (n - r), 0), max(r - y - 0.5, y + 0.5 - (n - r), 0); a = max(0, min(1, r + 0.5 - (dx * dx + dy * dy) ** 0.5)) if dx and dy else 1
                k = n * 0.18 <= x + 0.5 <= n * 0.82; c = (245, 245, 245) if k and n * 0.20 <= y + 0.5 <= n * 0.47 else (0, 120, 212) if k and n * 0.53 <= y + 0.5 <= n * 0.80 else (28, 30, 34); b += bytes(c) + bytes([round(255 * a)])
            baris.append(bytes(b))
        k = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d)); return b"\x89PNG\r\n\x1a\n" + k(b"IHDR", struct.pack(">2I5B", n, n, 8, 6, 0, 0, 0)) + k(b"IDAT", zlib.compress(b"".join(baris), 9)) + k(b"IEND", b"")
    g = [(n, png(n)) for n in (16, 24, 32, 48, 64, 256)]; o = 6 + 16 * len(g); d = struct.pack("<3H", 0, 1, len(g))
    for n, p in g: d += struct.pack("<4B2H2I", n & 255, n & 255, 0, 0, 1, 32, len(p), o); o += len(p)
    jalur.write_bytes(d + b"".join(p for _, p in g))


def isi(uefi, dtb):
    """Menu ditautkan di dua letak dan dua tujuan; di luar instruksi _ke_kernel keduanya harus sama persis, jadi aman ditempel di mana pun."""
    (a, s), (b, t) = D.rakit(0x2267000, 0x1D80000, nama="aplikasi"), D.rakit(0x1503000, 0x40, nama="aplikasi"); k = s["_ke_kernel"] - s["_pintu"]; assert k == t["_ke_kernel"] - t["_pintu"] and len(a) == len(b)
    beda = {i & ~3 for i in range(len(a)) if a[i] != b[i]}; assert beda == {k}, f"menu bergantung pada letaknya: {beda}"
    for m, awal, lanjut in ((a, 0x2267000, 0x1D80000), (b, 0x1503000, 0x40)): assert struct.unpack_from("<I", m, k)[0] == 5 << 26 | (lanjut - awal - k) >> 2 & 0x3FFFFFF
    m, _ = D.muatan(uefi, dtb); menu = a[:k] + bytes(4) + a[k + 4:]; return b"YSLDB1\0\0" + struct.pack("<4I", len(menu), k, len(m), 0) + hashlib.sha256(menu + m).digest() + menu + m


SUMBER = ("DualBoot.cs", "Kartu.cs", "Lzma.cs", "Jendela.cs")


def driver_zip(ke):
    """Paket driver tanpa tanda tangan, waktunya dibekukan supaya hasil bangunnya sama setiap kali."""
    import paket_driver; d = D.KERJA / "driver"; versi = paket_driver.susun(d)
    with zipfile.ZipFile(ke, "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(d.rglob("*")):
            if f.is_file(): i = zipfile.ZipInfo(f.relative_to(d).as_posix(), (2026, 12, 29, 0, 0, 0)); i.compress_type = zipfile.ZIP_DEFLATED; z.writestr(i, f.read_bytes(), compresslevel=9)
    return versi


def gpu_lzma(ke):
    """Driver GPU di berkas sendiri, karena pilihan: zip tanpa pemampatan, lalu LZMA sekaligus (45 MB jadi 6 MB; deflate 10,5 MB). Dibuka oleh Lzma.cs dan Lzma.java. Hasilnya disimpan, karena memampatkannya butuh 15 detik."""
    import paket_driver; d = D.KERJA / "driver-gpu"; versi = paket_driver.susun_gpu(d); b = io.BytesIO(); urut = {n: i for i, n in enumerate(("yslgl.dll", "yslumd.dll", "yslumd64.dll", "yslumd32.dll"))}
    with zipfile.ZipFile(b, "w", zipfile.ZIP_STORED) as z: [z.writestr(zipfile.ZipInfo(f.name, (2026, 12, 29, 0, 0, 0)), f.read_bytes()) for f in sorted(d.iterdir(), key=lambda f: (urut.get(f.name, 9), f.name))]
    b = b.getvalue(); kepala = struct.pack("<II", len(b), zlib.crc32(b))
    if not (ke.exists() and ke.read_bytes()[:8] == kepala and lzma.decompress(ke.read_bytes()[8:]) == b): ke.write_bytes(kepala + lzma.compress(b, format=lzma.FORMAT_ALONE, filters=[dict(id=lzma.FILTER_LZMA1, preset=9 | lzma.PRESET_EXTREME, dict_size=1 << 26, lc=1, lp=2, pb=2, nice_len=273, mf=lzma.MF_BT4, depth=1000)]))
    return versi


def kompilasi(sumber, exe, o):
    r = subprocess.run([CSC, "/nologo", "/target:winexe", "/platform:anycpu", "/optimize+", "/warn:4", "/warnaserror+", "/utf8output", f"/out:{exe}", f"/win32icon:{o / 'ikon.ico'}", f"/win32manifest:{SINI / 'app.manifest'}", f"/resource:{o / 'isi.bin'},isi.bin", f"/resource:{o / 'driver.zip'},driver.zip", f"/resource:{o / 'gpu.lzma'},gpu.lzma", f"/resource:{SINI / 'windows/unattend.xml'},unattend.xml", f"/resource:{SINI / 'windows/pasang.cmd'},pasang.cmd",
                        "/r:System.IO.Compression.dll", "/r:System.IO.Compression.FileSystem.dll", "/r:System.Management.dll", *map(str, sumber)], capture_output=True, text=True, encoding="utf-8")
    assert r.returncode == 0, r.stdout[-3000:]


if __name__ == "__main__":
    uefi, dtb, exe = (Path(sys.argv[i + 1]) if len(sys.argv) > i + 1 else AKAR / n for i, n in enumerate(("boot-ysl-v17.img", "dtb/uefi-ysl.dtb", "WindowsRedmiS2.exe"))); o = D.KERJA / "aplikasi"; o.mkdir(parents=True, exist_ok=True)
    (o / "isi.bin").write_bytes(isi(uefi.read_bytes(), dtb.read_bytes())); ikon(o / "ikon.ico"); print("driver:", ", ".join(f"{n} {v.split(',')[1]}" for n, (v, _) in {**driver_zip(o / "driver.zip"), **gpu_lzma(o / "gpu.lzma")}.items()))
    kompilasi([SINI / n for n in SUMBER], exe, o); print(exe, exe.stat().st_size, "byte, sha256", hashlib.sha256(exe.read_bytes()).hexdigest()[:16])
