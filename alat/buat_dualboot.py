"""Sisipkan menu "Android atau Windows" ke dalam boot.img Android. Berkas asli hanya dibaca, hasilnya berkas baru.
Pakai: buat_dualboot.py <boot.img Android> <image UEFI> <device tree UEFI dari dtb_uefi.py> <hasil.img>

Yang berubah di kernel Android hanya satu instruksi (lompatan di byte 4, atau di byte 0 pada kernel tanpa EFI). Menu, BootShim, isi FD UEFI, dan device tree untuk UEFI ditaruh SESUDAH akhir kernel.
Ramdisk, device tree Android, dan baris perintahnya tidak disentuh. Kernel dimampatkan ulang dengan gzip seperti aslinya."""
import hashlib, os, struct, subprocess, sys, zlib
from pathlib import Path

SINI = Path(__file__).resolve().parent; BIN = SINI.parent / "kompiler/isi/llvm-mingw-20261215-ucrt-x86_64/bin"; KERJA = Path(os.environ.get("KERJA", SINI.parent / "kompiler/hasil/o"))
SHIM, FD_N, HAL = 0x110, 0x02000000, 4096
rata = lambda n, k: (n + k - 1) // k * k


def bongkar(b):
    """(kepala, kernel terurai, device tree yang menempel, ramdisk) dari boot.img bergaya lama."""
    assert b[:8] == b"ANDROID!"; h = struct.unpack_from("<10I", b, 8); p = h[7]; k = b[p:p + h[0]]; z = zlib.decompressobj(31); u = z.decompress(k); assert z.eof
    r = b[p + rata(h[0], p):][:h[2]]; assert len(r) == h[2] and h[4] == 0 and h[8] == 0, "second atau dt tidak didukung"
    return h, u, z.unused_data, r


def mampat(u, sisa):
    """gzip biasa, dengan kepala 10 byte tanpa nama. Panjangnya diatur supaya device tree di belakangnya jatuh di letak (mod 8) yang sama dengan boot.img asli, yang sudah terbukti dibaca bootloader."""
    k = zlib.compressobj(9, zlib.DEFLATED, -15); a = b"\x1f\x8b\x08" + bytes(5) + b"\x02\x03" + k.compress(u[:-8192]); ekor = struct.pack("<II", zlib.crc32(u), len(u) & 0xFFFFFFFF)
    for n in range(128):
        c = k.copy(); t = c.compress(u[-8192:len(u) - 8192 + 64 * n]) + (c.flush(zlib.Z_SYNC_FLUSH) if n else b""); t += c.compress(u[len(u) - 8192 + 64 * n:]) + c.flush() + ekor
        if (len(a) + len(t)) % 8 == sisa: return a + t
    raise AssertionError("panjang gzip tidak bisa diatur")


def bungkus(b, h, u, dtb, r):
    p = h[7]; k = mampat(u, (h[0] - len(dtb)) % 8) + dtb; kep = bytearray(b[:p]); struct.pack_into("<I", kep, 8, len(k))
    s = hashlib.sha1(b"".join((k, struct.pack("<I", len(k)), r, struct.pack("<I", len(r)), struct.pack("<I", 0)))).digest(); kep[576:608] = s + bytes(12)
    return bytes(kep) + k.ljust(rata(len(k), p), b"\0") + r.ljust(rata(len(r), p), b"\0")


def jalankan(*a): r = subprocess.run([str(x) for x in a], capture_output=True, text=True); assert r.returncode == 0, r.stderr[-1500:]; return r.stdout


def rakit(awal, lanjut, bare=SINI / "bare", nama="pemilih"):
    """Bangun menu untuk letak `awal` di dalam kernel; (isi, simbol). Ditautkan di dua alamat dan harus sama persis: bukti tidak ada alamat mutlak."""
    KERJA.mkdir(parents=True, exist_ok=True); o = []
    bend = "--target=aarch64-none-elf -mcpu=cortex-a53 -mgeneral-regs-only -mstrict-align -O2 -ffreestanding -fno-builtin -fno-pic -fno-stack-protector -ffunction-sections -fdata-sections -Wall -Wextra -Werror".split()
    for f in (bare / "pemilih.S", bare / "pemilih.c", bare / "pembuka.c", bare.parent / "inti/inti.c"): t = KERJA / f"{nama}-{f.name}.o"; jalankan(BIN / "clang", *bend, "-c", f, "-o", t); o.append(t)
    hasil = []
    for geser in (0, 0x03000000):
        e = KERJA / f"{nama}.elf"; b = KERJA / f"{nama}.bin"
        jalankan(BIN / "ld.lld", "-T", bare / "pemilih.ld", "-e", "_pintu", "--gc-sections", "-z", "max-page-size=4096", f"--defsym=AWAL={awal + geser:#x}", f"--defsym=_kernel_lanjut={lanjut + geser:#x}", "-o", e, *o)
        jalankan(BIN / "llvm-objcopy", "-O", "binary", e, b); hasil.append(b.read_bytes())
        if not geser: simbol = {x.split()[2]: int(x.split()[0], 16) for x in jalankan(BIN / "llvm-nm", e).splitlines() if len(x.split()) == 3}
    assert hasil[0] == hasil[1], "ada alamat mutlak di dalam menu"; assert len(hasil[0]) % HAL == 0 and simbol["_muatan"] == awal + len(hasil[0]) and simbol["_pintu"] == awal
    return hasil[0], simbol


