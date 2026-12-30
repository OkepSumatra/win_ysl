"""Uji berkas padat (padat.c) dan pembaca wimlib di HP yang tersambung, sebagai pemakai biasa (tanpa root): python uji_padat.py [banyak benih]"""
import subprocess, sys
from pathlib import Path
import bangun_mesin as M, tempat
n = int(sys.argv[1]) if len(sys.argv) > 1 else 3
w, t = M.sumber(); cc = str(tempat.clang()); o = M.O.parent / "uji-padat"; l = [x for x in (M.HASIL.with_name("tautan.txt")).read_text().splitlines() if not x.endswith("/mesin/mesin.o")]
(o.with_suffix(".txt")).write_text("\n".join(l)); r = subprocess.run([cc, "--target=aarch64-linux-android28", "-static", "-O2", "-D_FILE_OFFSET_BITS=64", "-I", str(M.SINI / "mesin"), "-I", str(w / "include"), str(M.SINI / "uji/uji_padat.c"), f"@{o.with_suffix('.txt')}", "-Wl,--gc-sections", "-o", str(o)], capture_output=True, text=True); assert not r.returncode, r.stderr
subprocess.run(tempat.adb("push", str(o), "/data/local/tmp/winysl/uji-padat"), capture_output=True, check=True); r = subprocess.run(tempat.adb("shell", "cd /data/local/tmp/winysl; chmod 755 uji-padat; for i in " + " ".join(map(str, range(n))) + "; do ./uji-padat $i || break; done"), capture_output=True, text=True); print(r.stdout, r.stderr); sys.exit(r.stdout.count("LULUS") != n)
