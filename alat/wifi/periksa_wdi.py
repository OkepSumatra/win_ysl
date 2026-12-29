"""Memeriksa kabar yang dibuat wdi.c (bangun/kabar.bin dari uji_wdi) terhadap model resmi WDK (WiFiCxModel.xml) untuk versi 2.0.2.
Pakai: python -I periksa_wdi.py"""
import re, struct, sys, xml.etree.ElementTree as E
from pathlib import Path
S = Path(__file__).resolve().parent; K = S / "../../wdk/isi/c/Include/10.0.26100.0/km"; VERSI = 0x20002; T = lambda e: e.tag.split("}")[1]
r = E.parse(K / "wlan/2.0/WiFiCxModel.xml").getroot(); W = {c.get("name"): c for c in r.iter() if T(c) in ("container", "aggregateContainer")}; G = {c.get("name"): c for c in r.iter() if T(c) == "propertyGroup"}
NO, JENIS = {}, {"UINT8": 1, "UINT16": 2, "UINT32": 4, "UINT64": 8, "WDI_MAC_ADDRESS": 6}
for f in ("dot11wificxintf.h", "dot11wificxtypes.hpp"):
    t = (K / f).read_text(encoding="utf-8", errors="replace"); t = re.sub(r"#if WDI_DISABLED.*?#endif", "", t, flags=re.S); t = re.sub(r"//.*", "", t)
    for m in re.finditer(r"#define\s+(WDI_\w+)\s+\(?\s*(0x[0-9a-fA-F]+|\d+)U?\s*\)?\s*$", t, re.M): NO[m[1]] = int(m[2], 0)
    for m in re.finditer(r"#define\s+(WDI_VERSION_\w+)\s+\(\((\d+) << 16\) \| \((\d+) << 8\) \| (0x[0-9a-f]+)\)", t, re.I): NO[m[1]] = int(m[2]) << 16 | int(m[3]) << 8 | int(m[4], 16)
    for m in re.finditer(r"enum\s+_?(\w+)\s*\{", t): JENIS[m[1]] = 4
    for m in re.finditer(r"typedef\s+UINT32\s+(\w+)\s*;", t): JENIS[m[1]] = 4
berlaku = lambda a: NO.get(a.get("versionAdded"), 0) <= VERSI < NO.get(a.get("versionRemoved"), 1 << 30)
DASAR = {"bool": 1, "uint8": 1, "uint16": 2, "uint32": 4, "int32": 4, "uint64": 8, "enum": 4}; salah = 0
def keluh(*a): global salah; salah += 1; print("SALAH:", *a)
def ukuran(e):
    n = 0
    for c in e:
        t = T(c)
        if t == "groupRef": n += ukuran(G[c.get("ref")])
        elif t == "namedType": n += JENIS[c.get("type")] * int(c.get("count", 1))
        else: n += DASAR[t] * int(c.get("count", 1))
    return n
def isi(b, e, jalan):
    minta = {}; ada = {}
    for c in e:
        if T(c) == "containerRef" or T(c) == "aggregateContainerRef":
            if berlaku(c.attrib): minta[NO[c.get("id")]] = c
    o = 0
    while o < len(b):
        if o + 4 > len(b): keluh(jalan, "sisa", len(b) - o); return
        j, n = struct.unpack_from("<HH", b, o); x = b[o + 4:o + 4 + n]
        if len(x) != n: keluh(jalan, hex(j), "melewati batas"); return
        c = minta.get(j)
        if c is None: keluh(jalan, "isian tidak dikenal", hex(j)); return
        ada[j] = ada.get(j, 0) + 1; w = W[c.get("type")]; nama = jalan + "/" + c.get("name")
        if T(w) == "aggregateContainer": isi(x, w, nama)
        else:
            u = ukuran(w)
            if (n % u if w.get("isCollection") == "true" else n != u): keluh(nama, "panjang", n, "seharusnya", u)
        o += 4 + n
    for j, c in minta.items():
        if j not in ada and c.get("optional") != "true": keluh(jalan, "kurang isian wajib", c.get("name"))
        if ada.get(j, 0) > 1 and c.get("multiContainer") != "true": keluh(jalan, "isian ganda", c.get("name"))
b = (S / "bangun/kabar.bin").read_bytes(); o = 0; hit = {}
P = {}
for m in r.iter():
    if T(m) == "message" and m.get("direction") in ("FromIhv", "Both"): P[NO[m.get("commandId")] if m.get("commandId") in NO else int(m.get("commandId"), 0)] = m
while o < len(b):
    j, n = struct.unpack_from("<HH", b, o); isi(b[o + 4:o + 4 + n], P[j], P[j].get("commandId")); hit[P[j].get("commandId")] = hit.get(P[j].get("commandId"), 0) + 1; o += 4 + n
print("diperiksa:", ", ".join(f"{k[4:]} {v}" for k, v in sorted(hit.items()))); print("SESUAI MODEL WDK" if not salah else f"{salah} SALAH"); sys.exit(bool(salah))
