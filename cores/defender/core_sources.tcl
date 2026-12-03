# Layer-2 synthesis of the Defender core, out of context (the core owns its recipe).
# Sourced from host/ (Vivado's working directory) by host/core.tcl (core stage). Needs $part and $bdir; sets l2_dcp.
# No 1541 and no IEC bus, so neither Gideon's VHDL nor cores/common is read. What is read: Dar's Defender machine as changed here
# (rtl/src: a clock enable on every process, see rtl/NOTICE), our glue (rtl/trx) and the partition's edge (layer2_defender.v).
# rtl/src uses VHDL-2008 port map expressions (read with -vhdl2008); dpram.vhd is the true dual-port template with a shared
# variable and is read as VHDL-93.
set def ../cores/defender
set l2_dcp [file join $bdir layer2_defender_ooc.dcp]
create_project -in_memory -part $part
set_property target_language Verilog [current_project]
read_vhdl -library work [list $def/rtl/src/dpram.vhd]
read_vhdl -vhdl2008 -library work [list \
  $def/rtl/src/CEGen.vhd $def/rtl/src/gen_ram.vhd $def/rtl/src/pia6821.vhd $def/rtl/src/cpu68.vhd \
  $def/rtl/src/cpu09l_128a.vhd $def/rtl/src/williams_sound_board.vhd $def/rtl/src/defender.vhd \
  $def/rtl/trx/def_glue.vhd $def/rtl/trx/def_pixw.vhd $def/rtl/trx/def_regs.vhd $def/rtl/trx/def_core.vhd ]
read_verilog $def/layer2_defender.v
synth_design -top layer2_defender -part $part -mode out_of_context
write_checkpoint -force $l2_dcp
report_utilization -file $bdir/utilization_defender_synth.rpt
report_utilization -hierarchical -hierarchical_depth 3 -file $bdir/utilization_defender_hier_synth.rpt
set fh [open $bdir/utilization_defender_synth.rpt]
foreach ln [split [read $fh] "\n"] {
  if {[regexp {^\| (Slice LUTs\*?|Slice Registers|Block RAM Tile|RAMB36|RAMB18|DSPs) } $ln]} { puts "=== defender synth $ln" }
}
close $fh
close_project
puts "=== defender: module synthesized out of context ($l2_dcp)"
