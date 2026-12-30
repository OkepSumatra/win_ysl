"""Memeriksa indeks nama ($I30) satu folder di disk virtual: urutan, entri kembar, catatan yang tidak cocok, blok yatim. Pakai: python -I periksa_indeks.py <disk> <nomor rekaman folder>"""
import os, struct, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import baca_vhd as V
def semua_atribut(n, no):
    r = n.rekaman(no); h = [(t, a, no) for t, a in n.atribut(r)]; l = next((n.isi(a) for t, a, _ in h if t == 0x20), None)
    if l:
        o = 0; lain = set()
        while o < len(l): t, u = struct.unpack_from("<IH", l, o); lain.add(struct.unpack_from("<Q", l, o + 16)[0] & 0xFFFFFFFFFFFF); o += u
        for x in lain - {no}: h += [(t, a, x) for t, a in n.atribut(n.rekaman(x))]
    return h
def periksa(n, no):
    U = struct.unpack("<65536H", n.isi(next(a for t, a in n.atribut(n.rekaman(10)) if t == 0x80 and a[9] == 0))[:131072]); A = semua_atribut(n, no); G = {t: [a for q, a, _ in A if q == t] for t, _, _ in A}; root = n.isi(G[0x90][0]); al = b"".join(n.isi(a) if i == 0 else b"" for i, a in enumerate(G.get(0xA0, []))); bm = G.get(0xB0); salah = []
    if bm: a = bm[0]; print("bitmap", "menetap" if not a[8] else "lepas, ukuran %d awal %d" % struct.unpack_from("<2Q", a, 48), "| blok indeks", len(al) // 4096); bit = n.isi(a)
    def entri(b, o, akhir, di):
        while True:
            if o + 16 > akhir: salah.append(f"{di}: entri lewat batas"); return
            ref, l, k, f = struct.unpack_from("<QHHH", b, o)
            if l < 16 or l % 8 or o + l > akhir: salah.append(f"{di}: panjang entri {l}"); return
            v = struct.unpack_from("<Q", b, o + l - 8)[0] if f & 1 else None
            if f & 2:
                if o + l != akhir: salah.append(f"{di}: sisa {akhir - o - l} byte sesudah entri akhir")
                yield None, None, v; return
            yield ref, b[o + 16:o + 16 + k], v; o += l
    pakai = set()
    def blok(v):
        if v in pakai or v * 4096 >= len(al): salah.append(f"blok {v} dipakai dua kali atau di luar"); return
        pakai.add(v); b = bytearray(al[v * 4096:v * 4096 + 4096])
        if b[:4] != b"INDX" or struct.unpack_from("<Q", b, 16)[0] != v: salah.append(f"kepala blok {v}"); return
        if not bit[v >> 3] >> (v & 7) & 1: salah.append(f"blok {v} dipakai tetapi kosong di bitmap")
        u, c = struct.unpack_from("<HH", b, 4)
        for k in range(1, c):
            if b[k * 512 - 2:k * 512] != b[u:u + 2]: salah.append(f"fixup blok {v}")
            b[k * 512 - 2:k * 512] = b[u + 2 * k:u + 2 * k + 2]
        o, e, a, f = struct.unpack_from("<IIIB", b, 24); 
        if a + 24 != 4096: salah.append(f"blok {v} alokasi {a}")
        d = list(entri(bytes(b), 24 + o, 24 + e, f"blok {v}")); 
        if len(d) == 1: salah.append(f"blok {v} kosong (daun={not f & 1})")
        if bool(f & 1) != any(x[2] is not None for x in d): salah.append(f"blok {v}: tanda anak {f} tidak cocok")
        yield from d
    urut = []; dalam = {}
    def jalan(it, d):
        for ref, x, v in it:
            if v is not None: jalan(blok(v), d + 1)
            else: dalam[d] = dalam.get(d, 0) + 1
            if x is not None: urut.append((ref, x))
    sys.setrecursionlimit(9000); o, e, a, f = struct.unpack_from("<IIIB", root, 16); print("akar: jenis", struct.unpack_from("<4I", root), "isi", e, "alokasi", a, "tanda", f); jalan(entri(root, 16 + o, 16 + e, "akar"), 0); print(len(urut), "entri, kedalaman daun", dalam); lalu = None
    if bm: yatim = [i for i in range(len(bit) * 8) if bit[i >> 3] >> (i & 7) & 1 and i not in pakai]; yatim and salah.append(f"blok terpakai di bitmap tetapi tidak terjangkau: {yatim[:20]} ({len(yatim)})")
    for ref, x in urut:
        nm = x[66:66 + 2 * x[64]].decode("utf-16le", "surrogatepass"); k = [U[c] for c in struct.unpack(f"<{x[64]}H", x[66:66 + 2 * x[64]])]
        if lalu and k <= lalu[0]: salah.append(f"urutan {ascii(lalu[1])} {ascii(nm)}")
        lalu = (k, nm); r = ref & 0xFFFFFFFFFFFF; R = n.rekaman(r)
        if struct.unpack_from("<H", R, 16)[0] != ref >> 48: salah.append(f"nomor urut rekaman {ascii(nm)}")
        T = semua_atribut(n, r); F = [n.isi(a) for t, a, _ in T if t == 0x30]
        if not any(y[64:] == x[64:] and y[:8] == x[:8] for y in F): salah.append(f"nama {ascii(nm)} tidak ada di rekaman {r}")
        if struct.unpack_from("<Q", x, 0)[0] & 0xFFFFFFFFFFFF != no: salah.append(f"induk {ascii(nm)}")
    print("\n".join(salah[:40]) or "indeks baik"); print(len(salah), "keluhan")
if __name__ == "__main__": periksa(V.Ntfs(V.Disk(sys.argv[1]), 647168 * 512), int(sys.argv[2], 0))
