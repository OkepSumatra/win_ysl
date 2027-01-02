package io.github.okepsumatra.winysl;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.res.ColorStateList;
import android.net.ConnectivityManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.text.InputFilter;
import android.text.InputType;
import android.util.Log;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.Spinner;
import android.widget.TextView;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/** Satu layar: keadaan HP, menu di partisi boot, kartu SD Windows, dan kemajuan pekerjaan yang sedang berjalan. */
public final class Utama extends Activity {
    private static final String SITUS = "https://github.com/OkepSumatra/win_ysl";
    private final Handler h = new Handler(Looper.getMainLooper()); private Rupa r; private LinearLayout isi; private volatile boolean memeriksa; private boolean tampak; private int nomor = -1;
    /* hasil pemeriksaan terakhir; null = belum tahu */
    private Map<String, String> info; private String galatRoot, galatBoot, bahasaTampil = ""; private Boolean adaMenu, menuBaru;
    private TextView judulKerja, langkah, rinci; private ProgressBar bar; private Button batal; private String gambarTerakhir = "";

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b); r = new Rupa(this); String bhs = getPreferences(MODE_PRIVATE).getString("bahasa", null); if (bhs != null) T.id = bhs.equals("id"); ScrollView s = new ScrollView(this); s.setFillViewport(true); isi = r.tegak(); isi.setPadding(r.dp(18), r.dp(22), r.dp(18), r.dp(28)); s.addView(isi); s.setFitsSystemWindows(true); setContentView(s);
        Map<String, String> m = Layanan.bacaStatus(Layanan.status(this)); String l = m.getOrDefault("langkah", ""); if (Layanan.K.kerja == null && !l.isEmpty() && !l.equals("selesai") && !l.equals("gagal") && System.currentTimeMillis() - Layanan.status(this).lastModified() < 10000) Layanan.mulai(this, l.equals("driver") ? "ikuti-driver" : "ikuti-kartu", null);      /* mesinnya masih bekerja walau aplikasinya sempat ditutup */
    }
    @Override protected void onStart() { super.onStart(); tampak = true; nomor = -1; h.post(detak); }
    @Override protected void onStop() { super.onStop(); tampak = false; h.removeCallbacks(detak); }

    private final Runnable detak = new Runnable() { @Override public void run() { if (!tampak) return; if (Layanan.K.kerja == null && nomor != Layanan.K.nomor && !memeriksa) { nomor = Layanan.K.nomor; periksa(); } gambar(); h.postDelayed(this, 300); } };

    /** Membaca keadaan HP di belakang layar; tidak menulis apa pun. */
    private void periksa() {
        memeriksa = true; gambarTerakhir = "";
        new Thread(() -> {
            Map<String, String> i = null; String root = null, boot = null; Boolean ada = null, baru = null;
            try {
                i = Akar.info(this); if (i == null) root = T.t("Aplikasi ini butuh akses root. Izinkan \"Windows Redmi S2\" di Magisk, KernelSU atau APatch, lalu ketuk Coba lagi.", "This app needs root access. Allow \"Windows Redmi S2\" in Magisk, KernelSU or APatch, then tap Try again.");
                else if (ysl(i)) { final Map<String, String> k = i; h.post(() -> { info = k; galatRoot = null; }); String p = i.get("boot"); if (p == null) boot = T.t("Partisi boot tidak ditemukan.", "The boot partition was not found."); else { try { Citra c = Layanan.bacaBoot(this, p); ada = c.adaMenu; baru = c.menuBaru; } finally { Akar.hapus(Layanan.berkasBoot(this)); } } }
            } catch (Salah e) { boot = e.getMessage(); } catch (Exception | OutOfMemoryError e) { Log.e("winysl", "periksa", e); boot = String.valueOf(e.getMessage()); }
            final Map<String, String> k = i; final String kr = root, kb = boot; final Boolean ka = ada, kn = baru; h.post(() -> { info = k; galatRoot = kr; galatBoot = kb; adaMenu = ka; menuBaru = kn; memeriksa = false; gambarTerakhir = ""; gambar(); });
        }, "periksa").start();
    }
    private static boolean ysl(Map<String, String> i) { for (String s : (i.getOrDefault("perangkat", "") + "," + Build.DEVICE).toLowerCase(Locale.ROOT).split(",")) if (s.trim().equals("ysl")) return true; return false; }
    private static String kartuApa(Map<String, String> i) { String n = i.getOrDefault("nama", ""); return (n.isEmpty() ? T.t("Kartu SD", "SD card") : n) + ", " + gb(i); }
    private static String gb(Map<String, String> i) { try { return String.format(T.lokal(), "%.1f GB", Long.parseLong(i.getOrDefault("ukuran", "0")) / 1e9); } catch (NumberFormatException e) { return "?"; } }

    /* ---- tampilan ---- */
    private void gambar() {
        Layanan.Keadaan k = Layanan.K; String kunci = k.kerja + "|" + k.nomor + "|" + memeriksa + "|" + info + "|" + galatRoot + "|" + galatBoot + "|" + adaMenu + "|" + menuBaru + "|" + T.id + "|" + Unduh.sebagian(getFilesDir()) / (100 << 20);
        if (k.kerja != null && kunci.startsWith(k.kerja) && gambarTerakhir.startsWith(k.kerja + "|") && langkah != null) { kemajuan(); return; } if (kunci.equals(gambarTerakhir)) return; gambarTerakhir = kunci; isi.removeAllViews(); langkah = null; kepala();
        if (k.kerja != null) { kartuKerja(); return; } if (k.selesai != null || k.galat != null) kartuHasil(k);
        if (galatRoot != null) { kartuPesan(T.t("Butuh root", "Root needed"), galatRoot, T.t("Coba lagi", "Try again"), v -> { galatRoot = null; info = null; periksa(); }); return; }
        if (info == null) { LinearLayout c = r.kartu(); c.addView(baris(T.t("Memeriksa HP. Kalau muncul permintaan root, izinkan.", "Checking the phone. If a root request appears, allow it."))); isi.addView(c, r.lebar(16)); return; }
        if (!ysl(info)) { kartuPesan(T.t("Bukan Redmi S2", "Not a Redmi S2"), T.t("Aplikasi ini hanya untuk Redmi S2 / Redmi Y2 (ysl). HP ini: ", "This app is only for the Redmi S2 / Redmi Y2 (ysl). This phone: ") + Build.DEVICE + ".", null, null); return; }
        kartuMenu(); kartuSd(); kartuBerkas(); kaki();
    }

    private void kepala() {
        LinearLayout b = new LinearLayout(this); b.setGravity(Gravity.CENTER_VERTICAL); TextView j = r.tulisan(24, r.teks, true); j.setText(T.t("Windows di Redmi S2", "Windows on the Redmi S2")); b.addView(j, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        TextView bhs = r.tulisan(14, r.aksen, true); bhs.setText(T.id ? "English" : "Indonesia"); bhs.setPadding(r.dp(10), r.dp(12), r.dp(2), r.dp(12)); bhs.setOnClickListener(v -> { T.id = !T.id; getPreferences(MODE_PRIVATE).edit().putString("bahasa", T.id ? "id" : "en").apply(); gambarTerakhir = ""; if (Layanan.K.kerja == null) { Layanan.K.selesai = null; Layanan.K.galat = null; periksa(); } gambar(); }); b.addView(bhs); isi.addView(b, r.lebar(0));
        TextView t = r.tulisan(15, r.redup, false); t.setText(T.t("Pilih Android atau Windows 11 setiap kali HP menyala. Windows ada di kartu SD, data Android tidak diubah.", "Choose Android or Windows 11 every time the phone starts. Windows lives on the SD card, your Android data is not touched.")); isi.addView(t, r.lebar(4));
    }
    private View baris(String s) { LinearLayout b = new LinearLayout(this); b.setGravity(Gravity.CENTER_VERTICAL); ProgressBar p = new ProgressBar(this); p.setIndeterminateTintList(ColorStateList.valueOf(r.aksen)); LinearLayout.LayoutParams l = new LinearLayout.LayoutParams(r.dp(24), r.dp(24)); l.setMarginEnd(r.dp(14)); b.addView(p, l); TextView t = r.tulisan(15, r.teks, false); t.setText(s); b.addView(t, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1)); return b; }

    /** Judul, titik keadaan, penjelasan. */
    private LinearLayout kartu(String judul, int warna, String keadaan, String jelas) {
        LinearLayout c = r.kartu(); TextView j = r.tulisan(18, r.teks, true); j.setText(judul); c.addView(j, r.lebar(0)); LinearLayout b = new LinearLayout(this); b.addView(r.titik(warna)); TextView k = r.tulisan(15, r.teks, false); k.setText(keadaan); b.addView(k, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1)); c.addView(b, r.lebar(8)); if (jelas != null) { TextView t = r.tulisan(14, r.redup, false); t.setText(jelas); c.addView(t, r.lebar(6)); } isi.addView(c, r.lebar(16)); return c;
    }
    private void tombol(LinearLayout c, boolean utama, String s, View.OnClickListener k) { Button b = r.tombol(utama, k); b.setText(s); c.addView(b, r.lebar(utama ? 16 : 8)); }
    private void kartuPesan(String judul, String s, String t, View.OnClickListener k) { LinearLayout c = r.kartu(); TextView j = r.tulisan(18, r.teks, true); j.setText(judul); c.addView(j, r.lebar(0)); TextView p = r.tulisan(15, r.redup, false); p.setText(s); c.addView(p, r.lebar(6)); if (t != null) tombol(c, true, t, k); isi.addView(c, r.lebar(16)); }

    private void kartuHasil(Layanan.Keadaan k) {
        boolean baik = k.galat == null; LinearLayout c = kartu(baik ? T.t("Selesai", "Done") : T.t("Tidak selesai", "Not finished"), baik ? r.hijau : r.merah, baik ? k.selesai : k.galat, null);
        if (baik && info != null && "1".equals(info.get("windows")) && Boolean.TRUE.equals(menuBaru)) tombol(c, true, T.t("Restart sekarang", "Restart now"), v -> restart()); if (!baik) tombol(c, false, T.t("Kirim catatan", "Send the log"), v -> kirimCatatan(k.galat)); tombol(c, false, T.t("Tutup", "Dismiss"), v -> { k.selesai = null; k.galat = null; gambarTerakhir = ""; gambar(); });
    }

    /** Catatan mesin pemasang, untuk dikirim ke yang membantu. Isinya: HP, kartu, versi Windows, dan langkah yang gagal; tidak ada nama akun atau berkas pribadi. */
    private void kirimCatatan(String galat) {
        new Thread(() -> {
            String t; try { String f = Akar.kutip(Layanan.status(this).getPath() + ".catatan"); t = Akar.jalankan("uname -r; getprop ro.build.display.id; grep MemTotal /proc/meminfo; " + Akar.mesin(this) + " info; echo; ls -la " + f + "; tail -c 50000 " + f, 30).keluar; } catch (InterruptedException e) { return; }
            String versi = "?"; try { versi = getPackageManager().getPackageInfo(getPackageName(), 0).versionName; } catch (PackageManager.NameNotFoundException ignored) { }
            final String isi = "WindowsRedmiS2 " + versi + ", " + Build.DEVICE + ", Android " + Build.VERSION.RELEASE + "\n" + galat + "\n\n" + t;
            h.post(() -> { if (!isFinishing()) startActivity(Intent.createChooser(new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_SUBJECT, "WindowsRedmiS2").putExtra(Intent.EXTRA_TEXT, isi), T.t("Kirim catatan", "Send the log"))); });
        }).start();
    }

    private void kartuKerja() {
        Layanan.Keadaan k = Layanan.K; LinearLayout c = r.kartu(); judulKerja = r.tulisan(18, r.teks, true); c.addView(judulKerja, r.lebar(0)); langkah = r.tulisan(15, r.teks, false); c.addView(langkah, r.lebar(12)); bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal); bar.setMax(1000); bar.setProgressTintList(ColorStateList.valueOf(r.aksen)); bar.setIndeterminateTintList(ColorStateList.valueOf(r.aksen)); c.addView(bar, r.lebar(8)); rinci = r.tulisan(14, r.redup, false); c.addView(rinci, r.lebar(4));
        boolean lama = k.kerja.contains("kartu"); if (lama) { TextView t = r.tulisan(14, r.redup, false); t.setText(T.t("Aplikasi ini boleh ditutup, pekerjaannya tetap jalan. Jangan lepas kartunya, dan sebaiknya HP dicas.", "You can close this app, the work continues. Do not remove the card, and keep the phone charging.")); c.addView(t, r.lebar(14)); }
        batal = r.tombol(false, v -> { batal.setEnabled(false); Layanan.batalkan(); }); batal.setText(T.t("Batalkan", "Cancel")); c.addView(batal, r.lebar(16)); isi.addView(c, r.lebar(16)); kemajuan();
    }
    private void kemajuan() { Layanan.Keadaan k = Layanan.K; judulKerja.setText(k.judul.isEmpty() ? T.t("Menyiapkan", "Preparing") : k.judul); langkah.setText(k.langkah + (k.porsi >= 0 ? String.format(T.lokal(), " %.0f%%", Math.floor(k.porsi * 100)) : "")); bar.setIndeterminate(k.porsi < 0); if (k.porsi >= 0) bar.setProgress((int) (k.porsi * 1000)); rinci.setText(k.rinci); batal.setVisibility(k.bisaBatal ? View.VISIBLE : View.GONE); }

    private void kartuMenu() {
        String j = T.t("Menu Android / Windows", "Android / Windows menu");
        if (galatBoot != null) { LinearLayout c = kartu(j, r.merah, galatBoot, null); tombol(c, false, T.t("Periksa lagi", "Check again"), v -> { galatBoot = null; periksa(); }); return; } if (adaMenu == null) { LinearLayout c = r.kartu(); TextView t = r.tulisan(18, r.teks, true); t.setText(j); c.addView(t, r.lebar(0)); View b = baris(T.t("Memeriksa partisi boot", "Checking the boot partition")); c.addView(b, r.lebar(10)); isi.addView(c, r.lebar(16)); return; }
        if (!adaMenu) { LinearLayout c = kartu(j, r.redup, T.t("Belum dipasang", "Not installed"), T.t("Menunya ditambahkan ke partisi boot. ROM, kernel, dan root tetap sama.", "The menu is added to the boot partition. Your ROM, kernel and root stay as they are.")); tombol(c, true, T.t("Pasang menu", "Install the menu"), v -> tanyaMenu()); return; }
        LinearLayout c = kartu(j, menuBaru ? r.hijau : r.kuning, menuBaru ? T.t("Terpasang", "Installed") : T.t("Terpasang, tetapi versinya lama", "Installed, but an older version"), menuBaru ? "1".equals(info.get("windows")) ? null : T.t("Menu ini hanya pembukanya. Windows ada di kartu SD, jadi buat dulu kartunya di bawah sebelum memilih Windows.", "The menu only opens Windows. Windows itself lives on the SD card, so create the card below before you choose Windows.") : T.t("Kartu Windows buatan versi ini butuh menu yang baru, supaya suara, Wi-Fi, dan GPU jalan.", "Windows cards made by this version need the new menu for sound, Wi-Fi and the GPU."));
        if (!menuBaru) tombol(c, true, T.t("Perbarui menu", "Update the menu"), v -> tanyaMenu()); tombol(c, false, T.t("Lepas menu", "Remove the menu"), v -> tanya(T.t("Lepas menu?", "Remove the menu?"), T.t("HP akan langsung masuk Android lagi. Kartu SD Windows tidak diubah.", "The phone will go straight to Android again. The Windows SD card is not changed."), T.t("Lepas", "Remove"), () -> mulai("lepas", null)));
    }
    private void tanyaMenu() { tanya(T.t("Tulis partisi boot?", "Write the boot partition?"), adaMenu ? T.t("Menu lama diganti dengan yang baru. Kernel, ramdisk, dan root tidak berubah.", "The old menu is replaced with the new one. Kernel, ramdisk and root do not change.") : T.t("Salinan boot.img yang sekarang disimpan dulu di Download/WindowsRedmiS2. Menunya bisa dilepas lagi kapan saja dari sini.", "A copy of the current boot.img is first saved in Download/WindowsRedmiS2. The menu can be removed here at any time."), adaMenu ? T.t("Perbarui", "Update") : T.t("Pasang", "Install"), () -> mulai("pasang", null)); }

    private void kartuSd() {
        String j = T.t("Kartu SD Windows", "Windows SD card"), nama = info.get("kartu"); if (nama == null) { LinearLayout c = kartu(j, r.redup, T.t("Belum ada kartu SD di HP", "There is no SD card in the phone"), T.t("Pakai kartu 32 GB atau lebih. Makin cepat kartunya, makin lancar Windows-nya.", "Use a card of 32 GB or more. The faster the card, the smoother Windows runs.")); tombol(c, false, T.t("Periksa lagi", "Check again"), v -> periksa()); return; }
        String k = kartuApa(info); long n = Long.parseLong(info.getOrDefault("ukuran", "0")); if (n < 29_000_000_000L) { kartu(j, r.merah, k, T.t("Kartunya terlalu kecil. Butuh 32 GB atau lebih.", "The card is too small. 32 GB or more is needed.")); return; }
        boolean ada = "1".equals(info.get("windows")); LinearLayout c = kartu(j, ada ? r.hijau : r.redup, k + (ada ? T.t(", sudah berisi Windows", ", holds Windows") : T.t(", belum berisi Windows", ", no Windows yet")), ada ? null : T.t("Windows 11 diunduh dari Microsoft (3,9 GB), lalu dipasang ke kartu lengkap dengan driver. Biasanya 15 sampai 40 menit sesudah unduhan selesai.", "Windows 11 is downloaded from Microsoft (3.9 GB) and installed on the card with all drivers. Usually 15 to 40 minutes after the download."));
        if ("1".equals(info.get("aneh"))) { TextView w = r.tulisan(14, r.kuning, false); w.setText(T.t("Nama kartu ini tidak terbaca wajar, sering itu tanda kartu palsu. Kartunya diuji dulu sebelum Windows dipasang.", "The name of this card is garbled, which is often a sign of a fake card. It is tested before Windows is installed.")); c.addView(w, r.lebar(6)); }
        tombol(c, !ada, ada ? T.t("Buat ulang kartunya", "Create the card again") : T.t("Buat kartu Windows", "Create the Windows card"), v -> tanyaKartu(k, null)); tombol(c, false, T.t("Pakai berkas .esd sendiri", "Use your own .esd file"), v -> pilihEsd()); if (ada) tombol(c, false, T.t("Ganti driver saja", "Replace the drivers only"), v -> tanyaDriver());
    }

    private CheckBox pilihanGpu(LinearLayout l, boolean ya) {
        CheckBox g = r.centang(T.t("Pasang driver GPU (percobaan)", "Install the GPU driver (experimental)"), ya); l.addView(g, r.lebar(12)); TextView t = r.tulisan(14, r.redup, false);
        t.setText(T.t("Tampilan, video, dan program 3D memakai Adreno 506. Butuh menu versi ini. Kalau gagal dua kali, Windows kembali ke driver layar bawaannya.", "The desktop, video and 3D programs use the Adreno 506. Needs this version of the menu. If it fails twice, Windows goes back to its own display driver.")); l.addView(t, r.lebar(0)); return g;
    }
    private void tanyaDriver() {
        boolean ada = "1".equals(info.get("gpu")); LinearLayout l = r.tegak(); l.setPadding(r.dp(24), r.dp(10), r.dp(24), 0); TextView t = r.tulisan(15, r.teks, false); t.setText(T.t("Driver Redmi S2 di kartu ini diganti dengan versi di aplikasi. Data dan program di Windows tetap ada. Matikan Windows dengan Shut down dulu sebelumnya.", "The Redmi S2 drivers on this card are replaced with the ones in this app. Your Windows data and programs stay. Shut Windows down properly first.")); l.addView(t); CheckBox g = pilihanGpu(l, ada);
        if (ada) { TextView w = r.tulisan(14, r.kuning, false); w.setText(T.t("Driver GPU akan dilepas dari Windows di kartu ini.", "The GPU driver will be removed from the Windows on this card.")); w.setVisibility(View.GONE); l.addView(w, r.lebar(8)); g.setOnCheckedChangeListener((v, ya) -> w.setVisibility(ya ? View.GONE : View.VISIBLE)); }
        ScrollView s = new ScrollView(this); s.addView(l); new AlertDialog.Builder(this).setTitle(T.t("Ganti driver?", "Replace the drivers?")).setView(s).setNegativeButton(T.t("Batal", "Cancel"), null).setPositiveButton(T.t("Ganti", "Replace"), (d, w) -> mulai("driver", null, null, Esd.BAWAAN, g.isChecked())).show();
    }

    /* ---- Windows ARM64 yang diunduh pemakai sendiri ---- */
    private static final int PILIH_ESD = 2;
    private void pilihEsd() {
        try { startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*").putExtra(Intent.EXTRA_LOCAL_ONLY, true), PILIH_ESD); }
        catch (ActivityNotFoundException e) { kabari(T.t("Tidak ada pemilih berkas", "No file picker"), T.t("HP ini tidak punya aplikasi pemilih berkas bawaan Android.", "This phone has no Android file picker.")); }
    }
    @Override protected void onActivityResult(int minta, int hasil, Intent d) { super.onActivityResult(minta, hasil, d); if (minta == PILIH_ESD && hasil == RESULT_OK && d != null && d.getData() != null) periksaEsd(d.getData()); }
    private void kabari(String judul, String s) { new AlertDialog.Builder(this).setTitle(judul).setMessage(s).setPositiveButton(T.t("Tutup", "Close"), null).show(); }
    private void periksaEsd(Uri u) {
        LinearLayout l = r.tegak(); l.setPadding(r.dp(24), r.dp(20), r.dp(24), r.dp(20)); l.addView(baris(T.t("Memeriksa berkas Windows", "Checking the Windows file"))); AlertDialog t = new AlertDialog.Builder(this).setView(l).setCancelable(false).show();
        new Thread(() -> {
            Esd e = null; String galat = null, kartu = null;
            try { e = Esd.baca(this, u); Map<String, String> i = Akar.info(this); if (i != null && i.get("kartu") != null) kartu = kartuApa(i); } catch (Salah x) { galat = x.getMessage(); } catch (InterruptedException x) { galat = T.t("Dibatalkan.", "Cancelled."); }
            final Esd f = e; final String g = galat, k = kartu; h.post(() -> { if (isFinishing() || isDestroyed()) return; t.dismiss(); if (f == null) kabari(T.t("Berkas ini tidak bisa dipakai", "This file cannot be used"), g); else if (k == null) kabari(T.t("Belum ada kartu SD di HP", "There is no SD card in the phone"), T.t("Pasang kartu 32 GB atau lebih, lalu pilih berkasnya lagi.", "Insert a card of 32 GB or more, then choose the file again.")); else tanyaKartu(k, f); });
        }, "esd").start();
    }

    /** esd null = Windows yang diunduh aplikasi ini. */
    private void tanyaKartu(String k, Esd esd) {
        LinearLayout l = r.tegak(); l.setPadding(r.dp(24), r.dp(10), r.dp(24), 0); TextView t = r.tulisan(15, r.teks, false); boolean seluler = getSystemService(ConnectivityManager.class).isActiveNetworkMetered(), perlu = esd == null && !Unduh.siap(getFilesDir()); int[] pilih = {0};
        t.setText(T.t("Semua isi kartu " + k + " akan DIHAPUS dan tidak bisa dikembalikan.", "Everything on the card " + k + " will be ERASED and cannot be recovered.") + (perlu && seluler ? T.t("\n\nHP sedang memakai internet berbayar. Unduhannya 3,9 GB.", "\n\nThe phone is on a metered connection. The download is 3.9 GB.") : "")); l.addView(t);
        if (esd != null) {
            TextView w = r.tulisan(15, r.teks, false), c = r.tulisan(14, r.kuning, false); List<String> n = new ArrayList<>(); for (Esd.Edisi x : esd.edisi) n.add(x.nama); for (int i = 0; i < esd.edisi.size(); i++) if (esd.edisi.get(i).edisi.equals("Professional")) { pilih[0] = i; break; }
            Runnable isikan = () -> { Esd.Edisi x = esd.edisi.get(pilih[0]); w.setText(x.nama + ", ARM64, " + x.versi() + ", " + x.bahasa + "\n" + esd.nama); c.setText(T.t("Versi ini belum pernah dicoba di Redmi S2, jadi belum tentu jalan. Yang sudah terbukti: Windows 11 Pro 22000.318.", "This version has never been tried on the Redmi S2, so it may not work. Proven so far: Windows 11 Pro 22000.318.")); c.setVisibility(x.diuji() ? View.GONE : View.VISIBLE); }; isikan.run(); l.addView(w, r.lebar(14));
            if (n.size() > 1) {
                Spinner s = new Spinner(this); ArrayAdapter<String> a = new ArrayAdapter<>(this, android.R.layout.simple_spinner_item, n); a.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item); s.setAdapter(a); s.setSelection(pilih[0]); s.setMinimumHeight(r.dp(48)); l.addView(s, r.lebar(4));
                s.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() { @Override public void onItemSelected(AdapterView<?> p, View v, int i, long id) { pilih[0] = i; isikan.run(); } @Override public void onNothingSelected(AdapterView<?> p) { } });
            }
            l.addView(c, r.lebar(8));
        }
        TextView q = r.tulisan(14, r.redup, false); q.setText(T.t("Nama akun di Windows", "Account name in Windows")); l.addView(q, r.lebar(16));
        EditText e = new EditText(this); e.setText(getPreferences(MODE_PRIVATE).getString("nama", "Redmi")); e.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS); e.setSingleLine(true); e.setFilters(new InputFilter[] {new InputFilter.LengthFilter(20)}); e.setTextColor(r.teks); e.setMinHeight(r.dp(48)); l.addView(e, r.lebar(0)); CheckBox g = pilihanGpu(l, false);
        ScrollView gulung = new ScrollView(this); gulung.addView(l); AlertDialog d = new AlertDialog.Builder(this).setTitle(T.t("Buat kartu Windows?", "Create the Windows card?")).setView(gulung).setNegativeButton(T.t("Batal", "Cancel"), null).setPositiveButton(T.t("Hapus dan buat", "Erase and create"), null).show(); d.getButton(AlertDialog.BUTTON_POSITIVE).setTextColor(r.merah);
        d.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v -> { String n = e.getText().toString().trim(); if (!Siapkan.namaSah(n)) { e.setError(T.t("Hanya huruf, angka, spasi, garis bawah, dan tanda hubung.", "Only letters, digits, spaces, underscores and hyphens.")); return; } getPreferences(MODE_PRIVATE).edit().putString("nama", n).apply(); d.dismiss(); mulai("kartu", n, esd == null ? null : esd.jalur, esd == null ? Esd.BAWAAN : esd.edisi.get(pilih[0]), g.isChecked()); });
    }

    private void kartuBerkas() {
        long n = Unduh.sebagian(getFilesDir()); if (n < 1 << 20) return; boolean siap = n == Unduh.PANJANG; LinearLayout c = kartu(T.t("Berkas Windows", "Windows file"), siap ? r.hijau : r.kuning, String.format(T.lokal(), siap ? T.t("%.1f GB tersimpan di HP", "%.1f GB stored on the phone") : T.t("%.1f GB sudah diunduh, belum selesai", "%.1f GB downloaded, not finished"), n / 1e9), T.t("Hanya dipakai saat membuat kartu. Boleh dihapus kalau kartunya sudah jadi.", "Only used when creating the card. You can delete it once the card is done.")); tombol(c, false, T.t("Hapus berkasnya", "Delete the file"), v -> { Unduh.hapus(getFilesDir()); gambarTerakhir = ""; gambar(); });
    }

    private void kaki() {
        if ("1".equals(info.get("windows")) && Boolean.TRUE.equals(menuBaru) && Layanan.K.selesai == null) { LinearLayout c = kartu(T.t("Masuk ke Windows", "Start Windows"), r.hijau, T.t("Semua sudah siap", "Everything is ready"), T.t("Restart HP, lalu pilih Windows dengan tombol volume dan tekan power.", "Restart the phone, then choose Windows with the volume buttons and press power.")); tombol(c, true, T.t("Restart sekarang", "Restart now"), v -> restart()); }
        TextView t = r.tulisan(13, r.redup, false); t.setGravity(Gravity.CENTER); t.setPadding(0, r.dp(14), 0, r.dp(14)); String v; try { v = getPackageManager().getPackageInfo(getPackageName(), 0).versionName; } catch (PackageManager.NameNotFoundException e) { v = "?"; } t.setText(T.t("Versi ", "Version ") + v + "  ·  " + T.t("Petunjuk dan kode sumber", "Help and source code")); t.setOnClickListener(x -> { try { startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(SITUS))); } catch (android.content.ActivityNotFoundException e) { Log.i("winysl", SITUS); } }); isi.addView(t, r.lebar(10));
    }

    private void tanya(String judul, String s, String ya, Runnable k) { new AlertDialog.Builder(this).setTitle(judul).setMessage(s).setNegativeButton(T.t("Batal", "Cancel"), null).setPositiveButton(ya, (d, w) -> k.run()).show(); }
    private void restart() { tanya(T.t("Restart HP?", "Restart the phone?"), T.t("Di menu yang muncul, pilih Windows atau Android.", "Choose Windows or Android in the menu that appears."), T.t("Restart", "Restart"), () -> new Thread(() -> { try { Akar.jalankan("sync; svc power reboot || reboot", 20); } catch (InterruptedException ignored) { } }).start()); }
    private void mulai(String kerja, String nama) { mulai(kerja, nama, null, Esd.BAWAAN, false); }
    private void mulai(String kerja, String nama, String esd, Esd.Edisi w, boolean gpu) {
        if (Layanan.K.kerja != null) return; if (kerja.equals("kartu") && Build.VERSION.SDK_INT >= 33 && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) requestPermissions(new String[] {Manifest.permission.POST_NOTIFICATIONS}, 1); gambarTerakhir = ""; Layanan.mulai(this, kerja, nama, esd, w, gpu);
    }
}
