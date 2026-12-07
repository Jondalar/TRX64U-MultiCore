# The source list of the Atari 2600 core for tools/rtl_check.py (the case of cores/a2600/app/gateware.toml):
# the files cores/a2600/mono/build_mono.tcl reads for the core itself. The register path runs through
# layer2_a2600 and trx/a2600_regs.v; the host snapshot of cores/a2600/mono/host is not read. A file
# that mono/build_mono.tcl adds to or takes from that path has to be changed here too.
../cores/a2600/layer2_a2600.v
../cores/a2600/trx/a2600_regs.v
../cores/a2600/trx/a2600_nco.v
../cores/a2600/trx/a2600_pixw.v
../cores/a2600/trx/a2600_pots.v
../cores/a2600/trx/a2600_machine.vhd
../cores/a2600/rtl/detect2600.sv
../cores/a2600/rtl/video_stabilize.sv
../cores/a2600/rtl/A2601top.vhd
../cores/a2600/rtl/A2601Core.vhd
../cores/a2600/rtl/A6507.vhd
../cores/a2600/rtl/A6532.vhd
../cores/a2600/rtl/dac.vhd
../cores/a2600/rtl/TIA/TIA.vhd
../cores/a2600/rtl/TIA/Common.vhd
../cores/a2600/rtl/TIA/NTSCLookups.vhd
../cores/a2600/rtl/TIA/VGAColorTable.vhd
../cores/a2600/rtl/TIA/audio_argh2600.vhd
../cores/a2600/rtl/t65/T65.vhd
../cores/a2600/rtl/t65/T65_ALU.vhd
../cores/a2600/rtl/t65/T65_MCode.vhd
../cores/a2600/rtl/t65/T65_Pack.vhd
