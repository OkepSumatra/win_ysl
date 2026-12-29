"""Jalankan tahap awal UEFI (PrePi) dari image yang sudah jadi di penerjemah ARM64 kecil, lalu tampilkan RAM yang diserahkan ke sistem.
Pakai: uji_prepi.py <image> <device tree dari lk2nd> [alamat device tree]
Yang dijalankan kode mesin aslinya, mulai dari titik masuk FD sampai tabel halaman selesai dibuat; tulisan ke layar dicegat dan dicetak di sini."""
import struct, sys, zlib
from pathlib import Path

M64, M32 = (1 << 64) - 1, (1 << 32) - 1
FD, FD_N = 0x9C000000, 0x02000000


class Galat(Exception): pass


def sx(v, n): return (v & (1 << n) - 1) - ((v >> n - 1 & 1) << n)


def topeng(n, imms, immr, lebar):
    """DecodeBitMasks bagian wmask/tmask untuk instruksi logika dan geser bit."""
    p = (n << 6 | (~imms & 63)).bit_length() - 1
    if p < 1: raise Galat("immediate logika tidak sah")
    e = 1 << p; s, r = imms & e - 1, immr & e - 1
    w = (1 << s + 1) - 1; w = (w >> r | w << e - r) & (1 << e) - 1 if r else w
    t = (1 << (s - r & e - 1) + 1) - 1
    ulang = lambda x: sum(x << k for k in range(0, lebar, e))
    return ulang(w), ulang(t)


