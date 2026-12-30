package io.github.okepsumatra.winysl;
import java.io.File;
/** java TandaUji <folder>: menandatangani isi folder, untuk diperiksa Windows. */
public final class TandaUji { public static void main(String[] a) throws Exception { long t = System.nanoTime(); System.out.println(Tanda.folder(new File(a[0])) + " berkas ditandatangani, " + (System.nanoTime() - t) / 1000000 + " ms"); } }
