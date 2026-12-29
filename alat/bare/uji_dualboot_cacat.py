"""Pembuktian bahwa uji_dualboot.py menangkap kesalahan: tiap bug sengaja harus membuat skenario pasangannya gagal.
Pakai: uji_dualboot_cacat.py <boot-dualboot.img> <boot.img Android> <image UEFI> [bagian/banyak]"""
import contextlib, io, os, shutil, sys, tempfile
from pathlib import Path
import uji_dualboot as u, buat_dualboot as b
S, C, P = "bare/pemilih.S", "bare/pemilih.c", "bare/pembuka.c"
BUG = [
    ("x2 dan x3 tidak dikembalikan", S, "    bl      _kembali\n    ldp     x0, x1, [x13]\n    ldp     x2, x3, [x13, #16]\n", "    bl      _kembali\n    ldp     x0, x1, [x13]\n", "android_bawaan"),
    ("vektor galat menu tertinggal", S, "    msr     vbar_el1, x3\n", "", "android_bawaan"),
    ("kernel dimasuki satu instruksi terlalu jauh", S, "    b       _kernel_lanjut\n", "    b       _kernel_lanjut + 4\n", "android_bawaan"),
    ("tombol daya yang masih ditekan dianggap pilihan", C, "int stabil = tombol(), calon", "int stabil = 0, calon", "daya_masih_ditekan"),
    ("gambar bootloader tidak dikembalikan", C, "salin16(layar.dasar, LOGO, layar.isi); wr(R(PIN)", "wr(R(PIN)", "android_bawaan"),
    ("pin volume tidak dikembalikan", C, "wr(R(PIN), pin); sinkron(); return 0;", "(void)pin; sinkron(); return 0;", "android_bawaan"),
    ("device tree Android tertimpa sebelum isinya diperiksa", C, "salin16(FD, isi, m->nfd);", "salin16(DTB, isi + m->nfd, m->ndtb); salin16(FD, isi, m->nfd);", "isi_rusak"),
    ("isi UEFI tidak diperiksa", C, "if (jumlah8(FD, m->nfd) != m->jumlah) return 0;", "(void)jumlah8;", "isi_rusak"),
    ("sisa UEFI diisi nol, bukan 0xFF", C, "~0ull, FD_N", "0, FD_N", "windows_ingat"),
    ("lebar titik layar salah hitung", C, "layar.dasar + b * layar.baris + x * layar.byte", "layar.dasar + b * layar.baris + x * 3", "gambar_32"),
    ("mode pengecas tidak dikenali", C, '"androidboot.mode=charger"', '"androidboot.mode=chargr"', "pengecas"),
    ("ingatan Windows tidak dihapus", C, "if (ingat == 'W') (void)spmi_tulis(pon, INGAT, 0);", "", "balik_android"),
    ("tegangan L12 salah", P, "{0x4B, 12, 2950000}", "{0x4B, 12, 1800000}", "daya_mati_semua"),
    ("jalur prosesor daya ditinggal terbuka", P, "    smd_lepas(&k);           /*", "    /*", "daya_mati_semua"),
    ("CPU dipindah sebelum PLL-nya siap", P, "    wr(R(PLL), 7); sinkron(); h_tunda(10);\n    if (pindah(K1, 0x501)) return -4;\n", "    if (pindah(K1, 0x501)) return -4;\n    wr(R(PLL), 7); sinkron(); h_tunda(10);\n", "windows_dipilih"),
    ("nomor seri tidak dipindah", C, "    if (n) memcpy((u8 *)(u64)(d + m->seri), seri, 16);\n", "    (void)n;\n", "windows_ingat"),
    ("nomor seri dibaca sesudah device tree-nya tertimpa", C, "n = seri_hp(dtb, seri); salin16(d, isi + m->nfd, m->ndtb);", "n; salin16(d, isi + m->nfd, m->ndtb); n = seri_hp(dtb, seri);", "windows_ingat"),
    ("RAM selalu dianggap 4 GB", C, "if (a <= 0x40000000) return 0x40000000;", "if (a <= 0x40000000) return 0x10000000;", "ram_3gb"),
    ("ukuran RAM di device tree UEFI tidak ikut diganti", C, " wr(R(d + m->ram + 12), __builtin_bswap32(0x80000000u - ram));", "", "ram_3gb"),
    ("RAM berlubang dianggap tersambung", C, "r[i][0] < ujung && r[i][1] >= ujung", "r[i][0] < ujung", "ram_acak"),
    ("RAM yang tidak dikenal tetap dijalankan", C, "return !n && letak == 0x40000000 ? 0x40000000 : 0;", "return letak == 0x40000000 ? 0x40000000 : 0x10000000;", "ram_susunan"),
    ("lebar alamat di device tree diabaikan", C, 'nama(s, b, "#address-cells")) ka = be(v);', 'nama(s, b, "#address-cell")) ka = be(v);', "ram_acak"),
    ("panjang sifat device tree tidak diperiksa", C, "if (m > uk - p - 8 || q >= uk - ss) break;", "if (q >= uk - ss) break;", "ram_acak"),
    ("interupsi prosesor daya dibiarkan menggantung (galat di HP 29 Des)", C, "int i = diamkan_interupsi();", "int i = 0; (void)diamkan_interupsi;", "daya_mati_semua"),
]
if __name__ == "__main__":
    img, asli, uefi = (Path(x).read_bytes() for x in sys.argv[1:4]); m, n = (int(x) for x in (sys.argv[4] if len(sys.argv) > 4 else "0/1").split("/")); A = u.SINI.parent; _, k, dtb, _ = b.bongkar(asli); lolos = 0
    for nama, berkas, a, c, sk in (BUG[m::n] if n > 0 else BUG[m:m - n]):      # 5/-1 = hanya bug nomor 5
        with tempfile.TemporaryDirectory(dir=b.KERJA) as t:
            t = Path(t); [shutil.copytree(A / d, t / d, ignore=shutil.ignore_patterns("*.py", "*.sh", "bangun", "win", "paket*")) for d in ("bare", "inti", "YslTouchDxe")]; f = t / berkas; s = f.read_text(encoding="utf-8"); assert s.count(a) == 1, f"{nama}: potongan tidak ketemu ({s.count(a)})"; f.write_text(s.replace(a, c), encoding="utf-8")
            kernel, _, _ = b.susun(k, uefi, (A.parent / "dtb/uefi-ysl.dtb").read_bytes(), t / "bare", f"cacat{os.getpid()}"); o = io.StringIO()
            with contextlib.redirect_stdout(o): g = u.skenario(img, asli, uefi, [sk], t / "bare", kernel)
        lolos += not g; print(("ketahuan " if g else "TIDAK KETAHUAN ") + nama + " | " + o.getvalue().strip()[:150], flush=True)
    sys.exit(lolos != 0)
