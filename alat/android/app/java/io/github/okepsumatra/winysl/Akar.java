package io.github.okepsumatra.winysl;

import android.content.Context;
import java.io.BufferedReader;
import java.io.File;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.Map;
import java.util.concurrent.TimeUnit;

/** Perintah sebagai root lewat su (Magisk, KernelSU, APatch), dan mesin yang ikut di dalam APK. */
final class Akar {
    static final class Hasil { int kode = -1; String keluar = ""; }
    private static final String[] SU = {"su", "/product/bin/su", "/system/bin/su", "/debug_ramdisk/su", "/sbin/su", "/system/xbin/su"};
    private static volatile String su;
    private Akar() { }

    static String mesin(Context c) { return kutip(c.getApplicationInfo().nativeLibraryDir + "/libmesin.so"); }
    static String kutip(String s) { return "'" + s.replace("'", "'\\''") + "'"; }

    /** batas dalam detik. kode -1 = su tidak ada, -2 = kehabisan waktu. */
    static Hasil jalankan(String perintah, int batas) throws InterruptedException {
        Hasil h = new Hasil();
        for (String s : su != null ? new String[] {su} : SU) {
            Process p; try { p = new ProcessBuilder(s, "-c", perintah).redirectErrorStream(true).start(); } catch (IOException e) { continue; }
            StringBuilder k = new StringBuilder(); Thread t = new Thread(() -> { try (BufferedReader r = new BufferedReader(new InputStreamReader(p.getInputStream(), StandardCharsets.UTF_8))) { String b; while ((b = r.readLine()) != null) synchronized (k) { k.append(b).append('\n'); } } catch (IOException ignored) { } });
            t.start(); try { p.getOutputStream().close(); } catch (IOException ignored) { }
            try { if (!p.waitFor(batas, TimeUnit.SECONDS)) { p.destroy(); h.kode = -2; } else { h.kode = p.exitValue(); t.join(3000); } } catch (InterruptedException e) { p.destroy(); throw e; }
            synchronized (k) { h.keluar = k.toString(); } if (h.kode == 0) su = s; return h;
        }
        return h;
    }

    static boolean ada() throws InterruptedException { return jalankan("id -u", 40).keluar.trim().equals("0"); }

    /** Baris "nama=isi" dari mesin. null = tidak ada root. */
    static Map<String, String> info(Context c) throws InterruptedException {
        Hasil h = jalankan(mesin(c) + " info", 40); Map<String, String> m = pilah(h.keluar); return h.kode == 0 && "0".equals(m.get("uid")) ? m : null;
    }

    static Map<String, String> pilah(String s) { Map<String, String> m = new HashMap<>(); for (String b : s.split("\n")) { int i = b.indexOf('='); if (i > 0) m.put(b.substring(0, i), b.substring(i + 1).trim()); } return m; }

    static void hapus(File f) { File[] isi = f.listFiles(); if (isi != null) for (File x : isi) hapus(x); if (!f.delete() && f.exists()) f.deleteOnExit(); }
}
