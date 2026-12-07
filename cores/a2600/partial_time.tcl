# The colour clock is sys_clk gated by a pulse at least 8 sys_clk cycles apart
# (layer2_a2600.v: one colour enable per 8 palette enables). Vivado still times
# those flops at one sys_clk period, because the gate is a LUT on sys_clk.
# This does not re-place. It records that requirement and writes the partial
# when the real slack is non-negative. Run from host/ on the routed checkpoint.
set bdir build_a2600
if {[info exists ::env(TRX_BUILD)] && $::env(TRX_BUILD) ne ""} { set bdir $::env(TRX_BUILD) }
open_checkpoint $bdir/core_routed.dcp
set n [get_nets l2/machine/machine/cpu_clk_g]
set pins [get_pins -quiet -of_objects $n -filter {IS_LEAF && REF_PIN_NAME == C}]
if {[llength $pins] < 2} { error "partial_time: colour-clock net has [llength $pins] clock pins" }
set cells [get_cells -of_objects $pins]
puts "=== a2600: colour clock $n, [llength $cells] flops, multicycle 8"
set_multicycle_path 8 -setup -from $cells -to $cells
set_multicycle_path 7 -hold  -from $cells -to $cells
set p [get_timing_paths -setup -max_paths 1]
set wns [expr {[llength $p] == 0 ? 1000.0 : [get_property SLACK $p]}]
set h [get_timing_paths -hold -max_paths 1]
set whs [expr {[llength $h] == 0 ? 1000.0 : [get_property SLACK $h]}]
puts "=== a2600: WNS $wns ns, WHS $whs ns"
if {$wns < 0 || $whs < 0} { error "partial_time: timing still fails" }
write_bitstream -force -cell l2 $bdir/a2600_partial.bit
puts "=== a2600: partial [file size $bdir/a2600_partial.bit] bytes"
