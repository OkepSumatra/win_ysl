"""Letak alat bangun Android: dari ANDROID_HOME, ANDROID_NDK_HOME dan JAVA_HOME, atau dari alat/lokal.py."""
import os, sys
from pathlib import Path
SINI = Path(__file__).resolve().parent; AKAR = SINI.parent.parent; sys.path.insert(0, str(SINI.parent))
try: import lokal
except ImportError: lokal = None
E = ".exe" if os.name == "nt" else ""; HOST = {"win32": "windows-x86_64", "darwin": "darwin-x86_64"}.get(sys.platform, "linux-x86_64")

def _letak(nama, wajib=True):
    x = os.environ.get(nama) or getattr(lokal, nama, None)
    if not x and wajib: raise SystemExit(f"{nama} belum diisi (variabel lingkungan atau alat/lokal.py)")
    return Path(x) if x else None
def sdk(): return _letak("ANDROID_HOME")
def jdk(): return _letak("JAVA_HOME") / "bin"
def ndk(): return _letak("ANDROID_NDK_HOME", False) or sdk() / "ndk/27.2.12479018"
def clang(): return ndk() / "toolchains/llvm/prebuilt" / HOST / "bin" / f"clang{E}"
def adb(*a): s = getattr(lokal, "HP", "") or os.environ.get("ANDROID_SERIAL", ""); return ["adb", *(["-s", s] if s else []), *a]
