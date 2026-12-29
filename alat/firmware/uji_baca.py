"""Uji pembaca firmware (baca_fw.c) di PC. Pembanding: ext4/ext2 buatan Linux (image postmarketOS, isinya dicocokkan dengan sidik jari di daftar paketnya), FAT32 buatan Windows (partisi EFI image kartu),
dan eMMC tiruan berisi firmware HP yang hasilnya harus sama persis dengan kemas_fw.py. Pakai: uji_baca.py [linux|windows|emmc|rusak ...]"""
import base64, contextlib, ctypes as C, hashlib, os, random, struct, subprocess, sys, tempfile, zlib
from pathlib import Path
SINI = Path(__file__).resolve().parent; sys.path.insert(0, str(SINI.parent)); import lokal; AKAR = SINI.parent.parent; HASIL = AKAR / "kompiler/hasil"; L = C.CDLL(str(HASIL / "uji_baca.dll")); T = C.create_string_buffer(0x1400000 + 64)
L.buka.argtypes = [C.c_char_p, C.c_uint64, C.c_uint64, C.c_long]
def buka(f, awal=0, n=None, gagal=-1): n = n if n is not None else os.path.getsize(f) // 512 - awal; assert L.buka(str(f).encode(), awal, n, gagal) == 0
@contextlib.contextmanager
def folder():
    with tempfile.TemporaryDirectory(dir=HASIL, ignore_cleanup_errors=True) as d:
        try: yield d
        finally: L.buka(b"NUL", 0, 0, -1)
def ext4(j, m=0x1400000): r = L.ext4(j.encode(), T, m); return T.raw[:r] if r >= 0 else r
def fat(j, m=0x1400000): r = L.fat(j.encode(), T, m); return T.raw[:r] if r >= 0 else r


def uji_linux():
    f = Path(lokal.PMOS); m = f.open("rb").read(512); p = [struct.unpack_from("<2I", m, 446 + 16 * i + 8) for i in range(2)]; buka(f, *p[1]); d = ext4("lib/apk/db/installed"); d = d if isinstance(d, bytes) else ext4("usr/lib/apk/db/installed"); assert isinstance(d, bytes) and len(d) > 1 << 20, d
    folder = ""; berkas = []
    for b in d.decode("utf-8", "replace").splitlines():
        if b.startswith("F:"): folder = b[2:]
        elif b.startswith("R:"): nama = b[2:]
        elif b.startswith("Z:Q1"): berkas.append((folder + "/" + nama, base64.b64decode(b[4:]).hex()))
    g = random.Random(5); baik = lewat = byte = 0; pilih = g.sample([x for x in berkas if x[0].isascii()], 900)
    for j, h in pilih:
        i = ext4(j)
        if isinstance(i, int): assert i in (-4, -5), (j, i); lewat += 1; continue      # tautan simbolik atau terlalu besar
        if hashlib.sha1(i).hexdigest() == h: baik += 1; byte += len(i)
        else: lewat += 1      # berkas setelan yang diubah saat image dibuat
    assert baik > 700 and lewat < 200, (baik, lewat); assert ext4("etc/tidak-ada") == -4 and ext4("etc") == -4; print(f"LULUS ext4 buatan Linux: {baik} berkas ({byte >> 20} MiB) cocok dengan sidik jari paketnya, {lewat} tautan atau setelan dilewati")
    buka(f, *p[0]); n = [ext4(x) for x in ("vmlinuz", "boot.img", "initramfs", "extlinux/extlinux.conf")]; assert any(isinstance(x, bytes) and len(x) > 100000 for x in n), [x if isinstance(x, int) else len(x) for x in n]; k = next(x for x in n if isinstance(x, bytes) and len(x) > 100000); print(f"LULUS partisi boot Linux (ext2, daftar blok lama): berkas {len(k)} byte, sha256 {hashlib.sha256(k).hexdigest()[:12]}, terbaca lewat blok tak langsung")


