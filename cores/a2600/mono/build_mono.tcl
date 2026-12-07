# The Atari 2600 as a full bitstream of the XC7A50T. The host and layer2_a2600 are one design:
# no partition, no partial, no dependence on static_routed.dcp. The machine sources are the same
# files the partial recipe uses. Vivado's working directory is host/; nothing under host/ is read.
#
#   TRX_BUILD     output directory under host/ (default build_mono_a2600)
#   TRX_STOP      synth | place | route (default route, which also writes the bitstream)
#   TRX_FEATURES  host blocks: uci, jtag, streams (default jtag)
#   TRX_DEFS      extra Verilog defines, space separated
set part xc7a50tfgg484-1
set bdir build_mono_a2600
if {[info exists ::env(TRX_BUILD)] && $::env(TRX_BUILD) ne ""} { set bdir $::env(TRX_BUILD) }
set stop route
if {[info exists ::env(TRX_STOP)] && $::env(TRX_STOP) ne ""} { set stop $::env(TRX_STOP) }
set fpga_type 2
set core ../vendor/icepi
source ../tools/vivado_lib.tcl
set common ../cores/common
set hd     ../cores/a2600/mono/host
set a26    ../cores/a2600
file mkdir $bdir
set ::trx_build $bdir
set ::env(TRX_MONO) 1

source $hd/gideon_vhdl.tcl
set trx_on {jtag}
if {[info exists ::env(TRX_FEATURES)] && $::env(TRX_FEATURES) ne ""} { set trx_on [split $::env(TRX_FEATURES) ", "] }
set defs {}
if {"uci" ni $trx_on}     { lappend defs NO_UCI }
if {"jtag" ni $trx_on}    { lappend defs NO_JTAG_DBG }
if {"streams" ni $trx_on} { lappend defs NO_STREAMS }
if {[info exists ::env(TRX_DEFS)]} { foreach d $::env(TRX_DEFS) { lappend defs $d } }
set defs [lsort -unique $defs]
set synth_defs {}
foreach d $defs { lappend synth_defs -verilog_define $d }
puts "=== a2600 mono: defines $defs"

create_project -in_memory -part $part
set_property target_language Verilog [current_project]
set_msg_config -id {Project 1-486} -new_severity INFO

trx_ip gt_hdmi xilinx.com:ip:gtwizard [list \
  CONFIG.identical_val_tx_line_rate {1.5} \
  CONFIG.identical_val_tx_reference_clock {150.000} \
  CONFIG.identical_val_rx_line_rate {1.5} \
  CONFIG.identical_val_rx_reference_clock {150.000} \
  CONFIG.identical_val_no_rx {true} \
  CONFIG.gt0_val {true} CONFIG.gt1_val {true} CONFIG.gt2_val {true} CONFIG.gt3_val {true} \
  CONFIG.gt0_val_tx_refclk {REFCLK0_Q0} CONFIG.gt1_val_tx_refclk {REFCLK0_Q0} \
  CONFIG.gt2_val_tx_refclk {REFCLK0_Q0} CONFIG.gt3_val_tx_refclk {REFCLK0_Q0} \
  CONFIG.gt0_val_encoding {None} CONFIG.gt0_val_tx_data_width {20} CONFIG.gt0_val_tx_int_datawidth {20} \
  CONFIG.gt0_val_txbuf_en {true} CONFIG.gt0_usesharedlogic {1} CONFIG.gt_val_drp {false} \
]

