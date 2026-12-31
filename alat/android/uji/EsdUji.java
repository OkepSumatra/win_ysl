package io.github.okepsumatra.winysl;

import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/** Uji Esd.java di PC: letak berkas, penilaian isi berkas, setelan dan jawaban penyiapan. args: setelan.txt, unattend.xml */
public final class EsdUji {
    private static int gagal; private static void cek(String n, Object a, Object b) { boolean ok = a == null ? b == null : a.equals(b); if (!ok) gagal++; System.out.println((ok ? "LULUS " : "GAGAL ") + n + (ok ? "" : ": " + a + " seharusnya " + b)); }
    private static String nilai(String... g) { Map<String, String> m = new HashMap<>(); int i = 1; for (String s : g) m.put("g" + i++, s); try { StringBuilder b = new StringBuilder(); for (Esd.Edisi e : Esd.pilah(m)) b.append(e.gambar).append(e.edisi).append(e.diuji() ? "*" : "").append(' '); return b.toString().trim(); } catch (Salah e) { return "TOLAK " + e.getMessage().replaceAll("[.,(].*", ""); } }
    public static void main(String[] a) throws Exception {
        if (a.length > 2) { for (int i = 2; i < a.length; i++) { Map<String, String> m = Akar.pilah(new String(Files.readAllBytes(Paths.get(a[i])), StandardCharsets.UTF_8)); List<String> g = new java.util.ArrayList<>(); for (int q = 1; m.containsKey("g" + q); q++) g.add(m.get("g" + q)); System.out.println(m.containsKey("sebab") ? "SEBAB " + m.get("sebab") : nilai(g.toArray(new String[0]))); } return; }
        String[][] j = {{"/storage/emulated/0/Download/win 11.esd", "/data/media/0/Download/win 11.esd"}, {"/storage/emulated/10/x.esd", "/data/media/10/x.esd"}, {"/mnt/user/0/emulated/0/a/b.esd", "/data/media/0/a/b.esd"}, {"/mnt/pass_through/0/emulated/0/b.esd", "/data/media/0/b.esd"}, {"/storage/self/primary/b.esd", "/data/media/0/b.esd"}, {"/data/media/0/Download/b.esd", "/data/media/0/Download/b.esd"},
            {"/storage/1A2B-3C4D/win/x.esd", "/mnt/media_rw/1A2B-3C4D/win/x.esd"}, {"/mnt/media_rw/1A2B-3C4D/x.esd", "/mnt/media_rw/1A2B-3C4D/x.esd"}, {"/mnt/user/0/1A2B-3C4D/x.esd", "/mnt/media_rw/1A2B-3C4D/x.esd"}, {"pipe:[12345]", null}, {"socket:[1]", null}, {"/dev/ashmem", null}, {"/storage/emulated/0/x.esd (deleted)", null}, {null, null}, {"/data/data/lain/cache/x.esd", "/data/data/lain/cache/x.esd"}};
        for (String[] x : j) cek("letak " + x[0], Esd.jalurRoot(x[0]), x[1]);
        String media = "bukan-pemasangan|||||Windows Setup Media", pe = "bukan-pemasangan|WindowsPE|22000|318|en-US|Microsoft Windows PE (arm64)";
        cek("berkas Microsoft yang diuji", nilai(media, pe, pe, "baik|Core|22000|318|en-US|Windows 11 Home", "baik|CoreN|22000|318|en-US|Windows 11 Home N", "baik|Professional|22000|318|en-US|Windows 11 Pro"), "4Core 5CoreN 6Professional*");
        cek("23H2 diterima, bukan yang diuji", nilai(media, "baik|Professional|22631|2861|de-DE|"), "2Professional"); cek("x64 ditolak", nilai(media, "bukan-arm64|Core|22631|2861|en-US|Windows 11 Home", "bukan-arm64|Professional|22631|2861|en-US|Windows 11 Pro"), "TOLAK Ini Windows untuk PC biasa");
        cek("24H2 ditolak", nilai(media, "terlalu-baru|Professional|26100|1742|en-US|Windows 11 Pro"), "TOLAK Windows di berkas ini terlalu baru "); cek("Windows 10 ditolak", nilai("terlalu-lama|Professional|19045|2965|en-US|Windows 10 Pro"), "TOLAK Windows di berkas ini terlalu lama "); cek("hanya PE", nilai(media, pe), "TOLAK Tidak ada Windows yang bisa dipasang dari berkas ini"); cek("baris rusak dilewati", nilai("baik|x", "", "baik|Professional|22621|1|en-US|a|b"), "TOLAK Tidak ada Windows yang bisa dipasang dari berkas ini");
        String[][] b = {{"en-US", "en-US"}, {"sr-Latn-RS", "sr-Latn-RS"}, {"id-ID", "id-ID"}, {"", "en-US"}, {"en-us", "en-US"}, {"<x>", "en-US"}, {"de-DE\"/>", "en-US"}}; for (String[] x : b) cek("bahasa " + x[0], new Esd.Edisi(1, "Core", 22631, "1", x[0], "").bahasa, x[1]);
        String s = new String(Files.readAllBytes(Paths.get(a[0])), StandardCharsets.UTF_8).replace("\r", ""), u = new String(Files.readAllBytes(Paths.get(a[1])), StandardCharsets.UTF_8); cek("setelan 21H2 tidak berubah", Esd.setelan(s, 22000), s); String t = Esd.setelan(s, 22631); cek("setelan 23H2", t, s.replace("sz|21H2", "sz|23H2")); cek("setelan 23H2 beda satu baris", t.contains("|23H2") && !t.contains("21H2"), true);
        String d = Esd.setelan(s, 23620); cek("rilis tidak dikenal: Windows Update tidak dibatasi", !d.contains("TargetRelease") && !d.contains("ProductVersion") && d.contains("DisableUhsSupport") && d.split("\n").length == s.split("\n").length - 3, true);
        cek("jawaban en-US tidak berubah", Esd.jawaban(u, "en-US"), u); String v = Esd.jawaban(u, "de-DE"); cek("jawaban de-DE di tiga tempat", v.split(">de-DE<", -1).length - 1 + "/" + (v.split(">en-US<", -1).length - 1), "3/0"); cek("wilayah pemakai tidak tersentuh", v.contains("<UserLocale>{WILAYAH}</UserLocale>") && v.contains("0409:00000409"), true); cek("bawaan = yang diuji", Esd.BAWAAN.diuji() && Esd.BAWAAN.gambar == 6 && Esd.BAWAAN.bahasa.equals("en-US"), true);
        System.out.println(gagal == 0 ? "SEMUA LULUS" : gagal + " GAGAL"); System.exit(gagal == 0 ? 0 : 1);
    }
}