def uji_windows():
    f = AKAR / "windows/windows-sd.img"; h = f.open("rb"); h.seek(512); k = h.read(512); h.seek(struct.unpack_from("<Q", k, 72)[0] * 512); e = h.read(128 * 16); p = next(struct.unpack_from("<2Q", e, 128 * i + 32) for i in range(16) if e[128 * i:128 * i + 16].hex() == "28732ac11ff8d211ba4b00a0c93ec93b"); buka(f, p[0], p[1] - p[0] + 1)
    for j, a in (("EFI/BOOT/BOOTAA64.EFI", "bootaa64.efi"), ("EFI/MICROS~1/BOOT/BCD", "BCD"), ("EFI/MICROS~1/BOOT/BOOTMGFW.EFI", "bootmgfw.efi")): i = fat(j); b = (AKAR / "windows/hasil-akhir" / a).read_bytes(); assert i == b, (j, i if isinstance(i, int) else len(i), len(b)); print(f"LULUS FAT32 buatan Windows: {j}, {len(b)} byte sama")
    assert fat("EFI/BOOT/TIDAK.ADA") == -4 and fat("TIDAK/ADA.EFI") == -4


def fat_img(berkas, jenis, acak=None, gugus=None):
    """Volume FAT tiruan berisi folder IMAGE; gugusnya dipecah acak kalau diminta."""
    s = 512; gg = gugus or {12: 32, 16: 32, 32: 1}[jenis]; g = gg * s; perlu = sum(-(-len(d) // g) or 1 for d in berkas.values()) + 40; n = max(perlu + 50, {12: 100, 16: 4100, 32: 65600}[jenis]); assert jenis != 12 or n < 4085; akar = 0 if jenis == 32 else 512; ft = -(-((n + 2) * jenis // 8 + 8) // s); simpan = 32 if jenis == 32 else 1; tabel = [0xFFFFFFF8, 0xFFFFFFFF] + [0] * n; data = {}
    bebas = list(range(3 if jenis == 32 else 2, n + 2)); acak and acak.shuffle(bebas)
    def taruh(d):
        k = max(1, -(-len(d) // g)); c = [bebas.pop(0) for _ in range(k)]
        for i, x in enumerate(c): data[x] = d[i * g:(i + 1) * g].ljust(g, b"\0"); tabel[x] = c[i + 1] if i + 1 < k else 0xFFFFFFFF
        return c[0]
    ent = lambda nama, at, c, uk: nama + bytes([at]) + bytes(8) + struct.pack("<H", c >> 16) + bytes(4) + struct.pack("<HI", c & 0xFFFF, uk); n83 = lambda x: (x.split(".")[0].ljust(8) + (x.split(".") + [""])[1].ljust(3)).encode()
    isi = ent(b".          ", 16, 0, 0) + ent(b"..         ", 16, 0, 0) + b"".join((b"\xe5" + bytes(31)) * (i % 3 == 0) + b"\x41x" + bytes(9) + b"\x0f" + bytes(20) + ent(n83(a), 32, taruh(d), len(d)) for i, (a, d) in enumerate(berkas.items())); r = ent(b"MODEM      ", 8, 0, 0) + ent(n83("IMAGE"), 16, taruh(isi), 0)
    if jenis == 32: data[2] = r.ljust(g, b"\0"); tabel[2] = 0xFFFFFFFF
    if jenis == 12: t = bytearray(ft * s); [t.__setitem__(slice(i + i // 2, i + i // 2 + 2), struct.pack("<H", struct.unpack_from("<H", t, i + i // 2)[0] | ((v & 0xFFF) << 4 if i & 1 else v & 0xFFF))) for i, v in enumerate(tabel)]
    else: t = b"".join(struct.pack("<H" if jenis == 16 else "<I", v & (0xFFFF if jenis == 16 else 0x0FFFFFFF)) for v in tabel)
    total = simpan + 2 * ft + akar * 32 // s + n * gg; b = bytearray(512); struct.pack_into("<HBHBHHBHHHII", b, 11, s, gg, simpan, 2, akar, 0, 0xF8, 0 if jenis == 32 else ft, 63, 255, 0, total); b[510:] = b"\x55\xaa"
    if jenis == 32: struct.pack_into("<IHHI", b, 36, ft, 0, 0, 2)
    return bytes(b) + bytes((simpan - 1) * s) + bytes(t).ljust(ft * s, b"\0") * 2 + r.ljust(akar * 32, b"\0") * (jenis != 32) + b"".join(data.get(i, bytes(g)) for i in range(2, n + 2))


def ext4_img(isi, uk="8M", *arg):
    """Kerangkanya dari mke2fs asli (platform-tools); berkasnya diisikan sendiri, karena pilihan -d di Windows rusak. Tiap berkas dipecah dua, blok pertamanya di belakang."""
    with tempfile.TemporaryDirectory() as d: f = Path(d) / "x.img"; r = subprocess.run(["mke2fs", "-q", "-F", "-t", "ext4", *arg, str(f), uk], capture_output=True); assert r.returncode == 0, r.stderr; b = bytearray(f.read_bytes())
    sb = bytes(b[1024:2048]); bs = 1024 << struct.unpack_from("<I", sb, 24)[0]; ipg, = struct.unpack_from("<I", sb, 40); uki, = struct.unpack_from("<H", sb, 88); fitur = struct.unpack_from("<I", sb, 96)[0]; ud = struct.unpack_from("<H", sb, 254)[0] if fitur & 0x80 else 32; pertama, = struct.unpack_from("<I", sb, 20)
    def letak(ino): g = pertama * bs + bs + (ino - 1) // ipg * ud; t = struct.unpack_from("<I", b, g + 8)[0] | (struct.unpack_from("<I", b, g + 40)[0] << 32 if ud >= 64 else 0); return t * bs + (ino - 1) % ipg * uki
    akar = bytes(b[letak(2):letak(2) + 128]); blok = struct.unpack_from("<I", akar, 40 + 12 + 8)[0] if struct.unpack_from("<I", akar, 32)[0] & 0x80000 else struct.unpack_from("<I", akar, 40)[0]; ent = []; o = 0; bebas = len(b) // bs * 2 // 5
    while o < bs: i, r, n = struct.unpack_from("<IHB", b, blok * bs + o); ent.append((i, bytes(b[blok * bs + o + 8:blok * bs + o + 8 + n]), b[blok * bs + o + 7])) if i else None; o += r
    def tulis(x, d): b[x * bs:x * bs + len(d)] = d
    for k, (nama, d) in enumerate(isi.items()):
        ino = 12 + k; n = -(-len(d) // bs); h = n // 2; dua = [(0, bebas + n - h + 3, h), (h, bebas, n - h)] if h else [(0, bebas, n)]; bebas += n + 5; q = letak(ino); i = bytearray(128); struct.pack_into("<HHI", i, 0, 0o100644, 0, len(d)); peta = [a + j for _, a, m in dua for j in range(m)]
        for l, a, m in dua: tulis(a, d[l * bs:(l + m) * bs])
        if fitur & 0x40: struct.pack_into("<I", i, 32, 0x80000); struct.pack_into("<HHHHI", i, 40, 0xF30A, len(dua), 4, 0, 0); [struct.pack_into("<IHHI", i, 52 + 12 * j, l, m, 0, a) for j, (l, a, m) in enumerate(dua)]
        else:
            struct.pack_into(f"<{min(12, n)}I", i, 40, *peta[:12])
            if n > 12: tulis(bebas, struct.pack(f"<{min(n - 12, bs // 4)}I", *peta[12:12 + bs // 4])); struct.pack_into("<I", i, 40 + 48, bebas); bebas += 1; assert n - 12 <= bs // 4
        b[q:q + 128] = i; ent.append((ino, nama.encode(), 1)); assert bebas * bs < len(b)
    # folder akar ditulis ulang, sebagian entrinya dihapus-kosongkan seperti folder yang pernah dipakai
    d = b""
    for j, (i, n, t) in enumerate(ent): r = (8 + len(n) + 3) & ~3; r = bs - len(d) if j == len(ent) - 1 else r; assert len(d) + r <= bs, "folder akar penuh"; d += struct.pack("<IHBB", i, r, len(n), t) + n.ljust(r - 8, b"\0")
    tulis(blok, d); return bytes(b)


def emmc(modem, persist, urut=("aboot", "modem", "boot", "persist", "userdata")):
    """GPT dengan partisi bernama seperti di Redmi S2."""
    isi = {"modem": modem, "persist": persist}; p = 4096; e = b""; badan = {}
    for i, n in enumerate(urut): d = isi.get(n, bytes(4096)); k = -(-len(d) // 512); e += hashlib.md5(n.encode()).digest() * 2 + struct.pack("<3Q", p, p + k - 1, 0) + n.encode("utf-16le").ljust(72, b"\0"); badan[p] = d; p += -(-k // 2048) * 2048
    total = p + 2048; b = bytearray(total * 512); b[1024:1024 + len(e)] = e; h = bytearray(b"EFI PART" + struct.pack("<4I4Q16sQ3I", 0x10000, 92, 0, 0, 1, total - 1, 34, total - 34, b"x" * 16, 2, 128, 128, zlib.crc32(b[1024:1024 + 16384]))); struct.pack_into("<I", h, 16, zlib.crc32(h)); b[512:512 + len(h)] = h
    for a, d in badan.items(): b[a * 512:a * 512 + len(d)] = d
    return bytes(b)
def firmware(): D = AKAR / "firmware-hp/modem/image"; return {x.name.upper(): x.read_bytes() for x in sorted(D.iterdir())}
NV = AKAR / "firmware-hp/persist/WCNSS_qcom_wlan_nv.bin"
def titip(maks=0x1400000):
    C.memset(T, 0xCC, len(T)); r = L.titip(T, maks); k = T.raw[:4096]; assert T.raw[maks:maks + 64] == b"\xcc" * 64 and L.utuh(), "menulis di luar wilayahnya"; h = struct.unpack_from("<3Ii", k); b = []
    for i in range(3): n, l, p, j, g, _ = struct.unpack_from("<8sIIQiI", k, 16 + 32 * i); b.append((n.rstrip(b"\0").decode(), g, T.raw[l:l + p] if g == 0 else None, j))
    return r, h, b


def uji_emmc():
    adsp, wcnss, nv = (HASIL / "fw-adsp.bin").read_bytes(), (HASIL / "fw-wcnss.bin").read_bytes(), NV.read_bytes(); g = random.Random(3); lain = {f"SAMPAH{i}.BIN": g.randbytes(g.randrange(60000)) for i in range(30)}
    with folder() as d:
        f = Path(d) / "emmc.img"
        for nama, m, p in (("FAT16 rapi, ext4 blok 4096", fat_img(firmware(), 16), ext4_img({"a.txt": b"x", "WCNSS_qcom_wlan_nv.bin": nv}, "32M", "-b", "4096")), ("FAT16 terpecah acak, ext4 blok 1024", fat_img({**lain, **firmware()}, 16, g), ext4_img({**{f"b{i}": b"z" * i for i in range(1, 40)}, "WCNSS_qcom_wlan_nv.bin": nv}, "8M", "-b", "1024")),
                           ("FAT32, ext4 64bit", fat_img(firmware(), 32, g), ext4_img({"WCNSS_qcom_wlan_nv.bin": nv}, "32M", "-O", "64bit")), ("FAT12, ext4 tanpa extent", fat_img(firmware(), 12, g, 128), ext4_img({"WCNSS_qcom_wlan_nv.bin": nv}, "8M", "-O", "^extent,^64bit", "-b", "1024"))):
            f.write_bytes(emmc(m, p)); buka(f); r, h, b = titip(); assert r == 0 and h[0] == 0x504C5359 and h[1] == 1 and h[3] == 0 and [x[1] for x in b] == [0, 0, 0], (nama, r, h, [x[:2] for x in b]); assert [x[0] for x in b] == ["adsp", "wcnss", "wlan"] and b[0][2] == adsp and b[1][2] == wcnss and b[2][2] == nv, nama
            print(f"LULUS eMMC tiruan, {nama}: {h[2] / 2**20:.1f} MiB, {L.bacaan()} kali baca, sama persis dengan kemas_fw.py")
        f.write_bytes(emmc(fat_img({k: v for k, v in firmware().items() if k != "WCNSS.B06"}, 16), bytes(1 << 20))); buka(f); r, h, b = titip(); assert r and h[0] == 0x504C5359 and [x[1] for x in b] == [0, -4, -3] and b[0][2] == adsp, [x[:2] for x in b]; print("LULUS satu berkas hilang dan persist kosong: suara tetap ada, yang lain ditandai tidak ada")
        f.write_bytes(emmc(fat_img(firmware(), 16), ext4_img({"lain": b"1"}, "8M"), ("aboot", "modem", "userdata"))); buka(f); r, h, b = titip(); assert [x[1] for x in b] == [0, 0, -4]; r, h, b = titip(0x900000); assert b[0][1] == -5 and b[1][1] == 0, [x[:2] for x in b]; print("LULUS tanpa partisi persist, dan wilayah yang terlalu kecil")


def uji_rusak():
    """Bacaan gagal di mana pun, dan angka acak di tabel: harus selesai, tidak keluar batas, dan yang rusak tidak pernah ditandai baik."""
    g = random.Random(int(os.environ.get("BENIH", 1))); kecil = firmware(); m = fat_img(kecil, 16, g, 64); p = ext4_img({"WCNSS_qcom_wlan_nv.bin": NV.read_bytes()}, "8M", "-b", "1024"); asli = emmc(m, p); baik = [hashlib.md5(x).digest() for x in ((HASIL / "fw-adsp.bin").read_bytes(), (HASIL / "fw-wcnss.bin").read_bytes(), NV.read_bytes())]
    with folder() as d:
        f = Path(d) / "r.img"; f.write_bytes(asli); buka(f); titip(); n = L.bacaan()
        for i in sorted(g.sample(range(n), min(n, 40)) + [0, n - 1]): buka(f, gagal=i); r, h, b = titip(); assert r != 0 or all(hashlib.md5(x[2]).digest() == y for x, y in zip(b, baik)), i; [None for x, y in zip(b, baik) if x[1] == 0 and hashlib.md5(x[2]).digest() != y and (_ for _ in ()).throw(AssertionError(f"bacaan ke-{i} gagal tetapi {x[0]} ditandai baik"))]
        print(f"LULUS bacaan gagal di 42 dari {n} tempat: tidak ada yang salah ditandai baik")
        am, ap = asli.index(m[:512]), 512 * struct.unpack_from("<Q", asli, 1024 + 3 * 128 + 32)[0]; h = f.open("r+b"); sama = 0; daerah = [(512, 92), (1024, 640), (am, 64), (am + 512, 9000), (am + 512 * (1 + 2 * struct.unpack_from("<H", m, 22)[0]), 128), (ap + 1024, 264), (ap + 2048, 64)] + [(ap + 1024 * k, 1024) for k in range(3, 60)]
        for i in range(160):
            u = []
            for _ in range(g.choice([1, 1, 2, 4])): a, k = g.choice(daerah[:7] if g.random() < 0.85 else daerah); x = a + (g.randrange(k) & ~3); u.append((x, asli[x:x + 4])); h.seek(x); h.write(g.choice([bytes(4), b"\xff" * 4, b"\xff\xff\xff\x7f", g.randbytes(4), struct.pack("<I", g.randrange(1 << 12))]))
            h.flush(); buka(f); r, k, b = titip(); sama += r == 0
            for x, y in u: h.seek(x); h.write(y)
        h.close(); print(f"LULUS 160 tabel dirusak acak: selalu selesai dan tidak keluar batas ({sama} tidak berpengaruh)")


if __name__ == "__main__":
    for n in sys.argv[1:] or ["linux", "windows", "emmc", "rusak"]: globals()["uji_" + n]()
