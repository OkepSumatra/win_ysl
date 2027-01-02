"""Membangun WindowsRedmiS2.apk tanpa Gradle: mesin (NDK), sumber daya (aapt2), Java (javac + d8), lalu tanda tangan (apksigner).
Menu, UEFI dan paket driver diambil dari hasil bangun aplikasi PC (alat/aplikasi/bangun.py), jadi isinya sama persis.
Pakai: python bangun.py [hasil.apk]        Butuh ANDROID_HOME (build-tools 34 atau lebih baru, platform android-35) dan JAVA_HOME (JDK 17)."""
import hashlib, os, secrets, shutil, subprocess, sys, zipfile
from pathlib import Path
SINI = Path(__file__).resolve().parent; AKAR = SINI.parent.parent; sys.path.insert(0, str(SINI)); import bangun_mesin, tempat
from tempat import E
APP = SINI / "app"; O = AKAR / "kompiler/hasil/android/apk"; PC = AKAR / "kompiler/hasil/o/aplikasi"; KUNCI = SINI / "kunci"; WAKTU = (2026, 12, 30, 0, 0, 0)

def jalan(*a, **k):
    r = subprocess.run([str(x) for x in a], capture_output=True, text=True, encoding="utf-8", errors="replace", **k); pesan = (r.stdout + r.stderr).strip()
    if r.returncode: raise SystemExit(f"gagal: {Path(str(a[0])).name}\n{pesan[-3000:]}")
    return pesan

def kunci():
    """Kunci penanda APK. Dibuat sekali dan tidak pernah diterbitkan; kalau hilang, versi baru tidak bisa menimpa yang lama."""
    ks, pw = KUNCI / "winysl.jks", KUNCI / "sandi.txt"
    if not ks.exists(): KUNCI.mkdir(exist_ok=True); pw.write_text(secrets.token_urlsafe(24)); jalan(tempat.jdk() / f"keytool{E}", "-genkeypair", "-keystore", ks, "-storepass:file", pw, "-keypass:file", pw, "-alias", "winysl", "-keyalg", "RSA", "-keysize", "3072", "-validity", "12000", "-dname", "CN=Windows Redmi S2"); print("kunci baru dibuat:", ks)
    return ks, pw

def main(hasil):
    SDK, JDK = tempat.sdk(), tempat.jdk()
    bt = max((p for p in (SDK / "build-tools").iterdir() if (p / f"aapt2{E}").exists()), key=lambda p: [int(x) for x in p.name.split("-")[0].split(".")]); jar = max((SDK / "platforms").glob("android-3[4-9]/android.jar")); java = JDK / f"java{E}"
    bangun_mesin.main(); shutil.rmtree(O, ignore_errors=True); (O / "aset").mkdir(parents=True); (O / "kelas").mkdir()
    for a, b in ((PC / "isi.bin", "isi.bin"), (PC / "driver.zip", "driver.zip"), (PC / "gpu.lzma", "gpu.lzma"), (AKAR / "alat/aplikasi/windows/unattend.xml", "unattend.xml"), (AKAR / "alat/aplikasi/windows/pasang.cmd", "pasang.cmd"), (SINI / "aset/setelan.txt", "setelan.txt")): shutil.copyfile(a, O / "aset" / b)
    jalan(bt / f"aapt2{E}", "compile", "--dir", APP / "res", "-o", O / "res.zip"); jalan(bt / f"aapt2{E}", "link", "-I", jar, "--manifest", APP / "AndroidManifest.xml", "-A", O / "aset", "-0", "bin", "-0", "zip", "-0", "lzma", "--java", O / "gen", "-o", O / "dasar.apk", O / "res.zip")
    sumber = [*(APP / "java").rglob("*.java"), *(O / "gen").rglob("*.java")]; pesan = jalan(JDK / f"javac{E}", "-encoding", "UTF-8", "-Xlint:all,-options,-serial,-deprecation", "-Werror", "-source", "8", "-target", "8", "-bootclasspath", f"{jar}{os.pathsep}{bt / 'core-lambda-stubs.jar'}", "-d", O / "kelas", *sumber); pesan and print(pesan)
    jalan(java, "-cp", bt / "lib/d8.jar", "com.android.tools.r8.D8", "--release", "--min-api", "26", "--lib", jar, "--output", O, *(O / "kelas").rglob("*.class"))
    with zipfile.ZipFile(O / "dasar.apk") as a, zipfile.ZipFile(O / "gabung.apk", "w") as b:
        for i in a.infolist(): j = zipfile.ZipInfo(i.filename, WAKTU); j.compress_type = i.compress_type; b.writestr(j, a.read(i))
        for n, f in (("classes.dex", O / "classes.dex"), ("lib/arm64-v8a/libmesin.so", bangun_mesin.HASIL)): j = zipfile.ZipInfo(n, WAKTU); j.compress_type = zipfile.ZIP_DEFLATED; b.writestr(j, f.read_bytes())
    jalan(bt / f"zipalign{E}", "-f", "-p", "4", O / "gabung.apk", O / "rata.apk"); ks, pw = kunci(); jalan(java, "-jar", bt / "lib/apksigner.jar", "sign", "--ks", ks, "--ks-pass", f"file:{pw}", "--ks-key-alias", "winysl", "--v4-signing-enabled", "false", "--out", hasil, O / "rata.apk")
    print(jalan(java, "-jar", bt / "lib/apksigner.jar", "verify", "--print-certs", "--min-sdk-version", "26", hasil).splitlines()[0]); b = Path(hasil).read_bytes(); print(hasil, f"{len(b):,} byte, sha256", hashlib.sha256(b).hexdigest())

if __name__ == "__main__": main(Path(sys.argv[1]) if len(sys.argv) > 1 else AKAR / "WindowsRedmiS2.apk")
