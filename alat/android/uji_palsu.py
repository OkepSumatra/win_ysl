"""Uji lapisan kartu (mesin/perangkat.c) di PC, tanpa HP dan tanpa kartu: python uji_palsu.py [banyak benih]
1. uji/uji_palsu.c: kartu tiruan di memori (bagus, menelan data, berputar, satu halaman rusak) harus dikenali dengan benar.
2. uji/uji_perangkat.c yang sama dengan uji di HP, di atas berkas di memori: baca-tulis acak pada kartu sehat harus tetap benar."""
import subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
SINI = Path(__file__).resolve().parent; AKAR = SINI.parent.parent; O = AKAR / "kompiler/hasil/android"; O.mkdir(parents=True, exist_ok=True); CC = next(AKAR.glob("kompiler/isi/llvm-mingw-*/bin/x86_64-w64-mingw32-clang.exe"))
MEMORI = '''static unsigned char *M; static size_t Mn;
static geser x_pwrite(int f, const void *p, size_t n, geser o) { (void)f; if ((size_t)o + n > Mn) return -1; memcpy(M + o, p, n); return (geser)n; }
static geser x_pread(int f, void *p, size_t n, geser o) { (void)f; if ((size_t)o >= Mn) return 0; if (n > Mn - (size_t)o) n = Mn - (size_t)o; memcpy(p, M + o, n); return (geser)n; }
static int x_open(const char *j, int f, ...) { (void)f; return strcmp(j, "kartu") ? -1 : 3; }
static int x_close(int f) { (void)f; return 0; } static int x_fsync(int f) { (void)f; return 0; } static int x_ioctl(int f, unsigned long k, void *p) { (void)f; (void)k; (void)p; return 0; }
struct x_stat { unsigned st_mode; geser st_size, st_rdev; }; static int x_stat(const char *j, struct x_stat *s) { (void)j; s->st_mode = 0x8000; s->st_size = (geser)Mn; return 0; }
static int x_memalign(void **p, size_t a, size_t n) { (void)a; *p = malloc(n); return *p ? 0 : ENOMEM; } static geser x_read(int f, void *p, size_t n) { (void)f; (void)p; (void)n; return -1; } static FILE *x_fopen(const char *j, const char *m) { (void)j; (void)m; return NULL; }
static geser x_write(int f, const void *p, size_t n) { (void)f; Mn = n; M = malloc(n); memcpy(M, p, n); return (geser)n; } static int x_unlink(const char *j) { (void)j; return 0; }
#define write x_write
#define unlink x_unlink
#define O_CREAT 0
#define O_TRUNC 0
'''

def bangun(sumber, hasil):
    r = subprocess.run([str(CC), "-O2", "-w", "-static", "-o", str(hasil), str(sumber)], capture_output=True, text=True); assert not r.returncode, r.stderr[:3000]; return hasil
def main(benih):
    a = bangun(SINI / "uji/uji_palsu.c", O / "uji_palsu.exe"); r = subprocess.run([str(a)], capture_output=True, text=True, timeout=120); print(r.stdout, end=""); assert not r.returncode, "uji kartu palsu gagal"
    s = (SINI / "uji/uji_palsu.c").read_text(encoding="utf-8"); u = (SINI / "uji/uji_perangkat.c").read_text(encoding="utf-8").replace('#include <fcntl.h>\n#include <unistd.h>\n#include "perangkat.h"\n', ""); g = O / "uji_perangkat_pc.c"
    g.write_text(s[:s.index("enum { BAGUS")] + MEMORI + s[s.index("#define open x_open"):s.index('#include "../mesin/perangkat.c"')] + f'#include "{(SINI / "mesin/perangkat.c").as_posix()}"\n' + u.replace("(off_t)", "(geser)"), encoding="utf-8", newline="\n"); b = bangun(g, O / "uji_perangkat_pc.exe")
    with ThreadPoolExecutor(4) as p: h = list(p.map(lambda i: subprocess.run([str(b), "kartu", str(i)], capture_output=True, text=True, timeout=300), range(1, benih + 1)))
    for r in h: assert not r.returncode and "LULUS" in r.stdout, r.stdout + r.stderr[-500:]
    print(f"kartu sehat: {benih} x 60.000 baca-tulis acak, isi selalu sama")
if __name__ == "__main__": main(int(sys.argv[1]) if len(sys.argv) > 1 else 6)
