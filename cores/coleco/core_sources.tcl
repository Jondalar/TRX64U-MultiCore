# ColecoVision: layer-2 synthesis out of context. Sourced from host/ (Vivado's working directory) by host/core.tcl (core stage) or by
# cores/coleco/synth_check.tcl. Needs $part and $bdir; sets l2_dcp. No 1541, no IEC: neither Gideon's VHDL nor cores/common is read.
# The console (rtl/src, VHDL, read as VHDL-2008: T80pa has an expression in a port map), the wrapper and the glue (rtl/trx), the edge (layer2_coleco.v).
set cv ../cores/coleco
set l2_dcp [file join $bdir layer2_coleco_ooc.dcp]
create_project -in_memory -part $part
set_property target_language Verilog [current_project]
read_vhdl -vhdl2008 -library work [list \
  $cv/rtl/src/T80/T80_Reg.vhd $cv/rtl/src/T80/T80_MCode.vhd $cv/rtl/src/T80/T80_ALU.vhd $cv/rtl/src/T80/T80.vhd $cv/rtl/src/T80/T80pa.vhd \
  $cv/rtl/src/vdp18/vdp18_col_pack-p.vhd $cv/rtl/src/vdp18/vdp18_pack-p.vhd $cv/rtl/src/vdp18/vdp18_clk_gen.vhd \
  $cv/rtl/src/vdp18/vdp18_hor_vert.vhd $cv/rtl/src/vdp18/vdp18_ctrl.vhd $cv/rtl/src/vdp18/vdp18_cpuio.vhd \
  $cv/rtl/src/vdp18/vdp18_addr_mux.vhd $cv/rtl/src/vdp18/vdp18_pattern.vhd $cv/rtl/src/vdp18/vdp18_sprite.vhd \
  $cv/rtl/src/vdp18/vdp18_col_mux.vhd $cv/rtl/src/vdp18/vdp18_core.vhd \
  $cv/rtl/src/sn76489_audio.vhd $cv/rtl/src/ym2149_audio.vhd \
  $cv/rtl/src/cv_clock.vhd $cv/rtl/src/cv_por.vhd $cv/rtl/src/cv_ctrl.vhd $cv/rtl/src/cv_addr_dec.vhd $cv/rtl/src/cv_bus_mux.vhd \
  $cv/rtl/src/cv_console.vhd $cv/rtl/trx/coleco_machine.vhd ]
read_verilog [list $cv/rtl/trx/coleco_nco.v $cv/rtl/trx/coleco_mem.v $cv/rtl/trx/coleco_win.v $cv/rtl/trx/coleco_regs.v \
  $cv/rtl/trx/coleco_ctrl.v $cv/rtl/trx/coleco_pixw.v $cv/rtl/trx/coleco_audio.v $cv/rtl/trx/coleco_core.v $cv/layer2_coleco.v ]
synth_design -top layer2_coleco -part $part -mode out_of_context
write_checkpoint -force $l2_dcp
report_utilization -file $bdir/utilization_coleco_synth.rpt
report_utilization -hierarchical -hierarchical_depth 4 -file $bdir/utilization_coleco_hier_synth.rpt
set fh [open $bdir/utilization_coleco_synth.rpt]
foreach ln [split [read $fh] "\n"] {
  if {[regexp {^\| (Slice LUTs\*?|Slice Registers|Block RAM Tile|RAMB36|RAMB18|DSPs) } $ln]} { puts "=== coleco synth $ln" }
}
close $fh
close_project
puts "=== coleco: module synthesized out of context ($l2_dcp)"
