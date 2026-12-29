"""Baca (dan bila diminta, naikkan) kecepatan CPU dari lk2nd, lewat fastboot. Tidak ada partisi yang ditulis; restart mengembalikan semuanya.
Pakai: jam_cpu.py baca | ukur | naik [MHz, bawaan 1689.6]

Bootloader meninggalkan klaster 0 di 800 MHz (GPLL0) dan klaster 1 di 19,2 MHz (XO). `naik` menyalakan PLL CPU dan memindahkan kedua klaster dan CCI ke sana,
dengan urutan dan nilai yang sama dengan clock-cpu-8953.c dan clock-pll.c. Tegangan tidak diubah: bawaannya 870 mV, sedangkan chip HP ini butuh
paling banyak 780 mV di 1689,6 MHz (loop terbuka dari sekring, laporan-twrp-cpu2.txt)."""
import sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from periksa_sentuh import Lk2nd

PLL, MUX = 0x0B116000, {"klaster 0": 0x0B111050, "klaster 1": 0x0B011050, "CCI": 0x0B1D1050}
APM, ACC, S5 = 0x0B1112A8, 0x019461D4, 0x12000
SUMBER = {0: "XO 19,2 MHz", 2: "GPLL0 div2?", 4: "GPLL0 800 MHz", 5: "PLL CPU"}


def baca(hp, cetak=print):
    r = {n: hp.baca(PLL + o) for n, o in (("MODE", 0), ("L", 8), ("ALPHA", 0x10), ("USER", 0x18), ("CONFIG", 0x20), ("CONFIG_HI", 0x24), ("STATUS", 0x28), ("TEST_LO", 0x30), ("TEST_HI", 0x34))}
    cetak("PLL CPU: " + " ".join(f"{k}={v:08x}" for k, v in r.items()) + f" -> {r['L'] * 19.2:.1f} MHz, {'terkunci' if r['MODE'] >> 31 else 'tidak terkunci'}, keluaran {'nyala' if r['MODE'] & 7 == 7 else 'mati'}")
    for n, a in MUX.items():
        c, f = hp.baca(a), hp.baca(a + 4); cetak(f"{n}: CMD={c:08x} CFG={f:08x} -> sumber {f >> 8 & 7} ({SUMBER.get(f >> 8 & 7, '?')}), pembagi {((f & 31) + 1) / 2}")
    cetak(f"APM mode={hp.baca(APM):08x} status={hp.baca(APM + 8):08x} | mem-acc L1={hp.baca(ACC):08x} L2={hp.baca(ACC + 4):08x}")
    v = [hp.baca(S5 + o, "readpmic") for o in (0x40, 0x41, 0x42, 0x45, 0x46, 0x08)]
    cetak(f"PM8953 S5 (tegangan CPU): {80 + v[1] * 5} mV (register {v[1]:02x}/{v[2]:02x}, rentang {v[0]:02x}, mode {v[3]:02x}, nyala {v[4]:02x}, status {v[5]:02x})")
    return r


GLB_DIAG, GCC_DEBUG, UKUR, UKUR_ST, XO4 = 0x0B11101C, 0x01874000, 0x01874004, 0x01874008, 0x01830034
BUTUH_MV = {652.8: 650, 1036.8: 680, 1401.6: 740, 1689.6: 780, 1804.8: 845}   # chip HP ini, tabel 4 GB SD625 bin 2


