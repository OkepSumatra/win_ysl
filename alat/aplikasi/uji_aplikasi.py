"""Uji bagian boot.img di WindowsRedmiS2.exe dari luar, lewat --tanpa-jendela, seperti pemakai memakainya. Tidak menyentuh HP.
Pakai: uji_aplikasi.py [exe] [kelompok ...]      kelompok: asli, bentuk, letak, emulator, salah, ulang, cacat"""
import hashlib, os, struct, subprocess, sys, tempfile, threading, time, zipfile, zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
SINI = Path(__file__).resolve().parent; AKAR = SINI.parent.parent; sys.path[:0] = [str(SINI.parent), str(SINI.parent / "bare")]
import buat_dualboot as D, lokal      # lokal.py: salin dari lokal.contoh.py
UEFI, DTB = (AKAR / "boot-ysl-v17.img").read_bytes(), (AKAR / "dtb/uefi-ysl.dtb").read_bytes(); HAL = 2048
ASLI = {k: Path(v) for k, v in lokal.BOOT.items()}
os.environ["WINDOWSREDMIS2_LANG"] = "id"; rata = D.rata; NAMA = lambda: f"apl{os.getpid()}-{threading.get_ident()}"      # uji berjalan bersamaan, berkas antaranya tidak boleh bertabrakan


def jalankan(exe, *a): r = subprocess.run([str(exe), "--tanpa-jendela", *map(str, a)], capture_output=True, timeout=100); return r.returncode, r.stdout.decode("utf-8")
def rakit_img(kernel_terurai, dtb, ramdisk, *, kepala=None, versi=0, kedua=b"", dt=b"", dtbo=b"", dtb2=b"", nama_gzip=b"", ekor=b"", tingkat=6):
    """boot.img tiruan, ditulis terpisah dari kode yang diuji."""
    c = zlib.compressobj(tingkat, zlib.DEFLATED, -15); g = b"\x1f\x8b\x08" + (b"\x08" if nama_gzip else b"\0") + bytes(4) + b"\x02\x03" + (nama_gzip + b"\0" if nama_gzip else b"") + c.compress(kernel_terurai) + c.flush() + struct.pack("<II", zlib.crc32(kernel_terurai), len(kernel_terurai)); k = g + dtb; p = lambda b: b.ljust(rata(len(b), HAL), b"\0")
    h = bytearray(kepala or bytes(HAL)); h[:8] = b"ANDROID!"; struct.pack_into("<10I", h, 8, len(k), 0x80008000, len(ramdisk), 0x81000000, len(kedua), 0x80F00000 if kedua else 0, 0x80000100, HAL, len(dt) or versi, 0x200001A2)
    if versi: struct.pack_into("<IQI", h, 1632, len(dtbo), HAL + sum(len(p(x)) for x in (k, ramdisk, kedua)) if dtbo else 0, 1648 if versi == 1 else 1660)
    if versi == 2: struct.pack_into("<IQ", h, 1648, len(dtb2), 0x81F00000)
    s = hashlib.sha1(); [s.update(x + struct.pack("<I", len(x))) for x in [k, ramdisk, kedua] + ([dt] if dt else []) + ([dtbo] if versi else []) + ([dtb2] if versi == 2 else [])]; h[576:608] = s.digest() + bytes(12); return bytes(h) + b"".join(p(x) for x in (k, ramdisk, kedua, dt, dtbo, dtb2)) + ekor
def urai_img(b):
    """(kepala, kernel terurai, dtb, ramdisk, sesudah ramdisk, panjang gzip)"""
    h = struct.unpack_from("<10I", b, 8); k = b[HAL:HAL + h[0]]; z = zlib.decompressobj(31); u = z.decompress(k); assert z.eof; o = HAL + rata(h[0], HAL); e = o + rata(h[2], HAL); return h, u, z.unused_data, b[o:o + h[2]], b[e:], len(k) - len(z.unused_data)
def letak_muatan(k, n): return next(i for i in range(rata(n, 4096), rata(n, 4096) + (1 << 20), 4096) if struct.unpack_from("<I", k, i)[0] == 0x574C5359)
def tanpa_efi(k): o, t = D.lompatan(k); assert o == 4; return struct.pack("<II", 5 << 26 | t >> 2, 0) + k[8:]


