# Gideon's VHDL in the c64ref core (the core is self-contained; the UCI's files only, T283 D4)

Copies of the parts of Gideon Zweijtzer's 1541ultimate (GPL-3.0, `apps/ultimate/LICENSE.txt`) that the c64ref core uses, taken at
`aa2ef5dc62b9ff73a87a1a90e15439c16308b49d` (the commit `apps/ultimate` is at). Column "from": `vendor` = the file as
`tools/gideon_sources.sh` produces it (`vendor/gideon`: the 6502n entities carry the prefix `drv_`, and
`tools/patches/gideon` 0001/0002/0004 are applied where they touch the file), `app` = unchanged from `apps/ultimate`.
No file here carries the clause "not supposed to be used in other projects without written permission" (checked with grep before
copying; the files with that clause - UltiSID, copper, lp_filter, the sampler - are not here and were never opened).
The list is in dependency order (`core_sources.tcl` reads it as is).

Ours, next to them: `c64ref_l2.vhd` (the flat-port wrapper of the UCI) and `uci_unit_c64ref.vhd` (copy of `host/uci_unit.vhd`, renamed).
Since T283 D4 (2026-12-04) the drive (mm_drive and the 6502, VIA, floppy, WD177x files under it), the GCR codec and their
memory-port files are not here any more: the host's pblock took a tooth from the core partition, and `layer2_c64ref.v` holds the
drive's and the codec's partition pins with register stubs (`c64ref_drive_stub`).

| file | from | path under `apps/ultimate` |
|---|---|---|
| io_bus_pkg.vhd | vendor | fpga/ip/busses/vhdl_source/io_bus_pkg.vhd |
| io_bus_splitter.vhd | vendor | fpga/ip/busses/vhdl_source/io_bus_splitter.vhd |
| dpram.vhd | vendor | fpga/ip/memory/vhdl_source/dpram.vhd |
| slot_bus_pkg.vhd | vendor | fpga/ip/busses/vhdl_source/slot_bus_pkg.vhd |
| command_if_pkg.vhd | vendor | fpga/io/command_interface/vhdl_source/command_if_pkg.vhd |
| command_protocol.vhd | vendor | fpga/io/command_interface/vhdl_source/command_protocol.vhd |
| command_interface.vhd | vendor | fpga/io/command_interface/vhdl_source/command_interface.vhd |
| synchronizer_gzw.vhd | vendor | fpga/ip/synchroniser/vhdl_source/synchronizer_gzw.vhd |
| io_bus_bridge2.vhd | vendor | fpga/ip/busses/vhdl_source/io_bus_bridge2.vhd |
