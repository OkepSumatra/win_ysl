package io.github.okepsumatra.winysl;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.net.wifi.WifiManager;
import android.os.BatteryManager;
import android.os.IBinder;
import android.os.PowerManager;
import android.util.Log;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.security.GeneralSecurityException;
import java.text.SimpleDateFormat;
import java.util.Arrays;
import java.util.Date;
import java.util.Locale;
import java.util.Map;

/** Semua pekerjaan panjang: tetap berjalan walau aplikasinya ditutup. Tampilannya cukup membaca K. */
public final class Layanan extends Service {
    static final class Keadaan {
        volatile String kerja, judul = "", langkah = "", rinci = "", galat, selesai; volatile double porsi = -1; volatile boolean bisaBatal; volatile int nomor;
    }
    static final Keadaan K = new Keadaan();
    private static volatile boolean berhenti; private static volatile File tandaBatal;
    private PowerManager.WakeLock bangun; private WifiManager.WifiLock wifi; private long notifTerakhir;

    static void mulai(Context c, String kerja, String nama) { mulai(c, kerja, nama, null, Esd.BAWAAN, false); }
    /** esd null = Windows yang diunduh aplikasi ini. gpu = driver GPU ikut dipasang. */
    static void mulai(Context c, String kerja, String nama, String esd, Esd.Edisi w, boolean gpu) {
        c.startForegroundService(new Intent(c, Layanan.class).putExtra("kerja", kerja).putExtra("gpu", gpu).putExtra("nama", nama).putExtra("esd", esd).putExtra("gambar", w.gambar).putExtra("edisi", w.edisi).putExtra("build", w.build).putExtra("sp", w.sp).putExtra("bahasa", w.bahasa).putExtra("windows", w.nama));
    }
    static void batalkan() { berhenti = true; File f = tandaBatal; if (f != null) try { if (!f.createNewFile()) Log.i("winysl", "sudah dibatalkan"); } catch (IOException e) { Log.w("winysl", e); } }

    @Override public IBinder onBind(Intent i) { return null; }

    @Override public void onCreate() {
        super.onCreate(); NotificationManager m = getSystemService(NotificationManager.class); m.createNotificationChannel(new NotificationChannel("kerja", T.t("Kemajuan pekerjaan", "Work progress"), NotificationManager.IMPORTANCE_LOW)); m.createNotificationChannel(new NotificationChannel("hasil", T.t("Hasil pekerjaan", "Work result"), NotificationManager.IMPORTANCE_DEFAULT));
    }

    @Override public int onStartCommand(Intent i, int f, int id) {
        startForeground(1, notif(T.t("Menyiapkan", "Preparing"), -1)); String kerja = i == null ? null : i.getStringExtra("kerja"), nama = i == null ? null : i.getStringExtra("nama");
        synchronized (K) { if (K.kerja != null) return START_NOT_STICKY; if (kerja == null) { stopSelf(); return START_NOT_STICKY; } K.kerja = kerja; }
        berhenti = false; tandaBatal = null; K.galat = null; K.selesai = null; K.judul = ""; K.langkah = T.t("Menyiapkan", "Preparing"); K.rinci = ""; K.porsi = -1; K.bisaBatal = false; String esd = i.getStringExtra("esd"); Esd.Edisi w = esd == null ? Esd.BAWAAN : new Esd.Edisi(i.getIntExtra("gambar", 0), i.getStringExtra("edisi"), i.getIntExtra("build", 0), i.getStringExtra("sp"), i.getStringExtra("bahasa"), i.getStringExtra("windows")); boolean gpu = i.getBooleanExtra("gpu", false); new Thread(() -> kerjakan(kerja, nama, esd, w, gpu), "kerja").start(); return START_NOT_STICKY;
    }

