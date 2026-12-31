package io.github.okepsumatra.winysl;

import java.io.ByteArrayOutputStream;
import java.security.GeneralSecurityException;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.zip.DataFormatException;
import java.util.zip.Deflater;
import java.util.zip.Inflater;

/** boot.img yang sudah dibongkar. kernel = Image asli; kalau sudah berisi menu, menunya dilepas dulu. Aturannya sama dengan aplikasi PC (DualBoot.cs). */
final class Citra {
    private static final int TANDA = 0x574C5359, BATAS_KERNEL = 0x3400000, PARTISI = 0x4000000;      /* bootloader menaruh device tree 0x3400000 sesudah awal RAM; partisi boot 64 MiB */
    final byte[] kepala, kernel, pohon, ekor; final int hal, panjangGzip; final boolean adaMenu, menuBaru; final String linux; final Pohon hp;
    private final int letak, nkernel; private int tujuan; private final long versi; private final byte[] pasangan; private final Isi isi;

    Citra(byte[] b, Isi isi) throws Salah {
        this.isi = isi; if (b.length < 2048 || !B.teks(b, 0, 8).equals("ANDROID!")) throw new Salah("Ini bukan boot.img Android.", "This is not an Android boot.img.");
        long nk = B.u32(b, 8), nr = B.u32(b, 16), ns = B.u32(b, 24), h = B.u32(b, 36); versi = B.u32(b, 40);
        if (versi == 3 || versi == 4) throw new Salah("boot.img ini bergaya baru (versi " + versi + "), untuk HP yang lebih baru. Redmi S2 memakai versi 0.", "This boot.img uses a newer format (version " + versi + ") meant for newer phones. The Redmi S2 uses version 0.");
        if (h != 2048 && h != 4096 && h != 8192 && h != 16384) throw new Salah("Kepala boot.img ini rusak (ukuran halaman " + h + ").", "The header of this boot.img is damaged (page size " + h + ").");
        hal = (int) h; nkernel = (int) Math.min(nk, Integer.MAX_VALUE); List<Long> n = new ArrayList<>(Arrays.asList(nr, ns)); if (versi > 4) n.add(versi); else if (versi > 0) { n.add(B.u32(b, 1632)); if (versi == 2) n.add(B.u32(b, 1648)); }
        long awalEkor = hal + (nk + hal - 1) / hal * hal; if (nk == 0 || hal + nk > b.length) throw new Salah("boot.img ini terpotong: kernelnya tidak lengkap.", "This boot.img is cut off: its kernel is incomplete.");
        long q = awalEkor; ByteArrayOutputStream s = new ByteArrayOutputStream(); byte[] a = new byte[4];
        for (long u : n) { if (q + u > b.length && u > 0) throw new Salah("boot.img ini terpotong: isinya kurang dari yang tertulis di kepalanya.", "This boot.img is cut off: it holds less than its header says."); s.write(b, (int) Math.min(q, b.length), (int) u); B.t32(a, 0, (int) u); s.write(a, 0, 4); q += (u + hal - 1) / hal * hal; }
        pasangan = s.toByteArray(); kepala = B.potong(b, 0, hal); ekor = new byte[(int) (q - awalEkor)]; int mulai = (int) Math.min(awalEkor, b.length); System.arraycopy(b, mulai, ekor, 0, Math.min(ekor.length, b.length - mulai));

        int akhir = hal + nkernel; if (nkernel < 1024 || b[hal] != 0x1F || b[hal + 1] != (byte) 0x8B || b[hal + 2] != 8) throw new Salah("Partisi boot ini tidak berisi kernel Android yang dimampatkan gzip. Pasang dulu kernel dari ROM-nya, bukan lk2nd atau UEFI.", "This does not contain a gzip-compressed Android kernel. Install the kernel of your ROM first, not lk2nd or UEFI.");
        int[] di = {sesudahKepala(b, hal, akhir)}; byte[] k = urai(b, di, akhir); int e = di[0];
        if (e + 8 > akhir || B.i32(b, e) != B.crc(k) || B.i32(b, e + 4) != k.length || !(e + 8 == akhir || e + 12 <= akhir && B.be32(b, e + 8) == 0xD00DFEEDL)) throw new Salah("Kernel di dalam boot.img ini rusak (jumlah periksanya tidak cocok).", "The kernel in this boot.img is damaged (its checksum does not match).");
        e += 8; panjangGzip = e - hal; pohon = B.potong(b, e, akhir - e);
        if (k.length < 0x1000 || !B.teks(k, 56, 4).equals("ARMd")) throw new Salah("Kernel di dalam boot.img ini bukan kernel 64-bit (arm64).", "The kernel in this boot.img is not a 64-bit (arm64) kernel.");
        if (B.u64(k, 0x48) == 0x9C000000L) throw new Salah("Ini image UEFI untuk Windows, bukan boot.img Android. Pasang boot.img dari ROM-nya dulu.", "This is the UEFI image for Windows, not an Android boot.img. Install the boot.img of your ROM first.");
        int l = 0; for (; ; l += 4) { if (l > 4) throw tidakDikenal(); int i = B.i32(k, l); if (i >>> 25 == 10) { tujuan = l + ((i & 0x1FFFFFF) << 2); break; } } letak = l; if (tujuan < 64 || tujuan >= k.length) throw tidakDikenal();
        boolean ada = false; byte[] penuh = k;
        if ((tujuan & 4095) == 0) for (int i = tujuan + 4096; i + 64 <= k.length && i <= tujuan + 0x100000; i += 4096) if (B.i32(k, i) == TANDA) {
            int asli = B.i32(k, i + 12); if (asli <= 0 || asli > tujuan || tujuan - asli >= 4096) throw new Salah("Menu di partisi boot ini dari versi percobaan. Pasang dulu boot.img asli dari ROM-nya.", "The boot partition holds a test version of the menu. Install the original boot.img of your ROM first.");
            ada = true; byte[] c = Arrays.copyOf(k, asli); System.arraycopy(k, i + 24, c, 0, 8); k = c; int j = B.i32(k, letak); if (j >>> 25 != 10) throw new Salah("Menu lama di partisi boot ini rusak. Pasang dulu boot.img asli dari ROM-nya.", "The old menu in the boot partition is damaged. Install the original boot.img of your ROM first."); tujuan = letak + ((j & 0x1FFFFFF) << 2); break;
        }
        kernel = k; adaMenu = ada; menuBaru = ada && isi != null && Arrays.equals(kernelBaru(), penuh); int v = cari(k, "Linux version "), x = v + 14; if (v >= 0) while (x < k.length && x < v + 104 && k[x] > 32) x++; linux = v < 0 ? "?" : B.teks(k, v + 14, x - v - 14);

        List<Pohon> d = new ArrayList<>(); Pohon.kumpulkan(d, pohon); if (d.isEmpty()) Pohon.kumpulkan(d, ekor); Pohon c = null; for (Pohon t : d) if (t.redmiS2() && (c == null || t.cocok.contains("xiaomi,ysl") && !c.cocok.contains("xiaomi,ysl"))) c = t;
        if (d.isEmpty()) throw new Salah("Di boot.img ini tidak ada device tree, jadi tidak bisa dipastikan untuk Redmi S2.", "This boot.img has no device tree, so it cannot be confirmed to be for the Redmi S2."); if (c == null) throw new Salah("boot.img ini bukan untuk Redmi S2 (ysl). Isinya untuk: " + d.get(0).model, "This boot.img is not for the Redmi S2 (ysl). It is for: " + d.get(0).model); hp = c;
    }

