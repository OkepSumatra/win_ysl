"""Uji YslPesan: layar penjelasan kalau Windows di kartu SD tidak jalan. Layanan UEFI, layar, tombol dan kartunya tiruan; tiap keadaan kartu dicoba, layarnya disimpan sebagai gambar.
Dua cara: kode C yang sama dibangun untuk PC (cepat, semua keadaan), lalu kode mesin ARM64 aslinya di penerjemah kecil (dua keadaan) yang hasilnya harus sama persis.
Pakai: uji_pesan.py [pc | arm <nama uji>...] [--gambar folder]. Tanpa pilihan: semuanya."""
import ctypes as C, itertools, re, struct, subprocess, sys, threading, uuid
from pathlib import Path
SINI = Path(__file__).resolve().parent; AKAR = SINI.parents[1]; H = AKAR / "kompiler/hasil"; sys.path.insert(0, str(SINI.parent)); from uji_prepi import Cpu, Galat
G = lambda s: uuid.UUID(s).bytes_le
BLOK, VOLUME, JALUR, LAYAR, MASUK, FV = map(G, ("964E5B21-6459-11D2-8E39-00A0C969723B", "964E5B22-6459-11D2-8E39-00A0C969723B", "09576E91-6D3F-11D2-8E39-00A0C969723B", "9042A9DE-23DC-4A38-96FB-7ADED080516A", "387477C1-69C7-11D2-8E39-00A0C969723B", "220E73B6-6BDB-4413-8405-B974B108619A"))
KARTU, DRIVER = G("D2A7E6B1-58C3-4E0F-A46D-931C5B7E2064"), G("8E4B2F70-1D6A-4C39-9F25-6B0A7D13C5E8"); AKHIR = b"\x7f\xff\x04\0"; ERR = lambda n: 1 << 63 | n
SEMUA = "Open Close Read GetPosition SetPosition OpenVolume Blt ReadKeyStroke ReadSection ReadBlocks ResetSystem".split(); LAYANAN = {40: "AllocatePages", 64: "AllocatePool", 72: "FreePool", 152: "HandleProtocol", 200: "LoadImage", 208: "StartImage", 248: "Stall", 256: "SetWatchdogTimer", 264: "ConnectController", 312: "LocateHandleBuffer", 320: "LocateProtocol"}


class Berhenti(Exception): pass


def gpt(*p):
    b = bytearray(34 * 512); b[446:462] = bytes([0, 0, 2, 0, 0xEE, 0xFF, 0xFF, 0xFF]) + struct.pack("<2I", 1, 0xFFFFFFFF); b[510:512] = b"\x55\xaa"; b[512:520] = b"EFI PART"; struct.pack_into("<Q", b, 512 + 72, 2); struct.pack_into("<2I", b, 512 + 80, 128, 128)
    for i, (n, a, z) in enumerate(p): o = 1024 + 128 * i; b[o:o + 16] = b"\1" * 16; struct.pack_into("<2Q", b, o + 32, a, z); b[o + 56:o + 128] = n.encode("utf-16le").ljust(72, b"\0")
    return bytes(b)
def mbr(jenis, n): b = bytearray(34 * 512); struct.pack_into("<B3xB3x2I", b, 446, 0, jenis, 2048, n); b[510:512] = b"\x55\xaa"; return bytes(b)
WINDOWS = gpt(("Microsoft reserved partition", 34, 32801), ("EFI system partition", 32802, 647201), ("Basic data partition", 647202, 124735454))


