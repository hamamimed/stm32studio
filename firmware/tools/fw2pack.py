#!/usr/bin/env python3
"""fw2pack.py OBJCOPY raw.elf out.elf
Calcule la taille et le CRC32 de la partie QSPI (.qspi) et écrit l'en-tête de 16 octets
dans .fw2hdr (flash QSPI) et .fw2exp (flash interne) : la carte vérifie qu'ils sont identiques."""
import os, struct, subprocess, sys, tempfile, zlib
objcopy, raw, out = sys.argv[1:4]
d = tempfile.mkdtemp()
body = os.path.join(d, 'body.bin')
subprocess.check_call([objcopy, '-O', 'binary', '-j', '.qspi', raw, body])
b = open(body, 'rb').read()
if len(b) + 16 > 2 * 1024 * 1024:
    sys.exit('fw2pack: partie QSPI trop grande (%d octets)' % len(b))
hdr = struct.pack('<4sIII', b'FW2S', len(b), zlib.crc32(b) & 0xFFFFFFFF, len(b) + 16)
h = os.path.join(d, 'hdr.bin'); open(h, 'wb').write(hdr)
subprocess.check_call([objcopy, '--update-section', '.fw2hdr=' + h, '--update-section', '.fw2exp=' + h, raw, out])
print('fw2pack: partie QSPI %d Ko, CRC %08X' % ((len(b) + 1023) // 1024, zlib.crc32(b) & 0xFFFFFFFF))
