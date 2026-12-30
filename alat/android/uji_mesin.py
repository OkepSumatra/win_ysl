"""Uji bagian mesin yang tidak butuh HP: registry, menu boot Windows, GPT dan FAT32. Kode C-nya dibangun untuk PC, hasilnya dibaca pembaca terpisah (pembaca.py) dan pustaka registry milik Windows sendiri (offreg.dll).
Pakai: python uji_mesin.py [bcd gpt fat sarang acak]"""
import ctypes, hashlib, os, random, struct, subprocess, sys, tempfile, uuid
from ctypes import wintypes as W
from pathlib import Path
SINI = Path(__file__).resolve().parent; AKAR = SINI.parent.parent; sys.path.insert(0, str(SINI)); from pembaca import Fat32, Sarang
KERJA = AKAR / "kompiler/hasil/android"; KERJA.mkdir(parents=True, exist_ok=True); CC = next(AKAR.glob("kompiler/isi/llvm-mingw-*/bin/clang.exe")); C = [SINI / "mesin" / x for x in ("sarang.c", "bcd.c", "gpt.c", "fat.c")]
import tempat; CONTOH = Path(getattr(tempat.lokal, "KARTU_CONTOH", "") or AKAR / "hp-boot/kartu/awal.bin"); SARANG = Path(getattr(tempat.lokal, "SARANG_CONTOH", "") or AKAR / "windows/dari-image")      # milik penguji sendiri, lihat lokal.contoh.py
def esp(): return Fat32(CONTOH.read_bytes()[32768 * 512:647168 * 512])

def bangun():
    d = KERJA / f"uji-{os.getpid()}.dll"; e = KERJA / f"uji-{os.getpid()}.def"; e.write_text("EXPORTS\nsarang_buka\nsarang_baru\nsarang_kunci\nsarang_nilai\nsarang_baca\nsarang_tutup\nsarang_setel\nbcd_buat\ngpt_buat\nfat_buat\ncrc32_\n")
    r = subprocess.run([str(CC), "-shared", "-O1", "-g", "-fsanitize=undefined", "-fsanitize-trap=undefined", "-Wall", "-Wextra", "-Wno-sign-compare", "-Wno-unused-parameter", *map(str, C), str(e), "-o", str(d)], capture_output=True, text=True); assert not r.returncode, r.stderr; print(r.stderr[:1500], end=""); return d
class S(ctypes.Structure): _fields_ = [("b", ctypes.c_void_p), ("kap", ctypes.c_size_t), ("bebas", ctypes.c_uint32), ("ujung", ctypes.c_uint32), ("minor", ctypes.c_uint16), ("waktu", ctypes.c_uint64)]
WAKTU = 133_000_000_000_000_000

def siapkan(d):
    L = ctypes.CDLL(str(d)); u32, u64, p, c = ctypes.c_uint32, ctypes.c_uint64, ctypes.c_void_p, ctypes.c_char_p; s = ctypes.POINTER(S)
    for n, r, a in (("sarang_buka", ctypes.c_int, [s, c, ctypes.c_size_t, u64]), ("sarang_kunci", u32, [s, u32, c, ctypes.c_bool]), ("sarang_nilai", ctypes.c_int, [s, u32, c, u32, c, u32]), ("sarang_baca", ctypes.c_int, [s, u32, c, ctypes.POINTER(u32), p, u32]), ("sarang_tutup", ctypes.c_size_t, [s]), ("sarang_setel", ctypes.c_int, [s, c, c]),
                    ("bcd_buat", ctypes.c_size_t, [ctypes.POINTER(p), c, c, c, c, u64]), ("gpt_buat", None, [p, p, u64, c, p, ctypes.c_int]), ("fat_buat", ctypes.c_size_t, [ctypes.POINTER(p), u32, u32, p, ctypes.c_int, c, u32, ctypes.c_uint16, ctypes.c_uint16])): f = getattr(L, n); f.restype, f.argtypes = r, a
    return L

