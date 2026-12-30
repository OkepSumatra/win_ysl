package io.github.okepsumatra.winysl;

import java.util.Locale;

/** Dua bahasa: Indonesia kalau HP-nya berbahasa Indonesia atau Melayu, selain itu Inggris. */
final class T {
    static boolean id = bawaan();
    private T() { }
    private static boolean bawaan() { String l = Locale.getDefault().getLanguage(); return l.equals("in") || l.equals("id") || l.equals("ms"); }
    static String t(String indonesia, String inggris) { return id ? indonesia : inggris; }
    static Locale lokal() { return id ? new Locale("in", "ID") : Locale.UK; }
}
