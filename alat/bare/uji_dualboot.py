"""Uji di PC: menu Android/Windows yang benar-benar ada di boot-dualboot.img, dijalankan di CPU ARM64 tiruan dengan perangkat tiruan (layar, tombol, chip daya, prosesor daya, PLL CPU).
Pakai: uji_dualboot.py <boot-dualboot.img> <boot.img Android> <image UEFI> [skenario ...]     gambar menu ditulis ke kompiler/hasil/menu-*.png

Perangkat tiruannya ketat: alamat register atau RAM yang tidak dikenal langsung menggagalkan uji, jadi menu terbukti hanya menyentuh yang terdaftar di sini."""
import os, random, struct, sys, time, zlib
from pathlib import Path
sys.path[:0] = [str(Path(__file__).resolve().parent.parent), str(Path(__file__).resolve().parent.parent / "hp")]
import buat_dualboot, uji_prepi
from uji_prepi import Cpu, Galat

SINI = Path(__file__).resolve().parent; HASIL = SINI.parent.parent / "kompiler/hasil"; FD, LOGO, GIB4 = 0x9C000000, 0xA0400000, 1 << 32
RAM4, RAM3, RAM2 = [(0x10000000, 0x70000000), (0x80000000, 0x80000000)], [(0x40000000, 0x40000000), (0x80000000, 0x80000000)], [(0x80000000, 0x80000000)]      # Redmi S2 4 GB (terbaca di HP lewat lk2nd) dan 3 GB; 2 GB tidak pernah dijual
kode = lambda o0, o1, n, m, o2: (o0 & 1) << 14 | o1 << 11 | n << 7 | m << 3 | o2
CNTVCT, SCTLR, VBAR, ISR = kode(3, 3, 14, 0, 2), kode(3, 0, 1, 0, 0), kode(3, 0, 12, 0, 0), kode(3, 0, 12, 1, 0)


SERI = b"7e57c0de"
def isi_ram(d, daftar, seri=SERI):
    """Device tree seperti yang diserahkan bootloader ke Android: daftar RAM ditulis ke node memory, yang di ROM masih kosong."""
    st, ss = struct.unpack_from(">2I", d, 8); p = st; akar = []; baru = b""; isi = b"".join(struct.pack(">QQ", *x) for x in daftar); kena = 0
    while True:
        t, = struct.unpack_from(">I", d, p); a = p; p += 4
        if t == 1: e = d.index(b"\0", p); akar.append(d[p:e]); p = (e + 4) & ~3
        elif t == 2: akar.pop()
        elif t == 3:
            n, q = struct.unpack_from(">2I", d, p); p = (p + 8 + n + 3) & ~3
            if len(akar) == 2 and akar[1] == b"memory" and d[ss + q:ss + q + 4] == b"reg\0": baru += struct.pack(">3I", 3, len(isi), q) + isi; kena += 1; continue
            if len(akar) == 2 and akar[1] == b"chosen" and d[ss + q:ss + q + 9] == b"bootargs\0" and seri is not None: v = d[a + 12:a + 12 + n].rstrip(b"\0") + b" androidboot.emmc=true androidboot.serialno=" + seri + b" androidboot.baseband=msm\0"; baru += struct.pack(">3I", 3, len(v), q) + v + bytes(-len(v) % 4); kena += 2; continue
        baru += d[a:p]
        if t == 9: break
    nt, = struct.unpack_from(">I", d, 32); k = bytearray(d[:st]); struct.pack_into(">I", k, 4, st + len(baru) + nt); struct.pack_into(">I", k, 12, st + len(baru)); struct.pack_into(">I", k, 36, len(baru)); assert kena == (1 if seri is None else 3) and st < ss; return bytes(k) + baru + d[ss:ss + nt]
def tersambung(daftar):
    """Acuan untuk ram_mulai(): awal RAM yang tersambung terus sampai 4 GiB."""
    u = GIB4; r = [(a, a + n) for a, n in daftar if n]
    while any(a < u <= b for a, b in r): u = min(a for a, b in r if a < u <= b)
    return u


class Sistem(dict):
    """Register sistem; penghitung waktu maju tiap kali dibaca."""
    def get(s, r, d=0): return s.hp.waktu_baca() if r == CNTVCT else s.hp.gic.isr() if r == ISR else dict.get(s, r, d)


class Gic:
    """Pengatur interupsi seperti yang ditinggalkan bootloader: penyalur hidup, dan nomor 200 (prosesor daya) tetap menyala karena smd_uninit bootloader tidak mematikannya."""
    def __init__(s): s.hidup, s.nyala, s.tunggu, s.aktif, s.tulisan = 1, {*range(16), 200}, set(), set(), 0
    def isr(s): return 0x80 if s.hidup and s.nyala & s.tunggu else 0
    def baca(s, o):
        if o == 0: return s.hidup
        if o == 4: return 0xFC28
        if o == 0x2018: return min(s.nyala & s.tunggu, default=1023)
        raise Galat(f"register pengatur interupsi {o:#x} dibaca")
    def tulis(s, o, v):
        s.tulisan += 1
        if o == 0: s.hidup = v & 1; return
        d = {3: s.nyala, 5: s.tunggu, 7: s.aktif}.get(o >> 7)
        if d is None or (o & 0x7F) >= 36: raise Galat(f"register pengatur interupsi {o:#x} ditulis")
        d -= {n for n in range((o & 0x7F) * 8, (o & 0x7F) * 8 + 32) if v >> n % 32 & 1 and (n > 15 or o >> 7 != 3)}      # 16 nomor pertama selalu menyala