# ---- registry menurut Windows: offreg.dll, tidak butuh hak admin
def offreg(isi, hanya=None):      # hanya: jalur yang dilewati, untuk sarang besar; anak lain cukup dicatat namanya
    O = ctypes.WinDLL("offreg"); t = Path(tempfile.mkdtemp(dir=KERJA)) / "sarang"; t.write_bytes(isi); h = ctypes.c_void_p()
    for f in ("OROpenHive", "OREnumKey", "OREnumValue", "OROpenKey", "ORCloseKey", "ORCloseHive"): getattr(O, f).restype = W.DWORD
    r = O.OROpenHive(ctypes.c_wchar_p(str(t)), ctypes.byref(h)); assert r == 0, f"offreg menolak sarang: {r}"; hasil = {}
    def telusur(k, jalur):
        v = {}; i = 0; nama = ctypes.create_unicode_buffer(16384); data = ctypes.create_string_buffer(1 << 20)
        while True:
            a, b, j = W.DWORD(16384), W.DWORD(1 << 20), W.DWORD(); r = O.OREnumValue(k, i, nama, ctypes.byref(a), ctypes.byref(j), data, ctypes.byref(b))
            if r == 259: break
            assert r == 0, (jalur, r); v[nama.value] = (j.value, data.raw[:b.value]); i += 1
        hasil[jalur or "\\"] = v; i = 0; anak = []
        while True:
            a = W.DWORD(256); n = ctypes.create_unicode_buffer(256); r = O.OREnumKey(k, i, n, ctypes.byref(a), None, None, None)
            if r == 259: break
            assert r == 0, (jalur, r); anak.append(n.value); i += 1
        for n in anak:
            if hanya and not any((x + "\\").upper().startswith((jalur + "\\" + n + "\\").upper()) for x in hanya): hasil[jalur + "\\" + n] = {}; continue
            q = ctypes.c_void_p(); r = O.OROpenKey(k, ctypes.c_wchar_p(n), ctypes.byref(q)); assert r == 0, (jalur, n, r); telusur(q, jalur + "\\" + n); O.ORCloseKey(q)
    telusur(h, ""); O.ORCloseHive(h); t.unlink(); t.parent.rmdir(); return hasil
def sendiri(isi): return {j: v for j, k, v in Sarang(isi).pohon()}

def uji_bcd(L):
    asli = dict(esp().semua())["EFI/Microsoft/Boot/BCD"]; b = CONTOH.read_bytes()[:17408]; disk, efi, win = b[568:584], b[1024 + 128 + 16:1024 + 128 + 32], b[1024 + 256 + 16:1024 + 256 + 32]; p = ctypes.c_void_p(); n = L.bcd_buat(ctypes.byref(p), disk, efi, win, bytes(range(1, 33)), WAKTU); assert n
    isi = ctypes.string_at(p, n); a, m = sendiri(asli), sendiri(isi); assert offreg(isi) == m, "offreg dan pembaca sendiri berbeda"; assert offreg(asli) == a
    lama = ["{23e05e4f-044b-11f2-9ecc-00e04cc61af4}", "{23e05e50-044b-11f2-9ecc-00e04cc61af4}"]; baru = [x for x in Sarang(isi).pohon() if False] or sorted({j.split("\\")[2] for j in m if j.count("\\") >= 2} - {j.split("\\")[2] for j in a if j.count("\\") >= 2}, key=lambda g: m[f"\\Objects\\{g}\\Description"]["Type"][1], reverse=True); assert len(baru) == 2, baru
    def ganti(x, d, k):      # pengenal acak disamakan dulu
        for u, v in zip(d, k): x = x.replace(u.encode("utf-16-le"), v.encode("utf-16-le"))
        return x
    def nama(j, d, k):
        for u, v in zip(d, k): j = j.replace(u, v)
        return j
    m2 = {nama(j, baru, lama): {x: (t, ganti(y, baru, lama)) for x, (t, y) in v.items()} for j, v in m.items()}
    beda = [(j, a.get(j), m2.get(j)) for j in sorted(set(a) | set(m2)) if a.get(j) != m2.get(j)]; assert not beda, beda[:4]; print(f"bcd: {n} byte, {len(m)} kunci, sama dengan buatan bcdboot + bcdedit; Windows (offreg) membacanya sama")
    (KERJA / "BCD-contoh").write_bytes(isi)

