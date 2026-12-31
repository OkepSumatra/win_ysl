"""Uji pemilih berkas .esd di PC. Pakai: python uji_esd.py [java | wim [berkas.esd asli]]
java: Esd.java dengan kelas Android dari android.jar. wim: bagian "mesin esd" di mesin.c dibangun untuk PC dengan wimlib yang sama, lalu diberi berkas .esd asli, berkas buatan, dan berkas rusak; jawabannya dinilai Esd.java."""
import os, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
SINI = Path(__file__).resolve().parent; AKAR = SINI.parent.parent; sys.path.insert(0, str(SINI)); import tempat; JDK = tempat.jdk(); P = SINI / "app/java/io/github/okepsumatra/winysl"; JAR = next(iter(sorted(Path(tempat.sdk()).glob("platforms/android-*/android.jar"), reverse=True)))
CC = AKAR / "kompiler/isi/llvm-mingw-20261215-ucrt-x86_64/bin/clang.exe"; W = AKAR / "unduhan-sumber/isi/wimlib-1.14.5"; O = AKAR / "kompiler/hasil/android/wim-pc"


def susun(t):
    r = subprocess.run([str(JDK / "javac"), "-encoding", "UTF-8", "-source", "11", "-target", "11", "-nowarn", "-proc:none", "-cp", str(JAR), "-d", t, *(str(P / f"{k}.java") for k in ("Esd", "T", "Salah", "Akar")), str(SINI / "uji/EsdUji.java")], capture_output=True, text=True); assert not r.returncode, r.stderr[-2000:]
def java(t, *a): r = subprocess.run([str(JDK / "java"), "-Duser.language=in", "-Dstdout.encoding=UTF-8", "-cp", f"{t};{JAR}", "io.github.okepsumatra.winysl.EsdUji", str(SINI / "aset/setelan.txt"), str(AKAR / "alat/aplikasi/windows/unattend.xml"), *map(str, a)], capture_output=True, text=True, encoding="utf-8"); return r.returncode, r.stdout + r.stderr[-1500:]


def bangun_wim():
    """wimlib untuk PC (sekali saja), lalu fungsi dari mesin.c apa adanya; yang diganti hanya jenis huruf nama berkas di Windows."""
    O.mkdir(parents=True, exist_ok=True); (O / "config.h").write_text('#define PACKAGE "wimlib"\n#define PACKAGE_BUGREPORT ""\n#define PACKAGE_VERSION "1.14.5"\n#define VERSION "1.14.5"\n'); D = [str(CC), "--target=x86_64-w64-mingw32", "-O2", "-w", "-std=gnu99", "-D_FILE_OFFSET_BITS=64", "-D_WIN32_WINNT=0x0601", "-D_POSIX_C_SOURCE=200809L", "-DUNICODE", "-D_UNICODE", "-DHAVE_CONFIG_H", "-I", str(O), "-I", str(W / "include")]; (O / "lama.h").write_text("#include <stdio.h>\n#include <wchar.h>\n#define swprintf _swprintf\n"); D += ["-include", str(O / "lama.h")]      # swprintf tanpa ukuran, seperti di pustaka C lama yang dipakai wimlib
    f = [x for x in (W / "src").glob("*.c") if not x.name.startswith(("ntfs-3g", "unix_", "test_support"))]
    def satu(x):
        o = O / (x.stem + ".o")
        if not o.exists(): r = subprocess.run([*D, "-c", str(x), "-o", str(o)], capture_output=True, text=True); assert not r.returncode, x.name + r.stderr[-1500:]
        return str(o)
    with ThreadPoolExecutor(4) as p: obj = list(p.map(satu, f))
    m = (SINI / "mesin/mesin.c").read_text(encoding="utf-8"); a, z = m.index("static const char *sifat_win("), m.index("static enum wimlib_progress_status kemajuan("); s = m[a:z]
    for x, y in (("wimlib_get_image_property(w, g, n)", "sifat_pc(w, g, n)"), ("wimlib_get_error_string((enum wimlib_error_code)r)", "galat_pc(r)"), ("wimlib_open_wim(j, 0, &w)", "buka(j, &w)")): assert s.count(x) == 1, x; s = s.replace(x, y)
    (O / "esd_potong.h").write_text(s, encoding="utf-8"); e = O / "esd_pc.exe"; r = subprocess.run([str(CC), "--target=x86_64-w64-mingw32", "-O1", "-Wall", "-D_FILE_OFFSET_BITS=64", "-I", str(O), "-I", str(W / "include"), str(SINI / "uji/esd_pc.c"), *obj, "-lntdll", "-ladvapi32", "-lole32", "-luuid", "-lshlwapi", "-static", "-o", str(e)], capture_output=True, text=True); assert not r.returncode, r.stderr[-3000:]; return e


