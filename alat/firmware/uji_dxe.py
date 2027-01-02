"""Kode ARM64 YslFirmwareDxe.efi dijalankan di CPU tiruan dengan layanan UEFI, pengendali SDCC1 dan kartu eMMC tiruan yang ketat: perintah tulis apa pun langsung menggagalkan uji.
Hasil titipannya harus sama dengan versi PC yang sudah diuji uji_baca.py. Pakai: uji_dxe.py [nomor skenario 0-7 ...], supaya bisa dijalankan bersamaan."""
import ctypes as C, random, re, struct, sys
from pathlib import Path
SINI = Path(__file__).resolve().parent; sys.path[:0] = [str(SINI.parent), str(SINI)]; import uji_prepi, uji_baca as B
from uji_prepi import Cpu, Galat
EFI = (B.HASIL / "YslFirmwareDxe.efi").read_bytes(); RAM, N = 0x9A000000, 0x01400000; DASAR, TABEL, KAIT, TUMPUK, KOLAM = 0xB0000000, 0xB1000000, 0xB2000000, 0xB3000000, 0xB4000000
g64 = lambda a, b, c, d: struct.pack("<IHH", a, b, c) + bytes(d); RTB = g64(0x7CE88FB3, 0x4BD7, 0x4679, (0x87, 0xA8, 0xA8, 0xD8, 0xDE, 0xE5, 0x0D, 0x2B))


def elf(g, dasar, ukuran):      # firmware kecil: .mdt + .bXX
    n = len(ukuran) + 2; a = dasar; ph = [struct.pack("<8I", 0, 0, 0, 0, 52 + 32 * n, 0, 7 << 24, 0), struct.pack("<8I", 0, 4096, dasar + 0x800000, dasar + 0x800000, 600, 4096, 2 << 24, 4096)]; b = {}
    for i, (isi, mem) in enumerate(ukuran, 2): ph.append(struct.pack("<8I", 1, 0, a, a, isi, mem, 0, 4096)); a += (mem + 4095) & ~4095; b[i] = g.randbytes(isi)
    k = b"\x7fELF\1\1\1" + bytes(9) + struct.pack("<HHIIIIIHHHHHH", 2, 164, 1, dasar, 52, 0, 0, 52, 32, n, 0, 0, 0); return k + b"".join(ph) + g.randbytes(600), b


