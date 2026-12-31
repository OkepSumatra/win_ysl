"""Kode sumber lengkap libmesin.so (GPL-3.0-or-later) dalam satu zip, untuk dilampirkan ke setiap rilis yang memuat APK. Pakai: sumber_mesin.py <hasil.zip>"""
import hashlib, re, sys, zipfile
from pathlib import Path
SINI = Path(__file__).resolve().parent; AKAR = SINI.parent.parent
BACA = """Complete source of libmesin.so, the root engine inside WindowsRedmiS2.apk. It is distributed under the GPL-3.0-or-later as a whole.

unduhan-sumber/   the unmodified archives of wimlib 1.14.5 and ntfs-3g 2026.12.17, with their licence texts
alat/android/mesin/   the code of this project, including tambalan.py, which patches copies of two of their files while building
alat/android/bangun_mesin.py   the build script; it checks the archives by SHA-256

Build: Python 3 and the Android NDK r27 (set ANDROID_NDK_HOME, or ANDROID_HOME with the NDK inside), then

    python alat/android/bangun_mesin.py

See BUILDING.md in the repository: https://github.com/OkepSumatra/win_ysl
"""


def main(ke):
    tar = sorted((AKAR / "unduhan-sumber").glob("*.t*gz")); skrip = (SINI / "bangun_mesin.py").read_text(encoding="utf-8"); assert len(tar) == 2
    for t in tar: assert hashlib.sha256(t.read_bytes()).hexdigest() in skrip, f"{t.name} bukan arsip yang dipakai bangun_mesin.py"
    f = [*tar, *sorted(x for x in (SINI / "mesin").iterdir() if x.is_file() and x.suffix in (".c", ".h", ".py")), SINI / "bangun_mesin.py", SINI / "tempat.py", AKAR / "alat/lokal.contoh.py"]
    with zipfile.ZipFile(ke, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("README.txt", BACA); z.write(AKAR / "terbit/THIRD-PARTY.md", "THIRD-PARTY.md"); z.write(AKAR / "terbit/LICENSE", "LICENSE")
        for x in f: z.write(x, x.relative_to(AKAR).as_posix(), zipfile.ZIP_STORED if x in tar else zipfile.ZIP_DEFLATED)
    print(ke, Path(ke).stat().st_size, "byte,", len(f) + 3, "berkas")


if __name__ == "__main__": main(sys.argv[1])
