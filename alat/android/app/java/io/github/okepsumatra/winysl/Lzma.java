package io.github.okepsumatra.winysl;

import java.io.IOException;
import java.util.zip.CRC32;

/** Pembuka LZMA untuk paket driver GPU, ditulis dari spesifikasi LZMA Igor Pavlov (domain publik). Bentuknya dibuat alat/aplikasi/bangun.py: panjang asli 4 byte, CRC-32 4 byte, lalu berkas .lzma biasa. Kembarannya di aplikasi PC: Lzma.cs. */
final class Lzma {
    private final byte[] s, o; private int p = 21, k, jangkau = -1, kode;
    private Lzma(byte[] s, int n) { this.s = s; o = new byte[n]; }
    private static short[] peluang(int n) { short[] a = new short[n]; java.util.Arrays.fill(a, (short) 1024); return a; }
    private void isi() { if ((jangkau & 0xFF000000) == 0) { jangkau <<= 8; kode = kode << 8 | s[p++] & 255; } }
    private int bit(short[] a, int i) { int v = a[i], b = (jangkau >>> 11) * v; if ((kode ^ 0x80000000) < (b ^ 0x80000000)) { jangkau = b; a[i] = (short) (v + (2048 - v >> 5)); isi(); return 0; } jangkau -= b; kode -= b; a[i] = (short) (v - (v >> 5)); isi(); return 1; }
    private int pohon(short[] a, int di, int n) { int m = 1; for (int i = 0; i < n; i++) m = m << 1 | bit(a, di + m); return m - (1 << n); }
    private int balik(short[] a, int di, int n) { int m = 1, r = 0; for (int i = 0; i < n; i++) { int b = bit(a, di + m); m = m << 1 | b; r |= b << i; } return r; }
    private int langsung(int n) { int r = 0; while (n-- > 0) { jangkau >>>= 1; if ((kode ^ 0x80000000) >= (jangkau ^ 0x80000000)) { kode -= jangkau; r = r << 1 | 1; } else r <<= 1; isi(); } return r; }
    private static final class Panjang { final short[] pilih = peluang(2), rendah = peluang(128), tengah = peluang(128), tinggi = peluang(256); }
    private int baca(Panjang l, int letak) { return bit(l.pilih, 0) == 0 ? pohon(l.rendah, letak << 3, 3) : bit(l.pilih, 1) == 0 ? 8 + pohon(l.tengah, letak << 3, 3) : 16 + pohon(l.tinggi, 0, 8); }

    private void jalan(int lc, int lp, int pb) throws IOException {
        short[] cocok = peluang(192), ulang = peluang(12), g0 = peluang(12), g1 = peluang(12), g2 = peluang(12), satu = peluang(192), slot = peluang(256), dekat = peluang(115), rata = peluang(16), huruf = peluang(0x300 << lc + lp); Panjang baru = new Panjang(), lama = new Panjang();
        int st = 0, r0 = 0, r1 = 0, r2 = 0, r3 = 0, n = o.length; p++; for (int i = 0; i < 4; i++) kode = kode << 8 | s[p++] & 255;
        while (k < n) {
            int letak = k & (1 << pb) - 1, m;
            if (bit(cocok, (st << 4) + letak) == 0) {
                int di = 0x300 * (((k & (1 << lp) - 1) << lc) + ((k > 0 ? o[k - 1] & 255 : 0) >> 8 - lc)), h = 1;
                if (st >= 7) { int c = o[k - r0 - 1] & 255; do { int b = c >> 7 & 1, q = bit(huruf, di + (1 + b << 8) + h); c <<= 1; h = h << 1 | q; if (b != q) break; } while (h < 0x100); }
                while (h < 0x100) h = h << 1 | bit(huruf, di + h); o[k++] = (byte) h; st = st < 4 ? 0 : st < 10 ? st - 3 : st - 6; continue;
            }
            if (bit(ulang, st) != 0) {
                if (bit(g0, st) == 0) { if (bit(satu, (st << 4) + letak) == 0) { st = st < 7 ? 9 : 11; o[k] = o[k - r0 - 1]; k++; continue; } }
                else { int d; if (bit(g1, st) == 0) d = r1; else { if (bit(g2, st) == 0) d = r2; else { d = r3; r3 = r2; } r2 = r1; } r1 = r0; r0 = d; }
                m = baca(lama, letak); st = st < 7 ? 8 : 11;
            } else {
                r3 = r2; r2 = r1; r1 = r0; m = baca(baru, letak); st = st < 7 ? 7 : 10; int t = pohon(slot, Math.min(m, 3) << 6, 6); r0 = t;
                if (t >= 4) { int b = (t >> 1) - 1; r0 = (2 | t & 1) << b; r0 += t < 14 ? balik(dekat, r0 - t, b) : (langsung(b - 4) << 4) + balik(rata, 0, 4); }
            }
            if (r0 < 0 || r0 >= k) throw new IOException("lzma"); for (m += 2; m > 0 && k < n; m--, k++) o[k] = o[k - r0 - 1];
        }
    }
    private static int b32(byte[] b, int i) { return b[i] & 255 | (b[i + 1] & 255) << 8 | (b[i + 2] & 255) << 16 | b[i + 3] << 24; }
    static byte[] urai(byte[] s) throws IOException {
        int n = b32(s, 0), d = s[8] & 255; if (n < 0 || n > 1 << 28 || d >= 225) throw new IOException("lzma"); Lzma z = new Lzma(s, n); try { z.jalan(d % 9, d / 9 % 5, d / 45); } catch (ArrayIndexOutOfBoundsException e) { throw new IOException("lzma", e); }
        CRC32 c = new CRC32(); c.update(z.o); if ((int) c.getValue() != b32(s, 4)) throw new IOException("lzma CRC"); return z.o;
    }
}