def uji_wim(asli):
    e = bangun_wim(); T = "12|Client|Professional|22000|318|en-US|Windows 11 Pro"; gagal = 0
    with tempfile.TemporaryDirectory(dir=O) as t:
        t = Path(t); (t / "isi").mkdir(); (t / "isi/a.txt").write_text("x" * 5000); susun(str(t))
        BUATAN = {"Pro yang diuji": ([T], "1Professional*"), "beberapa edisi": (["", "12|WindowsPE|WindowsPE|22631|1|en-US|PE", "12|Client|Core|22631|2861|de-DE|Windows 11 Home", "12|Client|Professional|22631|2861|de-DE|Windows 11 Pro"], "3Core 4Professional"), "tanpa jenis pemasangan (UUP)": (["12||Professional|22621|1|en-US|Windows 11 Pro"], "1Professional"), "x64": (["9|Client|Professional|22631|1|en-US|Windows 11 Pro"], "TOLAK Ini Windows untuk PC biasa"),
            "24H2": (["12|Client|Professional|26100|1|en-US|Windows 11 Pro"], "TOLAK Windows di berkas ini terlalu baru "), "Windows 10": (["12|Client|Professional|19045|1|en-US|Windows 10 Pro"], "TOLAK Windows di berkas ini terlalu lama "), "Server ARM64": (["12|Server|ServerStandard|22000|1|en-US|Server"], "TOLAK Tidak ada Windows yang bisa dipasang dari berkas ini"), "batas bawah": (["12|Client|Core|22000|1|en-US|a"], "1Core"), "batas atas": (["12|Client|Core|25899|1|en-US|a", "12|Client|Core|25900|1|en-US|a"], "1Core"), "garis tegak di nama": (["12|Client|Core|22000|1|en-US|a"], "1Core")}
        kasus = []
        for i, (n, (g, h)) in enumerate(BUATAN.items()): f = t / f"b{i}.wim"; r = subprocess.run([str(e), "buat", str(f), str(t / "isi"), *g], capture_output=True, text=True); assert not r.returncode, (n, r.stderr); kasus.append((n, f, h))
        utuh = (t / "b1.wim").read_bytes(); RUSAK = {"kosong": b"", "teks": b"bukan windows" * 999, "terpotong setengah": utuh[:len(utuh) // 2], "kepala saja": utuh[:208], "ekor hilang": utuh[:-300], "daftar gambar rusak": utuh[:-2000] + bytes(1500) + utuh[-500:]}
        for i, (n, d) in enumerate(RUSAK.items()): f = t / f"r{i}.esd"; f.write_bytes(d); kasus.append((n, f, "SEBAB"))
        kasus.append(("berkas tidak ada", t / "tidakada.esd", "SEBAB hilang")); kasus += [("berkas Microsoft asli", Path(asli), "4Core 5CoreSingleLanguage 6Professional*")] if asli else []
        if asli:
            with open(asli, "rb") as x: (t / "unduhan-putus.esd").write_bytes(x.read(30 << 20))
            kasus.append(("unduhan Microsoft yang putus di 30 MB", t / "unduhan-putus.esd", "SEBAB rusak"))
        keluar = []
        for i, (n, f, h) in enumerate(kasus): r = subprocess.run([str(e), str(f)], capture_output=True, text=True, timeout=60); assert r.returncode in (0, 1), (n, r.returncode, r.stderr); o = t / f"k{i}.txt"; o.write_text(r.stdout, encoding="utf-8"); keluar.append((r.returncode, o, r.stdout))
        nilai = java(str(t), *(o for _, o, _ in keluar))[1].splitlines(); assert len(nilai) == len(kasus), nilai
        for (n, f, h), v, (k, _, s) in zip(kasus, nilai, keluar): ok = (v.startswith("SEBAB") and k == 1 if h == "SEBAB" else v == h) and (h.startswith("SEBAB") or f"ukuran={f.stat().st_size}\n" in s); gagal += not ok; print(("LULUS " if ok else "GAGAL ") + n + ": " + v + ("" if ok else f" | seharusnya {h} | {s[:300]}"))
    print("SEMUA LULUS" if not gagal else f"{gagal} GAGAL"); return gagal


if __name__ == "__main__":
    a = sys.argv[1:]; k = 0
    if not a or a[0] == "java":
        with tempfile.TemporaryDirectory() as t: susun(t); k, s = java(t); print(s, end="")
    if not a or a[0] == "wim": k |= bool(uji_wim(a[1] if len(a) > 1 else None))
    sys.exit(k)