    private void kerjakan(String kerja, String nama, String esd, Esd.Edisi w, boolean gpu) {
        PowerManager p = getSystemService(PowerManager.class); bangun = p.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "winysl:kerja"); bangun.acquire(6 * 3600_000L); String galat = null, selesai = null;
        try {
            switch (kerja) {
                case "pasang": menu(true); selesai = T.t("Menu sudah terpasang. Mulai sekarang HP menanyakan Android atau Windows setiap kali menyala. Windows baru bisa dipilih kalau kartu SD Windows-nya sudah dibuat.", "The menu is installed. From now on the phone asks for Android or Windows every time it starts. Windows can only be chosen once the Windows SD card has been created."); break;
                case "lepas": menu(false); selesai = T.t("Menu sudah dilepas. HP langsung masuk Android seperti semula.", "The menu is removed. The phone goes straight to Android again."); break;
                case "kartu": case "ikuti-kartu": kartu(nama, kerja.equals("ikuti-kartu"), esd, w, gpu); selesai = T.t("Kartu Windows sudah jadi. Restart HP, lalu pilih Windows di menu yang muncul. Penyiapan pertama butuh sekitar 10 menit.", "The Windows card is ready. Restart the phone and choose Windows in the menu. The first setup takes about 10 minutes.") + (gpu ? T.t(" GPU belum tampil sampai Windows restart sendiri sekali, sesudah masuk desktop dan drivernya terpasang.", " The GPU does not show up until Windows has restarted itself once, after you reach the desktop and the driver is installed.") : ""); break;
                case "driver": case "ikuti-driver": driver(kerja.equals("ikuti-driver"), gpu); selesai = T.t("Driver sudah diganti. Windows memasangnya sendiri saat menyala lagi.", "The drivers were replaced. Windows installs them by itself the next time it starts.") + (gpu ? T.t(" GPU belum tampil sampai Windows restart sendiri sekali, sekitar tiga menit sesudah menyala.", " The GPU does not show up until Windows has restarted itself once, about three minutes after it starts.") : ""); break;
                default: throw new Salah("Pekerjaan tidak dikenal.", "Unknown task.");
            }
        } catch (Salah e) { galat = e.getMessage(); } catch (InterruptedException e) { galat = T.t("Dibatalkan.", "Cancelled."); }
        catch (OutOfMemoryError e) { galat = T.t("Memori HP tidak cukup. Tutup aplikasi lain lalu coba lagi.", "The phone is out of memory. Close other apps and try again."); }
        catch (IOException | GeneralSecurityException | RuntimeException e) { Log.e("winysl", kerja, e); galat = T.t("Terjadi galat yang tidak terduga: ", "An unexpected error occurred: ") + e.getClass().getSimpleName() + ", " + e.getMessage(); }
        finally { if (bangun.isHeld()) bangun.release(); if (wifi != null && wifi.isHeld()) wifi.release(); }
        Log.i("winysl", kerja + ": " + (galat == null ? "selesai" : galat)); stopForeground(STOP_FOREGROUND_REMOVE); if (galat == null || !berhenti) hasil(galat == null ? selesai : galat); K.galat = galat; K.selesai = selesai; K.bisaBatal = false; K.nomor++; K.kerja = null; stopSelf();
    }

    /* ---- laporan ke tampilan dan notifikasi ---- */
    private void langkah(String judul, String l, double porsi, String rinci) {
        K.judul = judul; K.langkah = l; K.porsi = porsi; K.rinci = rinci; long t = System.currentTimeMillis(); if (t - notifTerakhir < 1000) return; notifTerakhir = t; getSystemService(NotificationManager.class).notify(1, notif(l, porsi));
    }
    private PendingIntent buka() { return PendingIntent.getActivity(this, 0, new Intent(this, Utama.class).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP), PendingIntent.FLAG_IMMUTABLE); }
    private Notification notif(String l, double porsi) { return new Notification.Builder(this, "kerja").setSmallIcon(R.drawable.ic_notif).setContentTitle(l).setProgress(1000, (int) (Math.max(porsi, 0) * 1000), porsi < 0).setOngoing(true).setOnlyAlertOnce(true).setContentIntent(buka()).build(); }
    private void hasil(String s) { getSystemService(NotificationManager.class).notify(2, new Notification.Builder(this, "hasil").setSmallIcon(R.drawable.ic_notif).setContentTitle(getString(R.string.nama)).setContentText(s).setStyle(new Notification.BigTextStyle().bigText(s)).setAutoCancel(true).setContentIntent(buka()).build()); }
    static String sisa(double d) { return d < 90 ? String.format(T.lokal(), T.t("sisa %.0f detik", "%.0f s left"), Math.max(d, 1)) : String.format(T.lokal(), T.t("sisa %.0f menit", "%.0f min left"), d / 60); }

    /* ---- partisi boot ---- */
    static File berkasBoot(Context c) { return new File(c.getFilesDir(), "boot-sekarang.img"); }

    /** Menyalin partisi boot lalu membongkarnya. Berkas salinannya dipakai lagi oleh mesin sebagai pembanding sebelum menulis. */
    static Citra bacaBoot(Context c, String partisi) throws Salah, IOException, InterruptedException {
        File f = berkasBoot(c); Akar.Hasil h = Akar.jalankan(Akar.mesin(c) + " baca " + Akar.kutip(partisi) + " " + Akar.kutip(f.getPath()), 60); if (h.kode != 0 || f.length() < 4096) throw new Salah("Partisi boot tidak bisa dibaca: " + h.keluar.trim(), "The boot partition cannot be read: " + h.keluar.trim());
        try (FileInputStream i = new FileInputStream(f)) { byte[] k = new byte[2048]; if (i.read(k) != 2048) throw new IOException("boot"); long n = Math.min(Math.max(Citra.panjang(k), 2048), f.length()); byte[] b = Arrays.copyOf(k, (int) n); int o = 2048, m; while (o < b.length && (m = i.read(b, o, b.length - o)) > 0) o += m; return new Citra(b, new Isi(Siapkan.aset(c, "isi.bin"))); }
    }

    private void menu(boolean pasang) throws Salah, IOException, InterruptedException {
        String j = pasang ? T.t("Memasang menu", "Installing the menu") : T.t("Melepas menu", "Removing the menu"); langkah(j, T.t("Membaca partisi boot", "Reading the boot partition"), -1, ""); Map<String, String> info = Akar.info(this); if (info == null) throw tanpaRoot(); String partisi = info.get("boot"); if (partisi == null) throw new Salah("Partisi boot tidak ditemukan di HP ini.", "The boot partition was not found on this phone.");
        File lama = berkasBoot(this), baru = new File(getFilesDir(), "boot-baru.img");
        try {
            Citra c = bacaBoot(this, partisi); if (pasang && !c.adaMenu) cadangkan(lama);
            langkah(j, pasang ? T.t("Menyusun boot.img dengan menu", "Building the boot.img with the menu") : T.t("Menyusun boot.img tanpa menu", "Building the boot.img without the menu"), -1, "Linux " + c.linux); byte[] b = pasang ? c.denganMenu() : c.tanpaMenu(); langkah(j, T.t("Memeriksa hasilnya", "Checking the result"), -1, ""); c.cocokkan(b, pasang); Files.write(baru.toPath(), b);
            langkah(j, T.t("Menulis partisi boot, jangan matikan HP", "Writing the boot partition, do not turn off the phone"), -1, ""); Akar.Hasil h = Akar.jalankan(Akar.mesin(this) + " tulis " + Akar.kutip(partisi) + " " + Akar.kutip(baru.getPath()) + " " + Akar.kutip(lama.getPath()), 120); Map<String, String> m = Akar.pilah(h.keluar); if (h.kode == 0 && "baik".equals(m.get("hasil"))) return; Log.e("winysl", h.keluar);
            if ("berubah".equals(m.get("sebab"))) throw new Salah("Isi partisi boot berubah saat dikerjakan, jadi tidak ditulis. Coba lagi.", "The boot partition changed in the meantime, so nothing was written. Try again."); if ("1".equals(m.get("kembali"))) throw new Salah("Partisi boot gagal ditulis. Isi lamanya sudah dikembalikan, HP tetap aman.", "Writing the boot partition failed. The previous contents were restored, the phone is safe.");
            if ("0".equals(m.get("kembali"))) throw new Salah("Partisi boot gagal ditulis dan isi lamanya tidak bisa dikembalikan. JANGAN matikan HP: coba pasang sekali lagi, atau pasang boot.img asli lewat fastboot.", "Writing the boot partition failed and the previous contents could not be restored. Do NOT turn off the phone: try again, or flash the original boot.img with fastboot."); throw new Salah("Partisi boot tidak bisa ditulis: " + h.keluar.trim(), "The boot partition cannot be written: " + h.keluar.trim());
        } finally { Akar.hapus(lama); Akar.hapus(baru); }
    }

    private void cadangkan(File f) throws IOException, Salah, InterruptedException {
        langkah(K.judul, T.t("Menyimpan cadangan boot.img asli", "Saving a copy of the original boot.img"), -1, "Download/WindowsRedmiS2"); byte[] k = new byte[2048]; try (FileInputStream i = new FileInputStream(f)) { if (i.read(k) != 2048) throw new IOException("boot"); }
        String d = "/data/media/" + android.os.Process.myUid() / 100000 + "/Download/WindowsRedmiS2", n = d + "/boot-asli-" + new SimpleDateFormat("yyyyMMdd-HHmm", Locale.ROOT).format(new Date()) + ".img";
        Akar.Hasil h = Akar.jalankan("mkdir -p " + d + " && head -c " + Math.min(Citra.panjang(k), f.length()) + " " + Akar.kutip(f.getPath()) + " > " + n + " && chown media_rw:media_rw " + d + " " + n + " && chmod 775 " + d + " && chmod 664 " + n + " && { restorecon -R " + d + " || true; } && sync", 60); if (h.kode != 0) throw new Salah("Cadangan boot.img tidak bisa disimpan, jadi menunya belum dipasang: " + h.keluar.trim(), "The copy of boot.img could not be saved, so the menu was not installed: " + h.keluar.trim());
    }
    private static Salah tanpaRoot() { return new Salah("Akses root ditolak. Izinkan aplikasi ini di Magisk atau KernelSU, lalu coba lagi.", "Root access was denied. Allow this app in Magisk or KernelSU, then try again."); }

    /* ---- kartu SD ---- */
    static File status(Context c) { return new File(c.getFilesDir(), "status"); }

    private void daya() throws Salah { BatteryManager b = getSystemService(BatteryManager.class); int n = b.getIntProperty(BatteryManager.BATTERY_PROPERTY_CAPACITY); if (n > 0 && n < 30 && !b.isCharging()) throw new Salah("Baterai tinggal " + n + "%. Colok pengisi daya dulu, karena prosesnya bisa sampai satu jam.", "The battery is at " + n + "%. Connect the charger first, this can take up to an hour."); }

    private void kartu(String nama, boolean ikuti, String sendiri, Esd.Edisi w, boolean gpu) throws Salah, IOException, GeneralSecurityException, InterruptedException {
        String j = T.t("Membuat kartu Windows", "Creating the Windows card"); K.bisaBatal = true; if (ikuti) { pantau(j); return; } if (nama == null || !Siapkan.namaSah(nama)) throw new Salah("Nama akun Windows itu tidak bisa dipakai.", "That Windows account name cannot be used."); daya();
        Map<String, String> info = Akar.info(this); if (info == null) throw tanpaRoot(); String kartu = info.get("kartu"); if (kartu == null) throw new Salah("Tidak ada kartu SD di HP ini.", "There is no SD card in this phone.");
        String esd = sendiri != null ? sendiri : esd(j); langkah(j, T.t("Menandatangani driver", "Signing the drivers"), -1, ""); File isi = Siapkan.isi(this, nama, w, gpu ? Siapkan.GPU_PASANG : Siapkan.GPU_TIDAK); if (gpu) firmwareGpu(isi); if (berhenti) throw new InterruptedException();
        try { mesin(Akar.mesin(this) + " kartu " + Akar.kutip(kartu) + " " + Akar.kutip(esd) + " " + w.gambar + " " + Akar.kutip(isi.getPath()) + " " + Akar.kutip(status(this).getPath())); pantau(j); } finally { Akar.hapus(isi); }
    }
    /** Firmware GPU milik HP ini sendiri disalin ke Windows di kartunya: cadangan untuk ROM yang partisi vendornya tidak bisa dibaca UEFI. Tidak ada = biar UEFI saja. */
    private void firmwareGpu(File isi) throws IOException, InterruptedException {
        File d = new File(isi, "ntfs/Windows/System32/yslgpu"); if (!d.mkdirs()) throw new IOException(d.getPath()); String k = Akar.kutip(d.getPath());
        Akar.Hasil h = Akar.jalankan("for f in a530_pm4.fw a530_pfp.fw a506_zap.mdt a506_zap.b02; do for d in /vendor/firmware /system/vendor/firmware /system/etc/firmware; do [ -s $d/$f ] && cat $d/$f > " + k + "/$f && break; done; done; chmod 644 " + k + "/*; ls -l " + k, 20); Log.i("winysl", "firmware GPU: " + h.keluar.trim().replace('\n', ';')); File[] b = d.listFiles(); if (b == null || b.length != 4) Akar.hapus(d);
    }
    private void driver(boolean ikuti, boolean gpu) throws Salah, IOException, GeneralSecurityException, InterruptedException {
        String j = T.t("Mengganti driver", "Replacing the drivers"); if (ikuti) { pantau(j); return; } Map<String, String> info = Akar.info(this); if (info == null) throw tanpaRoot(); String kartu = info.get("kartu"); if (kartu == null) throw new Salah("Tidak ada kartu SD di HP ini.", "There is no SD card in this phone.");
        langkah(j, T.t("Menandatangani driver", "Signing the drivers"), -1, ""); File isi = Siapkan.isi(this, null, Esd.BAWAAN, gpu ? Siapkan.GPU_PASANG : "1".equals(info.get("gpu")) ? Siapkan.GPU_LEPAS : Siapkan.GPU_TIDAK); if (gpu) firmwareGpu(isi); try { mesin(Akar.mesin(this) + " driver " + Akar.kutip(kartu) + " " + Akar.kutip(isi.getPath()) + " " + Akar.kutip(status(this).getPath())); pantau(j); } finally { Akar.hapus(isi); }
    }

    /** Berkas Windows: unduhan aplikasi ini, atau berkas yang sama di folder Download, atau diunduh sekarang. */
    private String esd(String j) throws Salah, InterruptedException {
        File d = getFilesDir(); String periksa = T.t("Memeriksa berkas Windows", "Checking the Windows file");
        if (!Unduh.siap(d) && Unduh.berkas(d).length() != Unduh.PANJANG) {
            String luar = "/data/media/" + android.os.Process.myUid() / 100000 + "/Download/" + Unduh.NAMA; Akar.Hasil h = Akar.jalankan("stat -c %s " + Akar.kutip(luar), 20);
            if (h.keluar.trim().equals(Long.toString(Unduh.PANJANG))) { langkah(j, periksa, -1, "Download/" + Unduh.NAMA); h = Akar.jalankan("sha256sum " + Akar.kutip(luar), 600); if (h.keluar.startsWith(Unduh.SHA)) return luar; Log.w("winysl", "berkas di Download berbeda"); }
            long perlu = Unduh.PANJANG - Unduh.sebagian(d) + (300 << 20); if (d.getUsableSpace() < perlu) throw new Salah(String.format(T.lokal(), "Memori HP kurang: butuh %.1f GB kosong untuk berkas Windows, ada %.1f GB.", perlu / 1e9, d.getUsableSpace() / 1e9), String.format(T.lokal(), "Not enough storage: %.1f GB free space is needed for the Windows file, %.1f GB is available.", perlu / 1e9, d.getUsableSpace() / 1e9));
            WifiManager w = getApplicationContext().getSystemService(WifiManager.class); wifi = w.createWifiLock(WifiManager.WIFI_MODE_FULL_HIGH_PERF, "winysl"); wifi.acquire(); String l = T.t("Mengunduh Windows 11 dari Microsoft", "Downloading Windows 11 from Microsoft");
            Unduh.ambil(d, (s, v) -> { if (berhenti) throw new InterruptedException(); langkah(j, l, (double) s / Unduh.PANJANG, String.format(T.lokal(), T.t("%.2f dari %.2f GB", "%.2f of %.2f GB"), s / 1e9, Unduh.PANJANG / 1e9) + (v > 0 ? String.format(T.lokal(), ", %.1f MB/s, ", v / 1e6) + sisa((Unduh.PANJANG - s) / v) : T.t(", menyambung lagi", ", reconnecting"))); });
        }
        Unduh.periksa(d, (s, v) -> { if (berhenti) throw new InterruptedException(); langkah(j, periksa, (double) s / Unduh.PANJANG, ""); }); return Unduh.berkas(d).getPath();
    }

    private void mesin(String perintah) throws Salah, IOException, InterruptedException {
        File s = status(this), b = new File(s.getPath() + ".batal"); Akar.hapus(s); Akar.hapus(b); if (!s.createNewFile()) throw new IOException(s.getPath()); tandaBatal = b; if (berhenti) throw new InterruptedException();
        Akar.Hasil h = Akar.jalankan(perintah, 60); if (h.kode != 0 || !h.keluar.contains("pid=")) { if (h.kode < 0) throw tanpaRoot(); throw new Salah("Mesin pemasangnya tidak bisa dijalankan: " + h.keluar.trim(), "The installer engine could not be started: " + h.keluar.trim()); }
    }

    static Map<String, String> bacaStatus(File s) { try { return Akar.pilah(new String(Files.readAllBytes(s.toPath()), StandardCharsets.UTF_8)); } catch (IOException e) { return Akar.pilah(""); } }
    private static double angka(Map<String, String> m, String k) { try { return Double.parseDouble(m.getOrDefault(k, "0")); } catch (NumberFormatException e) { return 0; } }

    private void pantau(String j) throws Salah, InterruptedException {
        File s = status(this); if (tandaBatal == null) tandaBatal = new File(s.getPath() + ".batal"); String detak = "", lalu = ""; long hidup = System.nanoTime(), mulai = hidup; double awal = 0;
        while (true) {
            Map<String, String> m = bacaStatus(s); String l = m.getOrDefault("langkah", "siap"), d = m.getOrDefault("detak", ""); long t = System.nanoTime(); if (!d.equals(detak)) { detak = d; hidup = t; } if (t - hidup > 45_000_000_000L) throw new Salah("Mesin pemasangnya berhenti mendadak. Restart HP lalu coba lagi.", "The installer engine stopped unexpectedly. Restart the phone and try again.");
            if (l.equals("selesai")) return; if (l.equals("gagal")) throw pesan(m.getOrDefault("sebab", ""), m.getOrDefault("rinci", "")); double a = angka(m, "sudah"), n = angka(m, "total"); if (!l.equals(lalu)) { lalu = l; mulai = t; awal = a; }
            double lama = (t - mulai) / 1e9, laju = (a - awal) / Math.max(lama, 0.5); String r = ""; boolean gb = l.equals("pasang") || l.equals("periksa"); if (gb && n > 0) r = String.format(T.lokal(), T.t("%.1f dari %.1f GB", "%.1f of %.1f GB"), a / 1e9, n / 1e9); if (n > 0 && laju > 0 && lama > 4) r += (r.isEmpty() ? "" : ", ") + sisa((n - a) / laju);
            langkah(j, berhenti ? T.t("Membatalkan", "Cancelling") : nama(l), n > 0 && !berhenti ? Math.min(a / n, 1) : -1, r); Thread.sleep(400);
        }
    }
    private static String nama(String l) {
        switch (l) {
            case "hapus": case "format": return T.t("Menyiapkan kartu", "Preparing the card"); case "uji": return T.t("Menguji kartu", "Testing the card"); case "berkas": return T.t("Membuat berkas dan folder Windows", "Creating the Windows files and folders"); case "pasang": return T.t("Memasang Windows", "Installing Windows"); case "setel": return T.t("Menyetel untuk Redmi S2", "Configuring for the Redmi S2");
            case "siram": return T.t("Menyelesaikan penulisan", "Finishing the writes"); case "periksa": return T.t("Membaca ulang kartu", "Reading the card back"); case "tutup": return T.t("Menulis tabel partisi", "Writing the partition table"); case "driver": return T.t("Mengganti driver di kartu", "Replacing the drivers on the card"); default: return T.t("Menyiapkan", "Preparing");
        }
    }
    private static Salah pesan(String s, String r) throws InterruptedException {
        Log.e("winysl", s + ": " + r); String e = r.isEmpty() || r.equals("-") ? "" : " (" + r + ")";
        switch (s) {
            case "batal": throw new InterruptedException(); case "kartu-hilang": return new Salah("Kartu SD-nya tidak terbaca lagi. Lepas, pasang kembali, lalu coba lagi.", "The SD card can no longer be read. Take it out, insert it again and retry."); case "kartu-internal": return new Salah("Kartu ini dipakai Android sebagai memori internal. Jadikan penyimpanan portabel dulu di Setelan, lalu coba lagi.", "Android uses this card as internal storage. Change it to portable storage in Settings first, then try again.");
            case "kartu-dipakai": return new Salah("Kartunya masih dipakai aplikasi lain. Restart HP lalu coba lagi.", "The card is still in use by another app. Restart the phone and try again."); case "kartu-terkunci": return new Salah("Kartu ini hanya bisa dibaca. Biasanya itu tanda kartunya rusak.", "This card is read-only. That usually means it is worn out."); case "kartu-kecil": return new Salah("Kartunya terlalu kecil. Pakai kartu 32 GB atau lebih.", "The card is too small. Use a card of 32 GB or more.");
            case "kartu-palsu": { String g; try { g = String.format(T.lokal(), "%.1f GB", Long.parseLong(r.trim()) / 1e9); } catch (NumberFormatException x) { g = "?"; }
                return new Salah("Kartu ini palsu atau rusak: yang benar-benar menyimpan data hanya sekitar " + g + ", sisanya hilang. Windows tidak bisa dipasang di sini. Pakai kartu asli 32 GB atau lebih.", "This card is fake or damaged: only about " + g + " of it really stores data, the rest is lost. Windows cannot be installed on it. Use a genuine card of 32 GB or more."); }
            case "kartu-rusak": return new Salah("Kartu ini tidak menyimpan data dengan benar. Kemungkinan rusak atau palsu, pakai kartu lain." + e, "This card does not store data correctly. It is probably damaged or fake, use another card." + e); case "esd": return new Salah("Berkas Windows rusak, belum lengkap, atau versinya tidak bisa dipakai. Unduh ulang berkasnya, lalu buat kartunya lagi." + e, "The Windows file is damaged, incomplete or a version that cannot be used. Download it again, then create the card again." + e); case "esd-di-kartu": return new Salah("Berkas Windows-nya ada di kartu SD yang akan dihapus. Pindahkan dulu ke memori HP, lalu pilih lagi.", "The Windows file is on the SD card that is about to be erased. Move it to the phone's storage first, then choose it again."); case "tanpa-windows": return new Salah("Di kartu ini tidak ada Windows. Buat kartunya dulu.", "There is no Windows on this card. Create the card first.");
            case "belum-ditutup": return new Salah("Windows di kartu ini belum dimatikan dengan benar. Nyalakan Windows, pilih Shut down, lalu coba lagi.", "The Windows on this card was not shut down properly. Start Windows, choose Shut down, then try again."); case "bukan-arm64": return new Salah("Windows di kartu ini bukan ARM64.", "The Windows on this card is not ARM64."); case "tulis": case "baca": return new Salah("Kartunya gagal dibaca atau ditulis. Coba lagi, atau pakai kartu lain." + e, "Reading or writing the card failed. Try again, or use another card." + e);
            default: return new Salah("Pemasangan gagal di langkah \"" + s + "\"" + e + ".", "The installation failed at step \"" + s + "\"" + e + ".");
        }
    }
}