read_verilog -sv $hd/hdmi_gtp.v
read_verilog -sv [list {*}[glob $hd/hdmi_enc/*.sv] $hd/hdmi_enc/hdmi.v $core/hdmi/audio_sample_packet.sv $core/hdmi/audio_info_frame.sv \
  $core/hdmi/source_product_description_info_frame.sv]
read_verilog [list $hd/top.v $hd/vic_scaler.v $hd/pal_ram.v $hd/hdmi_out.v $hd/hdmi_timing.v $hd/mode_req.v $hd/cdce_mode.v $hd/tmds_rep.v $hd/mode_ctl.v $hd/c64u_keyboard.v $hd/bling_keyboard.v $hd/jtag_dbg.v $hd/ddr2_port.v $hd/ddr2_ctrl.v $hd/ddr2_lean.v $hd/cal_seq.v $hd/i2s_out.v $hd/trx_gain.v $hd/trx_tone.v $hd/portlock_clk.v $hd/esp_ctl.v $hd/ui_buttons.v \
  $hd/con_ring.v $hd/pktport_host.v $hd/app_i2c.v $hd/overlay.v $hd/usb_phy.v $common/iec_bus.v \
  $hd/cart_fill.v $common/trx_io.v $common/trx_sys.v $common/dma_win.v $hd/pix_layer.v $hd/av_rgb.v $hd/c64_text.v $common/trx_engine.v \
  $common/drv_dbg.v $hd/app_input.v $hd/rv_dbg.v $hd/bling_io.v $hd/case_leds.v $hd/reu_ddr_map.v $hd/dfx_decouple.v]
read_vhdl -library work $gvhdl

# layer2_a2600 becomes the module "layer2" that top.v instantiates. The source file is not edited.
set fh [open $a26/layer2_a2600.v]; set txt [read $fh]; close $fh
set n [regsub {module layer2_a2600 } $txt {module layer2 } txt]
if {$n != 1} { error "layer2_a2600.v: 'module layer2_a2600 ' not found exactly once" }
set fh [open $bdir/layer2_mono.v w]; puts -nonewline $fh $txt; close $fh

set a26_vhdl [list \
    $a26/rtl/TIA/Common.vhd \
    $a26/rtl/TIA/NTSCLookups.vhd \
    $a26/rtl/t65/T65_Pack.vhd \
    $a26/rtl/t65/T65_MCode.vhd \
    $a26/rtl/t65/T65_ALU.vhd \
    $a26/rtl/t65/T65.vhd \
    $a26/rtl/A6507.vhd \
    $a26/rtl/A6532.vhd \
    $a26/rtl/TIA/audio_argh2600.vhd \
    $a26/rtl/TIA/VGAColorTable.vhd \
    $a26/rtl/TIA/TIA.vhd \
    $a26/rtl/A2601Core.vhd \
    $a26/rtl/A2601top.vhd \
    $a26/rtl/dac.vhd \
    $a26/trx/a2600_machine.vhd]
read_vhdl -vhdl2008 -library work $a26_vhdl
read_verilog -sv [list $a26/rtl/detect2600.sv $a26/rtl/video_stabilize.sv]
read_verilog [list $a26/trx/a2600_regs.v $a26/trx/a2600_nco.v $a26/trx/a2600_pixw.v $a26/trx/a2600_pots.v $bdir/layer2_mono.v]

# the A/V port: the host's scan-out of the frame buffer (mono/host/av_rgb.v, read with the host files above, in hdmi_out.v) and the foundation block it drives
read_verilog [list $common/av_port.v]

read_xdc $hd/ddr2_pins.xdc
read_xdc $hd/pins.xdc
read_xdc $hd/gtp_pins.xdc
read_xdc $hd/usb_pins.xdc

set incs [list $core $hd]
synth_design -top top -part $part -generic FPGA_TYPE=$fpga_type -include_dirs $incs {*}$synth_defs
report_utilization -file $bdir/utilization_synth.rpt
report_utilization -hierarchical -hierarchical_depth 8 -file $bdir/utilization_hier_synth.rpt
write_checkpoint -force $bdir/synth.dcp
puts "=== a2600 mono: synthesis done"
if {$stop eq "synth"} { return }

# The colour clock is sys_clk gated by a pulse at least 8 sys_clk cycles apart. Vivado times
# those flops at one sys_clk period. The palette clock can pulse on consecutive cycles, so it
# stays a single-cycle path.
set cnet [get_nets -quiet -hier -filter {NAME =~ */cpu_clk_g}]
set cpins [get_pins -quiet -of_objects $cnet -filter {IS_LEAF && REF_PIN_NAME == C}]
set ccells [get_cells -quiet -of_objects $cpins]
if {[llength $ccells] < 2} { error "a2600 mono: colour clock has [llength $ccells] flops" }
set_multicycle_path 8 -setup -from $ccells -to $ccells
set_multicycle_path 7 -hold  -from $ccells -to $ccells
puts "=== a2600 mono: colour clock [llength $ccells] flops, multicycle 8"

opt_design
opt_design -control_set_merge
trx_mtim_static   ;# T259 D31: tools/vivado_lib.tcl
write_checkpoint -force $bdir/opt.dcp
report_utilization -file $bdir/utilization_opt.rpt

proc impl_pass {place_dir} {
  global stop
  place_design -directive $place_dir
  phys_opt_design -directive AggressiveExplore
  if {$stop eq "place"} { return 1000.0 }
  route_design -directive Explore
  phys_opt_design -directive AggressiveExplore
  set p [get_timing_paths -setup -max_paths 1]
  if {[llength $p] == 0} { return 1000.0 }
  foreach d {AlternateReplication AggressiveFanoutOpt} {
    if {[get_property SLACK $p] >= 0} break
    phys_opt_design -directive $d
    set p [get_timing_paths -setup -max_paths 1]
    puts "=== post-route phys_opt $d: WNS [get_property SLACK $p] ns"
  }
  return [get_property SLACK $p]
}
set wns [impl_pass ExtraTimingOpt]
puts "=== impl pass 1 (ExtraTimingOpt): WNS $wns ns"
if {$wns < 0 && $stop eq "route"} {
  write_checkpoint -force $bdir/routed_pass1.dcp
  set best $wns
  set best_dcp $bdir/routed_pass1.dcp
  foreach dir {AltSpreadLogic_high} {
    open_checkpoint $bdir/opt.dcp
    set w [impl_pass $dir]
    puts "=== impl pass ($dir): WNS $w ns"
    if {$w > $best} {
      set best $w
      write_checkpoint -force $bdir/routed_alt.dcp
      set best_dcp $bdir/routed_alt.dcp
    }
    if {$w >= 0} { break }
  }
  open_checkpoint $best_dcp
  set wns $best
  puts "=== kept: $best_dcp (WNS $best ns)"
}
write_checkpoint -force $bdir/routed.dcp
report_utilization -file $bdir/utilization.rpt
report_utilization -hierarchical -hierarchical_depth 8 -file $bdir/utilization_hier.rpt
report_timing_summary -max_paths 5 -file $bdir/timing.rpt
report_route_status -file $bdir/route_status.rpt
puts "=== a2600 mono: WNS $wns ns"
if {$stop eq "route"} {
  if {$wns < 0} {
    puts "=== a2600 mono: timing failed, no bitstream"
  } else {
    write_bitstream -force $bdir/a2600_mono.bit
    puts "=== bitstream: $bdir/a2600_mono.bit [file size $bdir/a2600_mono.bit] bytes"
  }
}
