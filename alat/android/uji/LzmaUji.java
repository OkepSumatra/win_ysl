package io.github.okepsumatra.winysl;
import java.io.File; import java.io.IOException; import java.nio.file.Files; import java.util.Arrays;
/** java LzmaUji <folder>: tiap *.lz dibuka dan dicocokkan dengan *.asli di sebelahnya; *.rusak harus ditolak, kecuali isinya tetap sama persis. Contohnya dibuat uji_lzma.py. */
public final class LzmaUji {
    public static void main(String[] a) throws Exception {
        int baik = 0, tolak = 0, salah = 0, utuh = 0; long byt = 0, t = System.nanoTime(); File[] d = new File(a[0]).listFiles(); Arrays.sort(d);
        for (File f : d) {
            String n = f.getName(); if (n.endsWith(".rusak")) { try { if (Arrays.equals(Lzma.urai(Files.readAllBytes(f.toPath())), Files.readAllBytes(new File(f.getPath().replace(".rusak", ".asli")).toPath()))) utuh++; else { salah++; System.out.println("GAGAL diterima: " + n); } } catch (IOException | RuntimeException e) { tolak++; } continue; }
            if (!n.endsWith(".lz")) continue; byte[] x; try { x = Lzma.urai(Files.readAllBytes(f.toPath())); } catch (IOException | RuntimeException e) { salah++; System.out.println("GAGAL " + n + ": " + e); continue; }
            if (Arrays.equals(x, Files.readAllBytes(new File(f.getPath().replace(".lz", ".asli")).toPath()))) { baik++; byt += x.length; } else { salah++; System.out.println("GAGAL beda: " + n); }
        }
        System.out.println((salah == 0 ? "LULUS " : "GAGAL ") + baik + " berkas sama persis (" + byt + " byte), " + tolak + " berkas rusak ditolak, " + utuh + " kerusakannya tidak mengubah isi, " + (System.nanoTime() - t) / 1000000 + " ms"); System.exit(salah);
    }
}
