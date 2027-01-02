"""Uji pembuka LZMA di kedua aplikasi (Lzma.java dan Lzma.cs): paket GPU yang asli, contoh acak dengan berbagai setelan, dan berkas rusak. Pembandingnya liblzma milik Python. Pakai: python uji_lzma.py [exe]"""
import lzma, random, shutil, struct, subprocess, sys, zlib
from pathlib import Path
SINI = Path(__file__).resolve().parent; AKAR = SINI.parent.parent; sys.path.insert(0, str(SINI)); import tempat; J = tempat.jdk(); P = SINI / "app/java/io/github/okepsumatra/winysl"; U = AKAR / "kompiler/hasil/uji-lzma"; C = U / "c"


def contoh():
    shutil.rmtree(U, ignore_errors=True); C.mkdir(parents=True); g = random.Random(7); asli = (AKAR / "kompiler/hasil/o/aplikasi/gpu.lzma").read_bytes(); (C / "paket.lz").write_bytes(asli); raw = lzma.decompress(asli[8:]); (C / "paket.asli").write_bytes(raw)
    for i in range(240):
        n = g.choice([0, 1, 2, 5, 273, 274, 4096, g.randrange(1, 70000), g.randrange(1, 400000)]); k = i % 6; p = g.randrange(len(raw) - n)
        d = [g.randbytes(n), bytes(n), raw[p:p + n], bytes(g.choice(b"abcd ") for _ in range(min(n, 50000))), (g.randbytes(37) * (n // 37 + 1))[:n], b"".join(g.choice([raw[p:p + 900], g.randbytes(7), b"\0" * 300]) for _ in range(n // 400 + 1))][k]; lc = g.randrange(5); lp = g.randrange(5 - lc); pb = g.randrange(5)
        x = struct.pack("<II", len(d), zlib.crc32(d)) + lzma.compress(d, format=lzma.FORMAT_ALONE, filters=[dict(id=lzma.FILTER_LZMA1, preset=g.choice([0, 3, 6, 9]), dict_size=g.choice([4096, 65536, 1 << 20, 1 << 26]), lc=lc, lp=lp, pb=pb)]); (C / f"a{i:03}.lz").write_bytes(x); (C / f"a{i:03}.asli").write_bytes(d)
        if len(d) > 60:
            r = bytearray(x); m = i % 3
            if m == 0: r[g.randrange(22, len(r) - 8 if len(r) > 40 else len(r))] ^= 1 << g.randrange(8)
            elif m == 1: r = r[:g.randrange(21, max(22, len(r) * 2 // 3))]
            else: r[g.randrange(4, 9)] ^= 0xFF
            if bytes(r) != x: (C / f"a{i:03}.rusak").write_bytes(r)


def java():
    (U / "k").mkdir(exist_ok=True); r = subprocess.run([str(J / "javac"), "-encoding", "UTF-8", "--release", "11", "-nowarn", "-d", str(U / "k"), str(P / "Lzma.java"), str(SINI / "uji/LzmaUji.java")], capture_output=True, text=True); assert not r.returncode, r.stderr
    r = subprocess.run([str(J / "java"), "-Xmx192m", "-cp", str(U / "k"), "io.github.okepsumatra.winysl.LzmaUji", str(C)], capture_output=True, text=True); print("Java:", (r.stdout + r.stderr[-800:]).strip()); return r.returncode


def cs(exe):
    s = r"""$ErrorActionPreference='Stop'; $t=[Reflection.Assembly]::LoadFile('%s').GetType('Lzma'); $u=$t.GetMethod('Urai'); $baik=0;$tolak=0;$salah=0;$utuh=0;$w=[Diagnostics.Stopwatch]::StartNew(); $sha=[Security.Cryptography.SHA256]::Create()
foreach($f in Get-ChildItem -LiteralPath '%s' | Sort-Object Name){ if($f.Extension -eq '.rusak'){ try { $x=[byte[]]$u.Invoke($null,[object[]]@(,[IO.File]::ReadAllBytes($f.FullName))); $y=[IO.File]::ReadAllBytes($f.FullName.Replace('.rusak','.asli')); if($x.Length -eq $y.Length -and [BitConverter]::ToString($sha.ComputeHash($x)) -eq [BitConverter]::ToString($sha.ComputeHash($y))){$utuh++}else{$salah++; "GAGAL diterima: $($f.Name)"} } catch { $tolak++ } } elseif($f.Extension -eq '.lz'){ try { $x=[byte[]]$u.Invoke($null,[object[]]@(,[IO.File]::ReadAllBytes($f.FullName))); $y=[IO.File]::ReadAllBytes($f.FullName.Replace('.lz','.asli')); if($x.Length -eq $y.Length -and [BitConverter]::ToString($sha.ComputeHash($x)) -eq [BitConverter]::ToString($sha.ComputeHash($y))){$baik++}else{$salah++; "GAGAL beda: $($f.Name)"} } catch { $salah++; "GAGAL $($f.Name): $($_.Exception.InnerException.Message)" } } }
"$(if($salah){'GAGAL'}else{'LULUS'}) $baik berkas sama persis, $tolak berkas rusak ditolak, $utuh kerusakannya tidak mengubah isi, $($w.ElapsedMilliseconds) ms"; exit $salah""" % (exe, C)
    (U / "uji.ps1").write_text(s, encoding="utf-8-sig"); r = subprocess.run(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(U / "uji.ps1")], capture_output=True, text=True); print("C#:", (r.stdout + r.stderr[-800:]).strip()); return r.returncode


if __name__ == "__main__": contoh(); g = java() + cs(Path(sys.argv[1] if len(sys.argv) > 1 else AKAR / "WindowsRedmiS2.exe").resolve()); shutil.rmtree(C, ignore_errors=True); print("SEMUA LULUS" if not g else f"{g} GAGAL"); sys.exit(g != 0)
