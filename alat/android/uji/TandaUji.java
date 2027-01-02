package io.github.okepsumatra.winysl;
import java.io.File;
/** java TandaUji <folder ...>: menandatangani isi semua folder itu dengan satu kunci, untuk diperiksa Windows. */
public final class TandaUji { public static void main(String[] a) throws Exception { long t = System.nanoTime(); File[] f = new File[a.length]; for (int i = 0; i < a.length; i++) f[i] = new File(a[i]); System.out.println(Tanda.folder(f) + " berkas ditandatangani, " + (System.nanoTime() - t) / 1000000 + " ms"); } }
