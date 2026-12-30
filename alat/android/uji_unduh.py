"""Uji pengunduh Windows (Unduh.java) di PC: server tiruan yang memutus sambungan, mengabaikan permintaan lanjutan, mengirim isi yang salah, atau mati. Sumbernya dipakai apa adanya, hanya alamat, ukuran dan sidiknya yang diganti."""
import hashlib, os, random, subprocess, sys, tempfile, threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import tempat
ISI = random.Random(3).randbytes(9_000_000); PAKET = tempat.SINI / "app/java/io/github/okepsumatra/winysl"; catat = []

class S(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        m = self.path.strip("/"); r = self.headers.get("Range"); a = int(r[6:-1]) if r else 0; catat.append((m, a)); n = sum(1 for x, _ in catat if x == m); b = ISI if m != "salah" else ISI[:-1] + b"X"
        if m == "mati" or m == "sibuk" and n < 3: self.send_error(503); return
        if m == "bandel": a = 0      # selalu mengirim dari awal
        if a >= len(b): self.send_error(416); return
        self.send_response(206 if a else 200); self.send_header("Content-Length", str(len(b) - a)); self.end_headers(); b = b[a:]
        if m == "putus" and n < 6 or m == "bandel" and n < 3: b = b[:1_700_000]
        try: self.wfile.write(b)
        except OSError: pass

UJI = r'''package io.github.okepsumatra.winysl;
import java.io.File; import java.nio.file.Files;
public final class UnduhUji {
    public static void main(String[] a) throws Exception {
        T.id = true; File d = new File(a[0]); int henti = Integer.parseInt(a[1]); int[] n = {0}; long[] lalu = {-1};
        try {
            try { Unduh.ambil(d, (s, v) -> { if (s < 0 || s > Unduh.PANJANG) throw new IllegalStateException("maju " + s); if (henti > 0 && ++n[0] >= henti) throw new InterruptedException(); }); } catch (InterruptedException e) { System.out.println("DIBATALKAN " + Unduh.sebagian(d)); return; }
            Unduh.periksa(d, (s, v) -> { }); System.out.println("SIAP " + Unduh.siap(d) + " " + Unduh.berkas(d).length());
        } catch (Salah e) { System.out.println("SALAH " + e.getMessage()); }
    }
}'''
def main():
    s = ThreadingHTTPServer(("127.0.0.1", 0), S); threading.Thread(target=s.serve_forever, daemon=True).start(); gagal = 0
    with tempfile.TemporaryDirectory() as t:
        t = Path(t); k = t / "k"
        def susun(mode):
            x = (PAKET / "Unduh.java").read_text(encoding="utf-8"); g = [("3918917243L", f"{len(ISI)}L"), ("9af42a9852fdb990f92b9a441539659e9a0d528d73479e9666573fc848002a84", hashlib.sha256(ISI).hexdigest()), ("Thread.sleep(3000L * gagal)", "Thread.sleep(3)"), ("300_000_000L", "1L")]
            for a, b in g: assert x.count(a) == 1, a; x = x.replace(a, b)
            i = x.index('ALAMAT = "'); j = x.index(";", i); x = x[:i] + f'ALAMAT = "http://127.0.0.1:{s.server_port}/{mode}"' + x[j:]; q = t / mode; q.mkdir(); (q / "Unduh.java").write_text(x, encoding="utf-8"); (q / "UnduhUji.java").write_text(UJI, encoding="utf-8"); (q / "Akar.java").write_text("package io.github.okepsumatra.winysl; final class Akar { static void hapus(java.io.File f) { f.delete(); } }")
            r = subprocess.run([str(tempat.jdk() / "javac"), "-nowarn", "-encoding", "UTF-8", "--release", "11", "-d", str(q / "o"), *map(str, q.glob("*.java")), str(PAKET / "T.java"), str(PAKET / "Salah.java")], capture_output=True, text=True); assert not r.returncode, r.stderr; return q
        def jalan(q, henti=0): d = q / "d"; d.mkdir(exist_ok=True); r = subprocess.run([str(tempat.jdk() / "java"), "-Dstdout.encoding=UTF-8", "-cp", str(q / "o"), "io.github.okepsumatra.winysl.UnduhUji", str(d), str(henti)], capture_output=True, timeout=60); return r.stdout.decode().strip() + r.stderr.decode()[-300:], sorted(x.name for x in d.iterdir()), d
        def nilai(nama, baik, rinci=""): nonlocal gagal; gagal += not baik; print("LULUS" if baik else "GAGAL", nama, rinci)
        baik = f"SIAP true {len(ISI)}"; lengkap = ["windows.cocok", "windows.esd"]
        for m, ket in (("biasa", "sekali jalan"), ("putus", "sambungan putus 5 kali, dilanjutkan"), ("bandel", "server tidak bisa melanjutkan, diulang dari awal"), ("sibuk", "server sibuk dua kali")):
            catat.clear(); o, f, d = jalan(susun(m)); nilai(ket, o == baik and f == lengkap and (d / "windows.esd").read_bytes() == ISI and (m != "putus" or [a for _, a in catat] == [1_700_000 * i for i in range(6)]), f"{len(catat)} permintaan" + ("" if o == baik else " | " + o))
        catat.clear(); o, f, _ = jalan(susun("salah")); nilai("isi salah: ditolak dan dihapus", o.startswith("SALAH Berkas Windows rusak") and not f, o[:90]); o, f, _ = jalan(susun("mati")); nilai("server mati: berhenti dengan pesan", o.startswith("SALAH Windows tidak bisa diunduh") and "windows.esd" not in f, o[:120])
        q = susun("batal"); o, f, d = jalan(q, 5); n = (d / "windows.sebagian").stat().st_size; nilai("dibatalkan: bagian yang sudah ada disimpan", o == f"DIBATALKAN {n}" and 0 < n < len(ISI), o); catat.clear(); o, f, d = jalan(q); nilai("lanjut sesudah dibatalkan", o == baik and catat == [("batal", n)] and (d / "windows.esd").read_bytes() == ISI, str(catat)); catat.clear(); o, f, d = jalan(q); nilai("sudah lengkap: tidak mengunduh lagi", o == baik and not catat)
    print("SEMUA LULUS" if not gagal else f"{gagal} GAGAL"); return gagal
if __name__ == "__main__": sys.exit(bool(main()))
