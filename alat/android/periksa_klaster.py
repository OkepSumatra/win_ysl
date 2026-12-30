"""Menghitung ulang klaster yang dipakai semua berkas di disk virtual dan membandingkannya dengan $Bitmap. Pakai: python -I periksa_klaster.py <disk>"""
import os, struct, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import baca_vhd as V
def main(p):
    n = V.Ntfs(V.Disk(p), 647168 * 512); total = struct.unpack_from("<Q", n.d.baca(n.a, 512), 40)[0] * 512 // n.g; peta = n.isi(next(a for t, a in n.atribut(n.rekaman(6)) if t == 0x80)); print("klaster", total, "| byte peta", len(peta), "| perlu", (total + 7) // 8); milik = bytearray(total + 64); ganda = []; k = 0
    for v, l, c in n.runs:
        for q in range(0, c * n.g, 4 << 20):
            b = n.d.baca(n.a + l * n.g + q, min(4 << 20, c * n.g - q))
            for i in range(0, len(b), 1024):
                if b[i:i + 4] != b"FILE" or not b[i + 22] & 1: continue
                r = bytearray(b[i:i + 1024]); u, z = struct.unpack_from("<HH", r, 4); no = (v * n.g + q + i) // 1024
                for y in range(1, z): r[y * 512 - 2:y * 512] = r[u + 2 * y:u + 2 * y + 2]
                for t, a in n.atribut(r):
                    if not a[8] or no == 8: continue
                    k += 1
                    for _, x, j in n.lari(a):
                        if x is None: continue
                        if any(milik[x:x + j]): ganda.append((no, hex(t), x, j))
                        milik[x:x + j] = b"\1" * j
    print(k, "atribut di luar rekaman, bertumpuk:", ganda[:5]); lebih, kurang = [], []; bit = lambda i: peta[i >> 3] >> (i & 7) & 1
    for i in range(total):
        if bit(i) != milik[i]: (lebih if bit(i) else kurang).append(i)
    def rentang(x):
        r = []
        for i in x:
            if r and i == r[-1][1] + 1: r[-1][1] = i
            else: r.append([i, i])
        return r
    print("ditandai terpakai tetapi tidak dimiliki berkas:", len(lebih), rentang(lebih)[:12]); print("dipakai berkas tetapi ditandai kosong:", len(kurang), rentang(kurang)[:12]); sisa = [bit(i) for i in range(total, len(peta) * 8)]; print("bit sesudah ujung volume:", len(sisa), "nyala", sum(sisa))
    a = next(a for t, a in n.atribut(n.rekaman(6)) if t == 0x80); print("$Bitmap alokasi/ukuran/awal", struct.unpack_from("<3Q", a, 40)); m = next(a for t, a in n.atribut(n.rekaman(0)) if t == 0xB0); d0 = next(a for t, a in n.atribut(n.rekaman(0)) if t == 0x80); print("$MFT data", struct.unpack_from("<3Q", d0, 40), "bitmap", struct.unpack_from("<3Q", m, 40) if m[8] else ("menetap", struct.unpack_from("<I", m, 16)))
if __name__ == "__main__": main(sys.argv[1])
