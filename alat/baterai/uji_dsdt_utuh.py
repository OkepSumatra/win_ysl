"""Jalankan DSDT utuh (yang masuk image v11) di acpiexec, dengan register SPMI tiruan dari SSDT pembantu. Di VM: python3 uji_dsdt_utuh.py <dsdt.aml>"""
import os, re, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
S = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "uji_baterai.py")).read()
K = re.search(r"KULIT = '''(.*?)'''", S, re.S).group(1).replace("\\\\", "\\"); bantu = K[K.index("  Method (FTAB"):K.index("  // pengukur, status SPMI")] + K[K.index("  Method (ATUR"):K.index("  Method (SEMU")]
bantu = re.sub(r"^#define.*$", "", bantu, flags=re.M)
nama = sorted(set(re.findall(r"\\_SB\.(\w{4})\b", bantu)))
asl = 'DefinitionBlock ("", "SSDT", 2, "YSL   ", "BANTU", 1)\n{\n#define SPMI_TABLE 0x0200F800\n#define SPMI_READ  0x02C00000\n' + "".join(f"  External (\\_SB.{n}, IntObj)\n" for n in nama) + "".join(f"  External (\\_SB.{n}, MethodObj)\n" for n in ("BAT1._STA", "BAT1._BST", "ADP1._STA", "ADP1._PSR")) + bantu + '''
  Method (COBA, 5, Serialized)
  {
    Name (HSL, Package (6) {})
    PETA () ATUR (Arg0, Arg1, Arg2, Arg3, Arg4)
    HSL [0] = \\_SB.BAT1._STA () HSL [1] = \\_SB.ADP1._STA () HSL [2] = \\_SB.ADP1._PSR ()
    Local0 = \\_SB.BAT1._BST () HSL [3] = DerefOf (Local0 [0]) HSL [4] = DerefOf (Local0 [2]) HSL [5] = SizeOf (Local0)
    Return (HSL)
  }
}
'''
dsdt = os.path.abspath(sys.argv[1]); salah = 0
with tempfile.TemporaryDirectory() as d:
    open(d + "/bantu.asl", "w").write(asl); r = subprocess.run(["iasl", "-p", d + "/bantu", d + "/bantu.asl"], capture_output=True, text=True)
    assert "Compilation successful" in r.stdout, r.stdout[-1500:]
    for m, h in {"0x80 1 4 0 4": [0x1F, 0xF, 1, 2, 5929, 4], "0x40 1 0 0 0": [0x1F, 0xF, 0, 1, 2965, 4], "0xFF 1 4 0 0": [0x1F, 0xF, 1, 0, 11858, 4], "0x80 1 4 1 4": [0x1F, 0xF, 0, 1, 5929, 4], "0x80 3 0 0 0": [0xF, 0xF, 0, 0, 0xFFFFFFFF, 4]}.items():
        o = subprocess.run(["acpiexec", "-b", rf"execute \COBA {m}", dsdt, d + "/bantu.aml"], capture_output=True, text=True, timeout=60, cwd=d); o = o.stdout + o.stderr
        v = [int(x, 16) for x in re.findall(r"\[Integer\] = ([0-9A-F]{16})", o)][-6:]; ok = v == h; salah += not ok
        print("LULUS" if ok else "GAGAL", m, [hex(x) for x in v], "" if ok else f"mestinya {[hex(x) for x in h]}\n" + o[-600:])
    o = subprocess.run(["acpiexec", "-b", "namespace; quit", dsdt], capture_output=True, text=True, timeout=60).stdout
    ada = [n for n in ("SDC2", "USB0", "TCH0", "ADP1", "BAT1") if re.search(rf"\b{n}\b.*Device", o)]; print("perangkat:", " ".join(ada)); salah += len(ada) != 5
sys.exit(bool(salah))