def uji_gpt(L):
    b = CONTOH.read_bytes(); h = b[512:1024]; akhir = struct.unpack_from("<Q", h, 32)[0]
    class P(ctypes.Structure): _fields_ = [("jenis", ctypes.c_ubyte * 16), ("id", ctypes.c_ubyte * 16), ("awal", ctypes.c_uint64), ("akhir", ctypes.c_uint64), ("nama", ctypes.c_char_p)]
    q = (P * 3)(); 
    for i in range(3): e = b[1024 + 128 * i:1152 + 128 * i]; q[i].jenis[:] = e[:16]; q[i].id[:] = e[16:32]; q[i].awal, q[i].akhir = struct.unpack_from("<2Q", e, 32); q[i].nama = e[56:].decode("utf-16-le").rstrip("\0").encode()
    k, e = ctypes.create_string_buffer(17408), ctypes.create_string_buffer(16896); L.gpt_buat(k, e, akhir + 1, h[56:72], q, 3); k, e = k.raw, e.raw
    assert k[512:17408] == b[512:17408], "kepala atau daftar GPT berbeda dengan kartu buatan aplikasi PC"; x = e[16384:]; assert x[:8] == b"EFI PART" and struct.unpack_from("<2Q", x, 24) == (akhir, 1) and struct.unpack_from("<Q", x, 72)[0] == akhir - 32 and e[:16384] == k[1024:]
    c = bytearray(x[:92]); c[16:20] = bytes(4); import zlib; assert zlib.crc32(c) == struct.unpack_from("<I", x, 16)[0]; assert k[510:512] == b"\x55\xaa" and k[450] == 0xEE; print("gpt: 34 sektor awal sama persis dengan kartu buatan aplikasi PC, salinan di ujung sah")

def fat(L, daftar, sektor=614400, awal=32768):
    class K(ctypes.Structure): _fields_ = [("jalur", ctypes.c_char_p), ("isi", ctypes.c_char_p), ("n", ctypes.c_uint32)]
    q = (K * len(daftar))(*[K(a.encode(), c, len(c)) for a, c in daftar]); p = ctypes.c_void_p(); n = L.fat_buat(ctypes.byref(p), sektor, awal, q, len(daftar), b"ESP_SD", 0x12345678, 0x5D9E, 0x6000); return ctypes.string_at(p, n) if n else None
def uji_fat(L):
    f = esp(); asli = [(k, v) for k, v in f.semua() if v is not None]; b = fat(L, asli); assert b; g = Fat32(b); m = {k: v for k, v in g.semua() if v is not None}
    assert m == dict(asli), "isi berkas berbeda"; assert (g.jumlah, g.fsz, g.res, g.gugus, g.akar) == (f.jumlah, f.fsz, f.res, f.gugus, 2) and struct.unpack_from("<I", g.kepala, 28)[0] == 32768 and struct.unpack_from("<I", g.kepala, 32)[0] == 614400
    fs = b[512:1024]; bebas, lanjut = struct.unpack_from("<2I", fs, 488); assert bebas == g.jumlah - len(g.dipakai()) and lanjut == max(g.dipakai()) + 1 and b[:1536] == b[3072:4608]; terjangkau = set()
    def jelajah(c):
        terjangkau.update(g.rantai(c or g.akar)); pendek = [x for x in range(0)]
        for n, d, k, u in g.folder(c):
            if d: jelajah(k)
            elif k: r = g.rantai(k); assert not terjangkau & set(r); terjangkau.update(r)
    jelajah(None); assert terjangkau == g.dipakai(), "ada gugus yatim"; r = random.Random(5)      # nama aneh, folder besar, berkas kosong
    aneh = [(f"EFI/{r.choice(['A', 'Folder panjang sekali', 'x.y.z', 'en-US'])}/{''.join(r.choice('abcXYZ01-_ .') for _ in range(r.randint(1, 60))).strip(' .') or 'q'}{i}.{r.choice(['mui', 'EFI', 'dll', 'c'])}", r.randbytes(r.choice([0, 1, 4095, 4096, 4097, 9000]))) for i in range(700)]
    m = {k: v for k, v in Fat32(fat(L, aneh)).semua() if v is not None}; assert m == dict(aneh); h = Fat32(fat(L, aneh))
    for d in ("A", "Folder panjang sekali", "x.y.z", "en-US"): c = next(k for n, e, k, u in h.folder(next(k for n, e, k, u in h.folder() if n == "EFI")) if n == d); e = h.isi(c); s = [e[i:i + 11] for i in range(0, len(e), 32) if e[i] and e[i + 11] != 15]; assert len(s) == len(set(s)) > 100, "nama pendek kembar"
    assert fat(L, [("A/B", b"1"), ("A/B", b"2")]) is None and fat(L, [("A", b"1"), ("A/B", b"2")]) is None; print(f"fat: {len(asli)} berkas boot sama, {len(b) >> 20} MiB ditulis, 700 nama aneh sama, tidak ada gugus yatim atau nama kembar")

