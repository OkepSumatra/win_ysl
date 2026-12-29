"""DSDT v13 = DSDT v12 + tiga perangkat untuk driver sendiri: AUD0 (suara, ACPI\\YSLA0001), BTN0 (tombol dan lampu layar, ACPI\\YSLK0001), WLN0 (Wi-Fi, ACPI\\YSLW0001).
Dirakit langsung sebagai AML, lalu dibaca lagi sampai byte terakhir. Pakai: python dsdt_v13.py  ->  dtb/dsdt-ysl-baterai-v13.aml

  Device (AUD0) { Name (_HID, "YSLA0001") Name (_UID, Zero) Name (_CCA, Zero) }
  Device (BTN0) { Name (_HID, "YSLK0001") Name (_UID, Zero) }
  Device (WLN0) { Name (_HID, "YSLW0001") Name (_UID, Zero) Name (_CCA, Zero) Name (_CRS, ResourceTemplate () {
      Memory32Fixed (ReadWrite, 0x0A000000, 0x00280000)              // register Wi-Fi
      Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) {177} {178}   // selesai kirim, ada yang diterima
      Interrupt (ResourceConsumer, Edge,  ActiveHigh, Exclusive) {174} {176} {175}   // pesan SMD, SMSM, SMP2P dari prosesor Wi-Fi
  }) }"""
import struct
from pathlib import Path
DTB = Path(__file__).resolve().parents[1] / "dtb"


def pkg(isi):                                     # PkgLength ikut menghitung dirinya sendiri
    for k in (1, 2, 3):
        n = len(isi) + k
        if k == 1 and n < 64: return bytes([n]) + isi
        if k > 1 and n < 1 << 4 + 8 * (k - 1): return bytes([k - 1 << 6 | n & 15]) + (n >> 4).to_bytes(k - 1, "little") + isi
nama = lambda n, isi: b"\x08" + n.encode() + isi
teks = lambda s: b"\x0d" + s.encode() + b"\0"
def angka(v): return bytes([v]) if v < 2 else b"\x0a" + bytes([v]) if v < 256 else b"\x0b" + struct.pack("<H", v)
buffer = lambda b: b"\x11" + pkg(angka(len(b)) + b)
memori = lambda a, n: struct.pack("<BHBII", 0x86, 9, 1, a, n)
sela = lambda n, tepi=False: struct.pack("<BHBBI", 0x89, 6, 3 if tepi else 1, 1, n)
def perangkat(n, hid, crs=None, cca=True):
    b = nama("_HID", teks(hid)) + nama("_UID", angka(0)) + (nama("_CCA", angka(0)) if cca else b"")
    if crs: b += nama("_CRS", buffer(crs + b"\x79\0"))
    return b"\x5b\x82" + pkg(n.encode() + b)


def panjang(b, i):                                # -> (ukuran isi paket, letak sesudah PkgLength)
    k = b[i] >> 6; n = b[i] & 63 if not k else b[i] & 15 | int.from_bytes(b[i + 1:i + 1 + k], "little") << 4
    return n, i + 1 + k
def benda(b, i):                                  # lewati satu data: angka, teks, Buffer, Package
    o = b[i]
    if o in (0, 1, 0xFF): return i + 1
    if o in (0x0A, 0x0B, 0x0C, 0x0E): return i + 1 + {0x0A: 1, 0x0B: 2, 0x0C: 4, 0x0E: 8}[o]
    if o == 0x0D: return b.index(0, i) + 1
    if o in (0x11, 0x12): return i + 1 + panjang(b, i + 1)[0]
    raise ValueError(f"data {o:#x} di {i:#x}")
def telusuri(b, i, akhir, d=0, h=None):           # daftar benda di satu lingkup; harus habis tepat di akhir
    h = [] if h is None else h
    while i < akhir:
        if b[i] == 0x10 or b[i:i + 2] == b"\x5b\x82":
            k = i + (1 if b[i] == 0x10 else 2); n, j = panjang(b, k); j += b[j] == 0x5C; h.append((d, "lingkup" if b[i] == 0x10 else "perangkat", b[j:j + 4].decode())); assert k + n <= akhir, "paket melewati lingkupnya"
            telusuri(b, j + 4, k + n, d + 1, h); i = k + n
        elif b[i] == 0x14 or b[i:i + 2] == b"\x5b\x81":
            k = i + (1 if b[i] == 0x14 else 2); n, j = panjang(b, k); h.append((d, "metode" if b[i] == 0x14 else "bidang", b[j:j + 4].decode())); i = k + n
        elif b[i] == 0x08: e = benda(b, i + 5); h.append((d, "nama", b[i + 1:i + 5].decode(), b[i + 5:e])); i = e
        elif b[i:i + 2] == b"\x5b\x80": h.append((d, "wilayah", b[i + 2:i + 6].decode())); i = benda(b, benda(b, i + 7))
        elif b[i:i + 2] == b"\x5b\x01": h.append((d, "kunci", b[i + 2:i + 6].decode())); i += 7
        else: raise ValueError(f"kode {b[i]:#x} di {i:#x}")
    assert i == akhir, "tidak habis tepat di akhir"
    return h


def bangun(lama):
    assert lama[36] == 0x10 and panjang(lama, 37)[0] == len(lama) - 37, "seluruh isi DSDT harus satu lingkup \\_SB"
    isi = lama[panjang(lama, 37)[1]:]; irq = sela(177) + sela(178) + sela(174, True) + sela(176, True) + sela(175, True)
    isi += perangkat("AUD0", "YSLA0001") + perangkat("BTN0", "YSLK0001", cca=False) + perangkat("WLN0", "YSLW0001", memori(0x0A000000, 0x00280000) + irq)
    b = bytearray(lama[:36] + b"\x10" + pkg(isi)); b[4:8] = struct.pack("<I", len(b)); b[9] = 0; b[9] = -sum(b) & 0xFF
    return bytes(b)


if __name__ == "__main__":
    lama = (DTB / "dsdt-ysl-baterai-v12.aml").read_bytes(); baru = bangun(lama)
    a, b = telusuri(lama, 36, len(lama)), telusuri(baru, 36, len(baru)); assert b[:len(a)] == a and sum(baru) & 0xFF == 0 and struct.unpack_from("<I", baru, 4)[0] == len(baru)
    tambah = b[len(a):]; assert [x[2] for x in tambah if x[1] == "perangkat"] == ["AUD0", "BTN0", "WLN0"] and all(x[0] == 1 for x in tambah if x[1] == "perangkat")
    (DTB / "dsdt-ysl-baterai-v13.aml").write_bytes(baru); print(f"{len(lama)} -> {len(baru)} byte,", len(a), "->", len(b), "benda")
    for x in tambah: print("  " * x[0], *x[1:3], x[3].hex(" ") if len(x) > 3 else "")
