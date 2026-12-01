#!/usr/bin/env python3
"""Build defender.rom (36864 bytes, the layout the core's download port expects) from YOUR OWN files:
the MiSTer MRA "Defender (Red Label).mra" and the MAME ROM set defender.zip. Nothing of either is in this repository.

  python3 make_defender_rom.py "Defender (Red Label).mra" defender.zip defender.rom

The MRA's <rom index="0"> is followed part by part: <part name="x"> takes file x from the zip (CRC32 checked when the MRA gives one),
<part repeat="n">hh</part> repeats the byte, <part>hex bytes</part> is literal data (the CMOS defaults). Result: 0x0000-0x6FFF program,
0x7000 decoder.2, 0x7200 decoder.3, 0x7400 CMOS defaults, 0x8000 sound ROM (twice). Copy it to <cores dir>/defender/roms/defender.rom on the stick.
"""
import sys, zipfile, zlib, re
import xml.etree.ElementTree as ET

SIZE = 36864

def main(mra, zpath, out):
    root = ET.parse(mra).getroot()
    rom = next(r for r in root.iter('rom') if r.get('index') == '0')
    z = zipfile.ZipFile(zpath)
    names = {n.lower().split('/')[-1]: n for n in z.namelist()}
    img = bytearray()
    for p in rom.iter('part'):
        name = p.get('name')
        if name:
            key = name.lower()
            if key not in names:
                sys.exit(f'make_defender_rom: {name} is not in {zpath}')
            data = z.read(names[key])
            crc = p.get('crc')
            if crc and zlib.crc32(data) != int(crc, 16):
                sys.exit(f'make_defender_rom: {name}: CRC32 {zlib.crc32(data):08x}, the MRA says {crc}')
            img += data
        elif p.get('repeat'):
            img += bytes([int((p.text or '00').strip(), 16)]) * int(p.get('repeat'), 0)
        else:
            hexs = re.findall(r'[0-9A-Fa-f]{2}', p.text or '')
            img += bytes(int(h, 16) for h in hexs)
    if len(img) != SIZE:
        sys.exit(f'make_defender_rom: the image is {len(img)} bytes, the core expects {SIZE}')
    open(out, 'wb').write(img)
    print(f'make_defender_rom: {out}, {len(img)} bytes, CRC32 {zlib.crc32(img):08x}')

if __name__ == '__main__':
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
