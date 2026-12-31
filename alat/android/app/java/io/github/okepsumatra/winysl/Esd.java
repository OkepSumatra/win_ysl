package io.github.okepsumatra.winysl;

import android.content.Context;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.system.ErrnoException;
import android.system.Os;
import java.io.IOException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Map;

/** Berkas Windows ARM64 (.esd atau .wim) yang diunduh pemakai sendiri: letaknya untuk root, dan Windows apa saja yang ada di dalamnya. Berkasnya dibaca di tempat, tidak disalin. */
final class Esd {
    /** Satu Windows di dalam berkas. */
    static final class Edisi {
        final int gambar, build; final String edisi, sp, bahasa, nama;
        Edisi(int gambar, String edisi, int build, String sp, String bahasa, String nama) { this.gambar = gambar; this.edisi = edisi; this.build = build; this.sp = sp; this.bahasa = bahasaSah(bahasa); this.nama = nama.isEmpty() ? edisi : nama; }
        /** Satu-satunya yang sudah terbukti jalan di Redmi S2. */
        boolean diuji() { return build == 22000 && sp.equals("318") && edisi.equals("Professional"); }
        String versi() { return build + "." + sp; }
    }
    /** Yang diunduh aplikasi ini sendiri dari Microsoft. */
    static final Edisi BAWAAN = new Edisi(6, "Professional", 22000, "318", "en-US", "Windows 11 Pro");

    final String jalur, nama; final List<Edisi> edisi;
    private Esd(String jalur, List<Edisi> edisi) { this.jalur = jalur; this.nama = jalur.substring(jalur.lastIndexOf('/') + 1); this.edisi = edisi; }

    /** Kode bahasa Windows, misalnya en-US atau sr-Latn-RS; yang tidak dikenal dianggap en-US. */
    static String bahasaSah(String s) { return s.matches("[a-z]{2,3}(-[A-Z][a-z]{3})?-[A-Z]{2}") ? s : "en-US"; }

    /** Letak berkas menurut aplikasi biasa -> letak yang sama untuk root di luar ruang mount aplikasi. null = bukan berkas di HP ini. */
    static String jalurRoot(String j) {
        if (j == null || !j.startsWith("/") || j.startsWith("/dev/") || j.endsWith(" (deleted)")) return null;
        for (String a : new String[] {"/storage/emulated/", "/mnt/user/0/emulated/", "/mnt/pass_through/0/emulated/", "/mnt/runtime/full/emulated/", "/mnt/runtime/write/emulated/", "/mnt/runtime/read/emulated/", "/mnt/runtime/default/emulated/"}) if (j.startsWith(a)) return "/data/media/" + j.substring(a.length());
        for (String a : new String[] {"/storage/self/primary/", "/mnt/user/0/primary/"}) if (j.startsWith(a)) return "/data/media/0/" + j.substring(a.length());
        for (String a : new String[] {"/storage/", "/mnt/user/0/", "/mnt/pass_through/0/", "/mnt/runtime/full/", "/mnt/runtime/write/", "/mnt/runtime/read/", "/mnt/runtime/default/"}) if (j.startsWith(a) && j.indexOf('/', a.length()) > 0) return "/mnt/media_rw/" + j.substring(a.length());
        return j;
    }

    /** Jawaban "mesin esd" -> Windows yang bisa dipakai; kalau tidak ada, sebabnya. */
    static List<Edisi> pilah(Map<String, String> m) throws Salah {
        List<Edisi> l = new ArrayList<>(); List<String> sebab = new ArrayList<>(); String lama = "";
        for (int i = 1; i <= 99; i++) {
            String s = m.get("g" + i); if (s == null) continue; String[] b = s.split("\\|", -1); if (b.length != 6) continue; int build; try { build = Integer.parseInt(b[2]); } catch (NumberFormatException e) { build = 0; }
            if (b[0].equals("baik")) l.add(new Edisi(i, b[1], build, b[3], b[4], b[5])); else { sebab.add(b[0]); if (b[0].startsWith("terlalu")) lama = b[2]; }
        }
        if (!l.isEmpty()) return l;
        if (sebab.contains("terlalu-baru")) throw new Salah("Windows di berkas ini terlalu baru (" + lama + "). Mulai Windows 11 24H2, Windows butuh prosesor yang lebih baru dari Snapdragon 625. Pakai Windows 11 ARM64 versi 21H2, 22H2 atau 23H2.", "The Windows in this file is too new (" + lama + "). Starting with Windows 11 24H2, Windows needs a newer processor than the Snapdragon 625. Use Windows 11 ARM64 21H2, 22H2 or 23H2.");
        if (sebab.contains("terlalu-lama")) throw new Salah("Windows di berkas ini terlalu lama (" + lama + "). Driver Redmi S2 butuh Windows 11 ARM64, versi 21H2 sampai 23H2.", "The Windows in this file is too old (" + lama + "). The Redmi S2 drivers need Windows 11 ARM64, 21H2 to 23H2.");
        if (sebab.contains("bukan-arm64")) throw new Salah("Ini Windows untuk PC biasa, bukan ARM64. Cari berkas yang namanya memuat A64 atau ARM64.", "This is Windows for ordinary PCs, not ARM64. Look for a file with A64 or ARM64 in its name.");
        throw new Salah("Tidak ada Windows yang bisa dipasang dari berkas ini.", "There is no Windows in this file that can be installed.");
    }