def periksa_hasil(asal, hasil, harap=None):
    """Hasil aplikasi = hasil pembuat Python, dan semua yang bukan kernel tetap sama."""
    a, b = urai_img(asal), urai_img(hasil); baru, simbol, _ = D.susun(harap or a[1], UEFI, DTB, nama=NAMA()); assert b[1] == baru, "kernel hasil berbeda dari pembuat Python"
    assert b[2] == a[2] and b[3] == a[3] and b[0][1:] == a[0][1:] and b[5] % 8 == a[5] % 8, "device tree, ramdisk atau kepala berubah"; assert hasil[48:576] == asal[48:576] and hasil[608:1632] == asal[608:1632] and hasil[1660:HAL] == asal[1660:HAL]
    h = struct.unpack_from("<10I", hasil, 8); s = hashlib.sha1(); k = hasil[HAL:HAL + h[0]]; bagian = [k, b[3]]; o = HAL + rata(h[0], HAL) + rata(h[2], HAL); bagian.append(hasil[o:o + h[4]]); o += rata(h[4], HAL)
    if h[8] > 4: bagian.append(hasil[o:o + h[8]]); o += rata(h[8], HAL)
    if h[8] in (1, 2):
        n, l = struct.unpack_from("<IQ", hasil, 1632); bagian.append(hasil[o:o + n]); assert not n or l == o, "letak dtbo tidak digeser"; o += rata(n, HAL)
        if h[8] == 2: n = struct.unpack_from("<I", hasil, 1648)[0]; bagian.append(hasil[o:o + n]); o += rata(n, HAL)
    assert len(hasil) == o, "ada sisa di belakang"; [s.update(x + struct.pack("<I", len(x))) for x in bagian]; assert hasil[576:596] == s.digest() and not any(hasil[596:608]), "sha1 kepala salah"; a2 = HAL + rata(struct.unpack_from("<I", asal, 8)[0], HAL); assert hasil[HAL + rata(h[0], HAL):] == asal[a2:a2 + o - HAL - rata(h[0], HAL)], "bagian sesudah kernel berubah"
    return len(baru)


def uji_asli(exe, t):
    def satu(n):
        f = ASLI[n]; b = f.read_bytes(); o = t / f"{n}.img"; w = time.time(); r, k = jalankan(exe, f, o); w = time.time() - w; assert r == 0, k; assert f.read_bytes() == b, "berkas asal berubah"; u = periksa_hasil(b, o.read_bytes()); return f"LULUS hasil {n}: {k.splitlines()[1]}, Image {u} byte, {len(b) >> 20} -> {o.stat().st_size / 1048576:.1f} MiB, {w:.1f} detik"
    with ThreadPoolExecutor(3) as p: yield from p.map(satu, ASLI)


