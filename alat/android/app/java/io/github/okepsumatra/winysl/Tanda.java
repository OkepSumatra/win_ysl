package io.github.okepsumatra.winysl;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.security.GeneralSecurityException;
import java.security.KeyPair;
import java.security.KeyPairGenerator;
import java.security.MessageDigest;
import java.security.PrivateKey;
import java.security.SecureRandom;
import java.security.Signature;
import java.util.Arrays;
import java.util.Locale;

/**
 * Tanda tangan Authenticode untuk paket driver (.sys, .dll, .cat). Kuncinya dibuat di HP ini, dipakai sekali, dan tidak pernah disimpan:
 * tidak ada orang lain yang bisa membuat driver yang dipercaya Windows di kartu ini.
 */
final class Tanda {
    private static final String SHA256 = "2.16.840.1.101.3.4.2.1", SHA256_RSA = "1.2.840.113549.1.1.11", RSA = "1.2.840.113549.1.1.1", DATA_PE = "1.3.6.1.4.1.311.2.1.4", DATA_CTL = "1.3.6.1.4.1.311.10.1", SIGNED = "1.2.840.113549.1.7.2";
    private final PrivateKey kunci; private final byte[] penerbit, nomor; final byte[] sertifikat;

    Tanda() throws GeneralSecurityException {
        SecureRandom r = new SecureRandom(); KeyPairGenerator g = KeyPairGenerator.getInstance("RSA"); g.initialize(2048, r); KeyPair k = g.generateKeyPair(); kunci = k.getPrivate();
        byte[] no = new byte[16], ekor = new byte[4]; r.nextBytes(no); r.nextBytes(ekor); no[0] = (byte) (no[0] & 0x7F | 0x40); nomor = Der.angka(no); StringBuilder s = new StringBuilder("Driver Redmi S2 "); for (byte b : ekor) s.append(String.format(Locale.ROOT, "%02x", b));
        penerbit = Der.seq(Der.set(Der.seq(Der.oid("2.5.4.3"), Der.teks(s.toString()))));
        /* tanggalnya sengaja mundur: jam HP di Windows belum tentu benar saat driver dipasang */
        byte[] masa = Der.seq(Der.unsur(23, "200101000000Z".getBytes(StandardCharsets.US_ASCII)), Der.unsur(23, "490101000000Z".getBytes(StandardCharsets.US_ASCII))), spki = k.getPublic().getEncoded(), alg = Der.seq(Der.oid(SHA256_RSA), Der.kosong());
        int[] a = Der.baca(spki, 0, 0x30), b = Der.baca(spki, Der.baca(spki, a[0], 0x30)[1], 3); byte[] pengenal = MessageDigest.getInstance("SHA-1").digest(Arrays.copyOfRange(spki, b[0] + 1, b[1]));
        byte[] luas = Der.unsur(0xA3, Der.seq(Der.seq(Der.oid("2.5.29.15"), new byte[] {1, 1, -1}, Der.oktet(new byte[] {3, 2, 7, (byte) 0x80})), Der.seq(Der.oid("2.5.29.37"), Der.oktet(Der.seq(Der.oid("1.3.6.1.5.5.7.3.3")))), Der.seq(Der.oid("2.5.29.14"), Der.oktet(Der.oktet(pengenal)))));
        byte[] tbs = Der.seq(Der.unsur(0xA0, Der.angka(2)), nomor, alg, penerbit, masa, penerbit, spki, luas); sertifikat = Der.seq(tbs, alg, Der.unsur(3, new byte[1], sah(tbs)));
    }

    private byte[] sah(byte[] b) throws GeneralSecurityException { Signature s = Signature.getInstance("SHA256withRSA"); s.initSign(kunci); s.update(b); return s.sign(); }
    private static byte[] sha256(byte[] b, int dari, int sampai) throws GeneralSecurityException { MessageDigest d = MessageDigest.getInstance("SHA-256"); d.update(b, dari, sampai - dari); return d.digest(); }

    /** PKCS#7 SignedData dengan satu penanda tangan. isi = SEQUENCE yang ditandatangani, jenisnya ikut dicatat di atribut. */
    private byte[] pkcs7(String jenis, byte[] isi) throws GeneralSecurityException {
        int[] v = Der.baca(isi, 0, 0x30); byte[] sidik = Der.seq(Der.oid(SHA256), Der.kosong());
        byte[][] atribut = {Der.seq(Der.oid("1.2.840.113549.1.9.3"), Der.set(Der.oid(jenis))), Der.seq(Der.oid("1.2.840.113549.1.9.4"), Der.set(Der.oktet(sha256(isi, v[0], v[1])))), Der.seq(Der.oid("1.3.6.1.4.1.311.2.1.11"), Der.set(Der.seq(Der.oid("1.3.6.1.4.1.311.2.1.21")))), Der.seq(Der.oid("1.3.6.1.4.1.311.2.1.12"), Der.set(Der.seq()))};
        byte[] set = Der.set(atribut), dalam = set.clone(); dalam[0] = (byte) 0xA0; byte[] penanda = Der.seq(Der.angka(1), Der.seq(penerbit, nomor), sidik, dalam, Der.seq(Der.oid(RSA), Der.kosong()), Der.oktet(sah(set)));
        return Der.seq(Der.oid(SIGNED), Der.unsur(0xA0, Der.seq(Der.angka(1), Der.set(sidik), Der.seq(Der.oid(jenis), Der.unsur(0xA0, isi)), Der.unsur(0xA0, sertifikat), Der.set(penanda))));
    }

