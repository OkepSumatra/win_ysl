"""Device tree kecil untuk UEFI, dibuat dari yang diserahkan lk2nd di HP, tanpa data pribadi: nomor seri dan nomor chip dibuang. Nomor seri HP yang sedang menyala diisikan menu dual boot (bare/pemilih.c).
Pakai: dtb_uefi.py <dari lk2nd.dtb> <hasil.dtb>        Ukuran dan susunannya tidak berubah; yang diganti hanya isi baris perintah dan letak ramdisk kosong."""
import re, struct, sys
from pathlib import Path
SERI = b"androidboot.serialno="; BAWAAN = b"00000000"; RUANG = 17


def bersihkan(d):
    a = d.index(b"lk2nd androidboot.emmc"); n, = struct.unpack_from(">I", d, a - 8); lama = d[a:a + n]; assert lama[-1:] == b"\0" and lama.count(b"\0") == 1
    kata = [k for k in lama[:-1].split(b" ") if not re.match(rb"androidboot\.(serialno|cpuid|hwcountry|fpsensor)=|mdss_mdp\.panel=", k)]; baru = b" ".join(kata + [SERI + BAWAAN]); assert len(baru) - len(BAWAAN) + RUANG <= n; d = d[:a] + baru.ljust(n, b"\0") + d[a + n:]
    for x, y in ((0x13600001, 0x83600001), (0x13600000, 0x83600000)): assert d.count(struct.pack(">3I", 3, 4, 0)[:8]) >= 0 and d.count(struct.pack(">I", x)) == 1; d = d.replace(struct.pack(">I", x), struct.pack(">I", y))      # ramdisk kosong 1 byte dari lk2nd: alamat yang berupa RAM di HP 3 GB maupun 4 GB
    return d


if __name__ == "__main__":
    a = Path(sys.argv[1]).read_bytes(); b = bersihkan(a); assert len(a) == len(b) and not re.search(rb"serialno=(?!0{8}\0)|cpuid=", b); Path(sys.argv[2]).write_bytes(b); i = b.index(b"lk2nd androidboot"); print(len(b), "byte:", b[i:b.index(b"\0", i)].decode())
