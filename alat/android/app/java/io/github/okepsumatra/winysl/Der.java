package io.github.okepsumatra.winysl;

import java.io.ByteArrayOutputStream;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;

/** Penyandi ASN.1 DER secukupnya untuk sertifikat dan tanda tangan driver. */
final class Der {
    private Der() { }

    static byte[] gabung(byte[]... b) { ByteArrayOutputStream o = new ByteArrayOutputStream(); for (byte[] x : b) o.write(x, 0, x.length); return o.toByteArray(); }

    static byte[] unsur(int tag, byte[]... isi) {
        byte[] v = gabung(isi); int n = v.length; byte[] h;
        if (n < 0x80) h = new byte[] {(byte) tag, (byte) n};
        else if (n < 0x100) h = new byte[] {(byte) tag, (byte) 0x81, (byte) n};
        else if (n < 0x10000) h = new byte[] {(byte) tag, (byte) 0x82, (byte) (n >> 8), (byte) n};
        else h = new byte[] {(byte) tag, (byte) 0x83, (byte) (n >> 16), (byte) (n >> 8), (byte) n};
        return gabung(h, v);
    }

    static byte[] seq(byte[]... isi) { return unsur(0x30, isi); }
    static byte[] oktet(byte[] v) { return unsur(4, v); }
    static byte[] kosong() { return new byte[] {5, 0}; }
    static byte[] teks(String s) { return unsur(12, s.getBytes(StandardCharsets.UTF_8)); }

    /** SET OF: anggota DER wajib terurut menurut sandinya. */
    static byte[] set(byte[]... isi) {
        byte[][] b = isi.clone(); Arrays.sort(b, (x, y) -> { for (int i = 0; i < Math.min(x.length, y.length); i++) if (x[i] != y[i]) return (x[i] & 255) - (y[i] & 255); return x.length - y.length; }); return unsur(0x31, b);
    }

    static byte[] angka(byte[] besar) { int i = 0; while (i < besar.length - 1 && besar[i] == 0) i++; byte[] v = Arrays.copyOfRange(besar, i, besar.length); return unsur(2, v[0] < 0 ? gabung(new byte[1], v) : v); }
    static byte[] angka(int v) { return angka(new byte[] {(byte) (v >> 24), (byte) (v >> 16), (byte) (v >> 8), (byte) v}); }

    static byte[] oid(String s) {
        String[] p = s.split("\\."); ByteArrayOutputStream o = new ByteArrayOutputStream(); o.write(Integer.parseInt(p[0]) * 40 + Integer.parseInt(p[1]));
        for (int i = 2; i < p.length; i++) { long v = Long.parseLong(p[i]); int n = 1; for (long q = v >> 7; q > 0; q >>= 7) n++; while (n-- > 0) o.write((int) (v >> 7 * n & 0x7F) | (n > 0 ? 0x80 : 0)); }
        return unsur(6, o.toByteArray());
    }

    /** Satu unsur di letak o: {awal isi, akhir isi}. */
    static int[] baca(byte[] b, int o, int tag) {
        if (o + 2 > b.length || (b[o] & 255) != tag) throw new IllegalArgumentException("DER: tag di " + o); int n = b[o + 1] & 255, p = o + 2;
        if (n >= 0x80) { int k = n & 0x7F; if (k == 0 || k > 3 || p + k > b.length) throw new IllegalArgumentException("DER: panjang di " + o); n = 0; while (k-- > 0) n = n << 8 | b[p++] & 255; }
        if (p + n > b.length) throw new IllegalArgumentException("DER: terpotong di " + o); return new int[] {p, p + n};
    }
}