def ukur(hp):
    """Frekuensi nyata klaster 0, klaster 1 dan CCI (MHz) dengan penghitung jam milik chip, seperti measure_get_rate di kernel."""
    diag, dbg, xo = hp.baca(GLB_DIAG), hp.baca(GCC_DEBUG), hp.baca(XO4); h = {}
    hp.tulis(XO4, xo | 1); hp.tulis(GCC_DEBUG, 0x1016A)
    for n, (pilih, kali) in {"klaster 0": (0, 16), "klaster 1": (1, 16), "CCI": (2, 4)}.items():
        hp.tulis(GLB_DIAG, pilih << 8); mentah = []
        for tik in (0x1000, 0x10000):
            hp.tulis(UKUR, tik); hp.tulis(UKUR, 1 << 20 | tik); time.sleep(0.03); s = hp.baca(UKUR_ST); mentah.append(s & 0x1FFFFFF)
        h[n] = 0 if mentah[0] == mentah[1] else (mentah[1] * 10 + 15) * 4.8 / (0x10000 * 10 + 35) * kali
    for n, pilih in {"memori (BIMC)": 0x15A, "bus sistem (SNOC)": 0, "bus periferal (PCNOC)": 8, "bus multimedia": 1}.items():
        hp.tulis(GCC_DEBUG, 1 << 16 | pilih); mentah = []
        for tik in (0x1000, 0x10000):
            hp.tulis(UKUR, tik); hp.tulis(UKUR, 1 << 20 | tik); time.sleep(0.03); mentah.append(hp.baca(UKUR_ST) & 0x1FFFFFF)
        h[n] = 0 if mentah[0] == mentah[1] else (mentah[1] * 10 + 15) * 4.8 / (0x10000 * 10 + 35)
    hp.tulis(GLB_DIAG, diag); hp.tulis(GCC_DEBUG, dbg); hp.tulis(XO4, xo); return h


def rcg(hp, nama, cfg):
    a = MUX[nama]; hp.tulis(a + 4, cfg); hp.tulis(a, hp.baca(a) | 1)
    if hp.baca(a) & 1 or hp.baca(a + 4) != cfg: raise RuntimeError(f"{nama} tidak mau pindah: CMD={hp.baca(a):08x} CFG={hp.baca(a + 4):08x}")


def naik(hp, mhz=1689.6, cetak=print):
    """True bila CPU sudah di frekuensi baru. Kalau ada syarat yang tidak cocok, tidak ada yang ditulis."""
    L = round(mhz / 19.2); mv = 80 + hp.baca(S5 + 0x41, "readpmic") * 5
    if mhz not in BUTUH_MV or L * 19.2 - mhz > 0.01: raise RuntimeError("kecepatan itu tidak ada di tabel pabrik")
    if hp.baca(PLL) & 7: cetak("PLL CPU sudah menyala, dibiarkan"); return hp.baca(PLL + 8) == L
    if mv < BUTUH_MV[mhz] or mv > 1000 or hp.baca(APM) or hp.baca(ACC) or hp.baca(ACC + 4): raise RuntimeError(f"keadaan awal tidak seperti biasa (S5 {mv} mV), CPU dibiarkan")
    for o, v in ((0x18, 0x10F), (0x10, 0), (0x20, 0x200D4828), (0x24, 6), (0x30, 0x1C000000), (0x34, 0x4000), (8, L)): hp.tulis(PLL + o, v)
    hp.tulis(PLL, 2); hp.tulis(PLL, 6); time.sleep(0.01)
    if not all(hp.baca(PLL) >> 31 for _ in range(2)): hp.tulis(PLL, 0); raise RuntimeError("PLL CPU tidak terkunci, dimatikan lagi")
    hp.tulis(PLL, 7); rcg(hp, "klaster 1", 0x501); rcg(hp, "CCI", 0x504); rcg(hp, "klaster 0", 0x501)
    cetak(f"CPU: kedua klaster pindah ke {mhz} MHz, tegangan tetap {mv} mV (butuh paling banyak {BUTUH_MV[mhz]} mV)"); return True


if __name__ == "__main__":
    hp = Lk2nd(); assert hp.tunggu(40), "HP tidak muncul di lk2nd"; m = sys.argv[1] if len(sys.argv) > 1 else "baca"
    if m == "naik": naik(hp, float(sys.argv[2]) if len(sys.argv) > 2 else 1689.6)
    if m != "ukur": baca(hp)
    print("terukur: " + ", ".join(f"{k} {v:.1f} MHz" for k, v in ukur(hp).items()))