    private static Salah tidakDikenal() { return new Salah("Awal kernel ini tidak dikenal, jadi menu tidak bisa disisipkan.", "The start of this kernel is not recognised, so the menu cannot be added."); }
    private static Salah rusak() { return new Salah("Kernel di dalam boot.img ini rusak.", "The kernel in this boot.img is damaged."); }

    /** Panjang isi boot.img menurut kepalanya, supaya tidak perlu memuat seluruh partisi. */
    static long panjang(byte[] h) { long hal = B.u32(h, 36), v = B.u32(h, 40), n = hal; if (hal < 2048 || hal > 16384) return h.length; long[] u = {B.u32(h, 8), B.u32(h, 16), B.u32(h, 24), v > 4 ? v : v > 0 ? B.u32(h, 1632) : 0, v == 2 ? B.u32(h, 1648) : 0}; for (long x : u) n += (x + hal - 1) / hal * hal; return n; }

    private static int sesudahKepala(byte[] b, int o, int akhir) throws Salah {
        int f = b[o + 3], p = o + 10; if ((f & 4) != 0) p += 2 + (b[p] & 255 | (b[p + 1] & 255) << 8); for (int i = 8; i <= 16; i += 8) if ((f & i) != 0) { while (p < akhir && b[p] != 0) p++; p++; } if ((f & 2) != 0) p += 2; if (p >= akhir) throw rusak(); return p;
    }

    /** di[0]: awal data deflate, diganti letak sesudahnya. */
    private static byte[] urai(byte[] b, int[] di, int akhir) throws Salah {
        Inflater z = new Inflater(true); z.setInput(b, di[0], akhir - di[0]); byte[] h = new byte[48 << 20]; int n = 0;
        try {
            while (!z.finished()) { if (n == h.length) { if (n >= 128 << 20) throw new Salah("Kernel di dalam boot.img ini terlalu besar.", "The kernel in this boot.img is too large."); h = Arrays.copyOf(h, n + (16 << 20)); } int m = z.inflate(h, n, h.length - n); if (m == 0 && (z.needsInput() || z.needsDictionary())) throw rusak(); n += m; }
            di[0] += (int) z.getBytesRead(); return Arrays.copyOf(h, n);
        } catch (DataFormatException e) { throw rusak(); } finally { z.end(); }
    }

    private static int cari(byte[] b, String s) { for (int i = 0; i + s.length() <= b.length; i++) { int j = 0; while (j < s.length() && b[i + j] == (byte) s.charAt(j)) j++; if (j == s.length()) return i; } return -1; }

