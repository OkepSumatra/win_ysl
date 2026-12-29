"""Uji baterai.asl dengan penerjemah ACPI acpiexec dan register SPMI tiruan. Di VM: python3 uji_baterai.py [sabotase]"""
import os, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
SUMBER = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "baterai.asl")).read()
KULIT = '''DefinitionBlock ("", "DSDT", 2, "YSL   ", "UJIBAT", 1)
{
#define SPMI_TABLE 0x0200F800
#define SPMI_READ  0x02C00000
  Scope (\\_SB)
  {
%s
  }
  Method (FTAB, 2, Serialized) { OperationRegion (FTR, SystemMemory, SPMI_TABLE + (Arg0 << 2), 0x04) Field (FTR, DWordAcc, NoLock, Preserve) { FTV, 32 } FTV = Arg1 }
  Method (FCHN, 3, Serialized)
  {
    OperationRegion (FCR, SystemMemory, SPMI_READ + (Arg0 << 15), 0x20)
    Field (FCR, DWordAcc, NoLock, Preserve) { FCM, 32, Offset (0x08), FST, 32, Offset (0x18), FRD, 32 }
    FST = Arg1 FRD = Arg2
    Return (FCM)
  }
  Method (PETA, 0, Serialized) { FTAB (3, 0x1000) FTAB (7, 0x021000) FTAB (9, 0x021200) FTAB (0x15, 0x021300) FTAB (0x21, 0x024000) FTAB (0x30, 0x024000)
    \\_SB.SPOK = Zero \\_SB.CHFG = Ones \\_SB.CHCG = Ones \\_SB.CHBI = Ones \\_SB.CHUS = Ones
    \\_SB.BPCT = Zero \\_SB.BPWR = Zero \\_SB.BCHG = Zero \\_SB.BPLN = Zero \\_SB.BSHN = Zero \\_SB.BBAD = Zero }   // acpiexec sudah menjalankan _STA dengan tabel kosong
  // pengukur, status SPMI, jalur USB, perintah pengisi, fase pengisian
  Method (ATUR, 5, Serialized) { FCHN (0x21, Arg1, Arg0) FCHN (0x15, One, Arg2) FCHN (9, One, Arg3) FCHN (7, One, Arg4) }
  Method (SEMU, 0, Serialized)
  {
    Name (HSL, Buffer (0x0100) {})
    PETA () Local0 = 0
    While (Local0 < 0x0100) { ATUR (Local0, One, Zero, Zero, Zero) \\_SB.BTUP () HSL [Local0] = \\_SB.BPCT Local0++ }
    Return (HSL)
  }
  Method (KEAD, 5, Serialized)
  {
    Name (HSL, Package (6) {})
    PETA () ATUR (Arg0, Arg1, Arg2, Arg3, Arg4)
    HSL [0] = \\_SB.BAT1._STA () HSL [1] = \\_SB.ADP1._STA () HSL [2] = \\_SB.ADP1._PSR ()
    Local0 = \\_SB.BAT1._BST () HSL [3] = DerefOf (Local0 [0]) HSL [4] = DerefOf (Local0 [2]) HSL [5] = DerefOf (Local0 [3])
    Return (HSL)
  }
  Method (KABL, 0, Serialized)      // colok kabel sesudah Windows bertanya: pemberitahuan harus keluar tepat sekali
  {
    PETA () ATUR (0x80, One, Zero, Zero, Zero) \\_SB.ADP1._PSR () \\_SB.BAT1._BST ()
    ATUR (0x80, One, 0x04, Zero, 0x04) \\_SB.BAT1._BST () \\_SB.BAT1._BST ()
    Return (\\_SB.ADP1._PSR ())
  }
  Method (SISA, 0, Serialized) { Local0 = \\_SB.BAT1._BST () Return (DerefOf (Local0 [2])) }
  Method (KEDA, 0, Serialized) { Local0 = \\_SB.BAT1._BST () Return (DerefOf (Local0 [0])) }
  Method (GAGL, 1, Serialized)      // pengukur gagal dibaca Arg0 kali berturut-turut, lalu normal lagi
  {
    Name (HSL, Package (5) {})
    PETA () ATUR (0x80, One, 4, Zero, 4) HSL [0] = \\_SB.BAT1._STA () \\_SB.ADP1._PSR ()
    ATUR (0x20, 3, 4, Zero, 4) Local1 = Arg0
    While (Local1 > 0) { HSL [1] = SISA () Local1-- }
    HSL [2] = KEDA () HSL [3] = \\_SB.BAT1._STA ()
    ATUR (0x40, One, 4, Zero, 4) HSL [4] = SISA ()
    Return (HSL)
  }
  Method (JLUR, 0, Serialized)      // jalur USB, OTG dan pengisi gagal dibaca sesudah kabel diketahui tersambung
  {
    Name (HSL, Package (6) {})
    PETA () ATUR (0x80, One, 4, Zero, 4) HSL [0] = \\_SB.ADP1._PSR () HSL [1] = KEDA ()
    FCHN (0x15, 3, Zero) HSL [2] = \\_SB.ADP1._PSR () HSL [3] = KEDA ()
    FCHN (0x15, One, 4) FCHN (9, 5, One) FCHN (7, 9, Zero) HSL [4] = \\_SB.ADP1._PSR () HSL [5] = KEDA ()
    Return (HSL)
  }
  Method (SELG, 0, Serialized)      // gagal dan berhasil bergantian enam kali: baterai tidak boleh hilang
  {
    PETA () ATUR (0x80, One, 4, Zero, 4) \\_SB.BAT1._STA () \\_SB.ADP1._PSR () Local1 = 6
    While (Local1 > 0) { ATUR (0x80, 3, 4, Zero, 4) SISA () ATUR (0x80, One, 4, Zero, 4) SISA () Local1-- }
    ATUR (0x80, 3, 4, Zero, 4) Return (SISA ())
  }
  Name (KALI, Zero)
  Method (COBA, 2, Serialized) { Local0 = \\_SB.SPRB (Arg0, Arg1) If (KALI) { KALI-- Local0 ^= One } Return (Local0) }   // salinan kedua salah KALI kali
  Method (AWAL, 2, Serialized)      // pembacaan pertama sejak mulai, lalu pembacaan sesudah isinya diketahui
  {
    Name (HSL, Package (3) {})
    PETA () ATUR (0x80, One, 4, Zero, 4) KALI = Arg0 HSL [0] = \\_SB.BAT1._STA ()
    KALI = Zero \\_SB.BTUP () KALI = Arg1 \\_SB.BTUP () HSL [1] = \\_SB.BBAD KALI = Zero HSL [2] = SISA ()
    Return (HSL)
  }
  Method (KOSO, 0, Serialized) { ATUR (0x80, One, 4, Zero, 4) Name (HSL, Package (2) {}) HSL [0] = \\_SB.BAT1._STA () HSL [1] = \\_SB.ADP1._STA () Return (HSL) }
  Method (PERI, 0, Serialized) { PETA () ATUR (0x80, One, Zero, Zero, Zero) \\_SB.BTUP () Return (FCHN (0x21, One, 0x80)) }
}
'''


