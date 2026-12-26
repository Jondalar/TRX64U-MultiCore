#!/usr/bin/env python3
"""mono_part.py <build_mono.tcl> <out.tcl> <core> <part>: a large core's flat build script for another part (T53 section 8 P5).

ci/bitstream_mono.sh --lane <core>_100t runs the copy this writes; the core's own script stays as it is (so its 50T content key does not move).
Replaced, each exactly once or the copy is refused:
  set part xc7a50tfgg484-1      ->  set part <part>
  set fpga_type 2               ->  set fpga_type <type of the part>   (capability word bits 29:28: 2 = XC7A50T, 3 = XC7A100T; host/build.tcl)
  <core>_mono.bit  (as the file written by write_bitstream, after a "/")  ->  <core>_mono_100t.bit
A script without a `set fpga_type 2` line (its top keeps the default type 2) is refused: a 100T bitstream that says type 2 sends the boot ROM and the updater to the 50T addresses.
"""
import re, sys

TYPES = {"xc7a50tfgg484-1": (2, ""), "xc7a100tfgg484-1": (3, "_100t")}


def make(text, core, part):
    if part not in TYPES:
        raise SystemExit("no FPGA type for part %s" % part)
    ftype, suffix = TYPES[part]
    steps = (
        (r"^set part xc7a50tfgg484-1$", "set part %s" % part, 1, "the line `set part xc7a50tfgg484-1`"),
        (r"^set fpga_type 2$", "set fpga_type %d" % ftype, 1, "the line `set fpga_type 2`"),
        (r"(?<=/)%s_mono\.bit\b" % re.escape(core), "%s_mono%s.bit" % (core, suffix), 0, "the bitstream name %s_mono.bit" % core),
    )
    for pat, new, exact, what in steps:
        text, n = re.subn(pat, new, text, flags=re.M)
        if (exact and n != exact) or (not exact and n < 1):
            raise SystemExit("build script: %s found %d times (%s)" % (what, n, "once" if exact else "at least once"))
    return text


if __name__ == "__main__":
    if len(sys.argv) != 5:
        raise SystemExit(__doc__)
    src, dst, core, part = sys.argv[1:]
    out = make(open(src).read(), core, part)
    open(dst, "w").write(out)
