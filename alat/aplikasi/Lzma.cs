/* Pembuka LZMA untuk paket driver GPU, ditulis dari spesifikasi LZMA Igor Pavlov (domain publik). Bentuknya dibuat bangun.py: panjang asli 4 byte, CRC-32 4 byte, lalu berkas .lzma biasa. Kembarannya di aplikasi Android: Lzma.java. */
using System;
using System.IO;

sealed class Lzma
{
    readonly byte[] s, o; int p, k; uint jangkau = 0xFFFFFFFF, kode;
    Lzma(byte[] s, int n) { this.s = s; o = new byte[n]; }
    static ushort[] Peluang(int n) { ushort[] a = new ushort[n]; for (int i = 0; i < n; i++) a[i] = 1024; return a; }
    void Isi() { if (jangkau < 1u << 24) { jangkau <<= 8; kode = kode << 8 | s[p++]; } }
    int Bit(ushort[] a, int i) { uint v = a[i], b = (jangkau >> 11) * v; if (kode < b) { jangkau = b; a[i] = (ushort)(v + (2048 - v >> 5)); Isi(); return 0; } jangkau -= b; kode -= b; a[i] = (ushort)(v - (v >> 5)); Isi(); return 1; }
    int Pohon(ushort[] a, int di, int n) { int m = 1; for (int i = 0; i < n; i++) m = m << 1 | Bit(a, di + m); return m - (1 << n); }
    int Balik(ushort[] a, int di, int n) { int m = 1, r = 0; for (int i = 0; i < n; i++) { int b = Bit(a, di + m); m = m << 1 | b; r |= b << i; } return r; }
    int Langsung(int n) { int r = 0; while (n-- > 0) { jangkau >>= 1; if (kode >= jangkau) { kode -= jangkau; r = r << 1 | 1; } else r <<= 1; Isi(); } return r; }
    sealed class Panjang { public readonly ushort[] Pilih = Peluang(2), Rendah = Peluang(128), Tengah = Peluang(128), Tinggi = Peluang(256); }
    int Baca(Panjang l, int letak) { return Bit(l.Pilih, 0) == 0 ? Pohon(l.Rendah, letak << 3, 3) : Bit(l.Pilih, 1) == 0 ? 8 + Pohon(l.Tengah, letak << 3, 3) : 16 + Pohon(l.Tinggi, 0, 8); }

    void Jalan(int lc, int lp, int pb)
    {
        ushort[] cocok = Peluang(192), ulang = Peluang(12), g0 = Peluang(12), g1 = Peluang(12), g2 = Peluang(12), satu = Peluang(192), slot = Peluang(256), dekat = Peluang(115), rata = Peluang(16), huruf = Peluang(0x300 << lc + lp); Panjang baru = new Panjang(), lama = new Panjang();
        int st = 0, r0 = 0, r1 = 0, r2 = 0, r3 = 0, n = o.Length; p++; for (int i = 0; i < 4; i++) kode = kode << 8 | s[p++];
        while (k < n)
        {
            int letak = k & (1 << pb) - 1, m;
            if (Bit(cocok, (st << 4) + letak) == 0)
            {
                int di = 0x300 * (((k & (1 << lp) - 1) << lc) + ((k > 0 ? o[k - 1] : 0) >> 8 - lc)), h = 1;
                if (st >= 7) { int c = o[k - r0 - 1]; do { int b = c >> 7 & 1, q = Bit(huruf, di + (1 + b << 8) + h); c <<= 1; h = h << 1 | q; if (b != q) break; } while (h < 0x100); }
                while (h < 0x100) h = h << 1 | Bit(huruf, di + h); o[k++] = (byte)h; st = st < 4 ? 0 : st < 10 ? st - 3 : st - 6; continue;
            }
            if (Bit(ulang, st) != 0)
            {
                if (Bit(g0, st) == 0) { if (Bit(satu, (st << 4) + letak) == 0) { st = st < 7 ? 9 : 11; o[k] = o[k - r0 - 1]; k++; continue; } }
                else { int d; if (Bit(g1, st) == 0) d = r1; else { if (Bit(g2, st) == 0) d = r2; else { d = r3; r3 = r2; } r2 = r1; } r1 = r0; r0 = d; }
                m = Baca(lama, letak); st = st < 7 ? 8 : 11;
            }
            else
            {
                r3 = r2; r2 = r1; r1 = r0; m = Baca(baru, letak); st = st < 7 ? 7 : 10; int t = Pohon(slot, Math.Min(m, 3) << 6, 6); r0 = t;
                if (t >= 4) { int b = (t >> 1) - 1; r0 = (2 | t & 1) << b; r0 += t < 14 ? Balik(dekat, r0 - t, b) : (Langsung(b - 4) << 4) + Balik(rata, 0, 4); }
            }
            if (r0 < 0 || r0 >= k) throw new InvalidDataException("lzma"); for (m += 2; m > 0 && k < n; m--, k++) o[k] = o[k - r0 - 1];
        }
    }
    public static byte[] Urai(byte[] s)
    {
        int n = BitConverter.ToInt32(s, 0), d = s[8]; if (n < 0 || n > 1 << 28 || d >= 225) throw new InvalidDataException("lzma"); Lzma z = new Lzma(s, n) { p = 21 }; z.Jalan(d % 9, d / 9 % 5, d / 45);
        if (B.Crc(z.o) != BitConverter.ToUInt32(s, 4)) throw new InvalidDataException("lzma CRC"); return z.o;
    }
}