def persen(r): return 0 if r == 0 else 100 if r == 255 else round((r - 1) * 98 / 253) + 1       # qpnp-fg get_prop_capacity


def uji(sumber, dir):
    """Kembalikan daftar kegagalan."""
    awal = "SPRB (CHFG, 0x0A)" in sumber and "0x0A) ^" not in sumber
    if awal:                                  # salinan sumber dengan pembacaan yang bisa dibuat meleset
        k = os.path.join(dir, "k"); os.mkdir(k); open(k + "/u.asl", "w").write(KULIT % sumber.replace("SPRB (CHFG, 0x0A)", "COBA (CHFG, 0x0A)"))
        subprocess.run(["iasl", "-p", k + "/u", k + "/u.asl"], capture_output=True)
    salah = []
    def cek(ok, apa):
        if not ok: salah.append(apa)
    a = os.path.join(dir, "u.asl"); open(a, "w").write(KULIT % sumber)
    r = subprocess.run(["iasl", "-p", os.path.join(dir, "u"), a], capture_output=True, text=True)
    if "Compilation successful" not in r.stdout: return ["kompilasi: " + " | ".join(x.strip() for i, x in enumerate(r.stdout.splitlines()) if "rror" in x or "rror" in "".join(r.stdout.splitlines()[i + 1:i + 2]))[:400]]
    tugas = {}
    def jalan(p, berkas="u.aml"):             # semua perintah berjalan bersamaan: kebanyakan waktunya hanya menunggu
        return tugas[p, berkas].result()
    def jalankan(p, berkas):
        o = subprocess.run(["acpiexec", "-b", p, os.path.join(dir, berkas)], capture_output=True, text=True, timeout=60, cwd=dir); o = o.stdout + o.stderr
        return o, [int(x, 16) for x in re.findall(r"\[Integer\] = ([0-9A-F]{16})", o)]
    X = 0xFFFFFFFF; mwh = lambda p: next(x for x in range(11859) if x * 100 // 11858 == p)       # sisa terkecil yang oleh Windows ditampilkan sebagai p persen
    #        ukur  spmi usb  otg  fase     bat   ada  _PSR status sisa
    K = {(0x80, 1, 0, 0, 0): (0x1F, 0xF, 0, 1, mwh(50)), (0x80, 1, 4, 0, 4): (0x1F, 0xF, 1, 2, mwh(50)), (0xFF, 1, 4, 0, 0): (0x1F, 0xF, 1, 0, 11858),
                 (0x80, 1, 4, 1, 4): (0x1F, 0xF, 0, 1, mwh(50)), (0x80, 1, 5, 0, 4): (0x1F, 0xF, 0, 1, mwh(50)), (0x80, 1, 6, 0, 2): (0x1F, 0xF, 0, 1, mwh(50)),
                 (0x80, 1, 4, 0, 2): (0x1F, 0xF, 1, 2, mwh(50)), (0x01, 1, 0, 0, 0): (0x1F, 0xF, 0, 1, mwh(1)), (0x96, 1, 0, 0, 0): (0x1F, 0xF, 0, 1, mwh(59)), (0xFE, 1, 0, 0, 0): (0x1F, 0xF, 0, 1, mwh(99)), (0x00, 1, 0, 0, 0): (0x0F, 0xF, 0, 0, X),
                 (0x80, 0, 0, 0, 0): (0x0F, 0xF, 0, 0, X), (0x80, 3, 0, 0, 0): (0x0F, 0xF, 0, 0, X), (0x80, 5, 4, 0, 4): (0x0F, 0xF, 1, 0, X), (0x80, 9, 0, 0, 0): (0x0F, 0xF, 0, 0, X)}
    kead = lambda m: r"execute \KEAD " + " ".join(hex(x) for x in m)
    with ThreadPoolExecutor(12) as kolam:
        for x in [kead(m) for m in K] + [r"execute \SEMU"] + [rf"execute \GAGL {n}" for n in (1, 2, 3, 6)] + [rf"execute \{n}" for n in ("KABL", "SELG", "JLUR", "KOSO", "PERI", "_SB.BAT1._BIF")]: tugas[x, "u.aml"] = kolam.submit(jalankan, x, "u.aml")
        if awal:
            for x in ("9 2", "0xA 3"): tugas[rf"execute \AWAL {x}", "k/u.aml"] = kolam.submit(jalankan, rf"execute \AWAL {x}", "k/u.aml")
    o, _ = jalan(r"execute \SEMU")
    b = [int(x, 16) for l in re.findall(r"^\s*[0-9A-F]{3,4}: ((?:[0-9A-F]{2} ?)+)", o, re.M) for x in l.split()][:256]
    beda = [(i, b[i], persen(i)) for i in range(min(len(b), 256)) if b[i] != persen(i)]
    cek(len(b) == 256 and not beda, f"persen: {len(b)} nilai, beda {beda[:4]}")
    H = [jalan(kead(m))[1] for m in K]
    for (m, h), v in zip(K.items(), H): cek(tuple(v[-6:]) == h + (X,), f"keadaan {m}: {[hex(x) for x in v[-6:]]}, mestinya {[hex(x) for x in h]}")
    o, v = jalan(r"execute \KABL"); n = len(re.findall(r"Notify.*ADP1|ADP1.*Notify", o)); cek(v[-1:] == [1] and n == 1, f"kabel: {v[-1:]}, {n} pemberitahuan")
    kabar = lambda o: len(re.findall(r"Notify.*BAT1|BAT1.*Notify", o))
    G = [jalan(rf"execute \GAGL {n}") for n in (1, 2, 3, 6)]
    for n, (o, v) in zip((1, 2, 3, 6), G):       # 1 dan 2 kali gagal, ditambah _BST dan _STA sesudahnya; ke-4 berarti hilang
        bagus = {1: [0x1F, mwh(50), 2, 0x1F, mwh(25)], 2: [0x1F, mwh(50), 2, 0x0F, mwh(25)], 3: [0x1F, mwh(50), 0, 0x0F, mwh(25)], 6: [0x1F, X, 0, 0x0F, mwh(25)]}[n]; pesan = {1: 0, 2: 0, 3: 1, 6: 1}[n]
        cek(v[-5:] == bagus and kabar(o) == pesan, f"gagal baca {n} kali: {[hex(x) for x in v[-5:]]}, {kabar(o)} pemberitahuan, mestinya {[hex(x) for x in bagus]}, {pesan}")
    if awal:
        G = [jalan(rf"execute \AWAL {m}", "k/u.aml")[1][-3:] for m in ("9 2", "0xA 3")]
        cek(G == [[0x1F, 0, mwh(50)], [0x0F, 1, mwh(50)]], f"kesabaran membaca: {[[hex(x) for x in g] for g in G]}")
    o, v = jalan(r"execute \SELG"); cek(v[-1:] == [mwh(50)] and kabar(o) == 0, f"gagal bergantian: {[hex(x) for x in v[-1:]]}, {kabar(o)} pemberitahuan")
    o, v = jalan(r"execute \JLUR"); cek(v[-6:] == [1, 2, 1, 2, 1, 2], f"jalur daya gagal dibaca: {v[-6:]}")
    o, v = jalan(r"execute \KOSO"); cek(v[-2:] == [0, 0], f"tanpa blok pengukur: {v[-2:]}")
    o, v = jalan(r"execute \PERI"); cek(v[-1:] == [0x080000A0], f"perintah SPMI {[hex(x) for x in v[-1:]]}")
    o, _ = jalan(r"execute \_SB.BAT1._BIF"); cek(len(re.findall(r"\[(?:Integer|String)\]", o)) == 13, "_BIF tidak 13 isi")
    return salah


CACAT = [("(Local1 == Local2) && (Local1 > 0)", "(Local1 == Local2) && (Local1 >= 0)"), ("+ 126) / 253", ") / 253"), ("If (Local1 == 0xFF) { Local7 = 100 }", ""), ("If (Local1 & 0x0E) { Return (0x0100) }", ""),
         ("(Arg0 << 15)", "(Arg0 << 12)"), ("0x08000000 | (Arg1 << 4)", "0x08000000 | (Arg1 << 5)"), ("((Local1 & 0x07) == 0x04)", "((Local1 & 0x04) == 0x04)"), ("((Local2 & 0x01) == 0)", "(Local2 < 0x0100)"),
         ("(Local1 & 0x06)", "(Local1 & 0x02)"), ("If (BCHG) { BSTP [0] = 2 }", "If (BCHG) { BSTP [0] = One }"), ("BSHN = Zero\n        Return (0x0F)", "Return (0x1F)"), ("BPLN = BPWR\n          Notify", "Notify"),
         ("Local1 == 0x0240", "Local1 == 0x0040"), ("Return (0x0100)\n    }", "Return (0x50)\n    }"), ("+ 99) / 100", ") / 100"), ("+ 99) / 100", "+ 50) / 100"), ("Name (BLIM, 4)", "Name (BLIM, 1)"), ("Name (BLIM, 4)", "Name (BLIM, 90)"), ("BBAD = Zero\n      }", "}"), ("BSHN = Zero\n          Notify (BAT1, 0x81)", "Notify (BAT1, 0x81)"),
         ("If ((Local1 | Local2) < 0x0100)", "If (One)"), ("If (Local1 < 0x0100)\n        {", "If (One)\n        {"), ("If (!BPWR) { BCHG = Zero }", ""), ("Local0 = 10 }", "Local0 = 3 }"), ("Local0 = 3\n", "Local0 = 1\n")]


def satu(x):
    i, (a, b) = x
    if SUMBER.count(a) != 1: return f"TIDAK COCOK {i}: {a}"
    with tempfile.TemporaryDirectory() as d: s = uji(SUMBER.replace(a, b), d)
    return f"tertangkap {i}: {s[0][:110]}" if s else f"LOLOS {i}: {a} -> {b}"


if len(sys.argv) > 1:
    with ThreadPoolExecutor(int(os.environ.get("PARALEL", "5"))) as p: h = list(p.map(satu, enumerate(CACAT, 1)))      # acpiexec lebih banyak menunggu daripada menghitung
    print("\n".join(h)); print("CACAT BATERAI:", sum(x.startswith("tertangkap") for x in h), "dari", len(CACAT), "tertangkap")
else:
    def di(s):
        with tempfile.TemporaryDirectory() as d: return uji(s, d)
    with ThreadPoolExecutor(2) as p: s, t = p.map(di, (SUMBER, SUMBER.replace("SPRB (CHFG, 0x0A)", "SPRB (CHFG, 0x0A) ^ One")))       # yang kedua: dua salinan tidak sama
    print("\n".join("GAGAL " + x for x in s) or "semua pemeriksaan lulus"); print("dua salinan berbeda ->", "tidak ada baterai (benar)" if t and "persen" in t[0] and all("0x1f" not in x.split("mestinya")[0] for x in t) else f"SALAH {t[:3]}")
    sys.exit(bool(s))
