"""Pembaca bebas (hanya baca) untuk memeriksa hasil mesin Android di PC: FAT32 dan sarang registry (regf). Ditulis terpisah dari kode C-nya supaya kesalahan yang sama tidak lolos dua kali."""
import struct

class Fat32:
    def __init__(s, b, o=0):
        s.b, s.o = b, o; h = b[o:o + 512]; assert h[510:512] == b"\x55\xaa" and h[82:87] == b"FAT32", "bukan FAT32"
        s.bps, s.spc, s.res, s.nf = struct.unpack_from("<HBHB", h, 11); s.total, s.fsz = struct.unpack_from("<II", h, 32); s.akar, = struct.unpack_from("<I", h, 44); s.label = h[71:82].decode().strip(); s.kepala = h
        s.data = s.res + s.nf * s.fsz; s.gugus = s.bps * s.spc; s.jumlah = (s.total - s.data) // s.spc; assert s.jumlah >= 65525, "gugus terlalu sedikit untuk FAT32"
        t = [b[o + (s.res + i * s.fsz) * 512:o + (s.res + (i + 1) * s.fsz) * 512] for i in range(s.nf)]; assert all(x == t[0] for x in t), "kedua FAT berbeda"; s.fat = struct.unpack(f"<{len(t[0]) // 4}I", t[0])
    def rantai(s, c):
        r = []
        while c < 0x0FFFFFF8: assert 2 <= c < s.jumlah + 2 and len(r) <= s.jumlah, f"rantai rusak di {c}"; r.append(c); c = s.fat[c] & 0x0FFFFFFF
        return r
    def isi(s, c): return b"".join(s.b[(p := s.o + (s.data + (x - 2) * s.spc) * 512):p + s.gugus] for x in s.rantai(c)) if c else b""
    def folder(s, c=None):
        d = s.isi(c or s.akar); lfn = {}
        for i in range(0, len(d), 32):
            e = d[i:i + 32]
            if e[0] == 0: break
            if e[0] == 0xE5: lfn = {}; continue
            if e[11] == 0x0F: lfn[e[0] & 0x3F] = (e[1:11] + e[14:26] + e[28:32], e[13]); continue
            pendek = (e[:8].decode("cp437").rstrip() + "." + e[8:11].decode("cp437").rstrip()).rstrip("."); nama = pendek
            if lfn:
                k = 0
                for x in e[:11]: k = ((k & 1) << 7 | k >> 1) + x & 255
                assert sorted(lfn) == list(range(1, len(lfn) + 1)) and all(v[1] == k for v in lfn.values()), f"nama panjang rusak: {pendek}"; nama = b"".join(lfn[j][0] for j in sorted(lfn)).decode("utf-16-le").split("\0")[0]; lfn = {}
            if e[11] & 8 or e[0] == 0x2E: continue
            yield nama, bool(e[11] & 16), struct.unpack_from("<H", e, 20)[0] << 16 | struct.unpack_from("<H", e, 26)[0], struct.unpack_from("<I", e, 28)[0]
    def semua(s, c=None, jalur=""):
        for n, d, k, u in s.folder(c):
            if d: yield jalur + n + "/", None; yield from s.semua(k, jalur + n + "/")
            else: x = s.isi(k); assert len(x) >= u and len(x) - u < s.gugus, f"ukuran {n}"; yield jalur + n, x[:u]
    def dipakai(s): return {i for i in range(2, s.jumlah + 2) if s.fat[i] & 0x0FFFFFFF}

