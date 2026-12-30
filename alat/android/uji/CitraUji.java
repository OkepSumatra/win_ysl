package io.github.okepsumatra.winysl;
import java.nio.file.Files;
import java.nio.file.Paths;
/** java CitraUji <isi.bin> pasang|lepas|periksa <boot.img> [hasil]: keluar 1 kalau ditolak, dengan alasannya. */
public final class CitraUji {
    public static void main(String[] a) throws Exception {
        try {
            byte[] b = Files.readAllBytes(Paths.get(a[2])); long n = b.length >= 2048 ? Citra.panjang(java.util.Arrays.copyOf(b, 2048)) : b.length; if (n < b.length) b = java.util.Arrays.copyOf(b, (int) n); long t = System.nanoTime(); Citra c = new Citra(b, new Isi(Files.readAllBytes(Paths.get(a[0]))));
            System.out.println("Kernel: Linux " + c.linux + "\nHP: " + c.hp.model + " | " + c.hp.cocok + "\nMenu: " + (c.adaMenu ? "sudah ada, " + (c.menuBaru ? "terbaru" : "lama") : "belum ada")); if (a.length > 3) { boolean m = a[1].equals("pasang"); byte[] r = m ? c.denganMenu() : c.tanpaMenu(); c.cocokkan(r, m); Files.write(Paths.get(a[3]), r); } System.out.println((System.nanoTime() - t) / 1000000 + " ms, memori " + ((Runtime.getRuntime().totalMemory() - Runtime.getRuntime().freeMemory()) >> 20) + " MiB");
        } catch (Salah e) { System.out.println("GAGAL: " + e.getMessage()); System.exit(1); }
    }
}
