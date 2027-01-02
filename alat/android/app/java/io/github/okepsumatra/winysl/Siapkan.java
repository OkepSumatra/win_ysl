package io.github.okepsumatra.winysl;

import android.content.Context;
import android.icu.util.TimeZone;
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.security.GeneralSecurityException;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/** Berkas yang akan ditaruh mesin di Windows: driver yang ditandatangani di HP ini, skrip pemasangnya, dan jawaban penyiapan awal. */
final class Siapkan {
    private static final List<String> TERLARANG = Arrays.asList("administrator", "guest", "defaultaccount", "wdagutilityaccount", "redmi-s2", "system", "con", "prn", "aux", "nul", "none");
    private Siapkan() { }

    static boolean namaSah(String n) { return n.matches("[A-Za-z0-9][A-Za-z0-9 _-]{0,18}[A-Za-z0-9]|[A-Za-z0-9]") && !TERLARANG.contains(n.toLowerCase(Locale.ROOT)); }

    static byte[] aset(Context c, String nama) throws IOException { try (InputStream i = c.getAssets().open(nama)) { return semua(i); } }
    static byte[] semua(InputStream i) throws IOException { ByteArrayOutputStream o = new ByteArrayOutputStream(); byte[] b = new byte[1 << 16]; int n; while ((n = i.read(b)) > 0) o.write(b, 0, n); return o.toByteArray(); }

    /* driver GPU: tidak disentuh, dipasang, atau dilepas. Windows melaksanakannya lewat pasang.cmd; firmwarenya tidak ada di aplikasi ini (Layanan.firmwareGpu) */
    static final int GPU_TIDAK = 0, GPU_PASANG = 1, GPU_LEPAS = 2;
    private static void urai(Context c, String zip, File ke, String... saja) throws IOException {
        if (!ke.isDirectory() && !ke.mkdirs()) throw new IOException(ke.getPath());
        try (ZipInputStream z = new ZipInputStream(zip.endsWith(".lzma") ? new ByteArrayInputStream(Lzma.urai(aset(c, zip))) : c.getAssets().open(zip))) { ZipEntry e; while ((e = z.getNextEntry()) != null) { File f = new File(ke, e.getName()); if (!f.getCanonicalPath().startsWith(ke.getCanonicalPath() + File.separator)) throw new IOException(e.getName()); if (e.isDirectory() || (saja.length > 0 && !Arrays.asList(saja).contains(e.getName()))) continue; File atas = f.getParentFile(); if (atas != null && !atas.isDirectory() && !atas.mkdirs()) throw new IOException(atas.getPath()); Files.copy(z, f.toPath(), StandardCopyOption.REPLACE_EXISTING); } }
    }

    /** nama null = hanya driver, untuk Windows yang sudah ada. */
    static File isi(Context c, String nama, Esd.Edisi w, int gpu) throws IOException, GeneralSecurityException {
        File d = new File(c.getCacheDir(), "isi"), ysl = new File(d, "ntfs/ysl"), driver = new File(ysl, "driver"); Akar.hapus(d); if (!driver.mkdirs()) throw new IOException(driver.getPath()); Files.write(new File(d, "setelan.txt").toPath(), Esd.setelan(new String(aset(c, "setelan.txt"), StandardCharsets.UTF_8), w.build).getBytes(StandardCharsets.UTF_8)); Files.write(new File(ysl, "pasang.cmd").toPath(), aset(c, "pasang.cmd"));
        File dgpu = new File(ysl, "driver-gpu"); urai(c, "driver.zip", driver); if (gpu == GPU_PASANG) urai(c, "gpu.lzma", dgpu); else if (gpu == GPU_LEPAS) urai(c, "gpu.lzma", dgpu, "LEPAS-GPU.cmd", "ssdt-gpu.aml");
        if (gpu != GPU_TIDAK) Files.write(new File(ysl, "gpu.txt").toPath(), (gpu == GPU_PASANG ? "pasang\r\n" : "lepas\r\n").getBytes(StandardCharsets.UTF_8));
        if (gpu == GPU_PASANG ? Tanda.folder(driver, dgpu) != 14 : Tanda.folder(driver) != 8) throw new IOException("driver.zip"); if (nama == null) return d;
        File p = new File(d, "ntfs/Windows/Panther"); if (!p.mkdirs()) throw new IOException(p.getPath()); String zona = TimeZone.getWindowsID(TimeZone.getDefault().getID());
        String x = Esd.jawaban(new String(aset(c, "unattend.xml"), StandardCharsets.UTF_8), w.bahasa).replace("{NAMA}", nama).replace("{ZONA}", zona == null ? "UTC" : zona).replace("{WILAYAH}", wilayah(Locale.getDefault())); Files.write(new File(p, "unattend.xml").toPath(), x.getBytes(StandardCharsets.UTF_8)); return d;
    }

    /** Hanya bahasa-negara biasa; Windows menolak penyiapan kalau wilayahnya tidak dikenal. */
    static String wilayah(Locale l) { String b = l.getLanguage(), n = l.getCountry(); if (b.equals("in")) b = "id"; else if (b.equals("iw")) b = "he"; else if (b.equals("ji")) b = "yi"; String s = b + "-" + n; for (String k : KENAL) if (k.equals(s)) return s; return "en-US"; }
    private static final String[] KENAL = ("ar-AE ar-EG ar-SA bg-BG bn-BD bn-IN ca-ES cs-CZ da-DK de-AT de-CH de-DE el-GR en-AU en-CA en-GB en-IE en-IN en-MY en-NZ en-PH en-SG en-US en-ZA es-AR es-CL es-CO es-ES es-MX es-PE et-EE fa-IR fi-FI fil-PH fr-BE fr-CA fr-CH fr-FR gu-IN he-IL hi-IN hr-HR hu-HU id-ID it-IT ja-JP kk-KZ kn-IN ko-KR lt-LT lv-LV ml-IN mr-IN ms-MY nb-NO ne-NP nl-BE nl-NL pa-IN pl-PL pt-BR pt-PT ro-RO ru-RU si-LK sk-SK sl-SI sr-Latn-RS sv-SE ta-IN te-IN th-TH tr-TR uk-UA ur-PK uz-Latn-UZ vi-VN zh-CN zh-HK zh-TW").split(" ");
}