ACAK = lambda n, s: b"".join(hashlib.sha256(b"%d-%d" % (s, i)).digest() for i in range(n // 32 + 1))[:n]
def bahan(): a = urai_img(ASLI["utama"].read_bytes()); return a[1][:0x1D81000].ljust(0x1D82A00, b"\x5a"), a[2]      # kernel dipendekkan supaya cepat


def uji_bentuk(exe, t, hanya=None):
    efi, ysl = bahan(); acak = ACAK
    bentuk = {"tanpa EFI": dict(kernel_terurai=tanpa_efi(efi)), "Image tepat rata 4096": dict(kernel_terurai=efi[:0x1D81000]), "nama berkas di gzip": dict(kernel_terurai=efi, nama_gzip=b"Image"), "ramdisk kedua dan sisa partisi": dict(kernel_terurai=efi, kedua=acak(5000, 1), ekor=acak(9000, 2)),
              "versi 1 dengan dtbo": dict(kernel_terurai=efi, versi=1, dtbo=acak(3000, 3)), "versi 1 tanpa dtbo": dict(kernel_terurai=efi, versi=1), "versi 2, dtb terpisah": dict(kernel_terurai=efi, versi=2, dtbo=acak(100, 4), dtb=b"", dtb2=ysl), "dt gaya Qualcomm": dict(kernel_terurai=efi, dtb=b"", dt=b"QCDT" + bytes(2044) + ysl)}
    def dua(n):
        d = dict(dtb=ysl, ramdisk=acak(70001, 5)); d.update(bentuk[n]); b = rakit_img(d.pop("kernel_terurai"), d.pop("dtb"), d.pop("ramdisk"), **d); f = t / (n.replace(" ", "-") + ".img"); f.write_bytes(b); o = t / ("hasil-" + f.name); r, k = jalankan(exe, f, o); assert r == 0, (n, k); periksa_hasil(b, o.read_bytes()); return f"LULUS bentuk: {n}"
    with ThreadPoolExecutor(3) as p: yield from p.map(dua, hanya or bentuk)


def uji_letak(exe, t):
    efi, ysl = bahan(); acak = ACAK
    def tiga(x):      # device tree asal di semua letak mod 8
        n, b = 0, b""
        while not b or urai_img(b)[5] % 8 != x: b = rakit_img(efi, ysl, acak(100, 6), nama_gzip=b"I" * (n + 1)); n += 1
        f = t / f"mod{x}.img"; f.write_bytes(b); o = t / f"hasil-mod{x}.img"; r, k = jalankan(exe, f, o); assert r == 0, k; periksa_hasil(b, o.read_bytes()); return x
    with ThreadPoolExecutor(3) as p: yield f"LULUS letak device tree mod 8 dijaga: {list(p.map(tiga, range(8)))}"


def uji_ulang(exe, t):
    """Berkas yang sudah berisi menu, zip ROM, nama hasil."""
    f = ASLI["utama"]; a = f.read_bytes(); o1, o2 = t / "satu.img", t / "dua.img"; r, k = jalankan(exe, f, o1); assert r == 0; r, k = jalankan(exe, o1, o2); assert r == 0 and "sudah ada" in k, k; assert o1.read_bytes() == o2.read_bytes(); yield "LULUS menu lama diganti: hasilnya sama persis dengan menambal boot.img asli"
    z = t / "rom.zip"
    with zipfile.ZipFile(z, "w", zipfile.ZIP_DEFLATED) as q: q.writestr("META-INF/com/google/android/updater-script", "x"); q.writestr("install/boot.img", b"salah"); q.writestr("boot.img", a); q.writestr("system.new.dat.br", os.urandom(1000))
    o3 = t / "zip.img"; r, k = jalankan(exe, z, o3); assert r == 0 and "rom.zip > boot.img" in k, k; assert o3.read_bytes() == o1.read_bytes(); yield "LULUS boot.img di dalam zip ROM"
    r, k = jalankan(exe, f, f); assert r == 1 and "menimpa" in k and f.read_bytes() == a; r, k = jalankan(exe, o1, str(o1).upper().replace("\\", "/")); assert r == 1 and "menimpa" in k, k; yield "LULUS berkas asal tidak bisa ditimpa"
    lama = AKAR / "kompiler/hasil/boot-dualboot-1.0.img"; o4 = t / "naik.img"; r, k = jalankan(exe, lama, o4); assert r == 0 and "sudah ada" in k, k; assert o4.read_bytes() == o1.read_bytes(); yield "LULUS menu dari aplikasi 1.0 (yang terpasang di HP) diganti dengan yang baru"


def uji_salah(exe, t):
    """Tiap berkas harus ditolak dengan pesan yang tepat, tanpa meninggalkan hasil."""
    a = ASLI["utama"].read_bytes(); h, u, dtb, ram, _, ng = urai_img(a); pendek = u[:0x1D82A00]; bukan = bytearray(dtb); q = bukan.index(struct.pack(">II", 8, 0), struct.unpack_from(">I", dtb, 8)[0]); 
    while struct.unpack_from(">II", bukan, q - 8)[0] != 8: q = bukan.index(struct.pack(">II", 8, 0), q + 4)
    bukan[q:q + 8] = struct.pack(">II", 0x1000B, 8); rusak = bytearray(a); rusak[HAL + 9_000_000] ^= 0x10; crc = bytearray(a); crc[HAL + ng - 8] ^= 1; v3 = bytearray(a); struct.pack_into("<I", v3, 40, 3); hal = bytearray(a); struct.pack_into("<I", hal, 36, 1234); teks = lambda s: s.encode()
    besar = u + bytes(0x3000000 - len(u)); arm = bytearray(pendek); arm[56:60] = b"\0\0\0\0"; awal = bytearray(pendek); awal[:8] = bytes(8); acak = os.urandom(1 << 20)
    def zipa(*n):
        f = t / f"z{len(os.listdir(t))}.zip"
        with zipfile.ZipFile(f, "w") as q: [q.writestr(x, b"isi") for x in n]
        return f.read_bytes()
    kasus = [("berkas kosong", b"", "bukan boot.img"), ("berkas acak", acak, "bukan boot.img"), ("teks", teks("halo\n" * 900), "bukan boot.img"), ("lk2nd", Path(lokal.LK2ND).read_bytes(), "bukan lk2nd"), ("image UEFI", UEFI, "image UEFI"), ("boot-dualboot versi percobaan", None, "versi percobaan"),
             ("terpotong di kernel", a[:9_000_000], "terpotong"), ("terpotong di ramdisk", a[:-400_000], "terpotong"), ("satu bit kernel berubah", bytes(rusak), "rusak"), ("jumlah periksa gzip berubah", bytes(crc), "jumlah periksanya"), ("kepala versi 3", bytes(v3), "bergaya baru"), ("ukuran halaman aneh", bytes(hal), "ukuran halaman"),
             ("HP lain", rakit_img(pendek, bytes(bukan), ram), "bukan untuk Redmi S2"), ("tanpa device tree", rakit_img(pendek, b"", ram), "tidak ada device tree"), ("kernel terlalu besar", rakit_img(besar, dtb, ram, tingkat=1), "terlalu besar"), ("ramdisk membuat hasil lewat 64 MiB", rakit_img(u, dtb, os.urandom(49 << 20)), "partisi boot"),
             ("kernel 32-bit", rakit_img(bytes(arm), dtb, ram), "64-bit"), ("awal kernel aneh", rakit_img(bytes(awal), dtb, ram), "Awal kernel"), ("zip tanpa boot.img", zipa("system.img"), "tidak ada boot.img"), ("zip kernel", zipa("anykernel.sh", "Image.gz-dtb"), "AnyKernel"), ("zip terpotong", zipa("boot.img", "b", "c")[:-60], "zip ini rusak")]
    b = bytearray(D.susun(u, UEFI, DTB, nama=NAMA())[0]); struct.pack_into("<I", b, letak_muatan(b, len(u)) + 12, 0); lama = rakit_img(bytes(b), dtb, ram)      # versi percobaan: panjang kernel asli tidak dicatat
    def satu(i):
        n, b, pesan = kasus[i]; b = lama if b is None else b; k = ""; f = t / f"salah{i}.img"; f.write_bytes(b); o = t / f"salah{i}-hasil.img"; r, k = jalankan(exe, f, o); sisa = [x.name for x in t.iterdir() if x.name.startswith(f"salah{i}-")]
        return f"LULUS ditolak: {n} -> {k[k.find('GAGAL: ') + 7:].strip()[:150]}" if r == 1 and pesan in k and "GAGAL: " in k and not sisa else f"GAGAL {n}: kode {r}, sisa {sisa}, {k.strip()[:300]}"
    with ThreadPoolExecutor(3) as p: yield from p.map(satu, range(len(kasus)))


def uji_emulator(exe, t):
    """Kode mesin hasil aplikasi dijalankan di CPU tiruan: Android dan Windows, untuk tiap kernel."""
    a = urai_img(ASLI["utama"].read_bytes()); (t / "tanpa-efi.img").write_bytes(rakit_img(tanpa_efi(a[1]), a[2], a[3])); f = dict(ASLI, **{"tanpa EFI": t / "tanpa-efi.img"}); p = []
    for i, (n, x) in enumerate(f.items()): o = t / f"emu{i}.img"; r, k = jalankan(exe, x, o); assert r == 0, k; p.append((n, subprocess.Popen([sys.executable, "-u", str(SINI.parent / "bare/uji_dualboot.py"), str(o), str(x), str(AKAR / "boot-ysl-v17.img"), "android_bawaan", "android_dipilih", "isi_rusak", "galat", "daya_mati_semua", "windows_ingat", "ram_3gb"] + (["windows_dipilih"] if i in (1, 3) else []), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)))
    for n, q in p: k = q.communicate(timeout=110)[0]; yield f"{'LULUS' if not q.returncode else 'GAGAL'} emulator, kernel {n}: " + ("; ".join(b.split(" ", 1)[1].split(":")[0] for b in k.splitlines() if b.startswith("LULUS ")) if not q.returncode else k[-1500:])


def uji_cacat(exe, t):
    """Pembuktian bahwa uji di atas menangkap kesalahan: tiap bug sengaja di aplikasi harus membuat kelompok pasangannya gagal."""
    import bangun; o = D.KERJA / "aplikasi"; s = (SINI / "DualBoot.cs").read_text(encoding="utf-8"); b1 = lambda n: lambda e, d: uji_bentuk(e, d, [n])
    BUG = [("kembali ke kernel satu instruksi terlalu jauh", "(uint)(tujuan - l) >> 2 & 0x3FFFFFF", "(uint)(tujuan - l + 4) >> 2 & 0x3FFFFFF", b1("tanpa EFI")), ("lompatan ke menu dihitung dari byte 0", "(uint)(awal - letak) >> 2)", "(uint)awal >> 2)", b1("Image tepat rata 4096")), ("panjang kernel asli tidak dicatat", "B.Tulis(r, m + 12, (uint)Kernel.Length); ", "", b1("tanpa EFI")),
           ("sha1 kepala tidak dihitung ulang", "Buffer.BlockCopy(a.Hash, 0, kep, 576, 20);", "", b1("tanpa EFI")), ("letak dtbo tidak digeser", "o + (ulong)(long)geser", "o", b1("versi 1 dengan dtbo")), ("letak device tree tidak dijaga", "% 8 != sisa) h.Write", "% 8 == 9) h.Write", uji_letak), ("ramdisk ikut hilang", "Buffer.BlockCopy(Ekor, 0, r, Hal + B.Rata(k.Length, Hal), Ekor.Length); return r;", "return r;", b1("tanpa EFI")),
           ("HP lain diterima", "if (Hp == null)", "if (Hp == null && d.Count > 99)", uji_salah), ("jumlah periksa kernel diabaikan", "B.U32(b, i) == crc && ", "", uji_salah), ("batas kernel tidak diperiksa", "if (ujung > BATAS_KERNEL)", "if (ujung > int.MaxValue)", uji_salah), ("berkas asal boleh ditimpa", "StringComparison.OrdinalIgnoreCase)) throw new Salah(\"Hasilnya tidak", "StringComparison.Ordinal)) throw new Salah(\"Hasilnya tidak", uji_ulang)]
    def satu(i):
        n, a, b, uji = BUG[i]; assert s.count(a) == 1, (n, s.count(a)); d = t / f"cacat{i}"; d.mkdir(); (d / "a.cs").write_text(s.replace(a, b), encoding="utf-8"); bangun.kompilasi([d / "a.cs", SINI / "Kartu.cs", SINI / "Jendela.cs"], d / "a.exe", o); (d / "k").mkdir()
        try: buruk = next((x for x in uji(d / "a.exe", d / "k") if not x.startswith("LULUS")), None)
        except AssertionError as e: buruk = f"AssertionError {str(e)[:120]}"
        return f"LULUS ketahuan: {n} | {str(buruk).strip()[:130]}" if buruk else f"GAGAL TIDAK KETAHUAN: {n}"
    with ThreadPoolExecutor(3) as p: yield from p.map(satu, range(len(BUG)))


if __name__ == "__main__":
    a = sys.argv[1:]; exe = Path(a.pop(0)) if a and a[0].endswith(".exe") else AKAR / "WindowsRedmiS2.exe"; semua = {"asli": uji_asli, "bentuk": uji_bentuk, "letak": uji_letak, "ulang": uji_ulang, "salah": uji_salah, "emulator": uji_emulator, "cacat": uji_cacat}; gagal = 0
    for n in a or semua:
        w = time.time()
        with tempfile.TemporaryDirectory(dir=D.KERJA) as t:
            try:
                for b in semua[n](exe, Path(t)): gagal += not b.startswith("LULUS"); print(b, flush=True)
            except Exception as e: import traceback; gagal += 1; print(f"GAGAL {n}: {type(e).__name__} {str(e)[:500]} ({Path(traceback.extract_tb(e.__traceback__)[-1].filename).name} baris {traceback.extract_tb(e.__traceback__)[-1].lineno})", flush=True)
        print(f"   {n}: {time.time() - w:.0f} detik", flush=True)
    print("SEMUA LULUS" if not gagal else f"{gagal} GAGAL"); sys.exit(gagal != 0)