    /** Kernel + menu + muatan. Menu ditaruh rata 4 KiB sesudah akhir kernel; yang berubah di kernel hanya lompatan pertamanya. */
    private byte[] kernelBaru() {
        int awal = B.rata(kernel.length, 4096), m = awal + isi.menu.length, l = awal + isi.keKernel; byte[] r = Arrays.copyOf(kernel, m + isi.muatan.length); System.arraycopy(isi.menu, 0, r, awal, isi.menu.length); System.arraycopy(isi.muatan, 0, r, m, isi.muatan.length);
        B.t32(r, m + 12, kernel.length); System.arraycopy(kernel, 0, r, m + 24, 8); B.t32(r, letak, 5 << 26 | (awal - letak) >> 2); B.t32(r, l, 5 << 26 | (tujuan - l) >> 2 & 0x3FFFFFF); return r;
    }

    /** gzip berkepala 10 byte seperti boot.img ROM. Device tree di belakangnya dijaga di letak (mod 8) yang sama, dengan 0 sampai 7 blok kosong di awal. */
    private static byte[] mampat(byte[] u, int sisa) {
        Deflater z = new Deflater(6, true); z.setInput(u); z.finish(); ByteArrayOutputStream m = new ByteArrayOutputStream(u.length / 2), h = new ByteArrayOutputStream(u.length / 2); byte[] t = new byte[1 << 16]; while (!z.finished()) m.write(t, 0, z.deflate(t)); z.end();
        h.write(new byte[] {0x1F, (byte) 0x8B, 8, 0, 0, 0, 0, 0, 0, 3}, 0, 10); while ((h.size() + m.size() + 8) % 8 != sisa) h.write(new byte[] {0, 0, 0, -1, -1}, 0, 5); byte[] v = m.toByteArray(), e = new byte[8]; h.write(v, 0, v.length); B.t32(e, 0, B.crc(u)); B.t32(e, 4, u.length); h.write(e, 0, 8); return h.toByteArray();
    }

    byte[] denganMenu() throws Salah { return susun(kernelBaru()); }
    byte[] tanpaMenu() throws Salah { return susun(kernel); }

    private byte[] susun(byte[] u) throws Salah {
        long ujung = Math.max(0x80000, B.u64(kernel, 8)) + u.length;
        if (ujung > BATAS_KERNEL) throw new Salah(String.format(T.lokal(), "Kernel ini terlalu besar: bersama menu dan UEFI butuh %.1f MiB, batas bootloader Redmi S2 %d MiB.", ujung / 1048576.0, BATAS_KERNEL >> 20), String.format(T.lokal(), "This kernel is too large: with the menu and UEFI it needs %.1f MiB, and the Redmi S2 bootloader allows %d MiB.", ujung / 1048576.0, BATAS_KERNEL >> 20));
        byte[] g = mampat(u, panjangGzip % 8), k = Der.gabung(g, pohon), kep = kepala.clone(); int geser = B.rata(k.length, hal) - B.rata(nkernel, hal); B.t32(kep, 8, k.length); if (versi == 1 || versi == 2) { long o = B.u64(kep, 1636); if (o != 0) B.t64(kep, 1636, o + geser); }
        try { MessageDigest a = MessageDigest.getInstance("SHA-1"); byte[] p = new byte[4]; B.t32(p, 0, k.length); a.update(k); a.update(p); a.update(pasangan); Arrays.fill(kep, 576, 608, (byte) 0); System.arraycopy(a.digest(), 0, kep, 576, 20); } catch (GeneralSecurityException e) { throw new IllegalStateException(e); }
        int n = hal + B.rata(k.length, hal) + ekor.length; if (n > PARTISI) throw new Salah("Hasilnya lebih besar dari partisi boot Redmi S2 (64 MiB).", "The result is larger than the boot partition of the Redmi S2 (64 MiB)."); byte[] r = Arrays.copyOf(kep, n); System.arraycopy(k, 0, r, hal, k.length); System.arraycopy(ekor, 0, r, hal + B.rata(k.length, hal), ekor.length); return r;
    }

    /** Hasil dibongkar ulang: harus kembali menjadi kernel, device tree dan ramdisk yang sama persis. */
    void cocokkan(byte[] hasil, boolean menu) throws Salah {
        Citra c = new Citra(hasil, isi); byte[] a = kepala.clone(), b = c.kepala.clone(); for (byte[] x : new byte[][] {a, b}) { Arrays.fill(x, 8, 12, (byte) 0); Arrays.fill(x, 576, 608, (byte) 0); if (versi == 1 || versi == 2) Arrays.fill(x, 1636, 1644, (byte) 0); }
        if (c.adaMenu != menu || c.menuBaru != menu || !Arrays.equals(c.kernel, kernel) || !Arrays.equals(c.pohon, pohon) || !Arrays.equals(c.ekor, ekor) || !Arrays.equals(a, b)) throw new Salah("Hasilnya tidak cocok saat diperiksa ulang, jadi tidak dipasang. Coba lagi.", "The result did not match when checked again, so it was not installed. Try again.");
    }
}
