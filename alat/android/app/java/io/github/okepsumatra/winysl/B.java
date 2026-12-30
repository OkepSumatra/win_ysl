package io.github.okepsumatra.winysl;

import java.util.Arrays;
import java.util.zip.CRC32;

/** Baca-tulis bilangan di larik byte. */
final class B {
    private B() { }
    static int i32(byte[] b, int o) { return b[o] & 255 | (b[o + 1] & 255) << 8 | (b[o + 2] & 255) << 16 | b[o + 3] << 24; }
    static long u32(byte[] b, int o) { return i32(b, o) & 0xFFFFFFFFL; }
    static long u64(byte[] b, int o) { return u32(b, o) | (long) i32(b, o + 4) << 32; }
    static long be32(byte[] b, int o) { return (b[o] & 255L) << 24 | (b[o + 1] & 255) << 16 | (b[o + 2] & 255) << 8 | b[o + 3] & 255; }
    static void t32(byte[] b, int o, int v) { for (int i = 0; i < 4; i++) b[o + i] = (byte) (v >> 8 * i); }
    static void t64(byte[] b, int o, long v) { for (int i = 0; i < 8; i++) b[o + i] = (byte) (v >> 8 * i); }
    static int rata(int n, int k) { return (int) (((long) n + k - 1) / k * k); }
    static String teks(byte[] b, int o, int n) { char[] c = new char[n]; for (int i = 0; i < n; i++) c[i] = (char) (b[o + i] & 255); return new String(c); }
    static int crc(byte[] b) { CRC32 c = new CRC32(); c.update(b, 0, b.length); return (int) c.getValue(); }
    static byte[] potong(byte[] b, int o, int n) { return Arrays.copyOfRange(b, o, o + n); }
}