class Rpm:
    """Prosesor daya tiruan, sama dengan wifi/uji_daya.c: bangun 150 mikrodetik sesudah diketuk, hanya bereaksi pada perubahan yang sempat dilihatnya (kelakuan yang terukur di HP)."""
    def __init__(s, hp): s.hp, s.m, s.ketuk, s.kead, s.kep, s.ek, s.minta, s.rusak, s.bisu, s.buka = hp, [0] * 0x400, 0, 4, 0, 0, [], 0, 0, 0; s.m[11] = 4; s.lihat = 0; s.bangun = None
    def ambil(s, o): return s.m[0x200 + ((s.ek + o) & 1023) // 4]
    def balas(s, p):
        s.hp.gic.tunggu.add(200)
        for w in [4 * len(p), 0, 0, 0, 0] + p: s.m[0x300 + s.kep // 4] = w; s.kep = (s.kep + 4) & 1023
        s.m[21] = s.kep
    def jalan(s):
        if not s.ketuk or s.bisu: return
        if s.bangun is None: s.bangun = s.hp.t + 150 * 19.2
        while s.ketuk and s.hp.t >= s.bangun:
            s.bangun = None; s.ketuk = 0; t = s.m[0]; dulu = s.lihat; s.lihat = t
            if t != dulu:
                s.hp.gic.tunggu.add(200)      # setiap balasan mengetuk balik
                if s.kead == 2 and t != 2: s.m[11] = s.kead = 4; break
                if s.kead != 2 and t in (1, 2):
                    if dulu == 0 or (dulu == 1 and t == 2 and s.kead == 1):
                        if dulu == 0: s.kep = s.ek = 0; s.m[21] = s.m[9] = 0
                        s.m[11] = s.kead = t; s.buka += t == 2
                    else: s.m[11] = s.kead = 1
            if s.kead != 2: break
            while True:
                ada, n = (s.m[10] - s.ek) & 1023, s.ambil(0)
                if ada < 20: break
                if n < 24 or n > 200 or n & 3 or ada < 20 + n: s.rusak += 1; break
                q = [s.ambil(20 + 4 * i) for i in range(n // 4)]; s.ek = (s.ek + 20 + n) & 1023; s.m[9] = s.ek
                baik = q[0] == 0x00716572 and q[1] == n - 8 and q[6] == n - 28 and q[2]; s.balas([0, 0, 0x2367736D, 4, q[2]] + ([] if baik else [0x00727265, 0])); s.rusak += not baik
                isi, i = {}, 7
                while i + 1 < len(q): isi[struct.pack("<I", q[i]).rstrip(b"\0").decode()] = q[i + 2]; i += 2 + (q[i + 1] + 3) // 4
                s.minta.append((struct.pack("<I", q[4]).decode(), q[5], isi))
                if q[4] == 0x616F646C and isi.get("swen"): s.hp.pmic[1, 0x40 + q[5] - 1, 8] = 0x80


class Hp(Cpu):
    def __init__(s, kernel, dtb, simbol, dasar=0x10080000, tekan=(), ingat=0, ram=0x10000000, ldo_mati=(10,), layar=(0x90001000, 2160, 3), mdp=1, cepat=1):
        super().__init__(); s.ram0 = ram; s.sys = Sistem(); s.sys.hp = s; s.gic = Gic(); s.t = 5 * 19200000; s.t0 = s.t; s.kotor = set(); s.ketat = 1; s.reg = {}; s.urut = []; s.tekan = tekan; s.wdt = 0; s.panjang = len(kernel)
        s.pmic = {(0, 8, 0x8D): ingat, (1, 0x20, 0x41): 158, **{(1, 0x40 + n - 1, 8): 0 if n in ldo_mati else 0x80 for n in (10, 11, 12, 13)}}; s.pmic_tulis = []; s.saluran = {7: (0, 8), 31: (1, 0x20), 40: (1, 0x49), 41: (1, 0x4A), 42: (1, 0x4B), 43: (1, 0x4C)}
        s.fb, s.baris, s.bpp = layar; s.isi(s.fb, bytes((i * 7 + i // 2160) & 255 for i in range(4096)) * (s.baris * 1440 // 4096 + 1)); s.gambar_awal = s.ambil(s.fb, s.baris * 1440)
        s.reg.update({0x0184D078: 0x80222005 if mdp else 0, 0x0184D07C: 1, 0x01A15014: s.fb, 0x01A15004: 1440 << 16 | 720, 0x01A15024: s.baris, 0x01A15030: {2: 0x00022216, 3: 0x0002243F, 4: 0x000236FF}[s.bpp], 0x01A05014: 0, 0x01A05004: 0, 0x01A25014: 0, 0x01A25004: 0,
                      0x01055000: 0x203, 0x0B116000: 0, 0x0B116008: 0, 0x0B1112A8: 0, 0x019461D4: 0, 0x019461D8: 0, 0x0B111050: 0, 0x0B111054: 0x401, 0x0B011050: 0, 0x0B011054: 0, 0x0B1D1050: 0, 0x0B1D1054: 0x401})
        s.rpm = Rpm(s); s.dasar = dasar; s.dtb_alamat = dasar - 0x80000 + 0x3400000; s.isi(dasar, kernel); s.isi(s.dtb_alamat, dtb); s.kotor.clear()
        for i in range(31): s.x[i] = 0x1111111111111111 * (i % 15 + 1) ^ i
        s.x[0] = s.dtb_alamat; s.x[1] = s.x[2] = s.x[3] = 0; s.sp = 0x8F6FFF00; s.sys[SCTLR] = 0x30D00800; s.sys[VBAR] = 0xFFFF123400000800; s.pc = dasar; s.awal = list(s.x), s.sp, dict(s.sys)
        s.sys.update({kode(3, 0, 4, 2, 2): 4, kode(3, 0, 0, 7, 0): 0x1122, kode(3, 3, 0, 0, 1): 0x844F800F, kode(3, 3, 14, 0, 0): 19200000})
        s.sim = {n: a - buat_dualboot.rata(ASLI, 4096) + buat_dualboot.rata(ASLI, 4096) + dasar for n, a in simbol.items()}; s.sampai = None; s.kait[dasar + LANJUT] = lambda c: setattr(c, "sampai", "android") or True; s.kait[FD] = lambda c: setattr(c, "sampai", "windows") or True
        s.kait[s.sim["h_tunda"]] = lambda c: c.tunda(c.x[0] & 0xFFFFFFFF)
        if cepat: s.kait.update({s.sim[n]: getattr(s, "k_" + n) for n in ("isi16", "salin16", "jumlah8", "kotak", "cari", "ram_mulai") if n in s.sim})

    # waktu dan kejadian
    def waktu_baca(s): s.t += 38; s.rpm.jalan(); return s.t
    def detik(s): return (s.t - s.t0) / 19200000
    def tunda(s, us):
        while us > 0: d = min(us, 50 if s.rpm.ketuk else 1000); s.t += int(d * 19.2) + 1; us -= d; s.rpm.jalan()
        s.pc = s.x[30]
    def tombol(s): d = s.detik(); m = 0; [m := m | k for a, b, k in s.tekan if a <= d < b]; return m

    # fungsi yang dipercepat; satu skenario menjalankan aslinya
    def ambil(s, a, n):
        r = bytearray()
        while n: o = a & 0xFFFF; k = min(0x10000 - o, n); r += s._h(a)[o:o + k]; a += k; n -= k
        return bytes(r)
    def taruh(s, a, b): s.isi_ram(a, b); s.kotor.update(range(a >> 12, (a + len(b) + 4095) >> 12))
    def isi_ram(s, a, b): Cpu.isi(s, a, b)
    def k_isi16(s, c): t, v, n = s.x[:3]; assert not (t | n) & 15; s.taruh(t, struct.pack("<Q", v) * (n // 8)); s.pc = s.x[30]
    def k_salin16(s, c): t, a, n = s.x[:3]; assert not (t | n) & 15 and not a & 7; s.taruh(t, s.ambil(a, n)); s.pc = s.x[30]
    def k_jumlah8(s, c): s.x[0] = buat_dualboot.jumlah8(s.ambil(s.x[0], s.x[1])); s.pc = s.x[30]
    def k_kotak(s, c):
        x, y, l, t, abu = (v & 0xFFFFFFFF for v in s.x[:5]); assert not (x | l) & 3 and x + l <= 720 and y + t <= 1440
        for b in range(y, y + t): s.taruh(s.fb + b * s.baris + x * s.bpp, bytes([abu]) * (l * s.bpp))
        s.pc = s.x[30]
    def k_cari(s, c): t = s.teks(s.x[2]).encode("latin1"); s.x[0] = s.ambil(s.x[0], s.x[1] & 0xFFFFFFFF).find(t); s.x[0] = s.x[0] + len(t) if s.x[0] >= 0 else 0; s.pc = s.x[30]

    def k_ram_mulai(s, c):
        d = s.x[0]; o = struct.unpack(">4I", s.ambil(d, 16)); b = s.ambil(d, o[1]); st, ss = o[2:]; p = st; akar = []; r = []; assert o[0] == 0xD00DFEED and o[1] <= s.x[1] & 0xFFFFFFFF
        while True:
            t, = struct.unpack_from(">I", b, p); p += 4
            if t == 1: e = b.index(b"\0", p); akar.append(b[p:e]); p = (e + 4) & ~3
            elif t == 2: akar.pop()
            elif t == 3:
                n, q = struct.unpack_from(">2I", b, p); v = b[p + 8:p + 8 + n]; p = (p + 8 + n + 3) & ~3
                if len(akar) == 2 and akar[1].split(b"@")[0] == b"memory" and b[ss + q:ss + q + 4] == b"reg\0": r += [struct.unpack_from(">QQ", v, i) for i in range(0, n - 15, 16)]
            else: break
        s.tulis(s.x[2], sum(n > 0 for _, n in r), 4); s.x[0] = tersambung(r); s.pc = s.x[30]

    # memori: register di bawah 0x10000000, sisanya RAM di luar daerah prosesor lain
    def boleh(s, a): return s.ram0 <= a < 0x84A00000 or 0x90000000 <= a < 0x91400000 or 0x9C000000 <= a < 0xC0000000
    def baca(s, a, n): return s.alat_baca(a, n) if a < 0x10000000 else super().baca(a, n)
    def tulis(s, a, v, n):
        if a < 0x10000000: return s.alat_tulis(a, v & (1 << 8 * n) - 1, n)
        if a & n - 1 & 7: raise Galat(f"tulisan tidak rata {a:#x}/{n} di {s.pc:#x}")      # tanpa MMU, ini galat di chip asli
        s.kotor.add(a >> 12); super().tulis(a, v, n)
    def alat_baca(s, a, n):
        if not s.ketat: return s.reg.get(a, 0) & (1 << 8 * n) - 1
        if n != 4 or a & 3: raise Galat(f"register {a:#x} dibaca {n} byte di {s.pc:#x}")
        if 0x60000 <= a < 0x61000: s.rpm.jalan(); return s.rpm.m[(a - 0x60000) >> 2]
        if a >> 16 == 0x0B00 and a & 0xFFFF < 0x4000: return s.gic.baca(a & 0xFFFF)
        if 0x0200F800 <= a < 0x0200FC00: k = s.saluran.get((a - 0x0200F800) >> 2); return (k[0] << 8 | k[1]) << 8 if k else 0
        if a == 0x01055004: return 0 if s.tombol() & 1 else 1
        if a >> 24 == 2 and a in s.reg: return s.reg[a]
        if a == 0x0B116000: v = s.reg[a]; return v | (1 << 31 if v & 6 == 6 and s.reg.get(0x0B116018) == 0x10F else 0)
        if a in s.reg: return s.reg[a]
        raise Galat(f"register tak dikenal {a:#x} dibaca di {s.pc:#x}")
    def alat_tulis(s, a, v, n):
        if not s.ketat: s.reg[a] = v; return
        if n != 4 or a & 3: raise Galat(f"register {a:#x} ditulis {n} byte di {s.pc:#x}")
        if 0x60000 <= a < 0x61000: s.rpm.m[(a - 0x60000) >> 2] = v; return
        if a >> 16 == 0x0B00 and a & 0xFFFF < 0x4000: s.gic.tulis(a & 0xFFFF, v); return
        if a == 0x0B011008: s.rpm.ketuk |= v == 1; return
        if a == 0x0B017004: s.wdt += 1; return
        if a == 0x01055000: s.reg[a] = v; s.urut.append((a, v)); return
        if 0x02C00000 <= a < 0x03400000 or 0x02400000 <= a < 0x02C00000:
            tl = a < 0x02C00000; d = a & ~0x7FFF; k = s.saluran.get((a - (0x02400000 if tl else 0x02C00000)) >> 15); o = a & 0x7FFF
            if o == 0x10 and tl: s.reg[a] = v; return
            if o != 0 or not k or v & ~0xFF0 != (0 if tl else 1 << 27): raise Galat(f"perintah chip daya {a:#x}={v:#x}")
            r = (*k, v >> 4 & 0xFF)
            if tl: s.pmic[r] = s.reg[d + 0x10] & 0xFF; s.pmic_tulis.append((r, s.pmic[r]))
            elif r == (0, 8, 0x10): t = s.tombol(); s.reg[d + 0x18] = (t >> 1 & 2) >> 1 | t & 2
            else:
                if r not in s.pmic: raise Galat(f"register chip daya tak dikenal {r}")
                s.reg[d + 0x18] = s.pmic[r]
            s.reg[d + 8] = 1; return
        if 0x0B116000 <= a < 0x0B116040: s.reg[a] = v; s.urut.append((a, v)); return
        if a in (0x0B111050, 0x0B011050, 0x0B1D1050): s.urut.append((a, v)); s.reg[a] = v & ~1; return
        if a in (0x0B111054, 0x0B011054, 0x0B1D1054): s.urut.append((a, v)); s.reg[a] = v; return
        raise Galat(f"register tak dikenal {a:#x} ditulis {v:#x} di {s.pc:#x}")

    def gambar(s): return s.ambil(s.fb, s.baris * 1440)
    def foto(s, nama):
        b = s.gambar(); g = b"".join(b"\0" + bytes(b[y * s.baris + x * s.bpp] for x in range(0, 720, 2)) for y in range(0, 1440, 2)); k = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
        HASIL.joinpath(nama).write_bytes(b"\x89PNG\r\n\x1a\n" + k(b"IHDR", struct.pack(">2I5B", 360, 720, 8, 0, 0, 0, 0)) + k(b"IDAT", zlib.compress(g)) + k(b"IEND", b""))


def periksa_android(c, kernel, dtb, ramdisk_aman=True):
    """Kernel menerima mesin persis seperti tanpa menu."""
    x, sp, sis = c.awal; assert c.sampai == "android"; assert not c.gic.tulisan and c.gic.nyala == {*range(16), 200} and c.gic.hidup, "pengatur interupsi disentuh"; harap = list(x); harap[13] = x[18] + 0x16 & (1 << 64) - 1
    beda = [i for i in range(31) if c.x[i] != harap[i]]; assert not beda, f"register {beda} berubah"; assert c.sp == sp and c.sys[SCTLR] == sis[SCTLR] and c.sys[VBAR] == sis[VBAR], "register sistem berubah"
    assert c.ambil(c.dasar, ASLI) == kernel[:ASLI], "kernel berubah"; assert c.ambil(c.dtb_alamat, len(dtb)) == dtb, "device tree berubah"; assert c.reg[0x01055000] == 0x203, "pin tidak dikembalikan"; assert c.gambar() == c.gambar_awal, "layar tidak dikembalikan"
    a, b = (c.sim["_muatan"] - 0x6000) >> 12, c.sim["_muatan"] >> 12      # data dan tumpukan menu
    sisa = [p for p in c.kotor if not (a <= p < b or c.fb >> 12 <= p <= c.fb + c.baris * 1440 >> 12 or LOGO >> 12 <= p <= LOGO + c.baris * 1440 >> 12 or c.boleh_fd and FD >> 12 <= p < FD + 0x2000000 >> 12)]; assert not sisa, f"RAM lain ditulis: {[hex(p << 12) for p in sorted(sisa)[:5]]}"


def dt_uefi(ram): a = b"".join(struct.pack(">QQ", *x) for x in RAM4); b = struct.pack(">QQQQ", ram, 0x80000000 - ram, 0x80000000, 0x80000000); assert DT.count(a) == 1; return DT.replace(a, b)
def pakai_seri(d, seri): a = b"serialno=00000000" + bytes(9); assert d.count(a) == 1; return d.replace(a, b"serialno=" + seri[:16].ljust(17, b"\0")) if seri else d
def periksa_windows(c, fd, ram=0x10000000, seri=SERI):
    d = ram + 0x3400000; assert c.sampai == "windows" and c.x[0] == d and c.x[1] == FD, (c.sampai, hex(c.x[0]), hex(c.x[1])); assert c.ambil(FD, len(fd)) == fd, "isi UEFI berbeda"; assert c.ambil(d, len(DT)) == pakai_seri(dt_uefi(ram), seri), "device tree UEFI berbeda"; assert c.pmic[0, 8, 0x8D] == ord("W") and not c.rpm.rusak
    c.tunda(1000); g = c.gic; assert not g.hidup and g.nyala == {*range(16)} and not g.tunggu and not g.aktif, f"interupsi {sorted(g.nyala & g.tunggu)} menunggu UEFI: jatuh seperti di foto 29 Des"


def lanjut_prepi(c, uefi, ram=0x10000000):
    """Teruskan sampai UEFI selesai menata RAM-nya, lalu bandingkan dengan jalan yang sudah terbukti di HP."""
    u = uji_prepi.jalankan(uefi, dt_uefi(ram), ram + 0x3400000, diam=True); fd = c.ambil(FD, 0x2000000); x = fd.find(struct.pack("<I", 0x52B06602)); b = struct.unpack_from("<I", fd, x + 28)[0]; c.ketat = 0; c.log = []; c.boleh = lambda a: 0 <= a < 0x10000000 or ram <= a < 0x84000000 or 0x90000000 <= a < 0x90800000 or 0x9C000000 <= a < 0xC0000000
    def kait(s): t = uji_prepi.cetak(s.teks(s.x[1]), s.x[2:8]); s.log.append(t); s.pc = s.x[30]; return "Configure MMU Out" in t
    c.kait = {FD + x + 28 + (uji_prepi.sx(b, 26) << 2): kait}; c.jalan(c.langkah + 60_000_000); assert c.log == u.log and uji_prepi.hob(c, 0xA0000000) == uji_prepi.hob(u, 0xA0000000), "UEFI menata RAM secara berbeda"; h = uji_prepi.hob(c, 0xA0000000)[0]; assert min(a for a, _, t, _ in h if a >= 0x10000000 and t in (0, 5)) == ram, "UEFI mendaftarkan alamat yang bukan RAM di HP ini"; c.gib = sum(n for _, n, t, _ in h if t == 0) / 2**30; return len(c.log)


def pilih_dtb(d):
    """Device tree yang akan dipilih bootloader Redmi S2 dari yang menempel di kernel: papan 8, 0."""
    while d[:4] == b"\xd0\r\xfe\xed":
        n, st, ss = struct.unpack_from(">3I", d, 4); q = d.index(b"qcom,board-id\0", ss) - ss; t = struct.pack(">II", 3, 8) + struct.pack(">3I", q, 8, 0)
        if t in d[st:ss]: return d[:n]
        d = d[n:]
    raise AssertionError("tidak ada device tree Redmi S2")


def jalan(c, batas=4_000_000): c.boleh_fd = False; c.jalan(batas); return c


def skenario(img, asli, uefi, pilih, bare=SINI, kernel=None):
    global ASLI, LANJUT, DT
    _, isi_, dtb, _ = buat_dualboot.bongkar(img); kernel = kernel or isi_; _, lama, _, _ = buat_dualboot.bongkar(asli); ASLI = len(lama); lompat, LANJUT = buat_dualboot.lompatan(lama); mentah = pilih_dtb(dtb); dtb = isi_ram(mentah, RAM4); awal = buat_dualboot.rata(ASLI, 4096); menu, simbol = buat_dualboot.rakit(awal, LANJUT, bare, f"uji{os.getpid()}"); assert kernel[awal:awal + len(menu)] == menu, "menu di berkas bukan hasil sumber yang sekarang"
    DT = (SINI.parent.parent / "dtb/uefi-ysl.dtb").read_bytes(); fd = buat_dualboot.bongkar_uefi(uefi)[0x110:]; assert kernel[:lompat] == lama[:lompat] and kernel[lompat + 4:ASLI] == lama[lompat + 4:]; H = lambda **k: Hp(kernel, k.pop("dtb", dtb), simbol, **k); K = kernel
    def android_bawaan(): c = jalan(H()); periksa_android(c, K, dtb); assert 9.9 < c.detik() < 11 and not c.pmic_tulis and not c.rpm.minta and c.urut == [(0x01055000, 3), (0x01055000, 0x203)] and c.wdt > 900, (c.detik(), c.pmic_tulis, c.urut); return f"{c.detik():.1f} detik"
    def daya_masih_ditekan(): c = jalan(H(tekan=[(0, 4, 4)])); periksa_android(c, K, dtb); assert c.detik() > 9.9; return f"tombol daya yang belum dilepas diabaikan, {c.detik():.1f} detik"
    def android_dipilih(): c = jalan(H(tekan=[(0, 1, 4), (2, 2.2, 4)])); periksa_android(c, K, dtb); assert 2 < c.detik() < 2.3; return f"{c.detik():.1f} detik"
    def windows_dipilih():
        c = H(tekan=[(0, 1, 4), (2, 2.2, 2), (3, 3.2, 4)]); f = []; c.kait[c.sim["windows"] if "windows" in c.sim else c.sim["buka_daya"]] = lambda s: s.foto("menu-mulai.png")
        for t, n in ((1.5, "menu-android.png"), (2.6, "menu-windows.png")): f.append((t, n))
        asal = c.tunda
        def tunda(us):
            if f and c.detik() > f[0][0]: c.foto(f.pop(0)[1])
            asal(us)
        c.tunda = tunda; jalan(c); periksa_windows(c, fd); assert 3 < c.detik() < 4 and c.pmic_tulis == [((0, 8, 0x8D), 0x57)]; assert c.rpm.minta == [("ldoa", 10, {"swen": 1, "uv": 2850000, "ma": 40})] and c.rpm.m[0] == 0 and c.rpm.kead == 4
        import jam_cpu
        class Palsu(Hp):
            def __init__(s): s.reg = dict(H().reg); s.urut = []; s.ketat = 1
            def baca(s, a, m="readl"): return 158 if m == "readpmic" else s.alat_baca(a, 4)
            def tulis(s, a, v): s.alat_tulis(a, v, 4)
        p = Palsu(); assert jam_cpu.naik(p, cetak=lambda *a: 0); assert [u for u in c.urut if u[0] != 0x01055000] == p.urut, "urutan PLL beda dari jam_cpu.py"; n = lanjut_prepi(c, uefi); return f"{c.detik():.1f} detik, PLL sama dengan jam_cpu.py ({len(p.urut)} tulisan), UEFI jalan sampai RAM tertata ({n} baris log sama, {c.gib:.2f} GiB)"
    def ram_3gb():
        d = isi_ram(mentah, RAM3); c = jalan(H(dtb=d, dasar=0x40080000, ram=0x40000000, tekan=[(1, 1.1, 2), (2, 2.1, 4)])); periksa_windows(c, fd, 0x40000000); n = lanjut_prepi(c, uefi, 0x40000000); assert 2.7 < c.gib < 2.9
        a = jalan(H(dtb=d, dasar=0x40080000, ram=0x40000000, ingat=0x57, tekan=[(1, 1.1, 1), (2, 2.1, 4)])); periksa_android(a, K, d); return f"Windows mendapat {c.gib:.2f} GiB, semuanya di atas 0x40000000 ({n} baris log sama); Android juga jalan"
    def ram_susunan():      # bentuk daftar yang lain; harapan 0 = Windows ditolak dan Android dijalankan
        t = [("3 GB satu potong", 0x40000000, [(0x40000000, 0xC0000000)], 0x40000000), ("3 GB tidak urut", 0x40000000, [(0xC0000000, 0x40000000), (0x40000000, 0x50000000), (0x90000000, 0x30000000)], 0x40000000), ("3 GB, daftar kosong", 0x40000000, [(0, 0)], 0x40000000),
             ("4 GB satu potong", 0x10000000, [(0x10000000, 0xF0000000)], 0x10000000), ("4 GB, daftar kosong", 0x10000000, [(0, 0)], 0x10000000), ("4 GB, puncaknya tidak terdaftar", 0x10000000, [(0x10000000, 0x70000000), (0x80000000, 0x7E000000)], 0x10000000), ("RAM lebih rendah dari 4 GB", 0x10000000, [(0, 0x80000000), (0x80000000, 0x80000000)], 0x10000000),
             ("2 GB", 0x80000000, RAM2, 0), ("2 GB, daftar kosong", 0x80000000, [(0, 0)], 0), ("3 GB, puncaknya tidak terdaftar", 0x40000000, [(0x40000000, 0x40000000), (0x80000000, 0x7E000000)], 0), ("berlubang di tengah", 0x40000000, [(0x40000000, 0x3F000000), (0x80000000, 0x80000000)], 0), ("mulai di 0x60000000", 0x60000000, [(0x60000000, 0xA0000000)], 0)]
        for n, r, l, harap in t:
            d = isi_ram(mentah, l); c = H(dtb=d, dasar=r + 0x80000, ram=r, ingat=0x57, tekan=[(0.3, 0.4, 4)]); f = []; c.kait[c.sim["h_tunda"]] = lambda s, g=c.kait[c.sim["h_tunda"]], f=f: (f.append(s.gambar()) if s.x[0] == 3000000 else 0, g(s))[1]; jalan(c)
            if harap: periksa_windows(c, fd, harap); assert not f, n
            else: assert not c.rpm.minta and not c.rpm.buka and all(u[0] == 0x01055000 for u in c.urut) and len(f) == 1 and c.pmic_tulis == [((0, 8, 0x8D), 0)], n; periksa_android(c, K, d)
        return f"{len(t)} susunan: " + "; ".join(f"{n} -> {'Windows' if h else 'ditolak'}" for n, _, _, h in t)
    def ram_acak():         # kode mesin ram_mulai() lawan acuan, untuk device tree acak dan rusak; satu byte di luar device tree langsung gagal
        g = random.Random(int(os.environ.get("BENIH", 1))); awal = 0x20000000; tolak_ = rusak = 0; be = lambda *x: struct.pack(f">{len(x)}I", *x); rata4 = lambda b: b + bytes(-len(b) % 4)
        def pohon():
            teks = b""; ka, ku = g.choice([1, 2, 2, 2]), g.choice([1, 2, 2]); r = []; letak = {}
            def sifat(n, v): nonlocal teks; letak.setdefault(n, len(teks)) == len(teks) and (teks := teks + n + b"\0"); return be(3, len(v), letak[n]) + rata4(v)
            simpul = lambda n, isi: be(1) + rata4(n + b"\0") + isi + be(2); kosong = lambda: b"".join(sifat(g.choice([b"status", b"reg", b"regulator", b"re"]), g.randbytes(g.randrange(0, 40))) for _ in range(g.randrange(3)))
            isi = kosong() + b"".join(g.sample([sifat(b"#address-cells", be(ka)), sifat(b"#size-cells", be(ku)), sifat(b"model", b"x" * g.randrange(9) + b"\0")], 3))
            def bagian():
                if g.random() < 0.5: p = g.choice([0x10000000, 0x40000000, 0x80000000, g.randrange(0, GIB4, 0x1000000)]); return (p, g.choice([0, 0x40000000, GIB4 - p, 0x80000000, 0x1000000 * g.randrange(256)]))
                return g.choice([(0x10000000, 0x70000000), (0x80000000, 0x80000000), (0x40000000, 0x40000000), (0, 0)])
            for _ in range(g.randrange(1, 5)):
                j = g.random()
                if j < 0.6:
                    l = [(a, n if ku == 2 else min(n, GIB4 - 1)) for a, n in (bagian() for _ in range(g.randrange(0, 5)))]; r += l; isi += simpul(b"memory" + g.choice([b"", b"@40000000", b"@0"]), sifat(b"device_type", b"memory\0") + sifat(b"reg", b"".join(a.to_bytes(4 * ka, "big") + n.to_bytes(4 * ku, "big") for a, n in l) + bytes(4 * g.randrange(2)) * (ka + ku > 2)) + (simpul(b"memory", sifat(b"reg", be(0, 0, 1, 0))) if g.random() < 0.3 else b""))
                else: isi += simpul(g.choice([b"memory-region", b"mem", b"reserved-memory", b"soc", b"memoryx"]), kosong() + simpul(b"memory@1", sifat(b"reg", be(0, 0, 1, 0))) + be(4))
            if len([x for x in r if x[1]]) > 16: return pohon()
            s = simpul(b"", isi) + be(9); st = 56; return be(0xD00DFEED, st + len(s) + len(teks), st, st + len(s), 40, 17, 16, 0, len(teks), len(s)) + bytes(16) + s + teks, r
        def panjang_sifat(b):   # letak angka panjang tiap sifat, dan apakah itu daftar RAM
            st, ss = struct.unpack_from(">2I", b, 8); p = st; akar = []
            while True:
                t, = struct.unpack_from(">I", b, p); p += 4
                if t == 1: e = b.index(b"\0", p); akar.append(b[p:e]); p = (e + 4) & ~3
                elif t == 2: akar.pop()
                elif t == 3: n, q = struct.unpack_from(">2I", b, p); yield p, len(akar) == 2 and akar[1].split(b"@")[0] == b"memory" and b[ss + q:ss + q + 4] == b"reg\0"; p = (p + 8 + n + 3) & ~3
                elif t == 9: return
        class Sempit(Hp):
            def baca(s, a, n):
                if not (s.kode0 <= a and a + n <= s.kode1 or 0xA3000000 - 0x4000 <= a < 0xA3000000 or awal <= a and a + n <= s.batas): raise Galat(f"membaca {a:#x} di luar device tree")
                return Cpu.baca(s, a, n)
        c = Sempit(kernel, dtb, simbol, cepat=0); c.kode0, c.kode1 = c.dasar + buat_dualboot.rata(ASLI, 4096), c.sim["_muatan"]; Cpu.isi(c, 0xA2001000, struct.pack("<I", 0xD503201F)); c.kait[c.kode1] = lambda k: True
        def panggil(b, maks=0x200000): Cpu.isi(c, awal, b); c.batas = awal + len(b); c.pc = c.sim["ram_mulai"]; c.sp = 0xA3000000 - 64; c.x[0], c.x[1], c.x[2] = awal, maks, 0xA3000000 - 16; c.x[30] = c.kode1; c.langkah = 0; c.jalan(400_000); return c.x[0], Cpu.baca(c, 0xA3000000 - 16, 4)
        for i in range(400):
            b, r = pohon(); h = panggil(b); assert h == (tersambung(r), sum(n > 0 for _, n in r)), (i, [hex(x) for x in h], [(hex(a), hex(n)) for a, n in r]); tolak_ += h[0] == GIB4
            q = bytearray(b)
            for _ in range(g.choice([1, 1, 2, 5])):
                k = g.choice([4, 8, 12, g.randrange(40, len(q) - 4) & ~3, g.randrange(40, len(q) - 4) & ~3]); struct.pack_into(">I", q, k, g.choice([0, 1, 3, 0xFFFFFFFF, 0x7FFFFFFF, 0xFFFFFFF8, len(q), len(q) - 1, g.randrange(1 << 32), g.randrange(len(q) + 9)]))
            if struct.unpack_from(">I", q, 4)[0] > len(q): struct.pack_into(">I", q, 4, len(q))
            h = panggil(bytes(q)); rusak += 1; assert h[1] <= 16 and h[0] <= GIB4
            for p, daftar in panjang_sifat(b):      # panjang tiap sifat dilebihkan: tidak boleh ada yang dibaca sesudah akhir device tree
                if daftar or g.random() < 0.1: q = bytearray(b); struct.pack_into(">I", q, p, g.choice([len(b) - p - 8 + g.randrange(1, 300), 0x7FFFFFF0, 0xFFFFFFF0, 0xFFFFFFFF])); h = panggil(bytes(q)); rusak += 1; assert h[1] <= 16 and h[0] <= GIB4
        for b in (be(0xD00DFEEE) + bytes(60), be(0xD00DFEED, 0x300000, 56, 60) + bytes(40), be(0xD00DFEED, 40, 40, 40) + bytes(24)): assert panggil(b) == (GIB4, 0)
        return f"400 device tree acak sama dengan acuan ({tolak_} tanpa RAM tersambung), {rusak} device tree rusak tidak pernah dibaca keluar batas"
    def windows_ingat(): c = jalan(H(ingat=0x57)); periksa_windows(c, fd); assert 9.9 < c.detik() < 11.5 and not c.pmic_tulis; return f"pilihan terakhir dipakai, {c.detik():.1f} detik"
    def balik_android(): c = jalan(H(ingat=0x57, tekan=[(1, 1.1, 1), (2, 2.1, 4)])); periksa_android(c, K, dtb); assert c.pmic_tulis == [((0, 8, 0x8D), 0)]; return "ingatan dihapus"
    def pengecas(): d = dtb.replace(b"core_ctl_disable_cpumask=0-7", b"androidboot.mode=charger    ", 1); assert d != dtb; c = jalan(H(dtb=d, ingat=0x57)); periksa_android(c, K, d); assert c.detik() < 1 and not c.urut and not c.pmic_tulis and not any(c.fb >> 12 <= p < c.fb + 0x2F7600 >> 12 for p in c.kotor), (c.detik(), c.urut, c.pmic_tulis, sorted(c.kotor)[:3]); return "tanpa menu, layar tidak disentuh"
    def layar_mati(): c = jalan(H(mdp=0, ingat=0x57)); periksa_android(c, K, dtb); assert c.detik() < 1; return "langsung Android"
    def isi_rusak():
        c = H(ingat=0x57); a = c.sim["_muatan"] + 64 + 0x110 + 123456; b = c.ambil(a, 1); Cpu.isi(c, a, bytes([b[0] ^ 4])); c.boleh_fd = True; c.jalan(4_000_000); assert not c.rpm.minta and len(c.urut) == 2; K2 = bytearray(K); periksa_android(c, bytes(K2), dtb); assert c.pmic_tulis == [((0, 8, 0x8D), 0)]; return "kembali ke Android"
    def galat():
        n = 0
        for f, k in (("spmi_baca", 1), ("spmi_baca", 300), ("kotak", 40), ("salin16", 0)):
            c = H(tekan=[(1, 1.1, 2)]); hit = [k]; lama_ = c.kait.get(c.sim[f])
            def jebak(s, f=f, hit=hit, lama_=lama_):
                hit[0] -= 1
                if hit[0] == -1: s.pc = s.sys[VBAR] + 0x200; s.layar_rusak = 1; return
                if lama_: return lama_(s)
            c.kait[c.sim[f]] = jebak; jalan(c); assert c.layar_rusak; c.gambar_awal = c.gambar(); assert c.reg[0x01055000] in (3, 0x203); c.reg[0x01055000] = 0x203; periksa_android(c, K, dtb); n += 1      # jalur galat tidak mengembalikan layar dan pin; kernel mengatur keduanya sendiri
        return f"{n} titik galat berbeda, semuanya berakhir di Android"
    def lk2nd_32bit(): c = jalan(H(layar=(0x90001000, 2880, 4), tekan=[(1, 1.1, 2), (2, 2.1, 4)])); periksa_windows(c, fd); return "layar 32 bit"
    def layar_16bit(): c = jalan(H(layar=(0x90001000, 1440, 2))); periksa_android(c, K, dtb); return "layar 16 bit"
    def daya_mati_semua():
        c = jalan(H(ingat=0x57, ldo_mati=(10, 11, 12, 13))); periksa_windows(c, fd); assert [(b, i["uv"]) for a, b, i in c.rpm.minta] == [(10, 2850000), (11, 2950000), (12, 2950000), (13, 3125000)] and c.rpm.buka == 1 and c.rpm.kead == 4; return "L10, L11, L12, L13 dinyalakan"
    def daya_nyala_semua(): c = jalan(H(ingat=0x57, ldo_mati=())); periksa_windows(c, fd); assert not c.rpm.minta and not c.rpm.buka; return "tidak ada permintaan"
    def rpm_bisu(): c = H(ingat=0x57); c.rpm.bisu = 1; jalan(c, 40_000_000); periksa_windows(c, fd); assert c.detik() < 25; return f"Windows tetap jalan, {c.detik():.1f} detik"
    def dasar_lain(): c = jalan(H(dasar=0x80080000)); periksa_android(c, K, dtb); c = jalan(H(dasar=0x80080000, ingat=0x57)); periksa_windows(c, fd); return "kernel di 0x80080000"
    def seri():             # nomor seri HP yang sedang menyala sampai ke UEFI
        for s, harap in ((b"ABCDEF0123456789", b"ABCDEF0123456789"), (b"5", b"5"), (b"0123456789abcdefXYZ", b"0123456789abcdef"), (b"", b""), (None, b"")): c = jalan(H(dtb=isi_ram(mentah, RAM4, s), ingat=0x57, tekan=[(0.3, 0.4, 4)])); periksa_windows(c, fd, seri=harap)
        return "panjang 1 sampai 16, terlalu panjang dipotong, tidak ada = 00000000"
    def ram_asli():         # device tree ROM yang sesungguhnya, kode mesin asli lawan versi cepatnya
        o = []
        for l in (RAM4, RAM3, [(0, 0)]):
            g = []
            for cepat in (0, 1): d = isi_ram(mentah, l); c = H(cepat=cepat, dtb=d); c.x[0], c.x[1], c.x[2] = c.dtb_alamat, 0x200000, 0xA3000000 - 16; c.pc = c.sim["ram_mulai"]; c.sp = 0xA3000000 - 64; c.x[30] = 0xA2001000; c.isi_ram(0xA2001000, struct.pack("<I", 0xD503201F)); c.kait[0xA2001004] = lambda k: True; c.jalan(9_000_000); g.append((c.x[0], Cpu.baca(c, 0xA3000000 - 16, 4))); o.append(c.langkah)
            assert g[0] == g[1] == (tersambung(l), sum(n > 0 for _, n in l)), g
        return f"device tree ROM {len(mentah)} byte dibaca dalam {o[0]} instruksi"
    def fungsi_asli():      # isi16, salin16, jumlah8, cari: kode mesin asli lawan versi cepatnya
        for n, x, hasil in (("isi16", (0xA1000000, 0x0123456789ABCDEF, 0x4000), (0xA1000000, 0x4010)), ("salin16", (0xA1000000, 0x10080000 + 0x123458, 0x4000), (0xA1000000, 0x4010)), ("jumlah8", (0x10080000 + 0x200000, 0x8000), None), ("cari", (0x13400000, len(dtb), "kpti=0"), None), ("cari", (0x13400000, len(dtb), "kpti=9"), None)):
            g = []
            for cepat in (0, 1):
                c = H(cepat=cepat); c.isi_ram(0xA2000000, b"kpti=0\0" if x[-1] == "kpti=0" else b"kpti=9\0"); c.x[:len(x)] = [0xA2000000 if isinstance(v, str) else v for v in x]; c.pc = c.sim[n]; c.sp = 0xA3000000; c.x[30] = 0xA2001000; c.isi_ram(0xA2001000, struct.pack("<I", 0xD503201F)); c.kait[0xA2001004] = lambda k: True; c.jalan(9_000_000); g.append((c.x[0] if hasil is None else 0, c.ambil(*hasil) if hasil else 0))
            assert g[0] == g[1], n
        return "kode mesin asli dan versi cepatnya sama"
    def tanpa_percepatan():
        c = H(cepat=0, tekan=[(0.3, 0.4, 2), (0.6, 0.7, 4)])
        for f, k in (("isi16", 2), ("salin16", 2), ("jumlah8", 1)): c.kait[c.sim[f]] = lambda s, f=f, k=k: getattr(s, "k_" + f)(s) if s.x[k] > 0x310000 else None      # hanya salinan UEFI yang dipercepat
        jalan(c, 80_000_000); periksa_windows(c, fd); return f"{c.langkah} instruksi asli dijalankan"
    def tanpa_percepatan2(): c = jalan(H(cepat=0, ingat=0x57, tekan=[(0.5, 0.7, 1), (1, 1.2, 4)]), 80_000_000); periksa_android(c, K, dtb); return f"semua {c.langkah} instruksi asli dijalankan"
    def gambar(*lay):
        g = []
        for asli_ in (0, 1):
            c = Hp(kernel, dtb, simbol, layar=lay, tekan=[(0.1, 0.2, 2)]); asal = c.tunda
            if asli_: del c.kait[c.sim["kotak"]]
            c.kait[c.sim["h_tunda"]] = lambda k, c=c, asal=asal: True if c.detik() > 0.3 else asal(k.x[0] & 0xFFFFFFFF); jalan(c, 8_000_000); g.append(c.gambar())
        assert g[0] == g[1], f"gambar beda di {lay}"; return "kode gambar asli dan yang dipercepat menghasilkan titik yang sama"
    def gambar_16(): return gambar(0x90001000, 1440, 2)
    def gambar_24(): return gambar(0x90001000, 2160, 3)
    def gambar_32(): return gambar(0x90001000, 2880, 4)
    semua = {k: v for k, v in locals().items() if callable(v) and v.__qualname__.startswith("skenario.<locals>.") and k not in ("H", "gambar")}; gagal = 0
    for n in pilih or semua:
        t = time.time()
        try: print(f"LULUS {n}: {semua[n]()} [{time.time() - t:.0f} s]", flush=True)
        except (AssertionError, Galat) as e:
            import traceback; b = traceback.extract_tb(e.__traceback__)[-1]; gagal += 1; print(f"GAGAL {n}: {type(e).__name__} {str(e)[:300]} (baris {b.lineno}) [{time.time() - t:.0f} s]", flush=True)
    return gagal


if __name__ == "__main__":
    g = skenario(*(Path(x).read_bytes() for x in sys.argv[1:4]), sys.argv[4:]); print("SEMUA LULUS" if not g else f"{g} SKENARIO GAGAL"); sys.exit(g != 0)
