"""Menampilkan atribut rekaman MFT yang memuat berkas padat (WOF): python -I lihat_mft.py <potongan MFT> [banyaknya] [nama]"""
import struct, sys
b = open(sys.argv[1], "rb").read(); batas = int(sys.argv[2]) if len(sys.argv) > 2 else 3; cari = sys.argv[3].lower() if len(sys.argv) > 3 else None; n = file = 0; J = {0x10: "STANDARD", 0x20: "LIST", 0x30: "NAMA", 0x50: "SD", 0x80: "DATA", 0xC0: "REPARSE", 0xD0: "EA_INFO", 0xE0: "EA", 0x100: "LOG"}
for i in range(0, len(b) - 1023, 1024):
    r = bytearray(b[i:i + 1024])
    if r[:4] != b"FILE" or not r[22] & 1: continue
    file += 1
    if (cari.encode("utf-16le") not in r.lower()) if cari else ("WofCompressedData".encode("utf-16le") not in r): continue
    o, c = struct.unpack_from("<HH", r, 4)
    for k in range(1, c): r[k * 512 - 2:k * 512] = r[o + 2 * k:o + 2 * k + 2]
    o, = struct.unpack_from("<H", r, 20); print("--- rekaman", struct.unpack_from("<I", r, 44)[0], "flags", hex(struct.unpack_from("<H", r, 22)[0]), "terpakai", struct.unpack_from("<I", r, 24)[0]); n += 1
    while o + 8 <= 1024:
        t, l = struct.unpack_from("<2I", r, o)
        if t == 0xFFFFFFFF or not l: break
        a = r[o:o + l]; nn = a[9]; no, fl, iid = struct.unpack_from("<3H", a, 10); nama = a[no:no + 2 * nn].decode("utf-16le")
        if a[8] == 0:
            vl, vo = struct.unpack_from("<IH", a, 16); v = a[vo:vo + vl]
            x = f"menetap {vl} byte " + (f"sifat={struct.unpack_from('<I', v, 32)[0]:#x} secid={struct.unpack_from('<I', v, 52)[0] if vl > 48 else '-'}" if t == 0x10 else f"{v[66:66 + 2 * v[64]].decode('utf-16le')} sifat={struct.unpack_from('<I', v, 56)[0]:#x} tag={struct.unpack_from('<I', v, 60)[0]:#x} alok={struct.unpack_from('<Q', v, 40)[0]} ukuran={struct.unpack_from('<Q', v, 48)[0]} ruang={v[65]}" if t == 0x30 else v[:64].hex())
        else: sv, ev, ro, cu = struct.unpack_from("<QQHH", a, 16); al, ds, ini = struct.unpack_from("<3Q", a, 40); x = f"vcn {sv}..{ev} unit={cu} alokasi={al} ukuran={ds} awal={ini}" + (f" padat={struct.unpack_from('<Q', a, 64)[0]}" if fl & 0x8001 else "") + " runs=" + a[ro:ro + 24].hex()
        print(f"  {J.get(t, hex(t))} '{nama}' flags={fl:#x} id={iid} idx={a[22] if a[8] == 0 else '-'}: {x}"); o += l
    if n == batas: break
print(file, "rekaman terpakai di potongan ini")