class Emmc:
    """SDCC1 dan kartu eMMC seperti yang ditinggalkan bootloader: clock mati, mode SDHCI mati, kartu tidur. Kartu hanya menjawab kalau urutan, lebar bus dan kecepatannya benar."""
    JAWAB = {0: 0x00, 1: 0x02, 2: 0x09, 3: 0x1A, 5: 0x1B, 6: 0x1B, 7: 0x1A, 8: 0x3A, 12: 0x1B, 13: 0x1A, 17: 0x3A, 18: 0x3A}
    def __init__(s, d, tolak_hs=False, rusak8=False, hilang=False, clock_macet=False, galat=()):
        s.d, s.tolak_hs, s.rusak8, s.hilang, s.clock_macet, s.galat = d, tolak_hs, rusak8, hilang, clock_macet, set(galat); s.g = {0x18: 1 << 31, 0x1C: 1 << 31, 4: 0, 8: 0x500}; s.i = {0x78: 0, 0xDC: 0, 0xE0: 0, 0x50: 0x10000042}; s.h = bytearray(0x200); s.kead = "tidur"; s.sibuk1 = 3; s.status = s.err = 0; s.data = b""; s.n = 0; s.lebar, s.hs, s.saklar_salah = 1, 0, 0; s.daya = False; s.sisa_reset = 0; s.stabil = 0; s.no = []; s.kali_baca = 0
        struct.pack_into("<I", s.h, 0x40, 0x3029C8B2)
    def hidup(s): assert not s.g[0x1C] >> 31, "pengendali disentuh sebelum clock-nya hidup"
    def hz(s): c = struct.unpack_from("<H", s.h, 0x2C)[0]; b = c >> 8 | (c >> 6 & 3) << 8; assert s.g[8] == 0x108; return 177770000 // (2 * b or 1) if c & 4 else 0
    def baca(s, a, n):
        if a == 0x01845000: return 0
        if a >> 12 == 0x01842: return s.g[a & 0xFFF]
        s.hidup()
        if a < 0x07824900: return s.i[a & 0xFFF]
        o = a - 0x07824900
        if o == 0x2F: s.sisa_reset = max(0, s.sisa_reset - 1); return s.h[o] if s.sisa_reset else 0
        if o == 0x2C and n == 2: s.stabil += 1; return struct.unpack_from("<H", s.h, o)[0] | (2 if s.stabil > 3 and s.h[o] & 1 else 0)
        if o == 0x30 and n == 2: return s.status | (0x8000 if s.err else 0)
        if o == 0x20 and n == 4:
            assert s.status_blok, "membaca data yang belum ada"; v = struct.unpack_from("<I", s.data, 0)[0]; s.data = s.data[4:]; s.status_blok -= 4
            if not s.status_blok: s.siapkan_blok()
            return v
        if o == 0x24: return 0
        assert o in (0x10, 0x14, 0x18, 0x1C, 0x40, 0x10C), hex(o); return struct.unpack_from("<I", s.h, o)[0]
    status_blok = 0
    def siapkan_blok(s):
        if s.data: s.status_blok = 512; s.status |= 0x20
        else: s.status |= 2
    def tulis(s, a, v, n):
        if a == 0x01845000: assert v & 1; return
        if a >> 12 == 0x01842:
            o = a & 0xFFF; assert o in (4, 8, 0x18, 0x1C); s.g[o] = 0 if o == 4 else (v & ~(1 << 31) if v & 1 and not (s.clock_macet and o == 0x18) else v) if o >= 0x18 else v; return
        s.hidup(); o = a - 0x07824900
        if o < 0:
            o = a & 0xFFF; assert o in (0x78, 0xE0, 0xE4, 0xE8), hex(o)
            if o == 0xE4: s.i[0xDC] &= ~v
            elif o == 0xE8: s.daya = s.daya or (v & 1 and s.h[0x29] & 1)
            else: s.i[o] = v
            return
        assert {0x2F: 1, 0x28: 1, 0x29: 1, 0x2E: 1, 0x2C: 2, 4: 2, 6: 2, 0xC: 2, 0xE: 2, 0x34: 2, 0x36: 2, 0x38: 2, 0x3A: 2, 0x3E: 2, 8: 4, 0x10C: 4, 0x11C: 4}.get(o, n) == n and o in (0x2F, 0x28, 0x29, 0x2E, 0x2C, 4, 6, 0xC, 0xE, 0x34, 0x36, 0x38, 0x3A, 0x3E, 8, 0x10C, 0x11C, 0x30), f"tulisan {n} byte ke {o:#x}"
        if o == 0x30: s.status &= ~v & 0xFFFF; s.err = 0 if n == 4 else s.err; return
        s.h[o:o + n] = v.to_bytes(n, "little")
        if o == 0x2F: s.sisa_reset = 3; s.data = b""; s.status_blok = 0; s.status = s.err = 0
        if o == 0x2F and v == 1: s.i[0xDC] |= 2; s.h[0x28] = s.h[0x29] = 0; s.h[0x2C:0x2E] = bytes(2); s.daya = False
        if o == 0x29 and v & 1: assert v == 0x0B, "tegangan bus bukan 1,8 V"; s.i[0xDC] |= 1
        if o == 0x2C: s.stabil = 0
        if o == 0xE: s.jalankan(v)
    def gagal(s, e=1): s.err = e
    def jalankan(s, v):
        no, arg = v >> 8, struct.unpack_from("<I", s.h, 8)[0]; s.no.append(no); assert no in s.JAWAB, f"PERINTAH TERLARANG CMD{no}"; assert v & 0xFF == (0x00 if no == 7 and not arg else s.JAWAB[no]), f"bendera CMD{no} {v & 0xFF:#x}"; assert s.i[0x78] & 1 and s.i[0x78] >> 13 & 1, "mode SDHCI belum hidup"; assert struct.unpack_from("<H", s.h, 0x34)[0] == 0xFF and not any(s.h[0x38:0x3C]), "harus dilihat berkala tanpa interupsi"
        if not s.daya or not s.hz() or s.hilang: return s.gagal()
        r1 = lambda: {"siap": 1, "kenal": 2, "diam": 3, "transfer": 4}.get(s.kead, 0) << 9 | 0x100 | s.saklar_salah << 7; j = [0] * 4; k = s.kead; s.status |= 1
        if no == 0: assert s.hz() <= 400000; s.kead = "awal"; s.lebar = 1; s.hs = 0; s.sibuk1 = 3
        elif k == "tidur": s.status &= ~1; return s.gagal()
        elif no == 1: assert k in ("awal", "siap") and arg >> 30 & 1 and arg & 0xFF8000 == 0xFF8000 and s.hz() <= 400000; s.sibuk1 -= 1; s.kead = "siap" if s.sibuk1 <= 0 else k; j[0] = 0x40FF8080 | (1 << 31 if s.sibuk1 <= 0 else 0)
        elif no == 2: assert k == "siap"; s.kead = "kenal"
        elif no == 3: assert k == "kenal" and arg == 1 << 16; s.kead = "diam"
        elif no == 7: assert (k == "diam" and arg == 1 << 16) or (k == "transfer" and not arg); s.kead = "transfer" if arg else "diam"
        elif no == 5: assert k == "diam" and arg == 0x18000; s.kead = "tidur"; s.status |= 2
        elif no == 13: j[0] = r1(); s.saklar_salah = 0
        elif no == 12: s.status |= 2; j[0] = r1()
        elif no == 6:
            assert k == "transfer" and arg >> 24 == 3, "hanya EXT_CSD tulis byte"; x, y = arg >> 16 & 255, arg >> 8 & 255; assert (x, y) in ((183, 2), (185, 1)), f"EXT_CSD {x}={y} tidak boleh diubah"
            if x == 185 and s.tolak_hs: s.saklar_salah = 1
            elif x == 183: s.lebar = 8
            else: s.hs = 1
            s.status |= 2
        else:
            assert k == "transfer"; w = 8 if s.h[0x28] & 0x20 else 4 if s.h[0x28] & 2 else 1; n, uk, m = struct.unpack_from("<H", s.h, 6)[0], struct.unpack_from("<H", s.h, 4)[0], struct.unpack_from("<H", s.h, 0xC)[0]; assert uk == 512 and n and m == (0x36 if n > 1 else 0x10) and (no != 17 or n == 1) and (no != 18 or n > 1), (no, n, hex(m))
            if w != s.lebar or (s.rusak8 and w == 8) or s.hz() > (52000000 if s.hs else 26000000): return s.gagal(0x20)
            s.kali_baca += no != 8
            if no != 8 and s.kali_baca in s.galat: return s.gagal(0x20)
            if no == 8: assert n == 1; e = bytearray(512); struct.pack_into("<I", e, 212, len(s.d) // 512); s.data = bytes(e)
            else: assert (arg + n) * 512 <= len(s.d), "membaca di luar kartu"; s.data = s.d[arg * 512:(arg + n) * 512]
            s.siapkan_blok()
        struct.pack_into("<4I", s.h, 0x10, *j)


class Jam(dict):
    def get(s, r, d=0):
        if r == (3 & 1) << 14 | 3 << 11 | 14 << 7 | 0 << 3 | 2: s.t += 20; return s.t
        return 19200000 if r == (3 & 1) << 14 | 3 << 11 | 14 << 7 else dict.get(s, r, d)


class Uefi(Cpu):
    def __init__(s, emmc, sudah_dipakai=False):
        super().__init__(); s.sys = Jam(); s.sys.t = 0; s.e = emmc; s.catat = []; s.kolam = KOLAM; s.pakai = {}; s.acara = None; s.sudah = sudah_dipakai; s.halaman = None; e = struct.unpack_from("<I", EFI, 60)[0]; so = struct.unpack_from("<H", EFI, e + 20)[0]; s.masuk = DASAR + struct.unpack_from("<I", EFI, e + 40)[0]; s.ro = []
        for i in range(struct.unpack_from("<H", EFI, e + 6)[0]): q = EFI[e + 24 + so + 40 * i:][:40]; vs, va, rs, ro = struct.unpack_from("<4I", q, 8); s.isi(DASAR + va, EFI[ro:ro + rs].ljust(vs, b"\0")); s.ro.append((DASAR + va, DASAR + va + max(vs, rs), struct.unpack_from("<I", q, 36)[0] >> 31))
        dasar, (r, n) = struct.unpack_from("<Q", EFI, e + 24 + 24)[0], struct.unpack_from("<2I", EFI, e + 24 + 112 + 8 * 5)      # alamat mutlak digeser seperti yang dilakukan DxeCore
        while n: hal, uk = struct.unpack("<2I", s.teks_(DASAR + r, 8)); [Cpu.tulis(s, DASAR + hal + (x & 0xFFF), Cpu.baca(s, DASAR + hal + (x & 0xFFF), 8) - dasar + DASAR, 8) for x in struct.unpack(f"<{(uk - 8) // 2}H", s.teks_(DASAR + r + 8, uk - 8)) if x >> 12 == 10]; r += uk; n -= uk
        bs = TABEL + 0x1000; s.isi(TABEL, bytes(4096 * 4)); s.isi(TABEL + 96, struct.pack("<Q", bs)); nama = {40: "AllocatePages", 64: "AllocatePool", 72: "FreePool", 112: "CloseEvent", 368: "CreateEventEx"}
        for o in range(24, 376, 8): a = KAIT + 16 * (o // 8); s.isi(bs + o, struct.pack("<Q", a)); s.kait[a] = (lambda c, n=nama.get(o, f"layanan {o}"): s.layanan(n))
        m = re.search(r"\s+emmc_tunda\s+([0-9a-f]{16})", (B.HASIL / "YslFirmwareDxe.map").read_text()); s.kait[DASAR + int(m[1], 16) - 0x140000000] = s.tunda; s.sp = TUMPUK + 0x8000; s.isi(TUMPUK, bytes(0x8000)); s.isi(RAM, b"\xcc" * 8192)
    def tunda(s, c): s.sys.t += int((s.x[0] & 0xFFFFFFFF) * 19.2) + 1; s.pc = s.x[30]
    def boleh(s, a): return RAM <= a < RAM + N or 0xB0000000 <= a < 0xB8000000
    def baca(s, a, n): return s.e.baca(a, n) if a < 0x10000000 else super().baca(a, n)
    def tulis(s, a, v, n):
        if a < 0x10000000: return s.e.tulis(a, v & (1 << 8 * n) - 1, n)
        if DASAR <= a < DASAR + 0x10000 and not any(x <= a and a + n <= y and w for x, y, w in s.ro): raise Galat(f"menulis ke bagian baca-saja {a:#x}")
        if RAM <= a < RAM + N and not s.halaman: raise Galat("menulis sebelum wilayahnya disisihkan")
        if a & n - 1 & 7: raise Galat(f"tulisan tidak rata {a:#x}")
        if RAM > a >= 0x90000000 or a >= RAM + N and a < DASAR: raise Galat(f"di luar wilayah {a:#x}")
        super().tulis(a, v, n)
    def balik(s, r=0): s.x[0] = r; s.pc = s.x[30]
    def teks_(s, a, n): return bytes(Cpu.baca(s, a + i, 1) for i in range(n))
    def layanan(s, n):
        x = s.x; s.catat.append(n)
        if n == "AllocatePages":
            assert x[0] == 2 and x[1] == 0 and x[2] == N // 4096 and s.baca(x[3], 8) == RAM, "permintaan halaman"
            if s.sudah: return s.balik(1 << 63 | 14)
            s.halaman = RAM; return s.balik()
        if n == "AllocatePool": assert x[0] == 4; s.pakai[s.kolam + 8] = x[1]; s.isi(s.kolam, b"\xa5" * (x[1] + 64)); s.isi(x[2], struct.pack("<Q", s.kolam + 8)); s.kolam += x[1] + 4096 & ~7; return s.balik()      # sengaja tidak rata 4096
        if n == "FreePool": u = s.pakai.pop(x[0]); assert s.teks_(x[0] + u, 16) == b"\xa5" * 16, "penampung dilewati"; return s.balik()
        if n == "CreateEventEx": assert x[0] == 0x200 and x[1] == 8 and s.teks_(x[4], 16) == RTB; s.acara = x[2], x[3]; s.isi(x[5], struct.pack("<Q", 0x7777)); return s.balik()
        if n == "CloseEvent": assert x[0] == 0x7777; return s.balik()
        raise Galat("layanan UEFI yang tidak diduga: " + n)
    def panggil(s, f, *a): s.x[:len(a)] = a; s.x[30] = KAIT + 0x9000; s.kait[KAIT + 0x9000] = lambda c: True; s.pc = f; sp = s.sp; s.langkah = 0; s.jalan(80_000_000); assert s.sp == sp; return s.x[0]
    def siap(s): t = s.sys.t; assert s.panggil(s.masuk, 0x55, TABEL) == 0 and s.catat == ["AllocatePages", "CreateEventEx"] and s.teks_(RAM, 4096) == bytes(4096) and not s.e.no, "eMMC disentuh sebelum waktunya"; s.panggil(s.acara[0], 0x7777, s.acara[1]); assert not s.pakai, "penampung tidak dilepas"; return (s.sys.t - t) / 19200000


def main():
    pilih = [int(x) for x in sys.argv[1:]] or range(8); g = random.Random(2); fw = {}
    for n, dasar, u in (("ADSP", 0x8A200000, [(5000, 8192), (0, 4096), (70001, 90000), (16, 16)]), ("WCNSS", 0x8E600000, [(3000, 4000), (40000, 40960)])): m, b = elf(g, dasar, u); fw[n + ".MDT"] = m; fw.update({f"{n}.B{i:02d}": d for i, d in b.items() if d})
    e = B.emmc(B.fat_img(fw, 16, g), B.ext4_img({"WCNSS_qcom_wlan_nv.bin": B.NV.read_bytes()}, "8M", "-b", "1024"), B.ext4_img({f"firmware/{a}": d for a, d in B.GPU.items()}, "32M", "-b", "4096")); f = B.HASIL / f"uji_dxe{pilih[0]}.img"; f.write_bytes(e); B.buka(f); r, h, b = B.titip(); pc = B.T.raw[:h[2]]; B.L.buka(b"NUL", 0, 0, -1); f.unlink(); assert r == 0 and all(x[1] == 0 for x in b); bagian = [(0, 4096)] + [struct.unpack_from("<2I", pc, 16 + 32 * i + 8) for i in range(7)]
    def cocok(c): hasil = b"".join(bytes(c._h(RAM + a)) for a in range(0, (len(pc) + 65535) & ~65535, 65536)); return all(hasil[o:o + n] == pc[o:o + n] for o, n in bagian)      # sela di antara berkas tidak diisi
    for no, (nama, k) in enumerate((("biasa, 8 bit High Speed", {}), ("kartu menolak High Speed", dict(tolak_hs=True)), ("jalur 8 bit rusak, turun ke 1 bit", dict(rusak8=True)), ("tiga bacaan gagal lalu diulang", dict(galat=(2, 9, 30))))):
        if no not in pilih: continue
        c = Uefi(Emmc(e, **k)); t = c.siap(); assert cocok(c), nama; q = c.e; assert q.kead == "tidur" and not q.hz() and set(q.no) <= set(Emmc.JAWAB); print(f"LULUS {nama}: titipan sama dengan versi PC, {q.kali_baca} kali baca, {c.langkah} instruksi, kartu kembali tidur")
    for no, (nama, k) in enumerate((("eMMC tidak menjawab", dict(hilang=True)), ("clock pengendali macet", dict(clock_macet=True)), ("semua bacaan gagal", dict(galat=range(1, 4000)))), 4):
        if no not in pilih: continue
        c = Uefi(Emmc(e, **k)); t = c.siap(); k0 = c.teks_(RAM, 240); assert t < 20 and (k0[:4] == b"YSLP" and all(struct.unpack_from("<i", k0, 16 + 32 * i + 24)[0] < 0 for i in range(7))), (nama, t); print(f"LULUS {nama}: Windows tetap dilanjutkan sesudah {t:.1f} detik, tidak ada titipan palsu")
    if 7 not in pilih: return
    c = Uefi(Emmc(e), sudah_dipakai=True); assert c.panggil(c.masuk, 0x55, TABEL) and not c.acara and not c.e.no; print("LULUS wilayah sudah dipakai: driver berhenti, eMMC tidak disentuh")
if __name__ == "__main__": main()