class Dunia:
    """Layanan UEFI. kartu: None = tidak ada; berkas: isi partisi EFI; boot: kode balik bootmgr, None = Windows jalan terus; tombol: [(detik, (scan, huruf))]"""
    def __init__(s, kartu=None, berkas=None, boot=None, muat=0, tombol=(), driver=(ERR(14),), layar=(720, 1440), rusak_baca=False, habis=False, sudah=True, fv=True, lain=True):
        s.kartu, s.berkas, s.boot, s.muat, s.tombol, s.driver, s.rusak_baca, s.habis, s.fv = kartu, berkas, boot, muat, sorted(tombol), list(driver), rusak_baca, habis, fv; s.log = []; s.waktu = 0; s.kolam = {}; s.h = {}; s.citra = {}; s.buka = {}; s.no = itertools.count(0x1000, 8); s.jaga = 300; s.akhir = None; s.L = layar and [bytearray(b"\x40\x20\x10\0" * (layar[0] * layar[1])), *layar]
        s.fp = {n: s.fungsi(n) for n in [*LAYANAN.values(), *SEMUA]}; p = lambda *v: b"".join(struct.pack("<Q", x) for x in v)
        bs = bytearray(376); [struct.pack_into("<Q", bs, o, s.fp[LAYANAN[o]] if o in LAYANAN else 0xDEAD0000 + o) for o in range(24, 376, 8)]; rt = bytes(24) + p(*[0xDEAD0000] * 10, s.fp["ResetSystem"]); s.tabel = s.taruh(bytes(88) + p(s.taruh(rt), s.taruh(bytes(bs))))
        if layar: s.pasang(LAYAR, s.taruh(p(0, 0, s.fp["Blt"], s.taruh(struct.pack("<2IQ", 1, 0, s.taruh(struct.pack("<3I", 0, *layar)))))))
        s.masuk = [s.taruh(p(0, s.fp["ReadKeyStroke"], 0)) for _ in range(2)]; [s.pasang(MASUK, x) for x in s.masuk]
        if fv: s.pasang(FV, s.taruh(p(0, 0, 0, s.fp["ReadSection"])))
        if lain: usb = bytes([2, 1, 12, 0]) + bytes(8) + AKHIR; h = s.pasang(BLOK, s.blok(1000, 0)); s.pasang(JALUR, s.taruh(usb), h); h = s.pasang(VOLUME, s.taruh(p(0, s.fp["OpenVolume"]))); s.pasang(JALUR, s.taruh(usb), h)      # flash disk: tidak boleh dianggap kartu
        s.disk = 0
        if kartu and sudah: s.terbit()
    def blok(s, sektor, partisi): return s.taruh(struct.pack("<4Q", 0, s.taruh(struct.pack("<I5B3x2I4xQ", 7, 0, 1, partisi, 1, 0, 512, 1, sektor - 1)), 0, s.fp["ReadBlocks"]))
    def terbit(s): s.jk = bytes([1, 4, 20, 0]) + KARTU; s.disk = s.pasang(BLOK, s.blok(124735488, 0)); s.pasang(JALUR, s.taruh(s.jk + AKHIR), s.disk)
    def pasang(s, g, v, h=None): h = h or next(s.no); s.h.setdefault(h, {})[g] = v; return h
    def kutip(s): return [x for x in s.log if x[0] not in ("Stall", "ReadKeyStroke", "LocateHandleBuffer", "HandleProtocol", "AllocatePool", "FreePool", "Blt")]

    # ---- layanan; semua angka 64 bit
    def AllocatePages(s, jenis, mem, n, a): assert jenis == 0 and mem == 4; s.wr(a, struct.pack("<Q", s.alok(n * 4096))); return 0
    def AllocatePool(s, mem, n, a):
        if s.habis and n > 100000: return ERR(9)
        assert mem == 4 and n; b = s.alok(n + 32); s.wr(b, b"\xa5" * 16); s.wr(b + 16 + n, b"\xa5" * 16); s.kolam[b + 16] = n; s.wr(a, struct.pack("<Q", b + 16)); return 0
    def FreePool(s, a): n = s.kolam.pop(a); assert s.rd(a - 16, 16) == s.rd(a + n, 16) == b"\xa5" * 16, "penampung dilewati"; return 0
    def HandleProtocol(s, h, g, a): v = s.h[h].get(s.rd(g, 16)); s.wr(a, struct.pack("<Q", v or 0)); return 0 if v else ERR(3)
    def LocateProtocol(s, g, r, a): v = next((x[s.rd(g, 16)] for x in s.h.values() if s.rd(g, 16) in x), 0); s.wr(a, struct.pack("<Q", v)); return 0 if v else ERR(14)
    def LocateHandleBuffer(s, cara, g, k, n, a):
        assert cara == 2 and not k; d = [h for h, x in s.h.items() if s.rd(g, 16) in x]; s.wr(n, struct.pack("<Q", len(d))); s.wr(a, bytes(8))
        if not d: return ERR(14)
        habis, s.habis = s.habis, False; r = s.AllocatePool(4, 8 * len(d), a); s.habis = habis; s.wr(struct.unpack("<Q", s.rd(a, 8))[0], struct.pack(f"<{len(d)}Q", *d)); return r
    def Stall(s, us): s.waktu += us; return 0
    def SetWatchdogTimer(s, d, *_): s.jaga = d; return 0
    def ConnectController(s, h, *a):
        assert h == s.disk and a[2] & 1
        if s.berkas is not None and s.disk and not any(VOLUME in x and s.jalur(q).startswith(s.jk) for q, x in s.h.items()): v = s.pasang(VOLUME, s.taruh(struct.pack("<2Q", 0, s.fp["OpenVolume"]))); s.bagian = s.jk + bytes([4, 1, 42, 0]) + bytes(range(38)); s.pasang(JALUR, s.taruh(s.bagian + AKHIR), v); w = s.pasang(BLOK, s.blok(614400, 1)); s.pasang(JALUR, s.taruh(s.bagian + AKHIR), w)
        return 0
    def jalur(s, h):
        a = s.h[h].get(JALUR); b = b""
        while a: k = s.rd(a, 4); m = k[2] | k[3] << 8; b += s.rd(a, m); a = 0 if k[0] == 0x7F else a + m
        return b
    def urai(s, a):
        b = b""
        while True:
            k = s.rd(a, 4); m = k[2] | k[3] << 8; b += s.rd(a, m); a += m
            if k[0] == 0x7F: return b
    def ReadSection(s, f, g, jenis, ke, a, n, st): assert s.rd(g, 16) == DRIVER and jenis & 255 == 0x10 and not ke, "bagian firmware salah"; s.AllocatePool(4, 5000, a); s.wr(struct.unpack("<Q", s.rd(a, 8))[0], b"DRIVERSD"); s.wr(n, struct.pack("<Q", 5000)); return 0
    def LoadImage(s, boot, induk, jalur, isi, n, a):
        assert not boot & 255 and induk == 0x55; d = s.rd(isi, min(n, 16)); sd = d[:8] == b"DRIVERSD"; s.log.append(("LoadImage", "driver kartu" if sd else "bootmgr", n))
        if not sd:
            assert s.urai(jalur) == s.bagian + bytes([4, 4, 50, 0]) + "\\EFI\\BOOT\\BOOTAA64.EFI\0".encode("utf-16le") + AKHIR, "jalur perangkat salah"; assert s.rd(isi, n) == s.berkas["BOOTAA64"], "isi berkas berubah"
            if s.muat: return s.muat
        else: assert not jalur
        h = next(s.no); s.citra[h] = sd; s.wr(a, struct.pack("<Q", h)); return 0
    def StartImage(s, h, *a):
        sd = s.citra.pop(h); s.log.append(("StartImage", "driver kartu" if sd else "bootmgr"))
        if sd:
            if s.L:
                L, w, t = s.L; L[w * (t // 2) * 4:] = b"\x30\x90\x30\0" * (w * (t - t // 2))      # laporan driver di separuh bawah
            r = s.driver.pop(0) if len(s.driver) > 1 else s.driver[0]
            if not r: s.terbit()
            s.Stall(3_000_000); return r
        assert s.jaga == 300, "pengawas belum dipasang"
        if s.boot is None: s.akhir = "WINDOWS JALAN"; raise Berhenti
        return s.boot
    def OpenVolume(s, v, a): b = s.taruh(struct.pack("<8Q", 0, s.fp["Open"], s.fp["Close"], 0, s.fp["Read"], 0, s.fp["GetPosition"], s.fp["SetPosition"])); s.buka[b] = [None, 0]; s.wr(a, struct.pack("<Q", b)); assert v in [x.get(VOLUME) for q, x in s.h.items() if s.jalur(q).startswith(s.jk)], "membuka volume yang bukan di kartu"; return 0
    def Open(s, d, a, nama, mode, sifat):
        assert mode == 1 and s.buka[d][0] is None; t = b""
        while s.rd(nama, 2) != b"\0\0": t += s.rd(nama, 2); nama += 2
        t = t.decode("utf-16le"); k = {"\\EFI\\BOOT\\BOOTAA64.EFI": "BOOTAA64", "\\EFI\\Microsoft\\Boot\\BCD": "BCD"}[t]
        if k not in s.berkas: return ERR(14)
        b = s.taruh(s.rd(d, 64)); s.buka[b] = [s.berkas[k], 0]; s.wr(a, struct.pack("<Q", b)); return 0
    def Close(s, f): del s.buka[f]; return 0
    def SetPosition(s, f, p): b = s.buka[f]; b[1] = len(b[0]) if p == 2**64 - 1 else p; return 0
    def GetPosition(s, f, a): s.wr(a, struct.pack("<Q", s.buka[f][1])); return 0
    def Read(s, f, n, a):
        if s.rusak_baca: return ERR(7)
        b = s.buka[f]; m = min(struct.unpack("<Q", s.rd(n, 8))[0], len(b[0]) - b[1]); s.wr(a, b[0][b[1]:b[1] + m]); b[1] += m; s.wr(n, struct.pack("<Q", m)); return 0
    def ReadBlocks(s, b, id_, lba, n, a): assert id_ == 7 and lba == 0; s.wr(a, s.kartu[:n]); return 0
    def Blt(s, g, isi, cara, sx, sy, tx, ty, w, t, delta): assert cara == 2 and not (sx or sy or tx or delta) and w == s.L[1] and ty + t <= s.L[2]; s.L[0][ty * w * 4:(ty + t) * w * 4] = s.rd(isi, w * t * 4); s.log.append(("Blt", ty, t)); return 0
    def ReadKeyStroke(s, m, a):
        if m == s.masuk[1] and s.tombol and s.tombol[0][0] <= s.waktu / 1e6: s.wr(a, struct.pack("<2H", *s.tombol.pop(0)[1])); return 0
        return ERR(6)
    def ResetSystem(s, jenis, st, n, d): s.akhir = {0: "RESTART", 2: "MATI"}[jenis]; raise Berhenti


ARG = {n: len(getattr(Dunia, n).__code__.co_varnames[:getattr(Dunia, n).__code__.co_argcount]) - 1 for n in [*LAYANAN.values(), *SEMUA]}; ARG |= {"SetWatchdogTimer": 4, "ConnectController": 4, "StartImage": 3}


class Pc(Dunia):
    """kode C yang sama, dibangun untuk PC"""
    @staticmethod
    def bangun(n):
        f = H / f"uji_pesan{n}.dll"; d = H / f"o/uji_pesan_awal{n}.c"; d.write_text("int awal(void *a, unsigned b, void *c) { return 1; }\n"); subprocess.run([str(AKAR / "kompiler/isi/llvm-mingw-20261215-ucrt-x86_64/bin/clang.exe"), "--target=x86_64-w64-mingw32", "-O1", "-ffreestanding", "-fno-builtin", "-shared", "-nostdlib", "-Wl,--export-all-symbols,-e,awal", "-Wno-missing-field-initializers", str(SINI / "YslPesan.c"), str(d), "-o", str(f)], check=True); return f
    DLL = None
    def __init__(s, **k):
        s.simpan = []; s.balik = []; s.galat = None; s.usai = threading.Event(); super().__init__(**k)
    def alok(s, n): b = (C.c_ubyte * (n + 4096))(); s.simpan.append(b); return (C.addressof(b) + 4095) & ~4095
    def taruh(s, b): a = s.alok(len(b)); s.wr(a, b); return a
    def rd(s, a, n): return C.string_at(a, n)
    def wr(s, a, b): C.memmove(a, bytes(b), len(b))
    def fungsi(s, n):
        def f(*a):
            try: return getattr(s, n)(*[int(x) for x in a]) & M
            except Berhenti: pass
            except BaseException as e: s.galat = e
            s.usai.set(); threading.Event().wait()
        M = 2**64 - 1; c = C.CFUNCTYPE(C.c_uint64, *[C.c_uint64] * ARG[n])(f); s.balik.append(c); return C.cast(c, C.c_void_p).value
    def jalan(s):
        # variabel statis di DLL dipakai bersama, jadi setiap uji memakai salinan sendiri
        n = Pc.no = getattr(Pc, "no", 0) + 1; f = Pc.DLL.with_name(f"{Pc.DLL.stem}_{n}.dll"); f.write_bytes(Pc.DLL.read_bytes()); m = C.CDLL(str(f)); m.efi_main.argtypes = [C.c_uint64] * 2; threading.Thread(target=lambda: m.efi_main(0x55, s.tabel), daemon=True).start()
        assert s.usai.wait(60), "tidak selesai"
        if s.galat: raise s.galat
        return s


class Arm(Dunia, Cpu):
    """kode mesin ARM64 yang dipasang ke UEFI"""
    DASAR, KAIT, KOLAM = 0xB0000000, 0xB2000000, 0xA0000000
    def __init__(s, **k):
        Cpu.__init__(s); s.puncak = s.KOLAM; e = (H / "YslPesan.efi").read_bytes(); p = struct.unpack_from("<I", e, 60)[0]; so = struct.unpack_from("<H", e, p + 20)[0]; s.pc0 = s.DASAR + struct.unpack_from("<I", e, p + 40)[0]; assert struct.unpack_from("<H", e, p + 92)[0] == 10, "bukan aplikasi UEFI"
        for i in range(struct.unpack_from("<H", e, p + 6)[0]): vs, va, rs, ro = struct.unpack_from("<4I", e, p + 24 + so + 40 * i + 8); s.isi(s.DASAR + va, e[ro:ro + rs].ljust(vs, b"\0"))
        lama, (r, n) = struct.unpack_from("<Q", e, p + 48)[0], struct.unpack_from("<2I", e, p + 24 + 112 + 40)
        while n:
            hal, uk = struct.unpack("<2I", s.rd(s.DASAR + r, 8))
            for x in struct.unpack(f"<{(uk - 8) // 2}H", s.rd(s.DASAR + r + 8, uk - 8)):
                if x >> 12 == 10: a = s.DASAR + hal + (x & 0xFFF); s.wr(a, struct.pack("<Q", struct.unpack("<Q", s.rd(a, 8))[0] - lama + s.DASAR))
            r += uk; n -= uk
        Dunia.__init__(s, **k)
    def boleh(s, a): return s.KOLAM <= a < 0xB1000000
    def alok(s, n): a = s.puncak; s.puncak += (n + 8191) & ~4095; return a
    def taruh(s, b): a = s.alok(len(b)); s.wr(a, b); return a
    def rd(s, a, n):
        b = bytearray()
        while n: o = a & 0xFFFF; m = min(n, 0x10000 - o); b += s._h(a)[o:o + m]; a += m; n -= m
        return bytes(b)
    def wr(s, a, b): s.isi(a, bytes(b))
    def fungsi(s, n):
        a = s.KAIT + 16 * len(s.kait)
        def f(c): k = ARG[n]; v = s.x[:min(k, 8)] + [struct.unpack("<Q", s.rd(s.sp + 8 * i, 8))[0] for i in range(k - 8)]; q = getattr(s, n)(*v); s.x[1:18] = [0xBAD0BAD0BAD00000 + i for i in range(1, 18)]; s.x[0] = q & (1 << 64) - 1; s.pc = s.x[30]
        s.kait[a] = f; return a
    def jalan(s, batas=400_000_000):
        s.sp = s.alok(65536) + 65536; s.x[0], s.x[1], s.x[30], s.pc = 0x55, s.tabel, 0xDEAD, s.pc0
        try: Cpu.jalan(s, batas)
        except Berhenti: return s
        raise Galat("program kembali ke UEFI")


BAIK = {"BOOTAA64": bytes(range(256)) * 7860 + b"x" * 100, "BCD": bytes(20480)}; VOL, DAYA = (0x81, 0), (0, 13); muat = lambda n: [("LoadImage", "bootmgr", n)]
SD = lambda: [("LoadImage", "driver kartu", 5000), ("StartImage", "driver kartu")]; BM = [("LoadImage", "bootmgr", len(BAIK["BOOTAA64"])), ("StartImage", "bootmgr")]
UJI = {      # nama: (dunia, akhir yang benar, urutan yang benar)
    "1-tidak-terbaca": (dict(tombol=[(200, DAYA)]), "RESTART", SD()),
    "2-tanpa-windows": (dict(kartu=mbr(7, 124733440), berkas=None, tombol=[(1, VOL), (2, DAYA)]), "RESTART", []),
    "3-rusak": (dict(kartu=WINDOWS, berkas=BAIK, muat=ERR(3), tombol=[(1, VOL), (2, DAYA)]), "RESTART", BM[:1]),
    "4-berhenti": (dict(kartu=WINDOWS, berkas=BAIK, boot=ERR(1), tombol=[(1, VOL), (3, DAYA)]), "RESTART", BM * 2),
    "windows-jalan": (dict(kartu=WINDOWS, berkas=BAIK), "WINDOWS JALAN", BM),
    "kartu-telat": (dict(kartu=WINDOWS, berkas=BAIK, sudah=False, driver=(0,)), "WINDOWS JALAN", SD() + BM),
    "pasang-lagi-lalu-volume": (dict(kartu=WINDOWS, berkas=BAIK, sudah=False, driver=(ERR(12), ERR(7), 0), tombol=[(5, VOL), (10, VOL)]), "WINDOWS JALAN", SD() * 3 + BM),
    "tanpa-tombol-5-menit": (dict(), "MATI", SD()),
    "tombol-lama-tidak-dihitung": (dict(kartu=mbr(12, 60000000), tombol=[(0, DAYA), (0, VOL), (7, DAYA)]), "RESTART", []),
    "partisi-efi-kosong": (dict(kartu=WINDOWS, berkas={}, tombol=[(1, DAYA)]), "RESTART", []),
    "berkas-nol-byte": (dict(kartu=WINDOWS, berkas={"BOOTAA64": b""}, tombol=[(1, DAYA)]), "RESTART", []),
    "berkas-tidak-terbaca": (dict(kartu=WINDOWS, berkas=BAIK, rusak_baca=True, tombol=[(1, DAYA)]), "RESTART", []),
    "memori-habis": (dict(kartu=WINDOWS, berkas=BAIK, habis=True, tombol=[(1, DAYA)]), "RESTART", []),
    "tanpa-layar": (dict(kartu=WINDOWS, berkas=BAIK, boot=0, layar=None, tombol=[(1, VOL), (2, DAYA)]), "RESTART", BM * 2),
    "tanpa-volume-firmware": (dict(fv=False, tombol=[(1, DAYA)]), "RESTART", []),
    "keyboard-panah": (dict(kartu=WINDOWS, berkas=BAIK, boot=0, tombol=[(1, (1, 0)), (2, (2, 0)), (3, (0, 13))]), "RESTART", BM * 3)}


def uji_pc(t):
    gagal = 0; src = (SINI / "YslPesan.c").read_text(encoding="utf-8"); hasil = {}
    for a in re.search(r"pesan\[4\]\[13\] = \{(.*?)\};", src, re.S)[1].split("0}")[:4]:      # tidak ada tulisan yang terpotong di tepi layar
        p, _, e = a.partition(", 0,"); besar, kecil = re.findall(r'"([^"]*)"', p), re.findall(r'"([^"]*)"', e); assert besar and kecil and max(map(len, besar)) <= 28 and max(map(len, kecil)) <= 43, (besar, kecil)
    for n, (k, akhir, urut) in UJI.items():
        try:
            c = Pc(**k).jalan(); assert c.akhir == akhir, (c.akhir, akhir); assert c.kutip() == urut, c.kutip(); sisa = 1 if akhir == "WINDOWS JALAN" else 0; assert len(c.kolam) <= 2 * sisa and not c.buka, f"tidak dilepas: {len(c.kolam)} memori, {len(c.buka)} berkas"; hasil[n] = c; print(f"LULUS {n}: {akhir} sesudah {c.waktu / 1e6:.0f} detik")
        except AssertionError as e: gagal += 1; print(f"GAGAL {n}: {e}")
    try: from PIL import Image
    except ImportError: Image = None; print("     (tanpa Pillow: gambar tidak disimpan)")
    for n in list(UJI)[:4] if Image and t else ():
        if n in hasil: L, w, h = hasil[n].L; Image.frombytes("RGB", (w, h), bytes(L), "raw", "BGRX").save(t / f"{n}.png")
    L, w, h = hasil["1-tidak-terbaca"].L; assert bytes(L[w * (h // 2) * 4:]) == b"\x30\x90\x30\0" * (w * (h - h // 2)), "laporan driver kartu tertimpa"; print("LULUS laporan driver kartu di separuh bawah tetap utuh"); return gagal
def uji_arm(nama):
    for n in nama:
        k, akhir, urut = UJI[n]; a = Pc(**k).jalan(); c = Arm(**k).jalan(); assert c.akhir == a.akhir == akhir and c.kutip() == urut and bytes(c.L[0]) == bytes(a.L[0]), "kode ARM64 lain hasilnya"; print(f"LULUS kode mesin ARM64 {n}: urutan dan layar sama dengan versi PC, {c.langkah} instruksi", flush=True)
    return 0
def main():
    a = sys.argv[1:]; t = None
    if "--gambar" in a: i = a.index("--gambar"); t = Path(a[i + 1]); t.mkdir(exist_ok=True); del a[i:i + 2]
    Pc.DLL = Pc.bangun(a[0] + "_" + "_".join(a[1:]) if a else ""); gagal = uji_arm(a[1:]) if a[:1] == ["arm"] else uji_pc(t); gagal += 0 if a else uji_arm(["pasang-lagi-lalu-volume", "3-rusak"]); print("SEMUA LULUS" if not gagal else f"{gagal} GAGAL"); return gagal


if __name__ == "__main__": r = main(); sys.stdout.flush(); import os; os._exit(bool(r))
