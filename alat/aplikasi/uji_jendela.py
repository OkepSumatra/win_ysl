"""Uji jendela WindowsRedmiS2.exe: tab kartu SD, lalu di tab boot.img buka berkas, klik "Buat", simpan, lalu foto tiap keadaan. Jendelanya tidak merebut fokus, papan klip tidak disentuh.
Pakai: uji_jendela.py <exe> <folder foto> [boot.img]"""
import ctypes as C, ctypes.wintypes as W, os, struct, subprocess, sys, time, zlib, shutil, tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent.parent)); import lokal
u, g = C.WinDLL("user32"), C.WinDLL("gdi32"); PROSES = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
for f, r, a in ((u.SendMessageTimeoutW, W.LPARAM, [W.HWND, W.UINT, W.WPARAM, C.c_void_p, W.UINT, W.UINT, C.c_void_p]), (u.PostMessageW, W.BOOL, [W.HWND, W.UINT, W.WPARAM, W.LPARAM]), (u.GetDC, W.HDC, [W.HWND]), (u.PrintWindow, W.BOOL, [W.HWND, W.HDC, W.UINT]), (g.CreateCompatibleDC, W.HDC, [W.HDC]), (g.SelectObject, W.HGDIOBJ, [W.HDC, W.HGDIOBJ]),
                (g.CreateDIBSection, W.HBITMAP, [W.HDC, C.c_void_p, W.UINT, C.POINTER(C.c_void_p), W.HANDLE, W.DWORD]), (u.EnumChildWindows, W.BOOL, [W.HWND, PROSES, W.LPARAM]), (u.EnumWindows, W.BOOL, [PROSES, W.LPARAM]), (u.IsWindowVisible, W.BOOL, [W.HWND]), (u.IsWindowEnabled, W.BOOL, [W.HWND]), (g.DeleteObject, W.BOOL, [W.HGDIOBJ]), (g.DeleteDC, W.BOOL, [W.HDC])): f.restype, f.argtypes = r, a
u.SetProcessDpiAwarenessContext(C.c_void_p(-4))
def teks(h): b = C.create_unicode_buffer(2048); u.SendMessageTimeoutW(h, 0x0D, 2048, b, 2, 2000, None); return b.value
def kelas(h): b = C.create_unicode_buffer(256); u.GetClassNameW(h, b, 256); return b.value
def anak(h): d = []; u.EnumChildWindows(h, PROSES(lambda x, _: d.append(x) or True), 0); return d
def jendela(pid):
    d = []
    def f(h, _): p = W.DWORD(); u.GetWindowThreadProcessId(h, C.byref(p)); d.append(h) if p.value == pid and u.IsWindowVisible(h) else None; return True
    u.EnumWindows(PROSES(f), 0); return d
def foto(h, ke):
    r = W.RECT(); u.GetWindowRect(h, C.byref(r)); l, t = r.right - r.left, r.bottom - r.top; dc = u.GetDC(None); m = g.CreateCompatibleDC(dc); bi = C.create_string_buffer(struct.pack("<IiiHHIIiiII", 40, l, -t, 1, 32, 0, 0, 0, 0, 0, 0)); p = C.c_void_p(); b = g.CreateDIBSection(m, bi, 0, C.byref(p), None, 0); g.SelectObject(m, b); assert u.PrintWindow(h, m, 2); d = C.string_at(p, l * t * 4)
    px = bytearray(l * t * 3); px[0::3], px[1::3], px[2::3] = d[2::4], d[1::4], d[0::4]; k = lambda n, x: struct.pack(">I", len(x)) + n + x + struct.pack(">I", zlib.crc32(n + x)); ke.write_bytes(b"\x89PNG\r\n\x1a\n" + k(b"IHDR", struct.pack(">2I5B", l, t, 8, 2, 0, 0, 0)) + k(b"IDAT", zlib.compress(b"".join(b"\0" + px[i * l * 3:(i + 1) * l * 3] for i in range(t)))) + k(b"IEND", b"")); g.DeleteDC(m); g.DeleteObject(b); u.ReleaseDC(None, W.HDC(dc)); return l, t
def tunggu(f, s, apa):
    b = time.time() + s
    while time.time() < b:
        r = f()
        if r: return r
        time.sleep(0.05)
    raise SystemExit(f"GAGAL: {apa} tidak muncul dalam {s} detik")
if __name__ == "__main__":
    exe, keluar = Path(sys.argv[1]).resolve(), Path(sys.argv[2]); keluar.mkdir(parents=True, exist_ok=True); asal = Path(sys.argv[3] if len(sys.argv) > 3 else lokal.BOOT["utama"]); si = subprocess.STARTUPINFO(); si.dwFlags = 1; si.wShowWindow = 4
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
        f = Path(t) / asal.name; shutil.copy(asal, f); (Path(t) / "salah.img").write_bytes(b"bukan" * 1000)
        def buka(*a): p = subprocess.Popen([str(exe), *map(str, a)], startupinfo=si); w = tunggu(lambda: next((h for h in jendela(p.pid) if teks(h) == "Windows Redmi S2"), 0), 15, "jendela utama"); return p, w
        def ada(w, s): return next((h for h in anak(w) if u.IsWindowVisible(h) and s in teks(h)), 0)
        for b in ("en", "id"): os.environ["WINDOWSREDMIS2_LANG"] = b; p, w = buka(); time.sleep(2.5); print("kartu", b, foto(w, keluar / f"1-kartu-{b}.png")); u.PostMessageW(w, 0x10, 0, 0); p.wait(5)
        p, w = buka(Path(t) / "salah.img"); tunggu(lambda: ada(w, "bukan boot.img"), 10, "pesan salah"); time.sleep(0.2); print("salah", foto(w, keluar / "2-salah.png")); assert not u.IsWindowEnabled(ada(w, "Buat boot.img dual boot")); u.PostMessageW(w, 0x10, 0, 0); p.wait(5)
        p, w = buka(f); tunggu(lambda: ada(w, "Siap. Klik"), 20, "pesan siap"); time.sleep(0.2); print("siap", foto(w, keluar / "3-siap.png")); b = ada(w, "Buat boot.img dual boot"); assert u.IsWindowEnabled(b); u.PostMessageW(b, 0xF5, 0, 0)
        d = tunggu(lambda: next((h for h in jendela(p.pid) if h != w and kelas(h) == "#32770"), 0), 15, "kotak simpan"); time.sleep(0.8); nama = [teks(h) for h in anak(d) if kelas(h) == "Edit"]; print("kotak simpan:", teks(d), nama); assert any("-dualboot" in n for n in nama); u.PostMessageW(d, 0x111, 1, 0)
        tunggu(lambda: ada(w, "Menyisipkan"), 10, "pesan bekerja"); time.sleep(0.5); print("bekerja", foto(w, keluar / "4-bekerja.png")); tunggu(lambda: ada(w, "Selesai."), 40, "pesan selesai"); time.sleep(0.3); print("selesai", foto(w, keluar / "5-selesai.png")); print("perintah:", [teks(h) for h in anak(w) if "EDIT" in kelas(h).upper()])
        u.PostMessageW(w, 0x10, 0, 0); print("keluar dengan kode", p.wait(5)); h = sorted(x.name for x in Path(t).iterdir()); print("isi folder:", h); assert h == sorted([asal.name, asal.stem + "-dualboot.img", "salah.img"])
    print("LULUS")
