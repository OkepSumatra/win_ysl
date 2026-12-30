package io.github.okepsumatra.winysl;

import java.util.List;

/** Device tree di boot.img: hanya sifat di akarnya yang dibaca. */
final class Pohon {
    int panjang; String model = "?", cocok = ""; private long[] msm = new long[0], papan = new long[0];

    boolean redmiS2() {
        boolean a = false, b = false; for (int i = 0; i + 1 < msm.length; i += 2) a |= (msm[i] & 0xFFFF) == 0x125; for (int i = 0; i + 1 < papan.length; i += 2) b |= papan[i] == 8 && papan[i + 1] == 0; return a && b;
    }

    /** null = bukan device tree yang utuh. */
    static Pohon baca(byte[] b, int o, int akhir) {
        if (o + 40 > akhir || B.be32(b, o) != 0xD00DFEEDL) return null; long n = B.be32(b, o + 4), st = B.be32(b, o + 8), ss = B.be32(b, o + 12); if (n < 56 || o + n > akhir || st + 8 > n || ss >= n) return null;
        Pohon d = new Pohon(); d.panjang = (int) n; int dalam = 0, p = (int) (o + st), batas = (int) (o + n);
        while (p + 4 <= batas) {
            long t = B.be32(b, p); p += 4;
            if (t == 1) { if (++dalam > 1) return d; while (p < batas && b[p] != 0) p++; p = o + (p + 1 - o + 3 & ~3); }
            else if (t == 3) {
                if (p + 8 > batas) return null; long m = B.be32(b, p), q = o + ss + B.be32(b, p + 4); p += 8; if (p + m > batas || q >= batas) return null;
                int a = (int) q, e = a; while (e < batas && b[e] != 0) e++; String nama = B.teks(b, a, e - a);
                if (nama.equals("model")) d.model = tanpaNol(B.teks(b, p, (int) m)); else if (nama.equals("compatible")) d.cocok = tanpaNol(B.teks(b, p, (int) m)).replace('\0', ' ');
                else if (nama.equals("qcom,msm-id")) d.msm = angka(b, p, (int) m); else if (nama.equals("qcom,board-id")) d.papan = angka(b, p, (int) m);
                p = o + ((int) (p + m) - o + 3 & ~3);
            } else if (t != 4) return d;
        }
        return null;
    }

    private static String tanpaNol(String s) { int n = s.length(); while (n > 0 && s.charAt(n - 1) == 0) n--; return s.substring(0, n); }
    private static long[] angka(byte[] b, int p, int n) { long[] r = new long[n / 4]; for (int i = 0; i < r.length; i++) r[i] = B.be32(b, p + 4 * i); return r; }
    static void kumpulkan(List<Pohon> d, byte[] b) { for (int i = 0; i + 40 <= b.length;) { Pohon t = b[i] == (byte) 0xD0 ? baca(b, i, b.length) : null; if (t != null) { d.add(t); i += t.panjang; } else i++; } }
}
