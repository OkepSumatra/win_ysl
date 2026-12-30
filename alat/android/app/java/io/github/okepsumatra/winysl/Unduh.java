package io.github.okepsumatra.winysl;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.security.GeneralSecurityException;
import java.security.MessageDigest;
import java.util.Locale;

/** Windows 11 ARM64 langsung dari server Microsoft: berkas yang sama dengan aplikasi PC, bisa dilanjutkan, diperiksa SHA-256-nya. */
final class Unduh {
    static final long PANJANG = 3918917243L; static final String SHA = "9af42a9852fdb990f92b9a441539659e9a0d528d73479e9666573fc848002a84", NAMA = "22000.318.211104-1236.co_release_svc_refresh_CLIENTCONSUMER_RET_A64FRE_en-us.esd";
    private static final String ALAMAT = "http://dl.delivery.mp.microsoft.com/filestreamingservice/files/78630d4b-9cdc-44ee-9c4a-fd14e8d72936/" + NAMA;
    interface Maju { void maju(long sudah, double laju) throws InterruptedException; }
    private Unduh() { }

    static File berkas(File d) { return new File(d, "windows.esd"); }
    private static File tanda(File d) { return new File(d, "windows.cocok"); }

    /** Unduhan di folder ini sudah lengkap dan sudah pernah lulus pemeriksaan. */
    static boolean siap(File d) {
        File f = berkas(d), t = tanda(d); try { return f.length() == PANJANG && t.exists() && new String(Files.readAllBytes(t.toPath()), StandardCharsets.US_ASCII).equals(SHA + f.lastModified()); } catch (IOException e) { return false; }
    }
    static long sebagian(File d) { File f = berkas(d), s = new File(d, "windows.sebagian"); return f.exists() ? f.length() : s.length(); }
    static void hapus(File d) { for (String n : new String[] {"windows.esd", "windows.cocok", "windows.sebagian"}) Akar.hapus(new File(d, n)); }

    static void ambil(File d, Maju m) throws Salah, InterruptedException {
        File s = new File(d, "windows.sebagian"); int gagal = 0; if (berkas(d).length() == PANJANG) return;
        while (s.length() < PANJANG) {
            long ada = s.length(); HttpURLConnection h = null;
            try {
                h = (HttpURLConnection) new URL(ALAMAT).openConnection(); h.setConnectTimeout(30000); h.setReadTimeout(30000); h.setRequestProperty("User-Agent", "WindowsRedmiS2"); h.setRequestProperty("Accept-Encoding", "identity"); if (ada > 0) h.setRequestProperty("Range", "bytes=" + ada + "-");
                int k = h.getResponseCode(); if (k != 200 && k != 206) throw new IOException("HTTP " + k); boolean lanjut = ada > 0 && k == 206; if (!lanjut) ada = 0;
                try (InputStream i = h.getInputStream(); FileOutputStream o = new FileOutputStream(s, lanjut)) {
                    byte[] b = new byte[1 << 18]; int n; long mulai = System.nanoTime(), awal = ada, lapor = 0;
                    while ((n = i.read(b)) > 0) { if (ada + n > PANJANG) throw new IOException("terlalu panjang"); o.write(b, 0, n); ada += n; gagal = 0; long t = System.nanoTime(); if (t - lapor > 300_000_000L) { lapor = t; m.maju(ada, (ada - awal) / Math.max((t - mulai) / 1e9, 0.5)); } }
                }
                if (s.length() < PANJANG) throw new IOException("terputus");
            } catch (IOException e) {
                if (s.length() > PANJANG) Akar.hapus(s); if (d.getUsableSpace() < 64 << 20) throw new Salah("Memori HP penuh saat mengunduh Windows. Kosongkan sekitar 4 GB lalu coba lagi, unduhannya akan dilanjutkan.", "The phone's storage filled up while downloading Windows. Free about 4 GB and try again; the download will continue.");
                if (++gagal > 8) throw new Salah("Windows tidak bisa diunduh dari Microsoft (" + e.getMessage() + "). Periksa internetnya lalu coba lagi, unduhannya akan dilanjutkan.", "Windows could not be downloaded from Microsoft (" + e.getMessage() + "). Check the internet connection and try again; the download will continue."); m.maju(s.length(), 0); Thread.sleep(3000L * gagal);
            } finally { if (h != null) h.disconnect(); }
        }
        if (!s.renameTo(berkas(d))) throw new Salah("Berkas unduhan tidak bisa disimpan.", "The downloaded file could not be saved.");
    }

    static void periksa(File d, Maju m) throws Salah, InterruptedException {
        File f = berkas(d); if (siap(d)) return; StringBuilder h = new StringBuilder(); long s = 0;
        try {
            try (FileInputStream i = new FileInputStream(f)) {
                MessageDigest a = MessageDigest.getInstance("SHA-256"); byte[] b = new byte[1 << 20]; int n; long mulai = System.nanoTime(); while ((n = i.read(b)) > 0) { a.update(b, 0, n); s += n; m.maju(s, s / Math.max((System.nanoTime() - mulai) / 1e9, 0.1)); } for (byte x : a.digest()) h.append(String.format(Locale.ROOT, "%02x", x));
            }
            if (s != PANJANG || !h.toString().equals(SHA)) { hapus(d); throw new Salah("Berkas Windows rusak, jadi dihapus. Coba lagi supaya diunduh ulang.", "The Windows file is damaged and was deleted. Try again to download it once more."); } Files.write(tanda(d).toPath(), (SHA + f.lastModified()).getBytes(StandardCharsets.US_ASCII));
        } catch (IOException | GeneralSecurityException e) { throw new Salah("Berkas Windows tidak bisa dibaca: " + e.getMessage(), "The Windows file cannot be read: " + e.getMessage()); }
    }
}
