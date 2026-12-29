"""Ganti DSDT dan nomor versi di image UEFI yang sudah jadi, tanpa build ulang (dipakai saat VM build tidak bisa menyala).
Pakai: tempel_image.py <image lama> <dsdt lama.aml> <dsdt baru.aml> <versi lama> <versi baru> <image baru> [ram | 3gb]

Isi yang berubah hanya: DSDT (boleh lebih panjang: volume firmware-nya ikut diperpanjang) dan tulisan "UEFI vNN: " di driver sentuh dan USB. FVMAIN
dimampatkan ulang, lalu ukuran bagian, berkas FFS, dan jumlah periksa kepalanya disesuaikan. Hasilnya dibongkar lagi dan dibandingkan dengan yang lama, berkas per berkas."""
import ctypes, gzip, lzma, os, struct, sys, uuid, zlib
from pathlib import Path

LZMA_GUID = uuid.UUID("EE4E5898-3914-4259-9D6E-DC7BD79403CF").bytes_le
FD = 0x02000000
LIBLZMA = os.environ.get("LIBLZMA", "C:/Program Files/Git/ucrt64/bin/liblzma-5.dll")          # XZ Utils 5.4 ke atas


def bongkar(img):
    h = struct.unpack("<10I", img[8:48]); hal = h[7]
    z = zlib.decompressobj(31); mentah = z.decompress(img[hal:hal + h[0]]); dtb = z.unused_data
    fd = mentah[-FD:]; i = -1
    while (i := fd.find(LZMA_GUID, i + 1)) >= 0:
        s = i - 4
        if fd[s + 3] != 2 or struct.unpack_from("<H", fd, i + 16)[0] != 24:
            continue
        panjang = int.from_bytes(fd[s:s + 3], "little"); data = fd[s + 24:s + panjang]
        isi = lzma.LZMADecompressor(format=lzma.FORMAT_ALONE).decompress(data)
        if b"_FVH" in isi[:0x100]:
            f = s - 24                                               # kepala berkas FFS tepat sebelum bagian itu
            assert fd[f + 18] == 0x0B and fd[f + 19] == 0 and fd[f + 17] == 0xAA and int.from_bytes(fd[f + 20:f + 23], "little") == panjang + 24, "kepala berkas FVMAIN tidak seperti yang diharapkan"
            return h, mentah, dtb, s, panjang, isi, data[:13]
    raise SystemExit("bagian FVMAIN tidak ketemu")


class _Setelan(ctypes.Structure):
    _fields_ = [("dict_size", ctypes.c_uint32), ("preset_dict", ctypes.c_void_p), ("preset_dict_size", ctypes.c_uint32)] + [(n, ctypes.c_uint32) for n in ("lc", "lp", "pb", "mode", "nice_len", "mf", "depth", "ext_flags", "ext_size_low", "ext_size_high")] + [("cadangan", ctypes.c_uint32 * 9), ("cadangan_p", ctypes.c_void_p * 2)]


class _Saringan(ctypes.Structure):
    _fields_ = [("id", ctypes.c_uint64), ("options", ctypes.c_void_p)]


