"""Menguji penguji: driver Wi-Fi sengaja dirusak satu per satu, uji_tiruan harus menangkap semuanya. Pakai: python uji_cacat.py [bagian/dari | potongan nama]"""
import shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
ALAT = Path(__file__).resolve().parents[2]; BASH = r"C:\Program Files\Git\bin\bash.exe"
CACAT = [("menulis saat Windows dimatikan", "if (WdfDeviceGetSystemPowerAction(d) != PowerActionNone) InterlockedExchange(&Senyap, 1);", ""),
         ("tanda jatuh tertinggal", "if (dijaga) Aman(false); Simpan();", "Simpan();"),
         ("antrean kirim tidak dibangunkan", "InterlockedExchange(&Penuh, 0); Bunyikan(KIRIM);", "InterlockedExchange(&Penuh, 0);"),
         ("antrean terima tidak dibangunkan", "if (Ambil != Tulis) Bunyikan(TERIMA);", ""),
         ("cincin potongan tidak maju", "WriteRelease(&Ambil, i); fr->BeginIndex = f; pr->BeginIndex = p;", "WriteRelease(&Ambil, i); pr->BeginIndex = p;"),
         ("tugas sambung tidak dijawab saat mati", "if (D.sambung.ada) D.sambung.batal = 1;", ""),
         ("perintah tidak diselesaikan", "WifiRequestComplete(r, s, WDI_KEPALA + jawab); }", "if (jawab != 77 && s != STATUS_BUFFER_TOO_SMALL) WifiRequestComplete(r, s, WDI_KEPALA + jawab); }"),
         ("tiga kesempatan untuk versi baru", "== VERSI ? 3u : 1u", "== VERSI ? 3u : 3u"),
         ("firmware bisu dibiarkan", "if (W.bisu >= 2)", "if (W.bisu >= 200)"),
         ("penampung ditimpa", ">= N_SLOT) { Hilang++;", "> N_SLOT) { Hilang++;"),
         ("kabar tidak dilepas", "WdfObjectDelete(m);", ""),
         ("sambungan pertama tidak dijaga", "if ((id == 6 || id == 100) && !*pernah)", "if (id == 100 && !*pernah)"),
         ("potongan kirim hilang saat penuh", "if (r == -1) {", "if (r == -7) {"),
         ("penjaga dipasang terlambat", "if (BolehMencoba() && !NT_SUCCESS(r = Daftar(init)))", "if (!NT_SUCCESS(r = Daftar(init)) || !BolehMencoba())"),
         ("data tetap jalan sesudah pamit", "return; wifi_tutup(s->w); u8 k[2]", "return; u8 k[2]", "sta.c"),
         ("data polos tanpa kunci", " && (!(bersandi & 1) || w->ap.terkunci)", "", "wifi.h"),
         ("data ke router yang sudah dilepas", "(w->ap.aid && !memcmp", "(!memcmp", "wifi.h"),
         ("jam lama sesudah menyambung", "        t = h_waktu();  ", "        ", "sta.c")]
def satu(c):
    nama, a, b, berkas = (*c, "win/yslwifi.cpp")[:4]; i = CACAT.index(c); d = ALAT / f"cacat{i}"; shutil.rmtree(d, ignore_errors=True)
    try:
        for m in ("inti", "wifi", "wifi/win"):                    # salinan sumber saja, supaya inti yang dipakai bersama pun bisa dirusak tanpa menyentuh aslinya
            (d / m).mkdir(parents=True)
            for f in (ALAT / m).iterdir():
                if f.suffix in (".c", ".h", ".cpp", ".sh"): shutil.copy(f, d / m / f.name)
        f = d / "wifi" / berkas; s = f.read_text(encoding="utf-8"); assert s.count(a) == 1, (nama, s.count(a)); f.write_text(s.replace(a, b), encoding="utf-8", newline="\n")
        r = subprocess.run([BASH, (d / "wifi/win/uji_tiruan.sh").as_posix()], capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=110, creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS); t = r.stdout + r.stderr
        lolos = "SEMUA LULUS" in t; b = [l for l in t.splitlines() if l.startswith(("SALAH", "BUNTU")) or "error" in l]; return lolos or "error:" in t, f"{'LOLOS     ' if lolos else 'tertangkap'} {nama}: {(b or t.splitlines()[-1:] or ['jatuh'])[0][:130]} (keluar {r.returncode})"
    finally: shutil.rmtree(d, ignore_errors=True)
if __name__ == "__main__":
    a = sys.argv[1] if len(sys.argv) > 1 else "0/1"; i, dari = map(int, a.split("/")) if "/" in a else (0, 1); C = CACAT[i::dari] if "/" in a else [c for c in CACAT if a in c[0]]
    with ThreadPoolExecutor(3) as p: H = list(p.map(satu, C))
    for _, t in H: print(t)
    print(sum(not l for l, _ in H), "dari", len(H), "tertangkap"); sys.exit(any(l for l, _ in H))
