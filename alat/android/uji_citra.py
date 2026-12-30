"""Uji boot.img versi Android (Citra.java) di PC, memakai seluruh uji aplikasi PC (alat/aplikasi/uji_aplikasi.py): hasilnya dibandingkan dengan pembuat Python, dan dijalankan di CPU tiruan.
Pakai: python uji_citra.py [asli bentuk letak ulang salah emulator cacat]"""
import os, shutil, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
SINI = Path(__file__).resolve().parent; AKAR = SINI.parent.parent; sys.path.insert(0, str(SINI.parent / "aplikasi")); os.environ["KERJA"] = str(AKAR / "kompiler/hasil/android/citra"); Path(os.environ["KERJA"]).mkdir(parents=True, exist_ok=True); import uji_aplikasi as U
sys.path.insert(0, str(SINI)); import tempat; JDK = tempat.jdk(); ISI = AKAR / "kompiler/hasil/o/aplikasi/isi.bin"; PAKET = SINI / "app/java/io/github/okepsumatra/winysl"; KELAS = ("Der", "T", "B", "Salah", "Pohon", "Isi", "Citra")

def susun(ke, ganti=None):
    s = Path(ke) / "s"; s.mkdir(parents=True, exist_ok=True)
    for k in KELAS: t = (PAKET / f"{k}.java").read_text(encoding="utf-8"); (s / f"{k}.java").write_text(ganti(t) if ganti and k == "Citra" else t, encoding="utf-8")
    shutil.copy(SINI / "uji/CitraUji.java", s); r = subprocess.run([str(JDK / "javac"), "-encoding", "UTF-8", "--release", "11", "-nowarn", "-d", str(ke), *map(str, s.glob("*.java"))], capture_output=True, text=True); assert not r.returncode, r.stderr[-1500:]; return Path(ke)

def jalankan(kelas, *a): r = subprocess.run([str(JDK / "java"), "-Xmx400m", "-Duser.language=in", "-Dstdout.encoding=UTF-8", "-cp", str(kelas), "io.github.okepsumatra.winysl.CitraUji", str(ISI), "pasang" if len(a) > 1 else "periksa", *map(str, a)], capture_output=True, timeout=100); return r.returncode, r.stdout.decode("utf-8", "replace") + r.stderr.decode("utf-8", "replace")
U.jalankan = jalankan

def uji_ulang(k, t):
    f = U.ASLI["utama"]; o1, o2, o4 = t / "satu.img", t / "dua.img", t / "naik.img"; r, x = jalankan(k, f, o1); assert r == 0, x; r, x = jalankan(k, o1, o2); assert r == 0 and "sudah ada, terbaru" in x, x; assert o1.read_bytes() == o2.read_bytes(); yield "LULUS menu diganti: hasilnya sama persis dengan menambal boot.img asli"
    r, x = jalankan(k, AKAR / "kompiler/hasil/boot-dualboot-1.0.img", o4); assert r == 0 and "sudah ada, lama" in x, x; assert o4.read_bytes() == o1.read_bytes(); yield "LULUS menu 1.0 (yang terpasang di HP) dikenali sebagai lama dan diganti"
    r = subprocess.run([str(JDK / "java"), "-Xmx400m", "-cp", str(k), "io.github.okepsumatra.winysl.CitraUji", str(ISI), "lepas", str(o1), str(t / "lepas.img")], capture_output=True); assert not r.returncode, r.stdout; a, b = U.urai_img(f.read_bytes()), U.urai_img((t / "lepas.img").read_bytes()); assert a[1:4] == b[1:4]; yield "LULUS menu dilepas: kernel, device tree dan ramdisk kembali sama dengan boot.img ROM"

def uji_salah(k, t):
    for x in U.uji_salah(k, t):      # zip tidak dipakai di Android: partisinya dibaca langsung
        if not any(q in x for q in (": zip ", "GAGAL zip ")): yield x

def uji_cacat(k, t):
    b1 = lambda n: lambda e, d: U.uji_bentuk(e, d, [n])
    BUG = [("kembali ke kernel satu instruksi terlalu jauh", "(tujuan - l) >> 2 & 0x3FFFFFF", "(tujuan - l + 4) >> 2 & 0x3FFFFFF", b1("tanpa EFI")), ("lompatan ke menu dihitung dari byte 0", "(awal - letak) >> 2)", "awal >> 2)", b1("Image tepat rata 4096")), ("panjang kernel asli tidak dicatat", "B.t32(r, m + 12, kernel.length); ", "", b1("tanpa EFI")), ("sha1 kepala tidak dihitung ulang", "System.arraycopy(a.digest(), 0, kep, 576, 20);", "", b1("tanpa EFI")),
           ("letak dtbo tidak digeser", "o + geser", "o", b1("versi 1 dengan dtbo")), ("letak device tree tidak dijaga", "% 8 != sisa) h.write", "% 8 == 9) h.write", U.uji_letak), ("ramdisk ikut hilang", "System.arraycopy(ekor, 0, r, hal + B.rata(k.length, hal), ekor.length); ", "", b1("tanpa EFI")), ("HP lain diterima", "if (c == null) throw", "if (c == null && d.size() > 99) throw", uji_salah), ("jumlah periksa kernel diabaikan", "B.i32(b, e) != B.crc(k) || ", "", uji_salah), ("batas kernel tidak diperiksa", "if (ujung > BATAS_KERNEL)", "if (ujung > Integer.MAX_VALUE)", uji_salah)]
    def satu(i):
        n, a, b, uji = BUG[i]; s = (PAKET / "Citra.java").read_text(encoding="utf-8"); assert s.count(a) == 1, (n, s.count(a)); d = susun(t / f"cacat{i}", lambda x: x.replace(a, b)); (d / "k").mkdir()
        try: buruk = next((x for x in uji(d, d / "k") if not x.startswith("LULUS")), None)
        except AssertionError as e: buruk = f"AssertionError {str(e)[:120]}"
        return f"LULUS ketahuan: {n} | {str(buruk).strip()[:130]}" if buruk else f"GAGAL TIDAK KETAHUAN: {n}"
    with ThreadPoolExecutor(3) as p: yield from p.map(satu, range(len(BUG)))

if __name__ == "__main__":
    semua = {"asli": U.uji_asli, "bentuk": U.uji_bentuk, "letak": U.uji_letak, "ulang": uji_ulang, "salah": uji_salah, "emulator": U.uji_emulator, "cacat": uji_cacat}; gagal = 0
    with tempfile.TemporaryDirectory(dir=os.environ["KERJA"]) as d:
        k = susun(Path(d) / "kelas")
        for n in sys.argv[1:] or semua:
            w = time.time(); (Path(d) / n).mkdir()
            try:
                for x in semua[n](k, Path(d) / n): print(x); gagal += not x.startswith("LULUS")
            except AssertionError as e: print("GAGAL", n, str(e)[:600]); gagal += 1
            print(f"-- {n}: {time.time() - w:.0f} detik")
    print("SEMUA LULUS" if not gagal else f"{gagal} GAGAL"); sys.exit(bool(gagal))