    private static int b32(byte[] b, int o) { return b[o] & 255 | (b[o + 1] & 255) << 8 | (b[o + 2] & 255) << 16 | b[o + 3] << 24; }
    private static void t32(byte[] b, int o, int v) { for (int i = 0; i < 4; i++) b[o + i] = (byte) (v >> 8 * i); }

    byte[] pe(byte[] asal) throws GeneralSecurityException {
        byte[] b = Arrays.copyOf(asal, asal.length + 7 & ~7); int e = b32(b, 60); int jenis = b[e + 24] & 255 | b[e + 25] << 8; if (b32(b, e) != 0x4550 || (jenis != 0x20B && jenis != 0x10B)) throw new IllegalArgumentException("bukan PE"); int cek = e + 24 + 64, dir = e + 24 + (jenis == 0x20B ? 112 : 96) + 32; if (b32(b, dir) != 0) throw new IllegalArgumentException("sudah bertanda tangan");
        MessageDigest d = MessageDigest.getInstance("SHA-256"); d.update(b, 0, cek); d.update(b, cek + 4, dir - cek - 4); d.update(b, dir + 8, b.length - dir - 8);
        byte[] lama = "<<<Obsolete>>>".getBytes(StandardCharsets.UTF_16BE), data = Der.seq(Der.oid("1.3.6.1.4.1.311.2.1.15"), Der.seq(new byte[] {3, 1, 0}, Der.unsur(0xA0, Der.unsur(0xA2, Der.unsur(0x80, lama)))));
        byte[] p = pkcs7(DATA_PE, Der.seq(data, Der.seq(Der.seq(Der.oid(SHA256), Der.kosong()), Der.oktet(d.digest())))); int n = p.length + 8 + 7 & ~7; byte[] r = Arrays.copyOf(b, b.length + n);
        t32(r, b.length, n); r[b.length + 5] = 2; r[b.length + 6] = 2; System.arraycopy(p, 0, r, b.length + 8, p.length); t32(r, dir, b.length); t32(r, dir + 4, n); t32(r, cek, 0); t32(r, cek, jumlah(r)); return r;
    }

    private static int jumlah(byte[] b) { long s = 0; for (int i = 0; i < b.length; i += 2) { s += b[i] & 255 | (i + 1 < b.length ? (b[i + 1] & 255) << 8 : 0); s = (s & 0xFFFF) + (s >> 16); } return (int) ((s & 0xFFFF) + (s >> 16)) + b.length; }

    /** Katalog yang belum bertanda tangan: daftarnya dipertahankan, amplopnya diganti. */
    byte[] cat(byte[] b) throws GeneralSecurityException {
        int[] a = Der.baca(b, 0, 0x30), o = Der.baca(b, a[0], 6), s = Der.baca(b, Der.baca(b, o[1], 0xA0)[0], 0x30), v = Der.baca(b, s[0], 2), h = Der.baca(b, v[1], 0x31), c = Der.baca(b, h[1], 0x30), j = Der.baca(b, c[0], 6), i = Der.baca(b, j[1], 0xA0), l = Der.baca(b, i[0], 0x30);
        if (!Arrays.equals(Arrays.copyOfRange(b, c[0], j[1]), Der.oid(DATA_CTL))) throw new IllegalArgumentException("bukan katalog"); return pkcs7(DATA_CTL, Arrays.copyOfRange(b, i[0], l[1]));
    }

    /** Menandatangani semua berkas di folder-folder itu dengan satu kunci, dan menaruh sertifikatnya sebagai ysl.cer di masing-masing. Hasilnya banyaknya berkas. */
    static int folder(File... daftar) throws IOException, GeneralSecurityException { Tanda t = new Tanda(); int n = 0; for (File d : daftar) { n += t.jelajah(d); Files.write(new File(d, "ysl.cer").toPath(), t.sertifikat); } return n; }

    private int jelajah(File d) throws IOException, GeneralSecurityException {
        int n = 0; File[] isi = d.listFiles(); if (isi == null) throw new IOException(d.toString());
        for (File f : isi) { String m = f.getName().toLowerCase(Locale.ROOT); if (f.isDirectory()) { n += jelajah(f); continue; } boolean pe = m.endsWith(".sys") || m.endsWith(".dll"); if (!pe && !m.endsWith(".cat")) continue; byte[] b = Files.readAllBytes(f.toPath()); Files.write(f.toPath(), pe ? pe(b) : cat(b)); n++; }
        return n;
    }
}