SETELAN = (SINI / "aset/setelan.txt")
def sunting(L, isi, nama):
    s = S(); r = L.sarang_buka(ctypes.byref(s), isi, len(isi), WAKTU); assert r == 0, f"{nama}: buka {r}"; j = L.sarang_setel(ctypes.byref(s), SETELAN.read_bytes(), nama.encode()); assert j > 0, f"{nama}: setel {j}"; n = L.sarang_tutup(ctypes.byref(s)); return ctypes.string_at(s.b, n), j
def uji_sarang(L, pilih=("SYSTEM", "SOFTWARE", "PEMAKAI")):
    D = SARANG; harap = {}
    for x in SETELAN.read_text().splitlines():
        if x and x[0] != "#": n, k, v, t, d = x.split("|"); harap.setdefault(n, {})[("\\" + k, v)] = (4, struct.pack("<I", int(d, 0))) if t == "dword" else (1, (d + "\0").encode("utf-16-le"))
    for nama, berkas in (("SYSTEM", "SYSTEM"), ("SOFTWARE", "SOFTWARE"), ("PEMAKAI", "NTUSER.DAT")):
        f = D / berkas
        if nama not in pilih: continue
        if not f.exists(): print("sarang:", berkas, "tidak ada, dilewati"); continue
        asli = f.read_bytes(); baru, j = sunting(L, asli, nama); besar = len(asli) > 5 << 20 and "penuh" not in pilih; hanya = {k for k, v in harap[nama]} if besar else None; a, m = offreg(asli, hanya), offreg(baru, hanya); assert len(harap[nama]) == j
        for (k, v), x in harap[nama].items(): kk = next(q for q in m if q.upper() == k.upper()); assert m[kk][next(q for q in m[kk] if q.upper() == v.upper())] == x, (k, v)
        rubah = {(k.upper(), v.upper()) for k in m for v in m[k] if a.get(k, {}).get(v) != m[k][v]}; assert rubah <= {(k.upper(), v.upper()) for k, v in harap[nama]}, rubah; hilang = [(k, v) for k in a for v in a[k] if v not in m.get(k, {})]; assert not hilang, hilang[:3]
        # di bagian lama hanya sel yang memang harus berubah yang boleh berbeda
        beda = set(); n0 = struct.unpack_from("<I", asli, 40)[0]
        for i in range(4096, 4096 + n0, 1 << 16):
            z = min(i + 65536, 4096 + n0); x, y = asli[i:z], baru[i:z]
            if x != y: beda |= {(i + q) & ~7 for q in range(min(len(x), len(y))) if x[q] != y[q]}
        assert len(beda) < 40 * j, f"{len(beda)} tempat berubah"; assert baru[4096 + n0:4100 + n0] == b"hbin"
        if not besar:
            s = Sarang(baru); assert sendiri(baru) == m; sk = {}
            for _, k, _ in s.pohon(): sk[k["sk"]] = sk.get(k["sk"], 0) + 1
            assert all(struct.unpack_from("<I", s.sel(o), 12)[0] == n for o, n in sk.items()), "hitungan sk"
        print(f"sarang: {berkas} {len(asli):,} -> {len(baru):,} byte, {j} nilai disetel, {len(set(m) - set(a))} kunci baru, {len(m):,} kunci diperiksa menurut Windows, {len(beda)} tempat lama berubah")