class Cpu:
    def __init__(s):
        s.x = [0] * 32; s.sp = 0; s.pc = 0; s.n = s.z = s.c = s.v = 0; s.q = [0] * 32; s.sys = {}; s.hal = {}; s.kait = {}; s.langkah = 0; s.luar = []

    # memori jarang, per 64 KiB
    def _h(s, a):
        k = a >> 16
        if k not in s.hal:
            if not s.boleh(a): raise Galat(f"akses memori di luar RAM {a:#x} di pc {s.pc:#x}")
            s.hal[k] = bytearray(1 << 16)
        return s.hal[k]

    # di bawah 0x10000000 register chip: tulisan disimpan saja, bacaan awal nol
    def boleh(s, a): return 0 <= a < 0x84000000 or 0x90000000 <= a < 0x90800000 or 0x9C000000 <= a < 0xC0000000

    def baca(s, a, n):
        o = a & 0xFFFF
        if o + n <= 0x10000: return int.from_bytes(s._h(a)[o:o + n], "little")
        return int.from_bytes(bytes(s._h(a + i)[a + i & 0xFFFF] for i in range(n)), "little")

    def tulis(s, a, v, n):
        o = a & 0xFFFF; b = (v & (1 << 8 * n) - 1).to_bytes(n, "little")
        if o + n <= 0x10000: s._h(a)[o:o + n] = b
        else:
            for i in range(n): s._h(a + i)[a + i & 0xFFFF] = b[i]

    def isi(s, a, b):
        for i in range(0, len(b), 0x10000 - (a & 0xFFFF)) if a & 0xFFFF == 0 else [0]: pass
        i = 0
        while i < len(b):
            o = a + i & 0xFFFF; n = min(0x10000 - o, len(b) - i); s._h(a + i)[o:o + n] = b[i:i + n]; i += n

    def teks(s, a):
        r = b""
        while (c := s.baca(a, 1)) and len(r) < 300: r += bytes([c]); a += 1
        return r.decode("latin1")

    def g(s, r, w=1): return 0 if r == 31 else s.x[r] if w else s.x[r] & M32

    def gsp(s, r, w=1): v = s.sp if r == 31 else s.x[r]; return v if w else v & M32

    def set(s, r, v, w=1):
        if r != 31: s.x[r] = v & (M64 if w else M32)

    def setsp(s, r, v, w=1):
        v &= M64 if w else M32
        if r == 31: s.sp = v
        else: s.x[r] = v

    def tambah(s, a, b, c, w, bendera):
        n = 64 if w else 32; m = (1 << n) - 1; a &= m; b &= m; t = a + b + c; r = t & m
        if bendera: s.n = r >> n - 1; s.z = int(r == 0); s.c = t >> n; s.v = ((a ^ r) & (b ^ r)) >> n - 1 & 1
        return r

    def syarat(s, c):
        r = [s.z, s.c, s.n, s.v, s.c and not s.z, s.n == s.v, s.n == s.v and not s.z, 1][c >> 1]
        return bool(r) != bool(c & 1 and c != 15)

    @staticmethod
    def geser(v, t, k, w):
        n = 64 if w else 32; m = (1 << n) - 1; v &= m
        if t == 0: return v << k & m
        if t == 1: return v >> k
        if t == 2: return sx(v, n) >> k & m
        return (v >> k | v << n - k) & m if k else v

    @staticmethod
    def lebar(v, o, k): b = 8 << (o & 3); v &= (1 << b) - 1; return (sx(v, b) if o & 4 else v) << k

    def jalan(s, batas=60_000_000):
        while s.langkah < batas:
            k = s.kait.get(s.pc)
            if k and k(s): return
            s.satu()
        raise Galat(f"batas langkah habis di {s.pc:#x}")

    def satu(s):
        i = s.baca(s.pc, 4); pc = s.pc; s.pc = pc + 4; s.langkah += 1; w = i >> 31; rd, rn, rm = i & 31, i >> 5 & 31, i >> 16 & 31; op = i >> 25 & 15
        if op in (8, 9):                                                     # data processing, immediate
            t = i >> 23 & 7
            if t < 2:
                im = sx((i >> 5 & 0x7FFFF) << 2 | i >> 29 & 3, 21); s.set(rd, (pc & ~0xFFF) + (im << 12) if w else pc + im); return
            if t == 2:
                im = i >> 10 & 0xFFF; im <<= 12 * (i >> 22 & 1); f = i >> 29 & 1; a = s.gsp(rn, w)
                r = s.tambah(a, ~im, 1, w, f) if i >> 30 & 1 else s.tambah(a, im, 0, w, f); s.set(rd, r, w) if f else s.setsp(rd, r, w); return
            if t == 4:
                m, _ = topeng(i >> 22 & 1, i >> 10 & 63, i >> 16 & 63, 64 if w else 32); o = i >> 29 & 3; a = s.g(rn, w)
                r = a & m if o in (0, 3) else a | m if o == 1 else a ^ m
                if o == 3: s.n = r >> (63 if w else 31); s.z = int(r == 0); s.c = s.v = 0; s.set(rd, r, w)
                else: s.setsp(rd, r, w)
                return
            if t == 5:
                o = i >> 29 & 3; h = (i >> 21 & 3) * 16; im = i >> 5 & 0xFFFF
                s.set(rd, ~(im << h) if o == 0 else im << h if o == 2 else s.g(rd) & ~(0xFFFF << h) | im << h, w); return
            if t == 6:
                o = i >> 29 & 3; r_, s_ = i >> 16 & 63, i >> 10 & 63; n = 64 if w else 32; wm, tm = topeng(i >> 22 & 1, s_, r_, n); a = s.g(rn, w); p = s.geser(a, 3, r_, w)
                if o == 1: d = s.g(rd, w); s.set(rd, d & ~tm | (d & ~wm | p & wm) & tm, w)
                else:
                    top = ((1 << n) - 1) * (a >> s_ & 1) if o == 0 else 0; s.set(rd, top & ~tm | p & wm & tm, w)
                return
            if t == 7:
                k = i >> 10 & 63; n = 64 if w else 32; s.set(rd, (s.g(rn, w) << n | s.g(rm, w)) >> k, w); return
        elif op in (10, 11):                                                 # cabang dan sistem
            if i >> 26 & 31 == 5:
                if w: s.x[30] = pc + 4
                s.pc = pc + (sx(i, 26) << 2); return
            if i >> 25 & 63 == 0x1A:
                if (s.g(rd, w) == 0) != bool(i >> 24 & 1): s.pc = pc + (sx(i >> 5, 19) << 2)
                return
            if i >> 25 & 63 == 0x1B:
                b = (i >> 31) << 5 | i >> 19 & 31
                if (s.g(rd) >> b & 1) == (i >> 24 & 1): s.pc = pc + (sx(i >> 5, 14) << 2)
                return
            if i >> 24 == 0x54:
                if s.syarat(i & 15): s.pc = pc + (sx(i >> 5, 19) << 2)
                return
            if i >> 25 == 0x6B:
                o = i >> 21 & 15; t = s.g(rn)
                if o == 1: s.x[30] = pc + 4
                if o > 2: raise Galat(f"cabang register {i:#x}")
                s.pc = t; return
            if i >> 22 == 0x354:
                L = i >> 21 & 1; reg = (i >> 5 & 0x7FFF)
                if i >> 19 & 3 < 2:
                    if (i >> 12 & 15) == 4 and not L and rd == 31: return   # MSR DAIFSet dkk
                    if i >> 19 & 3 == 0 or i >> 19 & 3 == 1: return          # hint, barrier, DC/IC/TLBI/AT
                if L: s.set(rd, s.sys.get(reg, 0))
                else: s.sys[reg] = s.g(rd)
                return
        elif op & 5 == 4:                                                    # baca/tulis memori
            return s.memori(i, pc, w, rd, rn, rm)
        elif op & 7 == 5:                                                    # data processing, register
            if not i >> 28 & 1:
                o = i >> 29 & 3; sh = i >> 22 & 3; k = i >> 10 & 63
                if not i >> 24 & 1:
                    b = s.geser(s.g(rm, w), sh, k, w); m = M64 if w else M32
                    if i >> 21 & 1: b = ~b & m
                    a = s.g(rn, w); r = a & b if o in (0, 3) else a | b if o == 1 else a ^ b
                    if o == 3: s.n = r >> (63 if w else 31); s.z = int(r == 0); s.c = s.v = 0
                    s.set(rd, r, w); return
                f = o & 1
                if i >> 21 & 1: a = s.gsp(rn, w); b = s.lebar(s.g(rm), i >> 13 & 7, i >> 10 & 7)
                else: a = s.g(rn, w); b = s.geser(s.g(rm, w), sh, k, w)
                r = s.tambah(a, ~b, 1, w, f) if o & 2 else s.tambah(a, b, 0, w, f)
                s.setsp(rd, r, w) if i >> 21 & 1 and not f else s.set(rd, r, w); return
            t = i >> 21 & 15
            if t == 0:
                b = s.g(rm, w); o = i >> 29 & 3; r = s.tambah(s.g(rn, w), ~b if o & 2 else b, s.c, w, o & 1); s.set(rd, r, w); return
            if t == 2:
                if s.syarat(i >> 12 & 15):
                    b = rm if i >> 11 & 1 else s.g(rm, w); s.tambah(s.g(rn, w), ~b if i >> 30 & 1 else b, i >> 30 & 1, w, 1)
                else: s.n, s.z, s.c, s.v = i >> 3 & 1, i >> 2 & 1, i >> 1 & 1, i & 1
                return
            if t == 4:
                if s.syarat(i >> 12 & 15): r = s.g(rn, w)
                else:
                    r = s.g(rm, w)
                    if i >> 30 & 1: r = ~r
                    if i >> 10 & 1: r += 1
                s.set(rd, r, w); return
            if t == 6 and i >> 30 & 1:
                o = i >> 10 & 63; a = s.g(rn, w); n = 64 if w else 32
                if o == 0: r = int(f"{a:0{n}b}"[::-1], 2)
                elif o in (1, 2, 3):
                    u = 1 << o; b = a.to_bytes(n // 8, "little"); r = int.from_bytes(b"".join(b[j:j + u][::-1] for j in range(0, n // 8, u)), "little")
                elif o == 4: r = n - a.bit_length()
                else: raise Galat(f"satu sumber {i:#x}")
                s.set(rd, r, w); return
            if t == 6:
                o = i >> 10 & 63; a, b = s.g(rn, w), s.g(rm, w); n = 64 if w else 32
                if o == 2: r = a // b if b else 0
                elif o == 3: a, b = sx(a, n), sx(b, n); r = 0 if not b else abs(a) // abs(b) * (1 if (a < 0) == (b < 0) else -1)
                elif 8 <= o <= 11: r = s.geser(a, o - 8, b % n, w)
                else: raise Galat(f"dua sumber {i:#x}")
                s.set(rd, r, w); return
            if t >= 8:
                o = i >> 21 & 7; mn = i >> 15 & 1; ra = i >> 10 & 31
                if o == 0: r = s.g(rn, w) * s.g(rm, w); r = s.g(ra, w) - r if mn else s.g(ra, w) + r; s.set(rd, r, w); return
                a, b = (sx(s.g(rn), 32), sx(s.g(rm), 32)) if o == 1 else (s.g(rn) & M32, s.g(rm) & M32) if o == 5 else (sx(s.g(rn), 64), sx(s.g(rm), 64)) if o == 2 else (s.g(rn), s.g(rm))
                r = a * b
                s.set(rd, r >> 64 if o in (2, 6) else s.g(ra) - r if mn else s.g(ra) + r); return
        elif i >> 23 & 0xFF == 0b01011110 or i & 0xBFF8FC00 in (0x0F00E400, 0x2F00E400):
            if i & 0x9FF8FC00 == 0x0F00E400 and not i >> 16 & 7 and not i >> 5 & 31: s.q[rd] = 0; return   # movi v.16b, #0
        raise Galat(f"instruksi {i:08x} di {pc:#x} belum didukung")

    def memori(s, i, pc, w, rt, rn, rm):
        V = i >> 26 & 1; sz = i >> 30
        if i >> 27 & 7 == 3 and not i >> 24 & 1:                             # LDR literal
            a = pc + (sx(i >> 5, 19) << 2)
            if V: s.q[rt] = s.baca(a, 4 << sz)
            else: s.set(rt, sx(s.baca(a, 4), 32) if sz == 2 else s.baca(a, 8 if sz == 1 else 4))
            return
        if i >> 27 & 7 == 5:                                                 # LDP/STP
            n = 4 << sz if V else 8 if sz == 2 else 4; mode = i >> 23 & 3; a = s.gsp(rn); o = sx(i >> 15, 7) * n; r2 = i >> 10 & 31; al = a if mode == 1 else a + o
            for j, r in enumerate((rt, r2)):
                if i >> 22 & 1:
                    v = s.baca(al + j * n & M64, n)
                    if V: s.q[r] = v
                    else: s.set(r, sx(v, 32) if sz == 1 else v)
                else: s.tulis(al + j * n & M64, s.q[r] if V else s.g(r), n)
            if mode in (1, 3): s.setsp(rn, a + o)
            return
        if i >> 27 & 7 == 7:
            o = i >> 22 & 3; n = 1 << sz
            if V: n = 16 if o & 2 else n; muat = o & 1
            else: muat = o != 0
            a = s.gsp(rn)
            if i >> 24 & 1: al = a + (i >> 10 & 0xFFF) * n; balik = None
            elif i >> 21 & 1:
                if i >> 10 & 3 != 2: raise Galat(f"atomik {i:08x} di {pc:#x}")
                al = a + s.lebar(s.g(rm), i >> 13 & 7, (n.bit_length() - 1) * (i >> 12 & 1)); balik = None
            else:
                im = sx(i >> 12, 9); m = i >> 10 & 3; al = a if m == 1 else a + im; balik = a + im if m in (1, 3) else None
            al &= M64
            if not V and sz == 3 and o == 2: return                          # PRFM
            if muat:
                v = s.baca(al, n)
                if V: s.q[rt] = v
                elif o == 1: s.set(rt, v)
                else: s.set(rt, sx(v, 8 * n), o == 2)
            else: s.tulis(al, s.q[rt] if V else s.g(rt), n)
            if balik is not None: s.setsp(rn, balik)
            return
        raise Galat(f"akses memori {i:08x} di {pc:#x} belum didukung")


def cetak(fmt, arg):
    """Cukup untuk format DebugPrint yang dipakai PrePi."""
    out = ""; i = 0; arg = iter(arg)
    while i < len(fmt):
        if fmt[i] != "%": out += fmt[i]; i += 1; continue
        j = i + 1
        while j < len(fmt) and fmt[j] in "-0123456789.l": j += 1
        k = fmt[j]; v = next(arg, 0); panjang = "l" in fmt[i:j]; i = j + 1
        out += "%" if k == "%" else f"{v & (M64 if panjang else M32):x}" if k in "xX" else str(v & M32) if k in "du" else f"<{v:#x}>"
    return out.strip("\n")


def jalankan(img, dtb, alamat=0x13400000, diam=False):
    h = struct.unpack("<10I", img[8:48]); mentah = zlib.decompressobj(31).decompress(img[h[7]:h[7] + h[0]])
    c = Cpu(); c.isi(FD, mentah[-FD_N:]); c.isi(alamat, dtb); c.pc = FD; c.x[0] = alamat; c.log = []
    # MIDR/CTR/CLIDR nol membuat putaran cache kosong; CurrentEL = EL1; ID_AA64MMFR0 = 40 bit alamat fisik, halaman 4 KiB seperti Cortex-A53
    kode = lambda o0, o1, n, m, o2: (o0 & 1) << 14 | o1 << 11 | n << 7 | m << 3 | o2
    c.sys[kode(3, 0, 4, 2, 2)] = 4; c.sys[kode(3, 0, 0, 7, 0)] = 0x1122; c.sys[kode(3, 3, 0, 0, 1)] = 0x844F800F; c.sys[kode(3, 3, 14, 0, 0)] = 19200000
    # DebugPrint: tujuan BL kedelapan sesudah "mov w2, #0x83300000"
    x = mentah[-FD_N:].find(struct.pack("<I", 0x52B06602)); assert x > 0
    b = struct.unpack_from("<I", mentah[-FD_N:], x + 28)[0]; assert b >> 26 == 0x25, f"{b:#x}"
    debug = FD + x + 28 + (sx(b, 26) << 2)

    def kait(s):
        t = cetak(s.teks(s.x[1]), s.x[2:8]); s.log.append(t); s.pc = s.x[30]
        if not diam and t.strip(): print("   |", t)
        return "Configure MMU Out" in t
    c.kait[debug] = kait; c.jalan(); return c


def hob(c, a):
    """Baca daftar HOB: (awal, akhir, jenis) tiap keterangan memori, dan alokasinya."""
    ram, alok = [], []
    while True:
        t, n = c.baca(a, 2), c.baca(a + 2, 2)
        if t == 0xFFFF or n == 0: break
        if t == 3: ram.append((c.baca(a + 32, 8), c.baca(a + 40, 8), c.baca(a + 24, 4), c.baca(a + 28, 4)))
        if t == 2: alok.append((c.baca(a + 24, 8), c.baca(a + 32, 8), c.baca(a + 40, 4)))
        a += n
    return ram, alok


def halaman(c, a):
    """Terjemahkan satu alamat lewat tabel halaman yang dibuat UEFI: (alamat fisik, atribut) atau None."""
    ttbr = c.sys[(3 & 1) << 14 | 0 << 11 | 2 << 7 | 0 << 3 | 0]; tcr = c.sys[(3 & 1) << 14 | 0 << 11 | 2 << 7 | 0 << 3 | 2]; bit = 64 - (tcr & 63); t = ttbr & 0xFFFFFFFFF000
    for lv in range(4 - -(-(bit - 12) // 9), 4):
        k = 39 - 9 * lv; d = c.baca(t + (a >> k & (511 if lv > 4 - -(-(bit - 12) // 9) else (1 << bit - k) - 1)) * 8, 8)
        if not d & 1: return None
        if lv == 3 or not d & 2: return d & 0xFFFFFFFFF000 & ~((1 << k) - 1) | a & (1 << k) - 1, d
        t = d & 0xFFFFFFFFF000
    return None


if __name__ == "__main__":
    img, dtb = Path(sys.argv[1]).read_bytes(), Path(sys.argv[2]).read_bytes(); c = jalankan(img, dtb, int(sys.argv[3], 0) if len(sys.argv) > 3 else 0x13400000)
    ram, alok = hob(c, 0xA0000000); jml = 0; print(f"   {c.langkah} instruksi dijalankan")
    for a, n, t, at in sorted(ram):
        if t == 0: jml += n
        p = halaman(c, a); q = halaman(c, a + n - 1)
        print(f"   {a:#011x}-{a + n:#011x} {n / 1048576:8.2f} MiB {('RAM', 'register', 'IO', '?', '?', 'disisihkan')[t] if t < 6 else t:10} tabel halaman: " + (f"dipetakan (indeks {p[1] >> 2 & 7}, XN {p[1] >> 54 & 1}{p[1] >> 53 & 1})" if p and q else "TIDAK dipetakan" if not p and not q else "sebagian"))
    print(f"RAM yang diserahkan: {jml / 1048576:.1f} MiB = {jml / 2**30:.2f} GiB")
