"""Sisipkan YslFirmwareDxe.efi ke image UEFI yang sudah jadi (tanpa membangun ulang UEFI), sebagai berkas driver baru di FVMAIN, dan buang driver eMMC lama:
sejak ada YslFirmwareDxe, partisi HP tidak perlu lagi terlihat oleh UEFI. Tempat driver lama diisi berkas pengganjal, jadi letak berkas lain tidak berubah.
Pakai: sisipkan.py <image lama> <driver.efi> <versi lama> <versi baru> <image baru>"""
import struct, sys, uuid
from pathlib import Path
SINI = Path(__file__).resolve().parent; sys.path.insert(0, str(SINI.parent)); import tempel_image as T
GUID = uuid.UUID("3f0a5c6e-8d21-4b97-a1e4-6c7b20d9f581").bytes_le; NAMA = "YslFirmwareDxe"; EMMC = uuid.UUID("3c0d8c56-6a0f-4b0e-9b53-7f2f0f6f5a11").bytes_le


def tambah_driver(isi, efi, guid=GUID, nama=NAMA):
    """Ditaruh sebelum berkas tabel ACPI, yang harus tetap terakhir. Tanpa bagian DEPEX, sama seperti driver ysl lain: dijalankan sesudah semua layanan dasar siap."""
    _, h, _ = T.berkas_fv(isi); p, k, _ = h[-1]; assert k[:16] == T.ACPI_GUID and guid not in isi and efi[:2] == b"MZ"; bagian = lambda t, d: (4 + len(d)).to_bytes(3, "little") + bytes([t]) + d
    f = bagian(0x10, efi); f += bytes(-len(f) % 4) + bagian(0x15, nama.encode("utf-16le") + b"\0\0"); n = bytearray(guid + bytes([0, 0xAA, 7, 0]) + (24 + len(f)).to_bytes(3, "little") + b"\xf8"); n[16] = -(sum(n) - n[17] - n[23]) & 0xFF
    baru = bytes(n) + f; baru += b"\xff" * (-len(baru) % 8); akhir = p + int.from_bytes(k[20:23], "little"); uk, = struct.unpack_from("<I", isi, 68); v = bytearray(isi[8:p] + baru + isi[p:akhir]); v += b"\xff" * (-len(v) % 8); v += b"\xff" * (-len(v) % uk)
    struct.pack_into("<Q", v, 32, len(v)); struct.pack_into("<I", v, 56, len(v) // uk); struct.pack_into("<H", v, 50, 0); struct.pack_into("<H", v, 50, -sum(struct.unpack_from("<36H", v, 0)) & 0xFFFF)
    return b"\xff\xff\xff\x17" + struct.pack("<I", 8 + len(v)) + bytes(v)


def ganjal(isi, guid=EMMC):
    p, k, f = next(q for q in T.berkas_fv(isi)[1] if q[1][:16] == guid); n = bytearray(b"\xff" * 16 + bytes([0, 0xAA, 0xF0, 0]) + k[20:23] + b"\xf8"); n[16] = -(sum(n) - n[17] - n[23]) & 0xFF; return isi[:p] + bytes(n) + b"\xff" * len(f) + isi[p + 24 + len(f):]      # EFI_FV_FILETYPE_FFS_PAD


if __name__ == "__main__":
    lama, efi = Path(sys.argv[1]).read_bytes(), Path(sys.argv[2]).read_bytes(); a, b = (b"UEFI " + x.encode() + b": " for x in sys.argv[3:5]); isi = T.bongkar(lama)[5]; assert isi.count(a) == 2 and len(a) == len(b); asal = isi.replace(a, b); asal = ganjal(asal, GUID) if GUID in asal else asal; asal = ganjal(asal) if EMMC in asal else asal; hasil = T.pasang(lama, tambah_driver(asal, efi))
    H, M, D, S, N, I, K = T.bongkar(lama); h, m, d, s, n, i, k = T.bongkar(hasil); x, y = T.berkas_fv(I)[1], T.berkas_fv(i)[1]; assert D == d and S == s and M[:len(M) - T.FD + S - 24] == m[:len(m) - T.FD + s - 24] and len(y) == len(x) + 1 and H[1:] == h[1:]
    baru = [q for q in y if q[1][:16] == GUID]; sisa = [q for q in y if q[1][:16] != GUID];      # driver lama diganti berkas pengganjal
    assert len(baru) == 1 and efi in baru[0][2] and all((p[1][:16] == q[1][:16] and p[2].replace(a, b) == q[2]) or (p[1][:16] in (EMMC, GUID) and q[1][18] == 0xF0 and len(p[2]) == len(q[2])) for p, q in zip(x, sisa)) and EMMC not in i and b"publish BlockIo (READ-ONLY)" not in i, "ada berkas lain yang berubah"
    Path(sys.argv[5]).write_bytes(hasil); print(f"{sys.argv[5]}: {len(hasil)} byte, {len(y)} berkas (tambah {NAMA} {len(efi)} byte), volume {len(I)} -> {len(i)}, FVMAIN {N} -> {n}")