def mampatkan(isi, kepala):
    """LZMA sebentuk dengan LzmaCompress edk2: ukuran isi ditulis di kepala, tanpa penanda akhir. Modul lzma Python selalu menulis penanda, jadi memakai liblzma langsung (LZMA1EXT)."""
    sifat, kamus, _ = struct.unpack("<BIQ", kepala); lc, sisa = sifat % 9, sifat // 9
    L = ctypes.CDLL(LIBLZMA); L.lzma_raw_buffer_encode.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_char_p, ctypes.c_size_t, ctypes.c_void_p, ctypes.POINTER(ctypes.c_size_t), ctypes.c_size_t]
    o = _Setelan(dict_size=kamus, lc=lc, lp=sisa % 5, pb=sisa // 5, mode=2, nice_len=273, mf=0x14, depth=1000, ext_flags=0, ext_size_low=len(isi) & 0xFFFFFFFF, ext_size_high=len(isi) >> 32)
    f = (_Saringan * 2)(_Saringan(0x4000000000000002, ctypes.addressof(o)), _Saringan(0xFFFFFFFFFFFFFFFF, None)); n = ctypes.c_size_t(0); b = ctypes.create_string_buffer(len(isi) + 65536)
    r = L.lzma_raw_buffer_encode(f, None, isi, len(isi), b, ctypes.byref(n), len(b)); assert r == 0, f"liblzma galat {r}"
    return struct.pack("<BIQ", sifat, kamus, len(isi)) + b.raw[:n.value]


def ganti(isi, dsdt_lama, dsdt_baru, versi_lama, versi_baru):
    assert len(versi_lama) == len(versi_baru), "panjang nomor versi harus sama"
    assert sum(dsdt_baru) & 0xFF == 0 and dsdt_baru[:4] == b"DSDT" and struct.unpack_from("<I", dsdt_baru, 4)[0] == len(dsdt_baru), "DSDT baru rusak"
    assert isi.count(dsdt_lama) == 1, f"DSDT lama ada {isi.count(dsdt_lama)}"
    a, b = b"UEFI " + versi_lama.encode() + b": ", b"UEFI " + versi_baru.encode() + b": "
    assert isi.count(a) == 2, f"tulisan versi ada {isi.count(a)}"
    if len(dsdt_lama) != len(dsdt_baru): isi = perpanjang(isi, dsdt_lama, dsdt_baru)
    return isi.replace(dsdt_lama, dsdt_baru).replace(a, b)


ACPI_GUID = uuid.UUID("7E374E25-8E01-4FEE-87F2-390C23C606CD").bytes_le


def berkas_fv(isi):
    """Isi FVMAIN: 8 byte kepala bagian (jenis 0x17, ukuran panjang), lalu volume. -> (panjang volume, [(letak, kepala 24 byte, isi)], sisa kosong)"""
    assert isi[:4] == b"\xff\xff\xff\x17" and struct.unpack_from("<I", isi, 4)[0] == len(isi) and isi[48:52] == b"_FVH", "susunan FVMAIN lain dari biasanya"
    n, = struct.unpack_from("<Q", isi, 40); hl, _, ext = struct.unpack_from("<HHH", isi, 56); blok, uk, nol = struct.unpack_from("<IIQ", isi, 64)
    assert n == len(isi) - 8 == blok * uk and not ext and not nol and hl == 72 and not sum(struct.unpack_from("<36H", isi, 8)) & 0xFFFF, "kepala volume lain dari biasanya"
    h = []; p = 8 + hl
    while p + 24 <= len(isi) and isi[p:p + 24] != b"\xff" * 24:
        k = isi[p:p + 24]; m = int.from_bytes(k[20:23], "little"); assert not k[19] & 0x41 and k[17] == 0xAA and k[23] == 0xF8 and not (sum(k) - k[17] - k[23]) & 0xFF, f"kepala berkas di {p:#x}"
        h.append((p, k, isi[p + 24:p + m])); p = 8 + (p - 8 + m + 7 & ~7)
    return n, h, len(isi) - p


def perpanjang(isi, lama, baru):
    """Berkas tabel ACPI (yang terakhir di volume) ditulis ulang dengan DSDT yang lebih panjang; volumenya bertambah kelipatan ukuran blok."""
    _, h, _ = berkas_fv(isi); p, k, f = h[-1]; assert k[:16] == ACPI_GUID, "berkas ACPI bukan yang terakhir"
    o = 0; bagian = []
    while o < len(f): n = int.from_bytes(f[o:o + 3], "little"); assert n >= 4; bagian.append(f[o:o + n]); o = o + n + 3 & ~3
    assert sum(b[4:] == lama for b in bagian) == 1; baru_f = b""
    for b in bagian: baru_f += bytes(-len(baru_f) % 4) + (((4 + len(baru)).to_bytes(3, "little") + b[3:4] + baru) if b[4:] == lama else b)
    k = bytearray(k); k[20:23] = (24 + len(baru_f)).to_bytes(3, "little"); k[16] = 0; k[16] = -(sum(k) - k[17] - k[23]) & 0xFF
    uk, = struct.unpack_from("<I", isi, 68); v = bytearray(isi[8:p] + k + baru_f); v += b"\xff" * (-len(v) % 8); v += b"\xff" * (-len(v) % uk)
    struct.pack_into("<Q", v, 32, len(v)); struct.pack_into("<I", v, 56, len(v) // uk); struct.pack_into("<H", v, 50, 0); struct.pack_into("<H", v, 50, -sum(struct.unpack_from("<36H", v, 0)) & 0xFFFF)
    return b"\xff\xff\xff\x17" + struct.pack("<I", 8 + len(v)) + bytes(v)


# Batas bawah alamat device tree di PrePi: 0x40000000 -> 0x10000000, supaya device tree lk2nd di 0x13400000 diterima dan tabel RAM 4 GB dipakai.
# Perbaikan sumbernya (FdtParserLib.h) sudah ada sejak v4, tetapi MemoryInitPeiLib tidak ikut dikompilasi ulang.
PREPI = [(bytes.fromhex("e88762b2a802088b08fd5fd3e80000b5a80240b9"), bytes.fromhex("e88f64b2a802088b08fd5fd3e80000b5a80240b9"))]


def ram_atas(fd, s):
    """224 MiB teratas (0xF2000000-0xFFFFFFFF) disisihkan peta asal onclite. Kernel di HP ini memakainya sebagai "System RAM" biasa (/proc/iomem), jadi isinya disamakan dengan "RAM Partition 1A"."""
    cari = lambda n: fd.index(n.ljust(32, b"\0"), 0, s); a, b = cari(b"TZ & Sec Subsys"), cari(b"RAM Partition 1A"); lama = bytes(fd[a:a + 72])
    assert struct.unpack_from("<QQ", lama, 32) == (0xF2000000, 0x0E000000) and struct.unpack_from("<QQ", fd, b + 32) == (0xBE000000, 0x34000000), "tabel RAM tidak seperti yang diharapkan"
    return lama, b"RAM Partition 1B".ljust(32, b"\0") + lama[32:48] + bytes(fd[b + 48:b + 72])


def dtb_bawah(fd, s):
    """Area device tree 0x13400000 hanya berupa RAM di HP 4 GB, tetapi tabel asalnya mendaftarkannya untuk semua ukuran. Pilihannya diganti dari AddMem (1) menjadi Mem4G (6), sama dengan RAM di kiri-kanannya."""
    a = fd.index(b"lk2nd Tags & DTB".ljust(32, b"\0"), 0, s); lama = bytes(fd[a:a + 72]); assert struct.unpack_from("<QQI", lama, 32) == (0x13400000, 0x400000, 1) and struct.unpack_from("<I", fd, a + 72 + 48)[0] == 6, "tabel RAM tidak seperti yang diharapkan"
    return lama, lama[:48] + struct.pack("<I", 6) + lama[52:]


TAMBALAN = {"ram": lambda fd, s: [*PREPI, ram_atas(fd, s)], "3gb": lambda fd, s: [dtb_bawah(fd, s)]}


def pasang(img, isi_baru, jenis=None):
    h, mentah, dtb, s, panjang, _, kepala = bongkar(img); hal = h[7]; dasar = len(mentah) - FD
    fd = bytearray(mentah[-FD:]); data = mampatkan(isi_baru, kepala)
    for a, b in TAMBALAN[jenis](fd, s) if jenis else ():
        i = fd.find(a, 0, s); assert len(a) == len(b) and i > 0 and fd.find(a, i + 1, s) < 0, "pola PrePi tidak ada atau lebih dari satu"
        fd[i:i + len(a)] = b
    if 24 + len(data) <= panjang:
        data += bytes(panjang - 24 - len(data))                       # lebih kecil: sisanya nol, semua ukuran tetap
    baru = 24 + len(data); assert baru < 0xFFFFFF
    akhir = s + baru; assert set(fd[s + panjang:akhir + 64]) <= {0, 0xFF}, "sesudah FVMAIN bukan ruang kosong"
    fd[s + 24:akhir] = data
    if baru != panjang:
        fd[s:s + 3] = baru.to_bytes(3, "little"); f = s - 24; fd[f + 20:f + 23] = (baru + 24).to_bytes(3, "little")
        fd[f + 16] = 0; k = bytearray(fd[f:f + 24]); k[17] = 0; k[23] = 0; fd[f + 16] = -sum(k) & 0xFF
        ujung = akhir + 7 & ~7; fd[akhir:ujung] = b"\xff" * (ujung - akhir)
    k = gzip.compress(mentah[:dasar] + bytes(fd), 9, mtime=0) + dtb
    rapikan = lambda x: x + bytes(-len(x) % hal)
    ramdisk = img[hal + (h[0] + hal - 1) // hal * hal:]
    return img[:8] + struct.pack("<I", len(k)) + img[12:hal] + rapikan(k) + ramdisk


if __name__ == "__main__":
    lama, dl, db, vl, vb, keluar = Path(sys.argv[1]).read_bytes(), Path(sys.argv[2]).read_bytes(), Path(sys.argv[3]).read_bytes(), *sys.argv[4:7]
    jenis = sys.argv[7] if len(sys.argv) > 7 else None; isi = bongkar(lama)[5]; baru = pasang(lama, ganti(isi, dl, db, vl, vb), jenis)
    H, M, D, S, N, I, K = bongkar(lama); h, m, d, s, n, i, k = bongkar(baru)
    a, b = berkas_fv(I)[1], berkas_fv(i)[1]; av, bv = b"UEFI " + vl.encode() + b": ", b"UEFI " + vb.encode() + b": "
    assert d == D and s == S and k[:5] == K[:5] and len(a) == len(b) and i[8 + 72:8 + 72] == I[8 + 72:8 + 72], "susunan berubah"
    beda = [(p, q) for p, q in zip(a, b) if p[1:] != q[1:]]
    for (p0, k0, f0), (p1, k1, f1) in beda:
        assert p0 == p1 and k0[:16] == k1[:16] and k0[18:20] == k1[18:20], "berkas berpindah"
        if k0[:16] == ACPI_GUID: assert dl in f0 and db in f1 and f0[f0.index(dl) + len(dl):].lstrip(b"\0") == f1[f1.index(db) + len(db):].lstrip(b"\0") and f0.index(dl) == f1.index(db), "tabel ACPI lain ikut berubah"
        else: assert f0.replace(av, bv) == f1, "ada perubahan yang tidak diminta"
    dp = [x for x in range(len(M) - FD + S - 24) if m[x] != M[x]]; semua = TAMBALAN[jenis](M[-FD:], S) if jenis else []
    assert len(dp) == sum(sum(p != q for p, q in zip(a, b)) for a, b in semua), "bagian sebelum FVMAIN berubah lebih dari yang diminta"
    assert H[1:] == h[1:] and lama[48:H[7]] == baru[48:h[7]], "kepala image berubah selain ukuran"
    Path(keluar).write_bytes(baru)
    print(f"{keluar}: {len(baru)} byte, FVMAIN {N} -> {n} byte, volume {len(I)} -> {len(i)}, DSDT {len(dl)} -> {len(db)}, berkas berubah {len(beda)} dari {len(a)}" + (f", {len(dp)} byte PrePi" if dp else ""))
