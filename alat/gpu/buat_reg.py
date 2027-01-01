#!/usr/bin/env python3
"""Membuat a5xx_reg.h dari daftar register terbuka milik Mesa (src/freedreno/registers/adreno, lisensi MIT).
Pakai: python -I buat_reg.py <folder registers/adreno> <keluaran>"""
import sys, re
import xml.etree.ElementTree as ET
d, keluar = sys.argv[1], sys.argv[2]; N = '{http://nouveau.freedesktop.org/}'
h = ['/* Dibuat oleh buat_reg.py dari a5xx.xml dan adreno_pm4.xml milik Mesa (lisensi MIT). Jangan disunting. */', '#ifndef A5XX_REG_H', '#define A5XX_REG_H']
r = ET.parse(d + '/a5xx.xml').getroot(); ada = set()
def tambah(n, v):
    n = re.sub(r'\W', '_', n)
    if n in ada: return
    ada.add(n); h.append('#define %s 0x%x' % (n, v))
def jalan(e, dasar, awal):
    for c in e:
        t = c.tag.replace(N, '')
        if t in ('reg32', 'reg64'):
            tambah('A5XX_' + awal + c.get('name'), dasar + int(c.get('offset'), 0))
            if t == 'reg32' and awal == '':
                for b in c.iter(N + 'bitfield'):
                    p = b.get('pos') or (b.get('low') if b.get('low') == b.get('high') else None)
                    if p is not None: tambah('A5XX_%s_%s' % (c.get('name'), b.get('name')), 1 << int(p, 0))
        elif t == 'array': o = dasar + int(c.get('offset'), 0); tambah('A5XX_' + awal + c.get('name'), o); jalan(c, o, awal + c.get('name') + '_')
jalan(next(x for x in r.findall(N + 'domain') if x.get('name') == 'A5XX'), 0, '')
for b in r.findall(N + 'bitset'):
    if b.get('name') in ('A5XX_INT0', 'A5XX_CP_INT'):
        for f in b.iter(N + 'bitfield'): tambah('%s_%s' % (b.get('name'), f.get('name')), 1 << int(f.get('pos'), 0))
p = ET.parse(d + '/adreno_pm4.xml').getroot()
for e in p.findall(N + 'enum'):
    if e.get('name') in ('adreno_pm4_type3_packets', 'vgt_event_type'):
        for v in e.findall(N + 'value'):
            x = v.get('variants')
            if x and not re.search(r'A5XX|A2XX-|A3XX-|A4XX-|^A5', x): continue
            if v.get('value'): tambah(('PM4_' if e.get('name').startswith('adreno') else 'EV_') + v.get('name'), int(v.get('value'), 0))
h.append('#endif'); open(keluar, 'w', newline='\n').write('\n'.join(h) + '\n'); print(len(ada), 'nama')
