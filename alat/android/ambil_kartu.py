"""Menyalin kartu tiruan dari HP ke PC sebagai disk virtual (.vhd dinamis): hanya bagian yang terisi yang lewat kabel.
Pakai: python ambil_kartu.py <berkas di HP, atau /dev/block/mmcblk1 untuk kartu sungguhan (butuh root)> <hasil.vhd>"""
import struct, subprocess, sys, time, uuid
import tempat
from pathlib import Path
BLOK = 2 << 20

def jumlah(b): return ~sum(b) & 0xFFFFFFFF
def kaki(n):
    s = min(n // 512, 65535 * 16 * 255); c = s // (16 * 255) if s >= 65535 * 16 * 63 else 65535; g = struct.pack(">HBB", min(c, 65535), 16, 255)
    f = bytearray(512); struct.pack_into(">8sIIQI4sI4sQQ4sI", f, 0, b"conectix", 2, 0x10000, 512, int(time.time()) - 946684800, b"win ", 0xA0000, b"Wi2k", n, n, g, 3); f[68:84] = uuid.uuid4().bytes; struct.pack_into(">I", f, 64, jumlah(f)); return bytes(f)

class Vhd:
    def __init__(s, p, n): s.f = open(p, "wb"); s.n = n; s.bat = [0xFFFFFFFF] * ((n + BLOK - 1) // BLOK); s.awal = 1536 + (len(s.bat) * 4 + 511) // 512 * 512; s.ujung = s.awal; s.data = 0
    def tulis(s, o, b):
        while b:
            i, q = divmod(o, BLOK); m = min(len(b), BLOK - q)
            if s.bat[i] == 0xFFFFFFFF: s.ujung = (s.ujung + 512 + 4095) // 4096 * 4096 - 512; s.bat[i] = s.ujung // 512; s.f.seek(s.ujung); s.f.write(b"\xff" * 512); s.ujung += 512 + BLOK
            s.f.seek(s.bat[i] * 512 + 512 + q); s.f.write(b[:m]); s.data += m; o += m; b = b[m:]
    def tutup(s):
        k = kaki(s.n); h = bytearray(1024); struct.pack_into(">8sQQIII", h, 0, b"cxsparse", 0xFFFFFFFFFFFFFFFF, 1536, 0x10000, len(s.bat), BLOK); struct.pack_into(">I", h, 36, jumlah(h)); s.f.seek(0); s.f.write(k + h + struct.pack(f">{len(s.bat)}I", *s.bat)); s.f.seek(s.ujung); s.f.write(k); s.f.close()

class Aliran:
    """Keluaran perintah di HP; kalau kabelnya terputus, disambung lagi dari byte terakhir."""
    def __init__(s, perintah): s.perintah, s.n, s.p = perintah, 0, None; s.buka()
    def buka(s): s.p = subprocess.Popen(tempat.adb("exec-out", s.perintah + (f" | tail -c +{s.n + 1}" if s.n else "")), stdout=subprocess.PIPE, bufsize=1 << 20)
    def read(s, n):
        b = s.p.stdout.read(n); gagal = 0
        while len(b) < n:
            s.p.kill(); gagal += 1; assert gagal < 40, "aliran dari HP terputus"; print(f"terputus di {(s.n + len(b)) / 1e9:.2f} GB, menyambung lagi", flush=True); time.sleep(3); subprocess.run(tempat.adb("wait-for-device"), timeout=120); s.n += len(b); s.buka(); s.n -= len(b); b += s.p.stdout.read(n - len(b))
        s.n += n; return b

def bagian_kartu(dev, uk):
    """Kartu SD sungguhan: kepala, partisi EFI, dan klaster NTFS yang terpakai menurut $Bitmap-nya."""
    import baca_vhd as V
    class Hp:      # membaca langsung dari kartu lewat adb
        def baca(s, o, n):
            a, z = o // 4096, (o + n + 4095) // 4096; b = subprocess.run(tempat.adb("exec-out", f"su -c 'dd if={dev} bs=4096 skip={a} count={z - a} 2>/dev/null'"), capture_output=True).stdout; assert len(b) == (z - a) * 4096, "kartu tidak terbaca"; return b[o - a * 4096:o - a * 4096 + n]
    h = Hp(); k = h.baca(0, 17408); assert k[512:520] == b"EFI PART"; e = [struct.unpack_from("<2Q", k, 1024 + 128 * j + 32) for j in range(3)]; w, z = e[2][0] * 512, (e[2][1] + 1) * 512; n = V.Ntfs(h, w); m = n.isi(next(a for t, a in n.atribut(n.rekaman(6)) if t == 0x80)); r = [(0, 1 << 20), (e[1][0] * 512, 32 << 20)]; B = 1 << 16
    for q in range(0, len(m), 2):      # 16 klaster = 64 KiB
        if m[q] or m[q + 1:q + 2] not in (b"", b"\0"):
            o = w + q * 8 * n.g
            if r[-1][0] + r[-1][1] == o: r[-1] = (r[-1][0], r[-1][1] + B)
            else: r.append((o, B))
    r.append((uk - (1 << 20), 1 << 20)); return [(o // B * B, min((o + u + B - 1) // B * B, uk) - o // B * B) for o, u in r]

def dari_kartu(dev, ke):
    uk = int(subprocess.run(tempat.adb("shell", f"su -c 'blockdev --getsize64 {dev}'"), capture_output=True, text=True).stdout); r = bagian_kartu(dev, uk); t = time.time(); v = Vhd(ke, uk); lapor = 0; print(f"{len(r)} bagian, {sum(u for _, u in r) / 1e9:.2f} GB dari kartu {uk / 1e9:.1f} GB", flush=True); q = list(r); potong = []
    while q:      # paling banyak 256 MB per sambungan, jadi kalau terputus cukup mengulang itu
        o, u = q.pop(0)
        while u: m = min(u, 256 << 20); potong.append((o, m)); o += m; u -= m
    while potong:
        g, j = [], 0
        while potong and len(g) < 250 and j < 256 << 20: g.append(potong.pop(0)); j += g[-1][1]
        for coba in range(6):
            naskah = "; ".join(f"dd if={dev} bs=65536 skip={o // 65536} count={(u + 65535) // 65536} 2>/dev/null" for o, u in g); p = subprocess.Popen(tempat.adb("exec-out", f"su -c '{naskah}'"), stdout=subprocess.PIPE, bufsize=1 << 20); baik = True
            for o, u in g:
                b = p.stdout.read(u)
                if len(b) != u: baik = False; break
                v.tulis(o, b)
            p.kill()
            if baik: break
            print("terputus, diulang", flush=True); time.sleep(3); subprocess.run(tempat.adb("wait-for-device"), timeout=120)
        assert baik, "kartu tidak terbaca"
        if v.data - lapor > 1 << 30: lapor = v.data; print(f"{v.data / 1e9:.1f} GB, {v.data / 1e6 / (time.time() - t):.0f} MB/s", flush=True)
    v.tutup(); print(f"selesai: {v.data:,} byte, {time.time() - t:.0f} detik")

if __name__ == "__main__":
    if sys.argv[1].startswith("/dev/block/"): dari_kartu(*sys.argv[1:3]); sys.exit()
    di, ke = sys.argv[1:3]; a, n = di.rsplit("/", 1); t = time.time()
    r = Aliran(f"cd {a} && tar -c --sparse {n}")
    h = r.read(512); assert h[156:157] == b"S", h[:160]      # GNU sparse gaya lama, seperti buatan toybox
    angka = lambda x: int.from_bytes(x[1:], "big") if x[0] & 0x80 else int(x.rstrip(b"\0 ") or b"0", 8); bagian = []
    def daftar(x, k):
        for i in range(k):
            e = x[24 * i:24 * i + 24]
            if e[0]: bagian.append((angka(e[:12]), angka(e[12:])))
    daftar(h[386:], 4); lagi = h[482]
    while lagi: x = r.read(512); daftar(x, 21); lagi = x[504]
    v = Vhd(ke, angka(h[483:495])); assert sum(u for _, u in bagian) == angka(h[124:136]), "jumlah bagian tidak cocok"; lapor = 0
    for o, u in bagian:
        while u:
            b = r.read(min(u, 1 << 20)); assert b, "aliran dari HP terputus"; v.tulis(o, b); o += len(b); u -= len(b)
            if v.data - lapor > 1 << 30: lapor = v.data; print(f"{v.data / 1e9:.1f} GB, {v.data / 1e6 / (time.time() - t):.0f} MB/s", flush=True)
    v.tutup()
    r.p.kill(); print(f"selesai: {len(bagian)} bagian, {v.data:,} byte, disk {v.n:,} byte, {time.time() - t:.0f} detik")
