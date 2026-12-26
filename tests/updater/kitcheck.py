#!/usr/bin/env python3
"""T53: does the emulator kit's flash image fit the machine the flow runs? ue2emu mounts /flash at 0x400000 on a 50T and at 0x580000 on a 100T, but a 100T machine whose
flash holds a volume only at 0x400000 mounts that one (c64roms.rs locate_flash_disk: the older layout), so a kit made for a 50T (ci/emu_kit.sh without EMU_CAPS) would
let every 100T flow run on the 50T drive and prove nothing about 0x580000.

  kitcheck.py <flash.bin> <caps hex>      exit 0: fits (an erased flash or a volume at the part's own address); 1: the kit was made for the other part (said)"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fatread as F  # noqa: E402

raw = open(sys.argv[1], "rb").read()
caps = int(sys.argv[2], 16)
mine, other = F.flash_disk(caps), F.flash_disk(0x24E40226 if (caps >> 28) & 3 >= 3 else 0x34000226)
if mine != other and F.holds_volume(raw, other) and not F.holds_volume(raw, mine):
    print("kitcheck: %s holds a volume at %#x, the layout of the other FPGA part, and none at %#x: make the kit with EMU_CAPS=%s (ci/emu_kit.sh)" % (sys.argv[1], other[0], mine[0], sys.argv[2]))
    sys.exit(1)