def jumlah8(b):
    j = 0
    for (x,) in struct.iter_unpack("<Q", b): j = ((j << 1 | j >> 63) + x) & 0xFFFFFFFFFFFFFFFF
    return j


def lompatan(kernel):
    """(letak, tujuan) lompatan pertama kernel."""
    for o in (0, 4):
        i = struct.unpack_from("<I", kernel, o)[0]; t = o + ((i & 0x1FFFFFF) << 2)
        if i >> 25 == 10: assert 64 <= t < len(kernel); return o, t
    raise AssertionError("kernel tidak diawali lompatan")


def muatan(uefi, dtb_uefi):
    """Yang ditaruh di belakang menu: kepala 64 byte, BootShim, bagian FD yang terpakai, device tree untuk UEFI. -> (muatan, FD)"""
    mentah = bongkar_uefi(uefi); shim, fd = mentah[:SHIM], mentah[SHIM:]; assert len(fd) == FD_N and shim[:8] == bytes.fromhex("8108001015000014") and struct.unpack_from("<QQ", shim, 0x48) == (0x9C000000, FD_N)
    n = rata(len(fd.rstrip(b"\xff")), 16); d = dtb_uefi.ljust(rata(len(dtb_uefi), 16), b"\0"); assert d[:4] == b"\xd0\r\xfe\xed"
    r = struct.pack(">8I", 0, 0x10000000, 0, 0x70000000, 0, 0x80000000, 0, 0x80000000); assert d.count(r) == 1 and d.index(r) % 4 == 0, "daftar RAM di device tree UEFI bukan milik HP 4 GB"      # 16 byte pertamanya diisi menu sesuai RAM HP
    s = b"androidboot.serialno=00000000" + bytes(9); assert d.count(s) == 1 and b"cpuid=" not in d, "device tree UEFI harus dari dtb_uefi.py, tanpa nomor seri"      # diisi menu dengan nomor seri HP yang sedang menyala
    return struct.pack("<IIIIQIIII", 0x574C5359, n, len(d), 0, jumlah8(fd[:n]), 0, 0, d.index(r), d.index(s) + 21).ljust(64, b"\0") + shim + fd[:n] + d, fd


def susun(kernel, uefi, dtb_uefi, bare=SINI / "bare", nama="pemilih"):
    """Kernel baru, simbol menu, dan FD UEFI yang disimpan di dalamnya."""
    assert kernel[56:60] == b"ARM\x64"; o, lanjut = lompatan(kernel); awal = rata(len(kernel), HAL); menu, simbol = rakit(awal, lanjut, bare, nama); m, fd = muatan(uefi, dtb_uefi)
    baru = bytearray(kernel.ljust(awal, b"\0") + menu + m); q = awal + len(menu); struct.pack_into("<I", baru, q + 12, len(kernel)); baru[q + 24:q + 32] = kernel[:8]
    struct.pack_into("<I", baru, o, 5 << 26 | (awal - o) >> 2); return bytes(baru), simbol, fd


def bongkar_uefi(b): h = struct.unpack_from("<10I", b, 8); return zlib.decompressobj(31).decompress(b[h[7]:h[7] + h[0]])


if __name__ == "__main__":
    asal, uefi, dt, hasil = (Path(x) for x in sys.argv[1:5]); assert hasil.resolve() != asal.resolve(), "hasil tidak boleh menimpa boot.img asli"
    b = asal.read_bytes(); h, k, dtb, r = bongkar(b); baru, simbol, fd = susun(k, uefi.read_bytes(), dt.read_bytes()); g = bungkus(b, h, baru, dtb, r); hasil.write_bytes(g)
    h2, k2, d2, r2 = bongkar(hasil.read_bytes()); assert d2 == dtb and r2 == r and k2 == baru and h2[1:] == h[1:] and g[48:576] == b[48:576] and g[608:h[7]] == b[608:h[7]]
    beda = [i for i in range(0, len(k), 4) if k2[i:i + 4] != k[i:i + 4]] if k2[:len(k)] != k else []; assert beda == [lompatan(k)[0]], beda[:5]
    ujung = struct.unpack_from("<Q", k, 16)[0]; print(f"{hasil.name}: {len(g)} byte (asli {len(b)}); kernel {len(k)} -> {len(baru)} byte, menu {simbol['_muatan'] - simbol['_pintu']} byte di {simbol['_pintu']:#x}")
    print(f"kernel Android berubah hanya di byte {beda[0]}..{beda[0] + 3}; ramdisk, device tree, baris perintah sama. Ujung di RAM {0x80000 + len(baru):#x}, ujung kernel dengan BSS {0x80000 + ujung:#x}, device tree bootloader 0x3400000"); assert 0x80000 + len(baru) < 0x3400000
    print("sha256", hashlib.sha256(g).hexdigest())