def uji_acak(L):      # daftar anak dibelah, ri bertambah, nilai diganti
    contoh = dict(esp().semua())["EFI/Microsoft/Boot/BCD"]
    for benih in range(6):
        r = random.Random(benih); asli = contoh; s = S(); assert L.sarang_buka(ctypes.byref(s), asli, len(asli), WAKTU) == 0; s.minor = 3; m = sendiri(asli); peta = {k.upper(): k for k in m}; m = {k: dict(v) for k, v in m.items()}
        for i in range(2600):
            d = r.choice(["Uji", "Uji\\Dalam", "Objects", "uji"]); n = "".join(r.choice("abcdefgXYZ0123_- ") for _ in range(r.randint(1, 9))) if r.random() < .9 else "k" * r.randint(1, 200); j = d + "\\" + n; o = L.sarang_kunci(ctypes.byref(s), 0xFFFFFFFF, j.encode(), True); assert o != 0xFFFFFFFF, j; jalur = ""
            for x in j.split("\\"): lalu = jalur; jalur = peta.setdefault((lalu + "\\" + x).upper(), lalu + "\\" + x); m.setdefault(jalur, {})
            v, t, x = r.choice(["A", "b", "Nilai Panjang", ""]), r.choice([1, 3, 4]), r.randbytes(r.choice([0, 1, 4, 5, 8, 300, 5000])); assert L.sarang_nilai(ctypes.byref(s), o, v.encode(), t, x, len(x)) == 0; m[jalur][next((q for q in m[jalur] if q.upper() == v.upper()), v)] = (t, x)
            if i % 50 == 0: b = ctypes.create_string_buffer(6000); t2 = ctypes.c_uint32(); q = L.sarang_baca(ctypes.byref(s), o, v.encode(), ctypes.byref(t2), b, 6000); assert (q, t2.value, b.raw[:max(q, 0)]) == (len(x), t, x)
        n = L.sarang_tutup(ctypes.byref(s)); isi = ctypes.string_at(s.b, n); assert sendiri(isi) == m, "pembaca sendiri"; assert offreg(isi) == m, "offreg"
        jenis = Sarang(isi); k = jenis.cari("Uji"); print(f"acak {benih}: {len(m):,} kunci, akar daftar Uji {jenis.sel(k['danak'])[:2].decode()}, {n:,} byte, sama") if benih in (0, 5) else None
        for x in range(60):      # sarang rusak: tidak boleh macet atau menulis sembarangan
            z = bytearray(isi[:1 << 17]); 
            for _ in range(r.randint(1, 30)): z[r.randrange(4096, len(z))] = r.randrange(256)
            t = S(); 
            if L.sarang_buka(ctypes.byref(t), bytes(z), len(z), WAKTU) == 0: L.sarang_kunci(ctypes.byref(t), 0xFFFFFFFF, b"Uji\\Baru\\Lagi", True)

if __name__ == "__main__":
    d = bangun(); L = siapkan(d); pilih = sys.argv[1:] or ["bcd", "gpt", "fat", "sarang", "acak"]
    for x in pilih: uji_sarang(L, x.split(":")[1:]) if ":" in x else globals()["uji_" + x](L)
    ctypes.WinDLL("kernel32").FreeLibrary(ctypes.c_void_p(L._handle)); d.unlink(); d.with_suffix(".def").unlink(); d.with_suffix(".pdb").unlink(missing_ok=True); print("SEMUA LULUS")
