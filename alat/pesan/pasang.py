"""Dari image UEFI yang sudah jadi (tanpa membangun ulang UEFI):
1. UEFI Shell, pilihan boot terakhir, diganti YslPesan.efi: layar yang menjelaskan kenapa Windows di kartu SD tidak jalan.
2. SimpleInit (menu 10 detik) tidak lagi mendaftar minta dikabari kalau ada keyboard, mouse atau layar sentuh baru. Pendaftaran itu tidak pernah dicabutnya, jadi keyboard USB yang muncul sesudah
   SimpleInit selesai membuat UEFI memanggil memori yang sudah dihapus dan crash. Alat yang sudah tercolok saat SimpleInit mulai tetap dikenali.
Pakai: pasang.py <image lama> <YslPesan.efi> <versi lama> <versi baru> <image baru>"""
import struct, sys, uuid
from pathlib import Path
SINI = Path(__file__).resolve().parent; sys.path.insert(0, str(SINI.parent)); import tempel_image as T
SHELL, SIMPLE = uuid.UUID("7c04a583-9e3e-4f1c-ad65-e05268d0b4d1").bytes_le, uuid.UUID("6d77b2bb-69eb-42ab-becf-4f40c89568c3").bytes_le
EKOR = "88e245f9a0835ff8083540f900013fd6"; DAFTAR, KOSONG = bytes.fromhex("085540f900013fd6" + EKOR), bytes.fromhex("085540f91f2003d5" + EKOR)      # ldr x8, [x8, #0xa8] (RegisterProtocolNotify); blr x8 -> nop. Ekornya SignalEvent, supaya hanya tiga driver masukan SimpleInit yang kena
bagian = lambda t, d: (4 + len(d)).to_bytes(3, "little") + bytes([t]) + d
def kepala(guid, jenis, n): k = bytearray(guid + bytes([0, 0xAA, jenis, 0]) + n.to_bytes(3, "little") + b"\xf8"); k[16] = -(sum(k) - k[17] - k[23]) & 0xFF; return bytes(k)
def satu(isi, guid): q = [x for x in T.berkas_fv(isi)[1] if x[1][:16] == guid]; assert len(q) == 1; return q[0]


def ganti_shell(isi, efi, nama="YslPesan"):
    """Berkas dan nomor pengenalnya tetap, isinya baru; sisa tempatnya diisi berkas pengganjal, jadi letak berkas lain tidak berubah."""
    p, k, f = satu(isi, SHELL); assert k[18] == 9 and efi[:2] == b"MZ" and struct.unpack_from("<H", efi, struct.unpack_from("<I", efi, 60)[0] + 92)[0] == 10, "bukan aplikasi UEFI"
    b = bagian(0x10, efi); b += bytes(-len(b) % 4) + bagian(0x15, nama.encode("utf-16le") + b"\0\0"); baru = kepala(SHELL, 9, 24 + len(b)) + b; baru += b"\xff" * (-len(baru) % 8); lama = 24 + len(f) + 7 & ~7; sisa = lama - len(baru); assert sisa >= 24, "lebih besar dari Shell"
    return isi[:p] + baru + kepala(b"\xff" * 16, 0xF0, sisa) + b"\xff" * (sisa - 24) + isi[p + lama:]


def lepas_kabar(isi):
    p, k, f = satu(isi, SIMPLE); assert f.count(DAFTAR) == 6 and not f.count(KOSONG), f"pendaftaran di SimpleInit ada {f.count(DAFTAR)}"
    return isi[:p + 24] + f.replace(DAFTAR, KOSONG) + isi[p + 24 + len(f):]


if __name__ == "__main__":
    lama, efi = Path(sys.argv[1]).read_bytes(), Path(sys.argv[2]).read_bytes(); a, b = (b"UEFI " + x.encode() + b": " for x in sys.argv[3:5]); isi = T.bongkar(lama)[5]; assert isi.count(a) == 2 and len(a) == len(b) and ("UEFI " + sys.argv[4]).encode() in efi, "nomor versi"
    hasil = T.pasang(lama, lepas_kabar(ganti_shell(isi.replace(a, b), efi)))
    H, M, D, S, N, I, K = T.bongkar(lama); h, m, d, s, n, i, k = T.bongkar(hasil); x, y = T.berkas_fv(I)[1], T.berkas_fv(i)[1]; assert D == d and S == s and M[:len(M) - T.FD + S - 24] == m[:len(m) - T.FD + s - 24] and H[1:] == h[1:] and len(i) == len(I), "bagian di luar volume berubah"
    beda = []; y2 = [q for j, q in enumerate(y) if not (j and y[j - 1][1][:16] == SHELL)]; assert len(y) == len(x) + 1 and len(y2) == len(x)      # satu pengganjal tambahan, tepat sesudah berkas Shell
    for p, q in zip(x, y2):
        assert p[0] == q[0] and p[1][:16] == q[1][:16] and p[1][18] == q[1][18], "berkas berpindah"
        if p[2] != q[2]: beda.append(p[1][:16]); assert (p[1][:16] == SHELL and efi in q[2]) or (p[1][:16] == SIMPLE and len(p[2]) == len(q[2]) and p[2].replace(DAFTAR, KOSONG) == q[2] and sum(u != v for u, v in zip(p[2], q[2])) == 24) or p[2].replace(a, b) == q[2], "ada perubahan yang tidak diminta"
    assert len(beda) == 4 and SHELL in beda and SIMPLE in beda; Path(sys.argv[5]).write_bytes(hasil); print(f"{sys.argv[5]}: {len(hasil)} byte, FVMAIN {N} -> {n}; berubah: Shell -> YslPesan ({len(efi)} byte), SimpleInit (6 instruksi), nomor versi di 2 driver")
