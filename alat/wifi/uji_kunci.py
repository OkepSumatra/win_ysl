"""Menguji wifi_kunci() yang asli dari wifi.c di PC: isi pesan kunci ke firmware harus sama dengan urutan Windows (TKIP: kunci 16, periksa terima 8, periksa kirim 8). Pakai: python uji_kunci.py [berkas lain pengganti wifi.c]"""
import re, subprocess, sys
from pathlib import Path
D = Path(__file__).resolve().parent; L = D.parents[1] / "kompiler/isi/llvm-mingw-20261215-ucrt-x86_64/bin"; s = Path(sys.argv[1] if len(sys.argv) > 1 else D / "wifi.c").read_text(encoding="utf-8"); (D / "bangun").mkdir(exist_ok=True)
i = s.index("int wifi_kunci("); badan = s[i:s.index("\n}\n", i) + 3]; awal = s[s.index('#include "wifi.h"'):s.index('#include "hal_wcn36xx.h"') + 25]; pesan = awal + "\n" + re.search(r"#define PESAN\(.*", s).group(0)
C = r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
%s
static unsigned char akhir[2048]; static u32 nakhir; static int resmi;
static int tanya(struct wifi *w, const void *p, u32 n, const char *apa) { (void)w; (void)apa; memcpy(akhir, p, n); nakhir = n; return 0; }
int wifi_resmi(struct wifi *w) { (void)w; resmi++; return 0; }
%s
#define HARUS(x) do { if (!(x)) { printf("SALAH baris %%d: %%s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
    static struct wifi w; w.ap.bss = 1; w.ap.sta = 3; u8 k[32]; for (int i = 0; i < 32; i++) k[i] = (u8)(0xA0 + i);
    HARUS(!wifi_kunci(&w, 1, WCN36XX_HAL_ED_CCMP, 0, k, 16)); struct wcn36xx_hal_set_sta_key_req_msg *p = (void *)akhir; HARUS(p->header.msg_type == WCN36XX_HAL_SET_STAKEY_REQ && nakhir == sizeof *p && resmi == 1 && w.ap.terkunci);
    HARUS(p->set_sta_key_params.sta_index == 3 && p->set_sta_key_params.enc_type == WCN36XX_HAL_ED_CCMP && p->set_sta_key_params.key[0].unicast == 1 && p->set_sta_key_params.key[0].direction == WCN36XX_HAL_TX_RX && p->set_sta_key_params.key[0].length == 16 && !memcmp(p->set_sta_key_params.key[0].key, k, 16));
    HARUS(!wifi_kunci(&w, 0, WCN36XX_HAL_ED_TKIP, 2, k, 32)); struct wcn36xx_hal_set_bss_key_req_msg *b = (void *)akhir; HARUS(b->header.msg_type == WCN36XX_HAL_SET_BSSKEY_REQ && nakhir == sizeof *b && b->bss_idx == 1 && b->num_keys == 1 && resmi == 1);
    HARUS(b->enc_type == WCN36XX_HAL_ED_TKIP && b->keys[0].id == 2 && !b->keys[0].unicast && b->keys[0].direction == WCN36XX_HAL_RX_ONLY && b->keys[0].length == 32); HARUS(!memcmp(b->keys[0].key, k, 32));
    HARUS(!wifi_kunci(&w, 0, WCN36XX_HAL_ED_CCMP, 1, k, 16)); HARUS(b->enc_type == WCN36XX_HAL_ED_CCMP && b->keys[0].id == 1 && b->keys[0].length == 16 && !memcmp(b->keys[0].key, k, 16));
    HARUS(!wifi_kunci(&w, 0, WCN36XX_HAL_ED_CCMP, 1, NULL, 0)); HARUS(b->header.msg_type == WCN36XX_HAL_RMV_BSSKEY_REQ && w.ap.terkunci);
    puts("kunci: SEMUA LULUS"); return 0; }
''' % (pesan, badan)
f = D / "bangun/uji_kunci.c"; f.write_text(C, encoding="utf-8", newline="\n"); x = D / "bangun/uji_kunci.exe"
r = subprocess.run([L / "clang.exe", "--target=x86_64-w64-mingw32", "-O1", "-g", "-Wall", "-Wno-unused-function", "-DUJI_PC", f"-I{D}", "-o", x, f], capture_output=True, text=True, encoding="utf-8", errors="replace"); print((r.stdout + r.stderr)[-2500:], end="")
sys.exit(r.returncode or subprocess.run([x]).returncode)
