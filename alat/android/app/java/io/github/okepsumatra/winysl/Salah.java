package io.github.okepsumatra.winysl;

/** Kesalahan yang pesannya sudah siap dibaca pemakai. */
final class Salah extends Exception {
    private static final long serialVersionUID = 1L;
    Salah(String id, String en) { super(T.t(id, en)); }
}