class Sarang:
    """regf. Semua sel yang terjangkau diperiksa: harus terpakai dan tidak bertumpuk."""
    def __init__(s, b):
        s.b = b; assert b[:4] == b"regf", "bukan regf"; s.seq = struct.unpack_from("<II", b, 4); s.waktu, = struct.unpack_from("<Q", b, 12); s.versi = struct.unpack_from("<II", b, 20); s.akar, s.n = struct.unpack_from("<II", b, 36); x = 0
        for v in struct.unpack_from("<127I", b): x ^= v
        s.cek = x if x not in (0, 0xFFFFFFFF) else (1 if x == 0 else 0xFFFFFFFE); assert s.cek == struct.unpack_from("<I", b, 508)[0], "checksum regf"; s.nama = b[48:112].decode("utf-16-le").split("\0")[0]; assert len(b) >= 4096 + s.n
        s.sel_ = {}; p = 0
        while p < s.n:
            assert b[4096 + p:4100 + p] == b"hbin" and struct.unpack_from("<I", b, 4100 + p)[0] == p, f"hbin {p:#x}"; u, = struct.unpack_from("<I", b, 4104 + p); assert u and u % 4096 == 0; q = p + 32
            while q < p + u: m, = struct.unpack_from("<i", b, 4096 + q); assert m and abs(m) % 8 == 0 and q + abs(m) <= p + u, f"sel {q:#x}"; s.sel_[q] = m; q += abs(m)
            p += u
        s.jangkau = {}
    def sel(s, o, untuk=""): m = s.sel_.get(o); assert m is not None and m < 0, f"sel {o:#x} {untuk} tidak sah"; s.jangkau[o] = s.jangkau.get(o, 0) + 1; return s.b[4100 + o:4096 + o - m]
    def kunci(s, o):
        c = s.sel(o, "nk"); assert c[:2] == b"nk"; f, = struct.unpack_from("<H", c, 2); nk, nv, ns = struct.unpack_from("<I", c, 20)[0], struct.unpack_from("<I", c, 36)[0], struct.unpack_from("<H", c, 72)[0]; nama = c[76:76 + ns].decode("latin1" if f & 32 else "utf-16-le")
        return dict(o=o, flag=f, nama=nama, induk=struct.unpack_from("<I", c, 16)[0], nanak=nk, danak=struct.unpack_from("<I", c, 28)[0], nnilai=nv, dnilai=struct.unpack_from("<I", c, 40)[0], sk=struct.unpack_from("<I", c, 44)[0], kelas=struct.unpack_from("<I", c, 48)[0], maks=struct.unpack_from("<4I", c, 52))
    def daun(s, o):
        c = s.sel(o, "daftar"); j, n = c[:2], struct.unpack_from("<H", c, 2)[0]
        if j in (b"lh", b"lf"): return [(struct.unpack_from("<I", c, 4 + 8 * i)[0], c[8 + 8 * i:12 + 8 * i], j) for i in range(n)]
        if j == b"li": return [(struct.unpack_from("<I", c, 4 + 4 * i)[0], None, j) for i in range(n)]
        assert j == b"ri", j; return [x for i in range(n) for x in s.daun(struct.unpack_from("<I", c, 4 + 4 * i)[0])]
    def anak(s, k):
        if not k["nanak"]: return []
        r = []; lalu = ""
        for o, h, j in s.daun(k["danak"]):
            a = s.kunci(o); assert a["induk"] == k["o"], f"induk {a['nama']}"; assert a["nama"].upper() > lalu, f"urutan {lalu} {a['nama']}"; lalu = a["nama"].upper()
            if j == b"lh":
                x = 0
                for ch in lalu: x = (x * 37 + ord(ch)) & 0xFFFFFFFF
                assert struct.unpack("<I", h)[0] == x, f"hash {a['nama']}"
            r.append(a)
        assert len(r) == k["nanak"], f"jumlah anak {k['nama']}: {len(r)} bukan {k['nanak']}"; return r
    def nilai(s, k):
        r = {}
        if not k["nnilai"]: return r
        d = s.sel(k["dnilai"], "daftar nilai")
        for i in range(k["nnilai"]):
            c = s.sel(struct.unpack_from("<I", d, 4 * i)[0], "vk"); assert c[:2] == b"vk"; ns, n, o, t, f = struct.unpack_from("<HIIIH", c, 2); nama = c[20:20 + ns].decode("latin1" if f & 1 else "utf-16-le"); assert nama.upper() not in {x.upper() for x in r}, f"nilai kembar {nama}"
            if n & 0x80000000: x = c[8:8 + (n & 0x7FFFFFFF)]
            elif n > 16344 and s.sel(o)[:2] == b"db":
                g = s.sel(o); m, l = struct.unpack_from("<HI", g, 2); w = s.sel(l); x = b"".join(s.sel(struct.unpack_from("<I", w, 4 * q)[0])[:16344] for q in range(m))[:n]
            else: x = s.sel(o, "data")[:n] if n else b""
            assert len(x) == n & 0x7FFFFFFF, f"panjang {nama}"; r[nama] = (t, x)
        return r
    def cari(s, jalur):
        k = s.kunci(s.akar)
        for n in [x for x in jalur.replace("/", "\\").split("\\") if x]: k = next((a for a in s.anak(k) if a["nama"].upper() == n.upper()), None); assert k, f"kunci {n} tidak ada"
        return k
    def pohon(s, k=None, jalur=""):
        k = k or s.kunci(s.akar); yield jalur or "\\", k, s.nilai(k)
        for a in s.anak(k): yield from s.pohon(a, jalur + "\\" + a["nama"])
