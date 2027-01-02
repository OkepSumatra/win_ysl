"""Membangun mesin (program root) untuk aplikasi Android: wimlib + libntfs-3g + mkntfs + kode sendiri di mesin/. Tanpa make dan configure; hanya butuh NDK dan Python.
Pakai: python bangun_mesin.py      hasil: ../../kompiler/hasil/android/mesin"""
import hashlib, os, re, subprocess, sys, tarfile, urllib.request
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "mesin")); from tambalan import TAMBALAN
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import tempat

SINI = Path(__file__).resolve().parent; AKAR = SINI.parent.parent; SUMBER = AKAR / "unduhan-sumber"; O = AKAR / "kompiler/hasil/android/o"; HASIL = AKAR / "kompiler/hasil/android/mesin"
PAKET = {"wimlib-1.14.5.tar.gz": ("https://wimlib.net/downloads/", "84221a3abd5b91228f15f8e6065c335a336237b5738197b75bf419eea561a194", "wimlib-1.14.5"),
         "ntfs-3g_ntfsprogs-2026.12.17.tgz": ("https://tuxera.com/opensource/", "dc40c20fbfc559629155980c58e71e3565a127775129715e765e6ec940f5b774", "ntfs-3g-2026.12.17")}
KHUSUS = {"mkntfs.c": ["-Dmain=mkntfs_main"], "blob_table.c": ["-std=gnu99"]}      # blob_table: _Static_assert-nya bukan konstanta menurut clang

def sumber():
    for n, (u, h, d) in PAKET.items():
        f = SUMBER / n
        if not f.exists(): SUMBER.mkdir(exist_ok=True); print("mengunduh", u + n); f.write_bytes(urllib.request.urlopen(u + n, timeout=60).read())
        assert hashlib.sha256(f.read_bytes()).hexdigest() == h, f"checksum {n} salah"
        if not (SUMBER / "isi" / d).is_dir():
            with tarfile.open(f) as t: t.extractall(SUMBER / "isi", filter="data")
    return [SUMBER / "isi" / x[2] for x in PAKET.values()]

def main():
    w, n = sumber(); cc = tempat.clang(); assert cc.exists(), f"NDK tidak ada: {cc}"
    dasar = [str(cc), "--target=aarch64-linux-android28", "-mcpu=cortex-a53", "-O2", "-ffunction-sections", "-fdata-sections", "-fno-strict-aliasing", "-fvisibility=hidden", "-D_FILE_OFFSET_BITS=64", "-D_GNU_SOURCE", "-DHAVE_CONFIG_H", "-fstack-protector-strong", "-D_FORTIFY_SOURCE=2", *(f"-ffile-prefix-map={x}=." for x in (AKAR, AKAR.as_posix()))]
    am = (w / "Makefile.am").read_text(encoding="utf-8"); daftar = re.search(r"^libwim_la_SOURCES =(.*?)^\s*$", am, re.S | re.M)[1]; fw = [w / x for x in re.findall(r"src/[\w-]+\.c", daftar)] + [w / f"src/{x}.c" for x in ("ntfs-3g_apply", "ntfs-3g_capture", "unix_apply", "unix_capture")]
    lewat = {"unix_io.c", "win32_io.c", "realpath.c"}; fn = [x for x in sorted((n / "libntfs-3g").glob("*.c")) if x.name not in lewat] + [n / "ntfsprogs" / x for x in ("mkntfs.c", "attrdef.c", "boot.c", "sd.c", "utils.c")]
    kerja = []
    for nama, berkas, opsi in (("wimlib", fw, ["-I", SINI / "mesin", "-I", O / "cw", "-I", w / "include", "-I", n / "include", "-w", "-DHAVE_FFS"]), ("ntfs3g", fn, ["-I", O / "cn", "-I", n / "include/ntfs-3g", "-I", n / "include", "-w"]), ("mesin", sorted((SINI / "mesin").glob("*.c")), ["-isystem", O / "cn", "-isystem", w / "include", "-isystem", n / "include", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Wno-sign-compare", "-Werror=implicit-function-declaration"])):
        for f in berkas: kerja.append((f, O / nama / (f.stem + ".o"), [str(x) for x in opsi] + KHUSUS.get(f.name, [])))
    for x, y in (("cw", "setelan_wimlib.h"), ("cn", "setelan_ntfs3g.h")): (O / x).mkdir(parents=True, exist_ok=True); t = (SINI / "mesin" / y).read_bytes(); q = O / x / "config.h"; q.exists() and q.read_bytes() == t or q.write_bytes(t)
    def salin(f, isi): f.parent.mkdir(parents=True, exist_ok=True); f.exists() and f.read_bytes() == isi or f.write_bytes(isi); return f
    for i, (f, o, opsi) in enumerate(kerja):
        if f.name in TAMBALAN:
            t = f.read_text(encoding="utf-8")
            for a, b in TAMBALAN[f.name]: assert t.count(a) == 1, f"tambalan {f.name} tidak cocok: {a[:60]!r}"; t = t.replace(a, b)
            kerja[i] = (salin(O / "tambalan" / f.name, t.encode()), o, opsi)
    kepala = max(x.stat().st_mtime for x in [*(SINI / "mesin").glob("*.h"), O / "cw/config.h", O / "cn/config.h", Path(__file__)])
    def susun(k):
        f, o, opsi = k; o.parent.mkdir(parents=True, exist_ok=True)
        if o.exists() and o.stat().st_mtime > max(f.stat().st_mtime, kepala): return None
        r = subprocess.run([*dasar, *opsi, "-c", str(f), "-o", str(o)], capture_output=True, text=True, errors="replace"); return (f.name, r.returncode, r.stderr) if r.returncode or r.stderr else (f.name, 0, "")
    with ThreadPoolExecutor(5) as p: h = [x for x in p.map(susun, kerja) if x]
    for a, k, e in h: e.strip() and print(f"--- {a}\n{e[:1500]}")
    gagal = [a for a, k, e in h if k]; print(len(h), "berkas disusun,", len(kerja) - len(h), "tidak berubah,", len(gagal), "gagal"); assert not gagal, gagal
    m = HASIL.with_name("tautan.txt"); m.write_text("\n".join(str(o).replace("\\", "/") for _, o, _ in kerja))
    r = subprocess.run([str(cc), "--target=aarch64-linux-android28", "-static", "-Wl,--gc-sections", "-Wl,-z,max-page-size=16384", "-s", f"@{m}", "-o", str(HASIL)], capture_output=True, text=True, errors="replace"); print(r.stderr[:3000]); assert not r.returncode, "tautan gagal"
    b = HASIL.read_bytes(); print(HASIL.name, len(b), "byte", hashlib.sha256(b).hexdigest()[:16])

if __name__ == "__main__": main()