    static Esd baca(Context c, Uri u) throws Salah, InterruptedException {
        String j; long n;
        try (ParcelFileDescriptor p = c.getContentResolver().openFileDescriptor(u, "r")) { if (p == null) throw new IOException("null"); j = jalurRoot(Os.readlink("/proc/self/fd/" + p.getFd())); n = p.getStatSize(); }
        catch (IOException | ErrnoException | RuntimeException e) { throw new Salah("Berkas itu tidak bisa dibuka: " + e.getMessage(), "That file cannot be opened: " + e.getMessage()); }
        if (j == null) throw new Salah("Berkas itu belum tersimpan di HP. Simpan dulu ke memori HP, lalu pilih lagi.", "That file is not stored on the phone. Save it to the phone's storage first, then choose it again.");
        Akar.Hasil h = Akar.jalankan(Akar.mesin(c) + " esd " + Akar.kutip(j), 180); Map<String, String> m = Akar.pilah(h.keluar); String s = m.get("sebab"), r = m.getOrDefault("rinci", "");
        if (h.kode < 0) throw new Salah("Akses root ditolak. Izinkan aplikasi ini di Magisk atau KernelSU, lalu coba lagi.", "Root access was denied. Allow this app in Magisk or KernelSU, then try again.");
        if ("bukan-windows".equals(s)) throw new Salah("Ini bukan berkas Windows. Pilih berkas .esd (atau .wim) Windows 11 ARM64.", "This is not a Windows file. Choose a Windows 11 ARM64 .esd (or .wim) file.");
        if ("rusak".equals(s)) throw new Salah("Berkas ini rusak atau unduhannya belum lengkap. Unduh ulang, lalu pilih lagi. (" + r + ")", "This file is damaged or the download is not complete. Download it again, then choose it. (" + r + ")");
        if (s != null || h.kode != 0 || (n > 0 && !Long.toString(n).equals(m.get("ukuran")))) throw new Salah("Berkas itu tidak bisa dibaca lewat root" + (r.isEmpty() ? "" : " (" + r + ")") + ". Pindahkan ke folder Download, lalu pilih lagi.", "That file cannot be read as root" + (r.isEmpty() ? "" : " (" + r + ")") + ". Move it to the Download folder, then choose it again.");
        return new Esd(j, pilah(m));
    }

    /** Nama rilis untuk membatasi Windows Update di versi yang sama; null = tidak dibatasi. */
    static String rilis(int build) { return build == 22000 ? "21H2" : build == 22621 ? "22H2" : build == 22631 ? "23H2" : null; }

    /** Setelan registry untuk versi Windows ini. */
    static String setelan(String s, int build) {
        String v = rilis(build); StringBuilder o = new StringBuilder(); for (String b : s.split("\n")) if (v != null || !b.contains("\\WindowsUpdate|")) o.append(b.contains("|TargetReleaseVersionInfo|") ? b.replace("|21H2", "|" + v) : b).append('\n'); return o.toString();
    }
    /** Jawaban penyiapan memakai bahasa yang ada di Windows itu; bahasa lain membuat penyiapannya berhenti. */
    static String jawaban(String x, String bahasa) { for (String t : Arrays.asList("SystemLocale", "UILanguage", "UILanguageFallback")) x = x.replace("<" + t + ">en-US</" + t + ">", "<" + t + ">" + bahasa + "</" + t + ">"); return x; }
}
