#!/usr/bin/env python3
"""Compresse la page du studio (gzip) en tableau C pour la servir depuis la flash de la carte."""
import gzip, sys, os, re
src, dst = sys.argv[1], sys.argv[2]
data = gzip.compress(open(src, 'rb').read(), 9, mtime=0) if src and os.path.isfile(src) else b''
with open(dst, 'w') as f:
    f.write('/* Généré par tools/html2c.py depuis %s — ne pas modifier */\n' % os.path.basename(src or 'aucun'))
    m = re.search(r'_v(\d+)\.html?$', src or '')
    f.write('const unsigned int studio_html_ver = %du;   /* numéro du fichier stm32studio-pc_vN.html */\n' % (int(m.group(1)) if m else 0))
    f.write('const unsigned int studio_html_gz_len = %du;\n' % len(data))
    f.write('const unsigned char studio_html_gz[%d] __attribute__((aligned(4))) = {\n' % max(1, len(data)))
    for i in range(0, len(data), 24):
        f.write('  ' + ','.join('0x%02x' % b for b in data[i:i+24]) + ',\n')
    if not data: f.write('  0\n')
    f.write('};\n')
print('studio intégré : %s -> %d octets gzip' % (os.path.basename(src or '-'), len(data)))
