"""Membaca disk virtual .vhd dinamis buatan ambil_kartu.py, atau disk mentah, langsung dari Python: rekaman MFT nomor berapa pun. Pakai: python -I baca_vhd.py <disk> <nomor rekaman> ..."""
import struct, sys
J = {0x10: "STANDARD", 0x20: "LIST", 0x30: "NAMA", 0x40: "OBJEK", 0x50: "SD", 0x60: "VOLNAME", 0x70: "VOLINFO", 0x80: "DATA", 0x90: "IDXROOT", 0xA0: "IDXALLOC", 0xB0: "BITMAP", 0xC0: "REPARSE", 0xD0: "EA_INFO", 0xE0: "EA", 0x100: "LOG"}
class Disk:
    def __init__(s, p):
        s.f = open(p, "rb"); k = s.f.read(512); s.bat = None
        if k[:8] == b"conectix": h = s.f.read(1024); o, = struct.unpack_from(">Q", h, 16); n, s.blok = struct.unpack_from(">2I", h, 28); s.f.seek(o); s.bat = struct.unpack(f">{n}I", s.f.read(4 * n))
    def baca(s, o, n):
        if s.bat is None: s.f.seek(o); return s.f.read(n)
        r = b""
        while n: i, q = divmod(o, s.blok); m = min(n, s.blok - q); b = s.bat[i]; r += bytes(m) if b == 0xFFFFFFFF else (s.f.seek(b * 512 + 512 + q), s.f.read(m))[1]; o += m; n -= m
        return r
class Ntfs:
    def __init__(s, d, awal): s.d, s.a = d, awal; b = d.baca(awal, 512); assert b[3:7] == b"NTFS"; s.g = 512 * b[13]; s.mft = struct.unpack_from("<Q", b, 48)[0]; s.runs = [(0, s.mft, 1 << 20)]; r = s.rekaman(0); s.runs = s.lari(next(a for t, a in s.atribut(r) if t == 0x80))
    def lari(s, a):
        o, = struct.unpack_from("<H", a, 32); v = l = 0; r = []
        while a[o]: x, y = a[o] & 15, a[o] >> 4; n = int.from_bytes(a[o + 1:o + 1 + x], "little"); l += int.from_bytes(a[o + 1 + x:o + 1 + x + y], "little", signed=True); r.append((v, l if y else None, n)); v += n; o += 1 + x + y
        return r
    def isi(s, a):
        if a[8] == 0: n, o = struct.unpack_from("<IH", a, 16); return a[o:o + n]
        n, = struct.unpack_from("<Q", a, 48); return b"".join(s.d.baca(s.a + l * s.g, k * s.g) if l is not None else bytes(k * s.g) for _, l, k in s.lari(a))[:n]
    def rekaman(s, no):
        o = no * 1024; v, l, n = next(x for x in s.runs if x[0] * s.g <= o < (x[0] + x[2]) * s.g); r = bytearray(s.d.baca(s.a + l * s.g + o - v * s.g, 1024)); assert r[:4] == b"FILE", (no, r[:4]); u, c = struct.unpack_from("<HH", r, 4)
        for k in range(1, c): assert r[k * 512 - 2:k * 512] == r[u:u + 2], "fixup"; r[k * 512 - 2:k * 512] = r[u + 2 * k:u + 2 * k + 2]
        return bytes(r)
    def atribut(s, r):
        o, = struct.unpack_from("<H", r, 20)
        while True:
            t, l = struct.unpack_from("<2I", r, o)
            if t == 0xFFFFFFFF: return
            yield t, r[o:o + l]; o += l
    def lihat(s, no):
        r = s.rekaman(no); print(f"--- rekaman {no}: urut={struct.unpack_from('<H', r, 16)[0]} tautan={struct.unpack_from('<H', r, 18)[0]} flags={struct.unpack_from('<H', r, 22)[0]:#x} terpakai={struct.unpack_from('<I', r, 24)[0]} dasar={struct.unpack_from('<Q', r, 32)[0]:#x} id_berikut={struct.unpack_from('<H', r, 40)[0]} nomor={struct.unpack_from('<I', r, 44)[0]}")
        for t, a in s.atribut(r):
            no_, fl, iid = struct.unpack_from("<3H", a, 10); nama = a[no_:no_ + 2 * a[9]].decode("utf-16le")
            if a[8]: sv, ev, ro, cu = struct.unpack_from("<QQHH", a, 16); al, ds, ini = struct.unpack_from("<3Q", a, 40); x = f"vcn {sv}..{ev} unit={cu} alokasi={al} ukuran={ds} awal={ini} runs={s.lari(a)[:4]}"
            else:
                v = s.isi(a); x = f"menetap {len(v)}: "
                if t == 0x10: x += f"waktu {v[:32].hex()} sifat={struct.unpack_from('<I', v, 32)[0]:#x} " + (f"maxver/ver/kelas={struct.unpack_from('<3I', v, 36)} pemilik={struct.unpack_from('<I', v, 48)[0]} secid={struct.unpack_from('<I', v, 52)[0]} kuota={struct.unpack_from('<Q', v, 56)[0]} usn={struct.unpack_from('<Q', v, 64)[0]}" if len(v) > 48 else "(1.2)")
                elif t == 0x30: x += f"'{v[66:66 + 2 * v[64]].decode('utf-16le')}' induk={struct.unpack_from('<Q', v, 0)[0]:#x} alok={struct.unpack_from('<Q', v, 40)[0]} ukuran={struct.unpack_from('<Q', v, 48)[0]} sifat={struct.unpack_from('<I', v, 56)[0]:#x} tag={struct.unpack_from('<I', v, 60)[0]:#x} ruang={v[65]} waktu={v[8:40].hex()}"
                else: x += v[:96].hex()
            print(f"  {J.get(t, hex(t))} '{nama}' flags={fl:#x} id={iid} idx={a[22] if not a[8] else '-'} {x}")
if __name__ == "__main__":
    n = Ntfs(Disk(sys.argv[1]), 647168 * 512)
    for x in sys.argv[2:]: n.lihat(int(x))
