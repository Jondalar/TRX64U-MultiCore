# Out-of-context synthesis of the Atari 2600 partition. Sourced from host/ by host/core.tcl.
# Needs $part and $bdir. Sets l2_dcp.
set a26 ../cores/a2600
set l2_dcp [file join $bdir layer2_a2600_ooc.dcp]
create_project -in_memory -part $part
set_property target_language Verilog [current_project]
set vhdl [list \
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
read_vhdl -vhdl2008 -library work $vhdl
read_verilog -sv [list $a26/rtl/detect2600.sv $a26/rtl/video_stabilize.sv]
read_verilog [list $a26/trx/a2600_regs.v $a26/trx/a2600_nco.v $a26/trx/a2600_pixw.v $a26/trx/a2600_pots.v $a26/layer2_a2600.v]
synth_design -top layer2_a2600 -part $part -mode out_of_context
write_checkpoint -force $l2_dcp
report_utilization -file $bdir/utilization_a2600_synth.rpt
close_project
puts "=== a2600: layer2 synthesized out of context ($l2_dcp)"
