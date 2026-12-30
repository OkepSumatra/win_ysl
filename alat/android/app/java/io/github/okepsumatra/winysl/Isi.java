package io.github.okepsumatra.winysl;

import java.io.IOException;
import java.security.GeneralSecurityException;
import java.security.MessageDigest;
import java.util.Arrays;

/** Menu, UEFI dan device tree yang disisipkan ke kernel (isi.bin, berkas yang sama dengan yang ada di aplikasi PC). */
final class Isi {
    final int keKernel; final byte[] menu, muatan;
    Isi(byte[] b) throws IOException {
        int n = B.i32(b, 8), n2 = B.i32(b, 16); byte[] h; try { MessageDigest d = MessageDigest.getInstance("SHA-256"); d.update(b, 56, b.length - 56); h = d.digest(); } catch (GeneralSecurityException e) { throw new IOException(e); }
        if (!B.teks(b, 0, 6).equals("YSLDB1") || b.length != 56 + n + n2 || !Arrays.equals(h, B.potong(b, 24, 32))) throw new IOException("isi.bin"); keKernel = B.i32(b, 12); menu = B.potong(b, 56, n); muatan = B.potong(b, 56 + n, n2);
    }
}
